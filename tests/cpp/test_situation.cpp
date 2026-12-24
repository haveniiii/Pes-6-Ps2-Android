// Casos leídos del juego (estado, balón parado y quién tiene la pelota) y la situación que deben dar.
#include <cstdio>
#include <vector>

#include "../../third_party/PS2Recomp/ps2xRuntime/src/lib/pes6_situation.h"

static std::vector<uint8_t> ram(32u << 20);

static int at(uint8_t l0, uint8_t l1, uint8_t l2, uint8_t restart, bool ours, uint8_t feet, bool keeper = false,
              float height = 28.0f, uint8_t action = 0, bool run = false) {
    std::fill(ram.begin(), ram.end(), uint8_t{0});
    for (int i = 0; i < 8; ++i) ram[0x592800 + i * 0x28] = 0xFF;
    ram[0x592800] = 0; ram[0x592801] = 1; ram[0x592810] = 14;   // mando 1, visita, jugador 14
    ram[0x58E5B0 + 14 * 0x240 + 0x16] = action;
    ram[0xCBBDE0] = l0; ram[0xCBBDE1] = l1; ram[0xCBBDE2] = l2;
    ram[0x591F24] = restart; ram[0x591E67 + 1] = ours ? 0 : 1; ram[0x591E67] = ours ? 1 : 0;
    ram[0x591E4C] = feet; ram[0x591F14] = keeper;
    const float y = -height;
    std::memcpy(&ram[0x5A0BA4], &y, 4);
    return pes6Situation(ram.data(), run);
}

int main() {
    const struct { const char *name; int got, want; } t[] = {
        {"entrada al estadio", at(0, 0, 0, 0, true, 0), FC_SCENE},
        {"festejo", at(4, 12, 1, 7, true, 0), FC_SCENE},
        {"repeticion", at(4, 12, 2, 7, true, 0), FC_REPLAY},
        {"saque inicial", at(4, 14, 16, 7, true, 10), FC_WAIT},
        {"con la pelota", at(4, 1, 0, 0, true, 14), FC_BALL},
        {"corriendo con ella", at(4, 1, 0, 0, true, 14, false, 28, 25, true), FC_DASH},
        {"entre toques de conduccion", at(4, 1, 0, 0, true, 0, false, 28, 25), FC_BALL},
        {"la tiene un companero", at(4, 1, 0, 0, true, 16), FC_RECEIVE},
        {"la tiene el rival", at(4, 1, 0, 0, false, 3), FC_DEFEND},
        {"pelota alta del rival", at(4, 1, 0, 0, false, 0, false, 700), FC_AERIAL},
        {"nuestro arquero", at(4, 1, 0, 0, true, 12, true), FC_KEEPER},
        {"arquero rival", at(4, 1, 0, 0, false, 1, true), FC_DEFEND},
        {"tiro libre a favor", at(4, 14, 16, 1, true, 14), FC_FREE_KICK},
        {"tiro libre en contra", at(4, 14, 16, 1, false, 3), FC_WALL},
        {"lateral", at(4, 14, 16, 2, true, 14), FC_THROW},
        {"corner", at(4, 14, 16, 3, true, 14), FC_CORNER},
        {"penal a favor", at(4, 14, 16, 4, true, 14), FC_PENALTY},
        {"tanda, pateo", at(4, 5, 8, 8, true, 14), FC_PENALTY},
        {"tanda, atajo", at(4, 5, 8, 8, false, 0), FC_SAVE},
        {"penal en contra", at(4, 14, 16, 4, false, 3), FC_SAVE},
    };
    int bad = 0;
    at(4, 14, 16, 2, true, 14);   // en red este equipo puede ser el mando 2: el lateral es del rival
    ram[0x592828] = 1; ram[0x592829] = 0; ram[0x592838] = 3;
    if (pes6Situation(ram.data(), false, 1) != FC_DEFEND) { std::printf("mando 2: lateral del rival\n"); ++bad; }
    for (const auto &c : t)
        if (c.got != c.want) { std::printf("%s: dio %d, debia dar %d\n", c.name, c.got, c.want); ++bad; }
    return bad;
}
