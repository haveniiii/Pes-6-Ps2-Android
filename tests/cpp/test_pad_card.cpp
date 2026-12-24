// Ajustes que cada jugador lleva al partido online, y los lados fijos.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "pes6_pad_card.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace pes6;

int main() {
    std::vector<uint8_t> ram(0x2000000);

    PadCard c;
    c.speed = 10, c.display = 2, c.keeper = 1;
    std::memcpy(c.name, "VICHO", 6);
    c.write(ram.data(), 1);
    CHECK(PadCard::read(ram.data(), 1) == c && ram[0x3AA234 + 2] == 10 && ram[0x3AA234 + 0x32] == 1);

    PadCard bad;  // de la red puede llegar cualquier cosa
    std::memset(&bad, 0xFF, sizeof(bad));
    CHECK(bad.checked() == PadCard{});
    std::memset(bad.name, 'Z', sizeof(bad.name));
    CHECK(bad.checked().name[PadCard::kName - 1] == 0 && bad.checked().name[PadCard::kName - 2] == 'Z');

    // Alguien se pasó de lado y conectó un tercer mando: vuelve todo a su sitio sin tocar lo demás.
    ram[0x3AA201] = 1, ram[0x3AA235] = 0, ram[0x3AA269] = 1;
    lockSides(ram.data());
    CHECK(ram[0x3AA201] == 0xFF && ram[0x3AA235] == 1 && ram[0x3AA269] == 10 && ram[0x3AA36D] == 10);
    CHECK(PadCard::read(ram.data(), 1) == c);
    return 0;
}
