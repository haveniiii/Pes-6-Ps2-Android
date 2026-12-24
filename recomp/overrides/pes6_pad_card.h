// Lo que cada jugador lleva al partido online de "Player Settings": velocidad y nombre del cursor, y el cursor del arquero.
// Registros de los mandos: 0x3AA200, 8 de 0x34 bytes: +2 velocidad (0 fijo..10 auto), +3 muestra (0 número, 1 nombre), +4 nombre, +0x32 arquero.
#pragma once
#include <cstdint>
#include <cstring>

namespace pes6 {

struct PadCard {
    static constexpr uint32_t kRecords = 0x3AA200u, kStride = 0x34u;
    static constexpr size_t kSize = 24u, kName = 16u;
    uint8_t speed = 6, display = 0, keeper = 0, name[kName] = {'A'}, unused[5] = {};

    static PadCard read(const uint8_t *rdram, int pad) {
        const uint8_t *const r = rdram + kRecords + kStride * static_cast<uint32_t>(pad);
        PadCard c;
        c.speed = r[2], c.display = r[3], c.keeper = r[0x32];
        std::memcpy(c.name, r + 4, kName);
        return c.checked();
    }

    // Llega de la red: fuera de rango se queda lo normal, y el nombre siempre termina y solo lleva letras visibles.
    PadCard checked() const {
        PadCard c = *this;
        const PadCard normal;
        if (c.speed > 10) c.speed = normal.speed;
        if (c.display > 1) c.display = normal.display;
        if (c.keeper > 1) c.keeper = normal.keeper;
        size_t n = 0;
        while (n < kName - 1 && c.name[n] >= 0x20 && c.name[n] < 0x7F) ++n;
        std::memset(c.name + n, 0, kName - n);
        if (n == 0) std::memcpy(c.name, normal.name, kName);
        std::memset(c.unused, 0, sizeof(c.unused));
        return c;
    }

    void write(uint8_t *rdram, int pad) const {
        uint8_t *const r = rdram + kRecords + kStride * static_cast<uint32_t>(pad);
        r[2] = speed, r[3] = display, r[0x32] = keeper;
        std::memcpy(r + 4, name, kName);
    }

    bool operator==(const PadCard &o) const { return std::memcmp(this, &o, sizeof(o)) == 0; }
};
static_assert(sizeof(PadCard) == PadCard::kSize);

// Quita "Player Settings" (función 0x8FF2C0) de los menús de pausa: desde ahí se cambia de equipo en pleno partido. 0x92DA00 tiene
// las 22 listas de {función, texto y color}, algunas repetidas y pegadas unas a otras, y 0x92DA60 cuántas filas trae cada una.
inline int hidePlayerSettings(uint8_t *rdram) {
    constexpr uint32_t kLists = 0x92DA00u, kCounts = 0x92DA60u, kMenus = 22u, kFrom = 0x92CD00u, kPlayerSettings = 0x8FF2C0u, kRow = 8u;
    uint32_t list[kMenus];
    std::memcpy(list, rdram + kLists, sizeof(list));
    uint8_t *const count = rdram + kCounts;
    for (uint32_t i = 0; i < kMenus; ++i)  // otro módulo en esa memoria: no es la tabla
        if (list[i] < kFrom || count[i] == 0u || list[i] + count[i] * kRow > kLists) return 0;
    int hidden = 0;
    for (uint32_t i = 0; i < kMenus; ++i) {
        uint8_t *const rows = rdram + list[i];
        for (uint32_t r = 0; r < count[i]; ++r) {
            uint32_t function;
            std::memcpy(&function, rows + r * kRow, 4);
            if (function != kPlayerSettings) continue;
            std::memmove(rows + r * kRow, rows + (r + 1u) * kRow, (count[i] - r - 1u) * kRow);
            for (uint32_t k = kMenus; k-- > i;)
                if (list[k] == list[i]) --count[k];
            ++hidden;
            break;
        }
    }
    return hidden;
}

}  // namespace pes6
