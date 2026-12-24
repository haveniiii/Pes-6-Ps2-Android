// Lo que cada jugador lleva al partido online de "Player Settings": velocidad y nombre del cursor, y el cursor del arquero.
// Registros de los mandos: 0x3AA200, 8 de 0x34 bytes: +2 velocidad (0 fijo..10 auto), +3 muestra (0 número, 1 nombre del usuario, 2 nombre del futbolista), +4 nombre, +0x32 arquero.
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
        if (c.display > 2) c.display = normal.display;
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

// Button Configuration de un mando: opciones (tipo de pase largo, vaselina…) y qué hace cada botón, 16 acciones de 8 a 19.
struct PadButtons {
    static constexpr uint32_t kRecords = 0x591970u, kSize = 0x24u;
    uint8_t raw[kSize] = {};

    static PadButtons read(const uint8_t *rdram, int pad) {
        PadButtons b;
        std::memcpy(b.raw, rdram + kRecords + kSize * static_cast<uint32_t>(pad), kSize);
        return b;
    }
    bool valid() const {  // llega del rival
        for (uint32_t i = 0; i < kSize; ++i)
            if (i >= 15u && i < 31u ? raw[i] < 8u || raw[i] > 19u : raw[i] > 7u) return false;
        return true;
    }
    void write(uint8_t *rdram, int pad) const {
        if (valid()) std::memcpy(rdram + kRecords + kSize * static_cast<uint32_t>(pad), raw, kSize);
    }
};

// "Player Settings" también se abre desde la pausa. En línea cada uno puede cambiar ahí su cursor, pero no el lado (+1: -1 local,
// 1 visitante, 10 sin mando): se repone en cada cuadro, así que al confirmar siempre es el de quien retó y su rival.
inline void lockSides(uint8_t *rdram) {
    for (uint32_t pad = 0; pad < 8u; ++pad)
        rdram[PadCard::kRecords + PadCard::kStride * pad + 1u] = pad == 0u ? 0xFFu : pad == 1u ? 1u : 10u;
}

}  // namespace pes6
