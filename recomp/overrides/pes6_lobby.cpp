#include "pes6_lobby.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>

namespace pes6::lobby {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
using Lines = std::vector<std::pair<std::string, std::string>>;

enum Kind : uint8_t { HELLO = 1, WELCOME, ROOMS_Q, ROOMS, ENTER, ROOM, LEAVE, ERROR, CODE_Q, CODE, USE, MATCH, INVITE_Q, INVITE, ANSWER,
                      CANCEL = 17, OVER = 19, BYE = 21 };
constexpr char kMagic[] = "P2S1";
// El servidor repite todo lo vigente con cada saludo (2 s): lo que deja de repetir ya no existe.
constexpr auto kHello = milliseconds(2000), kFirstHello = milliseconds(500), kGone = milliseconds(7000), kRetry = milliseconds(500);
constexpr int kTries = 6;

std::vector<std::string> split(const std::string &s, char by) {
    std::vector<std::string> out(1);
    for (const char c : s)
        if (c == by) out.emplace_back(); else out.back() += c;
    return out;
}

// Dirección propia en la red local: dos teléfonos en el mismo WiFi se ven por ahí. connect() en UDP no manda nada.
std::string localAddress(const sockaddr_in &server, int sock) {
    sockaddr_in mine{}, bound{};
    socklen_t len = sizeof(mine), blen = sizeof(bound);
    const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    char ip[INET_ADDRSTRLEN] = {};
    const bool got = s >= 0 && ::connect(s, reinterpret_cast<const sockaddr *>(&server), sizeof(server)) == 0 &&
                     ::getsockname(s, reinterpret_cast<sockaddr *>(&mine), &len) == 0 &&
                     ::getsockname(sock, reinterpret_cast<sockaddr *>(&bound), &blen) == 0 &&
                     ::inet_ntop(AF_INET, &mine.sin_addr, ip, sizeof(ip));
    if (s >= 0) ::close(s);
    return got ? std::string(ip) + ":" + std::to_string(ntohs(bound.sin_port)) : "";
}

}  // namespace

struct Client::Impl {
    mutable std::mutex mutex;
    std::string host, name, game, token;
    uint16_t port = 0;
    int sock = -1;
    sockaddr_in server{};
    bool resolved = false;
    View v;
    Clock::time_point heard{}, helloAt{}, roomAt{}, codeAt{}, inviteAt{};
    struct { uint8_t kind = 0; Lines kv; int left = 0; Clock::time_point at{}; } pending;  // se repite hasta que haya respuesta
    std::atomic<bool> stop{false};
    std::thread thread;

    std::string packet(uint8_t kind, const Lines &kv) const {
        std::string b(kMagic, 4);
        b += static_cast<char>(kind);
        if (!token.empty()) b += "token=" + token + "\n";
        for (const auto &[k, val] : kv) b += k + "=" + val + "\n";
        return b;
    }

    void send(uint8_t kind, const Lines &kv) {
        if (!resolved) return;
        const std::string b = packet(kind, kv);
        ::sendto(sock, b.data(), b.size(), 0, reinterpret_cast<const sockaddr *>(&server), sizeof(server));
    }

    void ask(uint8_t kind, Lines kv = {}, bool repeat = true) {
        const std::lock_guard<std::mutex> lock(mutex);
        send(kind, kv);
        pending = {kind, std::move(kv), repeat ? kTries : 0, Clock::now()};
    }

    void answered(std::initializer_list<uint8_t> kinds) {
        for (const uint8_t k : kinds)
            if (pending.kind == k) pending.left = 0;
    }

