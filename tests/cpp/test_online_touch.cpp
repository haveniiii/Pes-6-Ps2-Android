// Lo que ve y manda la pantalla táctil del online.
#include <cstdio>
#include <cstdlib>

#include "pes6_online_touch.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

using namespace pes6::online;

int main() {
    Touch t;
    t.push({Tap::Ok, 0, ""});
    CHECK(t.shown().empty() && t.pop().what == Tap::None);  // sin menú no se guarda nada
    Screen s;
    s.title = "SALAS", s.help = "Elige", s.items = {"Sala 1   5/16", "Sala 2   0/16"}, s.cursor = 1;
    t.publish(Touch::describe(s, "VICE", total({{'G', 3, 0, 0, "NICO"}, {'P', 0, 1, 0, "NICO"}})));
    CHECK(t.shown() == "0\nSALAS\nElige\n1\n0\n0\n2\nSala 1   5/16\nSala 2   0/16\nVICE\nPartidos jugados\t2\nGanados\t1\nEmpatados\t0\nPerdidos\t1\nGoles a favor\t3\n"
                       "Goles en contra\t1\nMejor racha\t1 ganado\nMayor goleada\t3 - 0\nGP");
    t.push({Tap::Row, 1, "Sala 2   0/16"}), t.push({Tap::Back, 0, ""});
    CHECK(t.pop().row == 1 && t.pop().what == Tap::Back && t.pop().what == Tap::None);
    t.push({Tap::Ok, 0, ""});
    t.publish("");
    CHECK(t.pop().what == Tap::None);  // al cerrar, lo pendiente se olvida
    return 0;
}
