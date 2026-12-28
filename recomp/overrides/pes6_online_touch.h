// Lo que la pantalla táctil de Android (Multijugador.java) dibuja y lo que se toca en ella. El juego publica una vez por cuadro desde su hilo;
// la pantalla lee y encola desde el suyo. El mando no pasa por aquí: sigue llegando por el juego.
#pragma once
#include <deque>
#include <mutex>
#include <string>

#include "pes6_online_stats.h"
#include "pes6_online_ui.h"

namespace pes6::online {

struct Tap {
    enum What { None, Row, Type, Ok, Back, Scroll } what = None;
    int row = 0;       // Row: cuál; Scroll: cuántas filas
    std::string text;  // Row: lo que decía; Type: la letra
};

class Touch {
public:
    // Una línea por dato: tipo, título, ayuda, cursor, filas ocultas arriba y abajo, cuántas filas, las filas; después el dueño de las estadísticas, "dato<tab>valor" y los
    // últimos resultados. Vacío = no hay menú.
    static std::string describe(const Screen &s, const std::string &name, const Stats &t) {
        const auto n = [](int v) { return std::to_string(v); };
        std::string out = n(static_cast<int>(s.kind)) + "\n" + s.title + "\n" + s.help + "\n" + n(s.cursor) + "\n" + n(s.above) + "\n" + n(s.below) + "\n" + n(static_cast<int>(s.items.size())) + "\n";
        for (const std::string &i : s.items) out += i + "\n";
        const auto row = [&](const char *es, const char *en, const std::string &v) { out += std::string(tr(es, en)) + "\t" + v + "\n"; };
        out += name + "\n";
        row("Partidos jugados", "Matches played", n(t.played));
        row("Ganados", "Won", n(t.won));
        row("Empatados", "Drawn", n(t.drawn));
        row("Perdidos", "Lost", n(t.lost));
        row("Goles a favor", "Goals for", n(t.scored));
        row("Goles en contra", "Goals against", n(t.conceded));
        row("Mejor racha", "Best streak", t.streak ? n(t.streak) + (t.streak == 1 ? tr(" ganado", " win") : tr(" ganados", " wins")) : "-");
        row("Mayor goleada", "Biggest win", t.bestFor ? n(t.bestFor) + " - " + n(t.bestAgainst) : "-");
        return out + t.last;
    }

    void publish(std::string now) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (now.empty()) m_taps.clear();
        m_now = std::move(now);
    }
    std::string shown() const { std::lock_guard<std::mutex> lock(m_mutex); return m_now; }

    void push(Tap t) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_now.empty() && m_taps.size() < 32) m_taps.push_back(std::move(t));
    }
    Tap pop() {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_taps.empty()) return {};
        Tap t = std::move(m_taps.front());
        m_taps.pop_front();
        return t;
    }

private:
    mutable std::mutex m_mutex;
    std::string m_now;
    std::deque<Tap> m_taps;
};

// Un toque pasado a las páginas; devuelve la tecla que falta apretar.
inline Key apply(Ui &ui, const Tap &t) {
    if (t.what == Tap::Row) return ui.tap(t.row, t.text) ? Key::Ok : Key::None;
    if (t.what == Tap::Scroll) ui.scroll(t.row);
    if (t.what == Tap::Type && !t.text.empty()) ui.type(t.text[0]);
    return t.what == Tap::Ok ? Key::Ok : t.what == Tap::Back ? Key::Back : Key::None;
}

}  // namespace pes6::online
