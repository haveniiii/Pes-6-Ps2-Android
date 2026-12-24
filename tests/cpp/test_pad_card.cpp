// Ajustes que cada jugador lleva al partido online, y la pausa sin "Player Settings".
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "pes6_pad_card.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace pes6;

int main() {
    std::vector<uint8_t> ram(0x2000000);
    const auto put = [&](uint32_t at, uint32_t v) { std::memcpy(&ram[at], &v, 4); };
    const auto get = [&](uint32_t at) { uint32_t v; std::memcpy(&v, &ram[at], 4); return v; };

    PadCard c;
    c.speed = 10, c.display = 1, c.keeper = 1;
    std::memcpy(c.name, "VICHO", 6);
    c.write(ram.data(), 1);
    CHECK(PadCard::read(ram.data(), 1) == c && ram[0x3AA234 + 2] == 10 && ram[0x3AA234 + 0x32] == 1);

    PadCard bad;  // de la red puede llegar cualquier cosa
    std::memset(&bad, 0xFF, sizeof(bad));
    CHECK(bad.checked() == PadCard{});
    std::memset(bad.name, 'Z', sizeof(bad.name));
    CHECK(bad.checked().name[PadCard::kName - 1] == 0 && bad.checked().name[PadCard::kName - 2] == 'Z');

    CHECK(hidePlayerSettings(ram.data()) == 0);  // sin la tabla cargada no toca nada
    // Dos listas pegadas y el resto de los 22 menús repitiendo la segunda.
    const uint32_t a = 0x92CD40, b = a + 3 * 8;
    const uint32_t rows[] = {1, 0x8FF2C0, 3, 4, 0x8FF2C0, 6, 7};
    for (uint32_t i = 0; i < 7; ++i) put(a + i * 8, rows[i]), put(a + i * 8 + 4, 100 + i);
    for (uint32_t i = 0; i < 22; ++i) put(0x92DA00 + i * 4, i ? b : a), ram[0x92DA60 + i] = i ? 4 : 3;
    CHECK(hidePlayerSettings(ram.data()) == 2);
    CHECK(ram[0x92DA60] == 2 && get(a) == 1 && get(a + 8) == 3 && get(a + 12) == 102);
    CHECK(ram[0x92DA61] == 3 && ram[0x92DA75] == 3 && get(b) == 4 && get(b + 8) == 6 && get(b + 16) == 7);
    CHECK(hidePlayerSettings(ram.data()) == 0 && ram[0x92DA60] == 2);  // la segunda vez ya no hay nada
    return 0;
}
