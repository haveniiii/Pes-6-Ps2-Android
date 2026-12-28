// La pantalla propia del final del partido online: qué muestra y qué hace cada botón o toque. Es de cada teléfono; lo único que se comparte con el
// rival es lo que quiere cada uno (pes6_online_end.h). El chat y el ping no pasan por aquí: la pantalla los lee de ps2x::net.
#pragma once
#include <string>
#include <vector>

#include "pes6_lang.h"
#include "pes6_online_end.h"
#include "pes6_online_touch.h"

namespace pes6::online {

struct Detail { std::string name, home, away; };

struct FinalScore {
    int side = 0, goals[2] = {}, shootout[2] = {-1, -1};  // en orden local y visitante; −1: sin tanda
    std::vector<Detail> details;

    char result() const {  // de este jugador; la tanda decide un empate, y sus goles no son goles
        const int mine = goals[side], theirs = goals[1 - side];
        if (mine != theirs) return mine > theirs ? 'G' : 'P';
        if (shootout[0] < 0 || shootout[0] == shootout[1]) return 'E';
        return shootout[side] > shootout[1 - side] ? 'G' : 'P';
    }
    Played played(const std::string &rival, int day) const { return {result(), goals[side], goals[1 - side], day, rival}; }
};

// El menú del final y los de descanso son el mismo para el juego: los separa el momento del partido. Con lo que no se sabe, no es el final:
// queda el menú del juego.
struct Moment {
    enum Rule { Unknown = -1, No, Yes, SilverGoal, GoldenGoal };  // los números de General Settings
    enum Period { First, Second, ExtraFirst, ExtraSecond, Shootout };
    int period = First, goals[2] = {}, shootoutGoals[2] = {};
    Rule extra = Unknown, shootout = Unknown;

    void rules(int e, int s) {  // si un valor no cuadra, no se cree ninguno
        const bool ok = e >= No && e <= GoldenGoal && s >= No && s <= Yes;
        extra = ok ? static_cast<Rule>(e) : Unknown, shootout = ok ? static_cast<Rule>(s) : Unknown;
    }

    bool over() const {
        const bool level = goals[0] == goals[1];
        if (period == Second) return !level || (extra == No && shootout == No);
        if (period == ExtraFirst) return !level && (extra == SilverGoal || extra == GoldenGoal);  // con alargue común se juega entero
        if (period == ExtraSecond) return !level || shootout == No;
        return period == Shootout && shootoutGoals[0] != shootoutGoals[1];  // antes de patear va 0-0
    }
};

class FinalUi {
public:
    using Want = EndMenu::Want;
    enum Row { kRematch, kTeams, kDetails, kLeave, kRows };

    void open(std::string me, std::string rival, FinalScore score, Stats series) {
        *this = FinalUi();
        m_me = std::move(me), m_rival = std::move(rival), m_score = std::move(score), m_series = series;
        m_open = true;
    }
    void close() { m_open = false; }
    bool isOpen() const { return m_open; }

    // Un paso por turno. `theirs`: lo que quiere el rival; `gone`: ya no está. Devuelve lo que quiere este jugador.
    Want step(Key k, const Tap &t, Want theirs, bool gone) {
        m_theirs = theirs, m_gone = gone || theirs == Want::Leave;
        if (m_want == Want::Leave) return m_want;
        if (m_gone && (m_want == Want::Rematch || m_want == Want::Teams)) m_want = Want::Choosing;
        if (m_gone && m_cursor < kDetails) m_cursor = kDetails;
        if (t.what == Tap::Back) k = Key::Back;
        if (m_details) {
            if (k == Key::Back || k == Key::Ok) m_details = false;
            return visible();
        }
        if (t.what == Tap::Row && t.row >= 0 && t.row < kRows && !off(t.row)) m_cursor = t.row, k = Key::Ok;
        const int first = m_gone ? kDetails : kRematch;
        if (k == Key::Down) m_cursor = m_cursor >= kLeave ? first : m_cursor + 1;
        if (k == Key::Up) m_cursor = m_cursor <= first ? kLeave : m_cursor - 1;
        if (k == Key::Ok && m_cursor == kDetails) m_details = true;
        if (k == Key::Ok && m_cursor == kLeave) m_want = Want::Leave;
        if (k == Key::Ok && m_cursor < kDetails) {  // otra vez en la misma: se arrepiente
            const Want w = m_cursor == kRematch ? Want::Rematch : Want::Teams;
            m_want = m_want == w ? Want::Choosing : w;
        }
        return visible();
    }