    void take(uint8_t kind, const std::string &body) {
        const auto now = Clock::now();
        Lines kv;
        for (const std::string &line : split(body, '\n'))
            if (const size_t eq = line.find('='); eq != std::string::npos) kv.emplace_back(line.substr(0, eq), line.substr(eq + 1));
        const auto get = [&kv](const char *k) { for (const auto &i : kv) if (i.first == k) return i.second; return std::string(); };
        if (kind == ERROR && get("why") == "off") {  // en cada saludo, hasta que se vuelva a activar
            const int ping = v.ping;
            v = {};
            v.off = true;
            v.ping = ping;
            heard = {};
            token.clear();
            pending.left = 0;
            return;
        }
        heard = now;
        v.off = false;
        switch (kind) {
        case WELCOME:
            if (token != get("token")) { token = get("token"); helloAt = {}; }  // el saludo con token trae lo vigente
            v.self = get("id");
            v.ping = static_cast<int>(std::chrono::duration_cast<milliseconds>(now - helloSent).count());
            break;
        case ROOMS:
            answered({ROOMS_Q});
            v.rooms.clear();
            for (const auto &[k, val] : kv)
                if (const auto f = split(val, '|'); k == "room" && f.size() == 4)
                    v.rooms.push_back({f[0], f[1], std::atoi(f[2].c_str()), std::atoi(f[3].c_str())});
            break;
        case ROOM:
            answered({ENTER, LEAVE});
            roomAt = now;
            v.match = {};  // en un partido el servidor no manda la sala
            v.room = get("id");
            v.roomName = get("name");
            v.players.clear();
            for (const auto &[k, val] : kv)
                if (const auto f = split(val, '|'); k == "player" && f.size() == 4)
                    v.players.push_back({f[0], f[1], f[2] == "1", std::atoi(f[3].c_str())});
            break;
        case CODE:
            answered({CODE_Q});
            codeAt = now;
            if (v.code != get("code")) std::printf("[online] codigo %s\n", get("code").c_str()), std::fflush(stdout);
            v.code = get("code");
            break;
        case INVITE: {
            answered({INVITE_Q});
            inviteAt = now;
            const auto a = split(get("from"), '|'), b = split(get("to"), '|');
            if (a.size() != 2 || b.size() != 2) break;
            v.invited = b[0] == v.self;
            const auto &o = v.invited ? a : b;
            v.rival = {o[0], o[1], false, std::atoi(get("ping").c_str())};
            break;
        }
        case MATCH:
            answered({USE, INVITE_Q, ANSWER});
            v.match = {static_cast<uint32_t>(std::strtoul(get("session").c_str(), nullptr, 10)), std::atoi(get("side").c_str()),
                       std::atoi(get("delay").c_str()), get("peer"), get("local"), get("name")};
            v.code.clear();
            v.rival = {};
            break;
        case ERROR:
            answered({ENTER, USE, INVITE_Q, ANSWER});
            v.error = get("why");
            if (v.error == "expired") v.code.clear();
            if (v.error == "gone" || v.error == "declined" || v.error == "expired") v.rival = {};
            break;
        }
    }

    Clock::time_point helloSent{};

    Lines hello() const {
        Lines kv{{"name", name}, {"game", game}, {"ping", std::to_string(v.ping)}, {"local", localAddress(server, sock)}};
        if (const char *key = std::getenv("PES6_ACCESO")) kv.emplace_back("acceso", key);  // Acceso.java, solo en las APK de prueba
        return kv;
    }

    void tick() {
        const auto now = Clock::now();
        const std::lock_guard<std::mutex> lock(mutex);
        v.online = heard != Clock::time_point{} && now - heard < kGone;
        if (now - roomAt > kGone) { v.room.clear(); v.players.clear(); }
        if (now - codeAt > kGone) v.code.clear();
        if (now - inviteAt > kGone) v.rival = {};
        if (now - helloAt >= (v.online || v.off ? kHello : kFirstHello)) {
            helloAt = helloSent = now;
            send(HELLO, hello());
        }
        if (pending.left > 0 && now - pending.at >= kRetry) {
            --pending.left;
            pending.at = now;
            send(pending.kind, pending.kv);
        }
    }

    void resolve() {  // puede tardar segundos: nunca con el candado tomado
        addrinfo hints{}, *r = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        sockaddr_in a{};
        for (const std::string &h : split(host, ','))  // hay redes móviles cuyo DNS no resuelve el dominio: después del nombre va la IP
            if (::getaddrinfo(h.c_str(), nullptr, &hints, &r) == 0 && r) break;
            else r = nullptr;
        if (!r) return;
        std::memcpy(&a, r->ai_addr, sizeof(a));
        ::freeaddrinfo(r);
        a.sin_port = htons(port);
        const std::lock_guard<std::mutex> lock(mutex);
        server = a;
        resolved = true;
    }

