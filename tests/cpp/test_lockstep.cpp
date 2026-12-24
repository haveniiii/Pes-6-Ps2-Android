// Dos partidos con una red que pierde, repite y desordena paquetes: los dos deben jugar los mismos turnos con los mismos botones.
#include <cstdio>
#include <random>
#include <vector>

#include "ps2_lockstep.h"

using namespace ps2x::net;
#define CHECK(x) do { if (!(x)) { std::printf("falla linea %d: %s\n", __LINE__, #x); return 1; } } while (0)

static PadInput input(int side, uint32_t n) { PadInput p; p.buttons = static_cast<uint16_t>(n * 7919u + side * 31u); p.lx = static_cast<uint8_t>(n + side); return p; }

int main() {
    constexpr uint32_t kTurns = 5000;
    std::mt19937 rng(6);
    Lockstep game[2] = {{77, 5}, {77, 12}};  // cada uno con su retardo
    for (int s = 0; s < 2; ++s) { Card c{}; c.fill(static_cast<uint8_t>(s + 1)); game[s].setCard(c); }
    struct Packet { std::vector<uint8_t> data; int due; };
    std::vector<Packet> wire[2];
    uint32_t turn[2] = {0, 0};
    bool pushed[2] = {false, false};
    std::vector<uint64_t> played[2];
    for (int now = 0; now < 400000 && (turn[0] < kTurns || turn[1] < kTurns); ++now) {
        for (int s = 0; s < 2; ++s) {
            if (!pushed[s] && turn[s] < kTurns) {
                if (turn[s] % 60 == 0) game[s].setDelay(1 + rng() % 15);  // y cambiándolo en pleno partido
                game[s].push(turn[s], input(s, turn[s])); game[s].mark(turn[s], turn[s] * 1000ull); pushed[s] = true; }
            uint8_t b[Lockstep::kMaxPacket];
            const size_t n = game[s].encode(b, 0, 0);
            if (rng() % 100 >= 30) wire[1 - s].push_back({{b, b + n}, now + static_cast<int>(rng() % 6)});  // 30 % perdidos
            if (rng() % 10 == 0) wire[1 - s].push_back({{b, b + n}, now + 9});                              // repetidos tarde
            for (size_t i = 0; i < wire[s].size();) {
                if (wire[s][i].due > now) { ++i; continue; }
                Lockstep::Header h;
                CHECK(game[s].decode(wire[s][i].data.data(), wire[s][i].data.size(), h));
                wire[s].erase(wire[s].begin() + static_cast<long>(i));
            }
            if (pushed[s] && game[s].ready(turn[s])) {
                CHECK(game[s].peerCard()[0] == 2 - s && game[s].peerCard()[23] == 2 - s);  // lo del rival, desde el primer turno
                const PadInput &mine = game[s].local(turn[s]), &other = game[s].remote(turn[s]);
                const PadInput &first = s == 0 ? mine : other, &second = s == 0 ? other : mine;
                played[s].push_back(first.buttons * 65536ull + second.buttons);
                ++turn[s]; pushed[s] = false;
            }
        }
    }
    CHECK(turn[0] == kTurns && turn[1] == kTurns && played[0] == played[1]);
    CHECK(!game[0].desynced() && !game[1].desynced());

    // Lo apretado se juega `retardo` turnos después; al bajarlo, enseguida llega antes.
    Lockstep solo(3, 9);
    for (uint32_t t = 0; t < 200; ++t) {
        if (t == 100) solo.setDelay(4);
        solo.push(t, input(0, t));
        if (t >= 9 && t < 100) CHECK(solo.local(t).buttons == input(0, t - 9).buttons);
        if (t >= 110) CHECK(solo.local(t).buttons == input(0, t - 4).buttons);
    }

    // Un partido distinto se detecta.
    uint8_t b[Lockstep::kMaxPacket + 8];
    Lockstep::Header h;
    Lockstep a(1, 2), c(1, 2);
    for (uint32_t t = 0; t <= 32; ++t) { a.mark(t, t); c.mark(t, t + (t == 32)); }
    CHECK(c.decode(b, a.encode(b, 0, 0), h) && c.desyncTurn() == 32);

    // Nada de lo que llega de la red puede salirse de rango.
    Lockstep other(2, 2);
    CHECK(!c.decode(b, other.encode(b, 0, 0), h));  // otra partida
    const size_t n = a.encode(b, 0, 0);
    CHECK(!c.decode(b, n - 1, h) && !c.decode(b, n + 8, h) && !c.decode(b, 0, h));
    for (int field : {2, 3, 7}) {  // ack, first, delay+count
        a.encode(b, 0, 0);
        const uint32_t bad = 0xFFFFFFFFu;
        std::memcpy(b + field * 4, &bad, 4);
        CHECK(!c.decode(b, n, h));
    }
    return 0;
}
