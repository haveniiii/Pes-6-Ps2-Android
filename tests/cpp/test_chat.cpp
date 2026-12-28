// El chat del final del partido online: llega una vez y en orden aunque se pierdan paquetes, se limpia y se puede silenciar.
#include <cstdio>
#include <cstdlib>
#include <random>

#include "ps2_chat.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

using ps2x::net::Chat;
using ps2x::net::ChatLine;

static std::minstd_rand rng(3);

static void run(Chat &a, Chat &b, uint64_t &now, int ms, int loss) {
    for (int i = 0; i < ms; i += 5, now += 5) {
        uint8_t p[Chat::kMaxPacket];
        for (Chat *from : {&a, &b})
            if (const size_t n = from->encode(p, now); n && static_cast<int>(rng() % 100) >= loss) (from == &a ? b : a).decode(p, n);
    }
}

int main() {
    CHECK(Chat::clean("  hola\n\tñandú   qué tal ") == "hola ñandú qué tal");
    CHECK(Chat::clean("\xE2\x80\xAE" "abc\xFF\xC3") == "abc" && Chat::clean("\n \r").empty());  // marcas de dirección y UTF-8 roto
    CHECK(Chat::clean("\xE2\x9A\xBD gol") == "\xE2\x9A\xBD gol");
    std::string longest;
    for (int i = 0; i < 200; ++i) longest += "ñ";
    CHECK(Chat::clean(longest).size() == Chat::kMaxText && Chat::clean("a" + longest).size() == Chat::kMaxText - 1);  // sin cortar una letra

    Chat a(7), b(7), other(8);
    uint64_t now = 1000;
    CHECK(!a.say("  ") && a.say("uno") && a.say("dos") && b.say("tres"));
    run(a, b, now, 20000, 40);
    CHECK(b.lines().size() == 3 && b.lines()[0] == (ChatLine{true, "tres"}));
    CHECK(b.lines()[1] == (ChatLine{false, "uno"}) && b.lines()[2] == (ChatLine{false, "dos"}));
    CHECK(a.lines().size() == 3);
    uint8_t p[Chat::kMaxPacket];
    CHECK(a.encode(p, now) == 0 || a.encode(p, now) == 0);  // sin nada pendiente, calla

    b.mute(true);
    CHECK(a.say("no se ve"));
    run(a, b, now, 5000, 0);
    b.mute(false);
    CHECK(a.say("sí se ve"));
    run(a, b, now, 5000, 0);
    CHECK(b.lines().size() == 4 && b.lines()[3].text == "sí se ve");

    int sent = 0;
    while (a.say("x")) ++sent;
    CHECK(sent == static_cast<int>(Chat::kWaiting));
    run(a, other, now, 2000, 0);
    CHECK(other.lines().empty());  // otro partido
    for (int i = 0; i < 40; ++i) { a.say("m" + std::to_string(i)); run(a, b, now, 1000, 0); }
    CHECK(b.lines().size() == Chat::kKept);
    b.clear();
    CHECK(b.lines().empty());
    return 0;
}
