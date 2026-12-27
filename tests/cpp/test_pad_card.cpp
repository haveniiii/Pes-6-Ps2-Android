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
    c.speed = 10, c.keeper = 1;
    c.setName("VICHO");
    c.write(ram.data(), 1);
    CHECK(PadCard::read(ram.data(), 1) == c && ram[0x3AA234 + 2] == 10 && ram[0x3AA234 + 0x32] == 1);

    ram[0x3AA237] = 0;  // número en su archivo de opciones: en línea igual sale el nombre de usuario
    CHECK(PadCard::read(ram.data(), 1).display == PadCard::kUserName);
    PadCard longName;
    longName.setName(std::string(40, 'Z'));
    CHECK(longName.checked().name[PadCard::kName - 2] == 'Z' && longName.name[PadCard::kName - 1] == 0);

    PadCard bad;  // de la red puede llegar cualquier cosa
    std::memset(&bad, 0xFF, sizeof(bad));
    CHECK(bad.checked() == PadCard{});
    std::memset(bad.name, 'Z', sizeof(bad.name));
    CHECK(bad.checked().name[PadCard::kName - 1] == 0 && bad.checked().name[PadCard::kName - 2] == 'Z');

    // La huella del mod viaja en lo que sobraba, y una versión anterior manda 0. No cambia los ajustes que se aplican.
    uint8_t wire[PadCard::kSize];
    std::memcpy(wire, &c, sizeof(wire));
    CHECK(PadCard::mod(wire) == 0);
    PadCard::setMod(wire, 0xABC89AF7u);
    PadCard back;
    std::memcpy(&back, wire, sizeof(wire));
    CHECK(PadCard::mod(wire) == 0xABC89AF7u && back.checked() == c.checked());

    // Alguien se pasó de lado y conectó un tercer mando: vuelve todo a su sitio sin tocar lo demás.
    ram[0x3AA201] = 1, ram[0x3AA235] = 0, ram[0x3AA269] = 1;
    const PadCard cards[2] = {PadCard{}, c};
    ram[0x3AA237] = 2, ram[0x3AA238] = 'X';  // y desde la pausa eligió el nombre del futbolista y otro nombre
    lockSides(ram.data(), cards);
    CHECK(ram[0x3AA201] == 0xFF && ram[0x3AA235] == 1 && ram[0x3AA269] == 10 && ram[0x3AA36D] == 10);
    CHECK(PadCard::read(ram.data(), 1) == c);

    PadButtons b;
    const uint8_t normal[16] = {8, 9, 10, 11, 12, 13, 14, 15, 8, 9, 10, 11, 16, 17, 18, 19};
    b.raw[0] = 1, std::memcpy(b.raw + 15, normal, 16);
    b.write(ram.data(), 1);
    CHECK(ram[0x591994] == 1 && ram[0x5919A3] == 8 && ram[0x591970] == 0 && PadButtons::read(ram.data(), 1).valid());
    PadButtons junk = b;
    junk.raw[20] = 200;
    junk.write(ram.data(), 1);
    CHECK(!junk.valid() && ram[0x591994 + 20] == 13);
    return 0;
}
