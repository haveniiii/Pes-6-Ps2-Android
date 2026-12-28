// Estadísticas del online: una línea por partido terminado en un archivo del teléfono, y los totales salen de leerlas. Un corte no cuenta.
#pragma once
#include <algorithm>
#include <cstdio>
#include <istream>
#include <string>
#include <vector>

namespace pes6::online {

struct Played {
    char result = 'E';  // G, E o P; aparte de los goles, porque un empate puede definirse por penales
    int scored = 0, conceded = 0, day = 0;  // day: 20261228, la fecha del teléfono
    std::string rival;

    std::string line() const {
        std::string name = rival;
        std::replace_if(name.begin(), name.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
        return std::string(1, result) + " " + std::to_string(scored) + " " + std::to_string(conceded) + " " + std::to_string(day) + " " + name;
    }
};

struct Stats {
    int played = 0, won = 0, drawn = 0, lost = 0, scored = 0, conceded = 0;
    int streak = 0;                // más victorias seguidas
    int bestFor = 0, bestAgainst = 0;  // mayor goleada; 0-0 = todavía no gana por goles
    std::string last;              // los últimos 5, el más nuevo al final
};

// Las líneas dañadas (se cerró la app a medio escribir) se saltan.
inline std::vector<Played> readPlayed(std::istream &in) {
    std::vector<Played> all;
    for (std::string line; std::getline(in, line);) {
        Played p;
        int at = 0;
        if (std::sscanf(line.c_str(), "%c %d %d %d%n", &p.result, &p.scored, &p.conceded, &p.day, &at) != 4) continue;
        if ((p.result != 'G' && p.result != 'E' && p.result != 'P') || p.scored < 0 || p.conceded < 0 || p.scored > 99 || p.conceded > 99) continue;
        if (static_cast<size_t>(at) < line.size()) p.rival = line.substr(static_cast<size_t>(at) + 1);
        all.push_back(p);
    }
    return all;
}

// Con `rival`, solo los jugados contra ese nombre (y con `day`, ese día): no hay cuentas, así que dos personas con el mismo nombre se suman.
inline Stats total(const std::vector<Played> &all, const std::string &rival = "", int day = 0) {
    Stats s;
    int run = 0;
    for (const Played &p : all) {
        if (!rival.empty() && p.rival != rival) continue;
        if (day != 0 && p.day != day) continue;
        ++s.played;
        (p.result == 'G' ? s.won : p.result == 'P' ? s.lost : s.drawn)++;
        s.scored += p.scored, s.conceded += p.conceded;
        run = p.result == 'G' ? run + 1 : 0;
        s.streak = std::max(s.streak, run);
        const int by = p.scored - p.conceded, best = s.bestFor - s.bestAgainst;
        if (by > best || (by > 0 && by == best && p.scored > s.bestFor)) s.bestFor = p.scored, s.bestAgainst = p.conceded;
        s.last += p.result;
    }
    if (s.last.size() > 5) s.last.erase(0, s.last.size() - 5);
    return s;
}

}  // namespace pes6::online