    void run() {
        while (!stop.load()) {
            if (!resolved) {
                resolve();
                if (!resolved) { std::this_thread::sleep_for(kRetry); continue; }
            }
            tick();
            pollfd p{sock, POLLIN, 0};
            if (::poll(&p, 1, 50) <= 0) continue;
            char b[1500];
            sockaddr_in from{};
            socklen_t len = sizeof(from);
            const ssize_t n = ::recvfrom(sock, b, sizeof(b), 0, reinterpret_cast<sockaddr *>(&from), &len);
            if (n < 5 || std::memcmp(b, kMagic, 4) != 0 || from.sin_addr.s_addr != server.sin_addr.s_addr || from.sin_port != server.sin_port)
                continue;
            const std::lock_guard<std::mutex> lock(mutex);
            take(static_cast<uint8_t>(b[4]), std::string(b + 5, static_cast<size_t>(n) - 5));
        }
    }
};

Client::Client(const std::string &host, uint16_t port, uint16_t localPort, std::string name, std::string game, std::string token) : d(new Impl) {
    d->token = std::move(token);
    d->host = host; d->port = port; d->name = std::move(name); d->game = std::move(game);
    sockaddr_in mine{};
    mine.sin_family = AF_INET;
    mine.sin_port = htons(localPort);
    d->sock = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (d->sock >= 0 && ::bind(d->sock, reinterpret_cast<const sockaddr *>(&mine), sizeof(mine)) != 0) {
        mine.sin_port = 0;  // puerto ocupado: cualquiera sirve
        if (::bind(d->sock, reinterpret_cast<const sockaddr *>(&mine), sizeof(mine)) != 0) { ::close(d->sock); d->sock = -1; }
    }
    if (d->sock >= 0) d->thread = std::thread([this] { d->run(); });
}

Client::~Client() {
    d->stop = true;
    if (d->thread.joinable()) d->thread.join();
    if (d->sock >= 0) ::close(d->sock);
}

bool Client::ok() const { return d->sock >= 0; }
View Client::view() const { const std::lock_guard<std::mutex> lock(d->mutex); return d->v; }
Link Client::link() const {
    const std::lock_guard<std::mutex> lock(d->mutex);
    sockaddr_in mine{};
    socklen_t len = sizeof(mine);
    char ip[INET_ADDRSTRLEN] = {};
    ::getsockname(d->sock, reinterpret_cast<sockaddr *>(&mine), &len);
    ::inet_ntop(AF_INET, &d->server.sin_addr, ip, sizeof(ip));
    return {std::string(ip) + ":" + std::to_string(d->port), d->packet(HELLO, d->hello()), d->token, ntohs(mine.sin_port)};
}
void Client::rename(const std::string &name) {
    const std::lock_guard<std::mutex> lock(d->mutex);
    d->name = name;
    d->helloAt = {};
}
void Client::clearError() { const std::lock_guard<std::mutex> lock(d->mutex); d->v.error.clear(); }

void Client::askRooms() { d->ask(ROOMS_Q); }
void Client::enter(const std::string &room) { d->ask(ENTER, {{"id", room}}); }
void Client::leave() { d->ask(LEAVE); }
void Client::askCode() { d->ask(CODE_Q); }
void Client::useCode(const std::string &code) { d->ask(USE, {{"code", code}}); }
void Client::invite(const std::string &player) { d->ask(INVITE_Q, {{"player", player}}); }
void Client::answer(const std::string &player, bool yes) {
    d->ask(ANSWER, {{"player", player}, {"ok", yes ? "1" : "0"}}, yes);
    if (yes) return;
    const std::lock_guard<std::mutex> lock(d->mutex);
    d->v.rival = {};
}
void Client::cancel() {
    d->ask(CANCEL, {}, false);
    const std::lock_guard<std::mutex> lock(d->mutex);
    d->v.code.clear();
    d->v.rival = {};
}
void Client::over() {
    d->ask(OVER, {}, false);
    const std::lock_guard<std::mutex> lock(d->mutex);
    d->v.match = {};
}
void Client::bye() { d->ask(BYE, {}, false); }

}  // namespace pes6::lobby
