// Online: el menú del final. El juego de los dos se queda quieto en el suyo mientras cada uno elige en una pantalla propia. Lo que quiere cada
// jugador viaja como botones, en los turnos de siempre: los dos equipos lo ven en el mismo turno y la revancha parte igual en ambos.
#pragma once
#include <cstdint>

namespace pes6::online {

class EndMenu {
public:
    enum class Want : uint8_t { Choosing, Rematch, Teams, Details, Leave };  // lo que se ve al lado del nombre
    static constexpr int kWants = 5;

    // Los dos sticks apretados y una dirección: nadie llega con eso puesto de la jugada. Se manda mientras dure, no como un toque.
    static uint16_t code(Want w) {
        constexpr uint16_t kCodes[kWants] = {0, kSticks | 0x0010, kSticks | 0x0020, kSticks | 0x0040, kSticks | 0x0080};
        return kCodes[static_cast<int>(w)];
    }

    // Un turno, igual en los dos equipos. `here`: el juego está en el menú del final. Los botones no le llegan.
    // Devuelve Rematch o Teams una sola vez, cuando los dos quieren lo mismo; si no, Choosing.
    Want step(bool here, uint16_t (&pad)[2]) {
        if (!here) { *this = EndMenu(); return Want::Choosing; }
        for (int i = 0; i < 2; ++i) {
            if (m_want[i] != Want::Leave) m_want[i] = read(pad[i]);  // quien se fue no vuelve
            pad[i] = 0;
        }
        if (m_agreed || m_want[0] != m_want[1] || (m_want[0] != Want::Rematch && m_want[0] != Want::Teams)) return Want::Choosing;
        m_agreed = true;
        return m_want[0];
    }

    Want want(int side) const { return m_want[side]; }
    bool agreed() const { return m_agreed; }

private:
    static constexpr uint16_t kSticks = 0x0006;  // L3 y R3

    static Want read(uint16_t pad) {
        for (int i = 1; i < kWants; ++i)
            if (pad == code(static_cast<Want>(i))) return static_cast<Want>(i);
        return Want::Choosing;
    }

    Want m_want[2] = {};
    bool m_agreed = false;
};

}  // namespace pes6::online