    // Una línea por dato: 0 menú o 1 detalles, título, ayuda, cursor; goles, tanda (o vacío); los dos nombres con su estado y su color
    // (0 normal, 1 listo, 2 se fue); la serie; las filas "texto<tab>marca<tab>apagada"; los detalles "dato<tab>local<tab>visitante".
    std::string describe() const {
        if (!m_open) return "";
        const auto n = [](int v) { return std::to_string(v); };
        const std::string home = m_score.side == 0 ? m_me : m_rival, away = m_score.side == 0 ? m_rival : m_me;
        std::string out = std::string(m_details ? "1\n" : "0\n") + (m_details ? tr("Detalles del partido", "Match details") : tr("Partido terminado", "Match over")) + "\n" + help() + "\n" + n(m_cursor) + "\n";
        out += home + "\n" + n(m_score.goals[0]) + " - " + n(m_score.goals[1]) + "\n" + away + "\n";
        out += (m_score.shootout[0] >= 0 ? std::string(tr("Penales ", "Penalties ")) + n(m_score.shootout[0]) + " - " + n(m_score.shootout[1]) : "") + "\n";
        out += m_me + "\t" + state(visible(), false) + "\t" + n(tone(visible(), false)) + "\n" + m_rival + "\t" + state(m_theirs, m_gone) + "\t" + n(tone(m_theirs, m_gone)) + "\n";
        out += m_me + " " + n(m_series.won) + " - " + n(m_series.lost) + " " + m_rival + "\n";
        const char *rows[kRows] = {tr("Revancha", "Rematch"), tr("Cambiar equipos", "Change teams"), tr("Detalles del partido", "Match details"), tr("Volver a la sala", "Back to the room")};
        out += n(kRows) + "\n";
        for (int i = 0; i < kRows; ++i) out += std::string(rows[i]) + "\t" + mark(i) + "\t" + (off(i) ? "1" : "0") + "\n";
        out += n(static_cast<int>(m_score.details.size())) + "\n";
        for (const Detail &d : m_score.details) out += d.name + "\t" + d.home + "\t" + d.away + "\n";
        return out;
    }

private:
    bool off(int row) const { return m_gone && row < kDetails; }
    Want visible() const { return m_want == Want::Choosing && m_details ? Want::Details : m_want; }  // quien pidió revancha la sigue pidiendo mientras mira

    static std::string state(Want w, bool gone) {
        if (gone) return tr("Se fue", "Left");
        switch (w) {
        case Want::Rematch: return tr("Quiere revancha", "Wants a rematch");
        case Want::Teams: return tr("Quiere otros equipos", "Wants new teams");
        case Want::Details: return tr("Viendo detalles", "Viewing details");
        case Want::Leave: return tr("Saliendo...", "Leaving...");
        default: return tr("Eligiendo...", "Choosing...");
        }
    }
    static int tone(Want w, bool gone) { return gone ? 2 : w == Want::Rematch || w == Want::Teams ? 1 : 0; }

    std::string mark(int row) const {
        const Want w = row == kRematch ? Want::Rematch : Want::Teams;
        if (row >= kDetails || m_gone) return "";
        if (m_theirs == w) return m_rival + tr(": listo", ": ready");
        return m_want == w ? tr("1 de 2", "1 of 2") : "";
    }

    std::string help() const {
        if (m_gone) return m_rival + (m_details ? tr(" se fue. Puedes seguir viendo los detalles.", " left. You can keep viewing the details.") : tr(" se fue. Mira los detalles o vuelve a la sala.", " left. View the details or go back to the room."));
        if (m_want == Want::Rematch || m_want == Want::Teams) return tr("Esperando a ", "Waiting for ") + m_rival + tr("... Elígelo otra vez para cancelar.", "... Choose it again to cancel.");
        if (m_theirs == Want::Rematch) return m_rival + tr(" quiere la revancha con los mismos equipos.", " wants a rematch with the same teams.");
        if (m_theirs == Want::Teams) return m_rival + tr(" quiere jugar otra con equipos distintos.", " wants another match with new teams.");
        return tr("La revancha empieza cuando los dos la eligen.", "The rematch starts once you both choose it.");
    }

    std::string m_me, m_rival;
    FinalScore m_score;
    Stats m_series;
    Want m_want = Want::Choosing, m_theirs = Want::Choosing;
    int m_cursor = 0;
    bool m_open = false, m_details = false, m_gone = false;
};

// Los botones que aprietan el menú del juego cuando los dos están de acuerdo; mientras dura, los mandos no cuentan. El cursor del juego sigue
// en la primera opción, porque nada le llegó. "Play again with the same teams", "To Mode Select menu", "Play again with different teams".
struct EndPress {
    static constexpr int kTurns = 90;  // más que el retardo máximo: lo que venía de camino ya pasó
    static uint16_t at(EndMenu::Want w, int turn) {
        constexpr uint16_t kDown = 0x0040u, kCross = 0x4000u;
        const auto held = [turn](int from) { return turn >= from && turn < from + 5; };
        if (w == EndMenu::Want::Rematch) return held(20) ? kCross : 0;
        if (w == EndMenu::Want::Teams) return held(20) || held(35) ? kDown : held(50) ? kCross : 0;
        return 0;
    }
};

}  // namespace pes6::online
