// Online: 3 pausas de 70 s por jugador. START la pide y toma efecto cuando el balón sale de juego. Ahí el partido queda guardado y cada
// equipo abre su propio menú de pausa, a solas; al terminar los dos, se vuelve a ese punto y se aplican los cambios de ambos.
#pragma once
#include <cstdint>

namespace pes6::online {

class MatchPause {
public:
    enum : uint16_t { kStart = 0x0008, kLeft = 0x0080, kTriangle = 0x1000, kCross = 0x4000 };
    static constexpr int kLimit = 70 * 60;  // turnos
    static constexpr int kGiveUp = 15 * 60;  // si al cerrar a la fuerza algo no responde
    static constexpr uint32_t kSettle = 90;  // recién terminada una escena, START era para saltarla
    static constexpr int kGrace = 45;  // al abrir: un botón que venía de la jugada no cuenta en el menú
    static constexpr int kEach = 3;

    struct Game {
        bool playing = false;    // en la cancha: ni repetición ni escena
        bool scene = true;       // repetición, festejo o fuera del partido: START es del juego
        bool shootout = false;   // tanda de penales: no hay pausa
        bool dead = false;       // balón parado
        bool paused = false;
        bool formation = false;  // "Formation Settings" abierta
        bool ready[2] = {};      // ese lado ya salió ("Please wait")
        bool sub = false;        // otra pantalla de la pausa o un aviso
    };

    void reset() { *this = MatchPause(); }

    // Partido normal, un turno: START no llega al juego, solo pide. true = la pausa toma efecto ahora.
    bool step(const Game &g, uint16_t (&pad)[2]) {
        ++m_now;
        if (g.scene) m_scene = m_now;
        if (g.shootout) m_who = -1;
        const uint16_t raw[2] = {pad[0], pad[1]};
        bool opens = false;
        if (!g.scene) {  // también mientras se prepara un saque: ahí START abría la pausa original, compartida y sin límite
            for (int i = 0; i < 2; ++i) {
                if ((raw[i] & kStart) && !(m_last[i] & kStart) && m_who < 0 && !g.shootout && m_now - m_scene > kSettle) {
                    if (m_left[i] > 0) m_who = i;
                    else m_denied[i] = m_now;
                }
                pad[i] = static_cast<uint16_t>(raw[i] & ~kStart);
            }
            if (m_who >= 0 && g.playing && g.dead && !m_open) {
                m_open = opens = true;
                --m_left[m_who];
                m_seen = false;
                m_where = 0;
            }
        }
        m_last[0] = raw[0], m_last[1] = raw[1];
        return opens;
    }

    // A solas, un turno: `pad` es el de este equipo, `t` los turnos desde que empezó. true = este jugador terminó.
    bool alone(const Game &g, int side, int t, uint16_t &pad) {
        if (!g.paused) {
            if (m_seen || t > 300) return true;
            pad = t % 16 >= 12 ? kStart : 0;  // la abre
            return false;
        }
        if (!m_seen) m_seen = true, m_opened = t;
        if (t - m_opened < kGrace) return pad = 0, false;
        if (t < kLimit) return false;
        if (t >= kLimit + kGiveUp) return true;
        pad = close(g, side, t);
        return false;
    }

    void back() { m_open = false, m_who = -1, m_last[0] = m_last[1] = 0xFFFF; }

    int asked() const { return m_who; }  // quién la pidió, −1 nadie
    bool open() const { return m_open; }
    int left(int side) const { return m_left[side]; }
    static int seconds(int t) { return t >= kLimit ? 0 : (kLimit - t + 59) / 60; }
    bool denied(int side) const { return m_denied[side] != 0u && m_now - m_denied[side] < 120u; }

private:
    // Se acabó el tiempo: un toque cada tanto, según dónde esté. Triángulo vuelve atrás y, en la lista de la formación, deja el cursor en "Exit".
    uint16_t close(const Game &g, int side, int t) {
        const int where = g.formation ? 1 : g.sub ? 2 : 3;
        if (where != m_where) m_where = where, m_step = t;
        const int every = where == 2 ? 30 : 20, n = (t - m_step) / every;
        if ((t - m_step) % every < every - 4) return 0;
        if (where == 1) return g.ready[side] ? 0 : n % 6 == 5 ? kCross : kTriangle;
        // Triángulo cierra, o pregunta si se pierden los cambios (Yes está a la izquierda); START termina la repetición.
        constexpr uint16_t kOut[] = {kTriangle, kStart, kLeft, kCross};
        return where == 2 ? kOut[n % 4] : kStart;
    }

    int m_who = -1, m_left[2] = {kEach, kEach}, m_where = 0, m_step = 0, m_opened = 0;
    bool m_open = false, m_seen = false;
    uint16_t m_last[2] = {};
    uint32_t m_now = 0, m_scene = 0, m_denied[2] = {};
};

}  // namespace pes6::online
