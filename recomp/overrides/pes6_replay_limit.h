// Online: la repetición de un gol la maneja quien marcó y los Highlights siguen hasta START, así que el rival esperaría sin límite.
#pragma once
#include <cstdint>

namespace pes6::online {

class ReplayLimit {
public:
    // flow: estado del partido en 0xCBBDE0; {4, 12, 1} festejo o escena, {4, 12, 2} repetición, Highlights o menú del entretiempo.
    // module: el módulo cargado en 0x8F6000 (número en 0x8F6004); 15 es el visor de repeticiones y 13 el menú del entretiempo. true = ya pasaron 10 s: cualquiera la salta.
    // El tiempo es del reloj emulado, igual en los dos equipos. Ver la repetición otra vez no lo reinicia.
    bool step(const uint8_t *flow, uint32_t module, uint64_t vblank) {
        if (flow[0] != 4u || flow[1] != 12u) { m_running = false; return false; }
        if (flow[2] != 2u || module != kReplayModule) return false;
        if (!m_running) { m_running = true; m_since = vblank; }
        return vblank - m_since >= kLimit;
    }

private:
    static constexpr uint64_t kLimit = 600u;  // 10 s a 60 Hz
    static constexpr uint32_t kReplayModule = 15u;
    bool m_running = false;
    uint64_t m_since = 0;
};

}  // namespace pes6::online
