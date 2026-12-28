// El menú del final online (revancha de a dos) y las estadísticas.
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "pes6_online_end.h"
#include "pes6_online_stats.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

using namespace pes6::online;
using Want = EndMenu::Want;

static Want turn(EndMenu &m, uint16_t a, uint16_t b, bool here = true) {
    uint16_t pad[2] = {a, b};
    const Want w = m.step(here, pad);
    CHECK(here ? pad[0] == 0 && pad[1] == 0 : pad[0] == a && pad[1] == b);  // en el menú nada le llega al juego; fuera, todo
    return w;
}

int main() {
    const uint16_t again = EndMenu::code(Want::Rematch), teams = EndMenu::code(Want::Teams), out = EndMenu::code(Want::Leave), see = EndMenu::code(Want::Details);
    EndMenu m;
    CHECK(turn(m, again, again, false) == Want::Choosing);
    CHECK(turn(m, 0x4000, 0x4008) == Want::Choosing && m.want(0) == Want::Choosing);  // X y START que venían del partido
    CHECK(turn(m, again, 0) == Want::Choosing && m.want(0) == Want::Rematch && m.want(1) == Want::Choosing);
    CHECK(turn(m, 0, again) == Want::Choosing && m.want(0) == Want::Choosing);  // uno se arrepintió justo cuando el otro aceptó
    CHECK(turn(m, teams, again) == Want::Choosing);
    CHECK(turn(m, again, see) == Want::Choosing && m.want(1) == Want::Details);
    CHECK(turn(m, again, again) == Want::Rematch && m.agreed());
    CHECK(turn(m, again, again) == Want::Choosing);  // una sola vez
    turn(m, 0, 0, false);
    CHECK(!m.agreed() && turn(m, teams, teams) == Want::Teams);  // el partido siguiente empieza de cero
    turn(m, 0, 0, false);
    turn(m, 0, out);
    CHECK(turn(m, again, again) == Want::Choosing && m.want(1) == Want::Leave);  // quien se fue no revive

    std::stringstream file;
    for (const Played &p : {Played{'G', 5, 0, 20261228, "NICO"}, Played{'G', 2, 1, 20261228, "ANA MARIA"}, Played{'E', 1, 1, 20261228, "NICO"}, Played{'P', 0, 0, 20261228, "NICO"}, Played{'G', 7, 2, 20261228, "NICO"}}) file << p.line() << "\n";
    file << "\nG 3\nX 1 1 A\nG 900 0 20261227 A\nP 0 3 20261227";  // dañadas, y una sin nombre
    const std::vector<Played> all = readPlayed(file);
    CHECK(all.size() == 6 && all[1].rival == "ANA MARIA" && all[5].rival.empty());
    const Stats s = total(all), nico = total(all, "NICO"), none = total({});
    CHECK(s.played == 6 && s.won == 3 && s.drawn == 1 && s.lost == 2 && s.scored == 15 && s.conceded == 7);
    CHECK(s.streak == 2 && s.bestFor == 7 && s.bestAgainst == 2 && s.last == "GEPGP");
    CHECK(nico.played == 4 && nico.won == 2 && nico.lost == 1);
    CHECK(total(all, "NICO", 20261228).played == 4 && total(all, "NICO", 20261227).played == 0);
    CHECK(none.played == 0 && none.last.empty() && none.bestFor == 0);
    return 0;
}
