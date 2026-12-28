// La pantalla del final online: qué quiere cada uno, qué se ve cuando el rival se va, y el resultado con tanda de penales.
#include <cstdio>
#include <cstdlib>

#include "pes6_online_final.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n%s", __FILE__, __LINE__, #c, ui.describe().c_str()); std::exit(1); } } while (0)

using namespace pes6::online;
using Want = EndMenu::Want;

int main() {
    FinalUi ui;
    CHECK(ui.describe().empty());
    FinalScore s;
    s.side = 1, s.goals[0] = 1, s.goals[1] = 1;
    CHECK(s.result() == 'E');
    s.shootout[0] = 4, s.shootout[1] = 3;
    CHECK(s.result() == 'P' && s.played("NICO", 20261228).line() == "P 1 1 20261228 NICO");
    s.side = 0;
    CHECK(s.result() == 'G');
    s.details = {{"Remates", "8", "11"}};
    Stats series;
    series.won = 2, series.lost = 1;
    ui.open("VICE", "NICO", s, series);
    const auto has = [&](const char *text) { return ui.describe().find(text) != std::string::npos; };
    const auto step = [&](Key k, Want theirs = Want::Choosing, bool gone = false) { return ui.step(k, {}, theirs, gone); };
    CHECK(step(Key::None) == Want::Choosing && has("VICE\n1 - 1\nNICO\nPenales 4 - 3\n") && has("VICE 2 - 1 NICO"));
    CHECK(step(Key::None, Want::Rematch) == Want::Choosing && has("Revancha\tNICO: listo\t0") && has("NICO\tQuiere revancha\t1"));
    CHECK(step(Key::Ok) == Want::Rematch && has("Revancha\t1 de 2\t0"));
    CHECK(step(Key::Ok) == Want::Choosing);  // se arrepiente
    CHECK(step(Key::Down) == Want::Choosing && step(Key::Ok) == Want::Teams);
    CHECK(ui.step(Key::None, {Tap::Row, FinalUi::kDetails, ""}, Want::Choosing, false) == Want::Teams && has("1\nDetalles del partido\n"));  // la sigue pidiendo
    CHECK(step(Key::None, Want::Choosing, true) == Want::Details && has("NICO se fue. Puedes seguir viendo los detalles.") && has("Remates\t8\t11"));
    CHECK(step(Key::Back, Want::Choosing, true) == Want::Choosing && has("Revancha\t\t1") && has("NICO\tSe fue\t2"));
    CHECK(ui.step(Key::None, {Tap::Row, FinalUi::kRematch, ""}, Want::Choosing, true) == Want::Choosing);  // apagada
    CHECK(step(Key::Down, Want::Choosing, true) == Want::Choosing && step(Key::Ok, Want::Choosing, true) == Want::Leave && step(Key::Ok) == Want::Leave);

    const auto over = [](int period, int home, int away, Moment::Rule extra, Moment::Rule shootout, int last = 3, bool played = false) {
        Moment m;
        m.period = period, m.goals[0] = home, m.goals[1] = away, m.extra = extra, m.shootout = shootout, m.lastExtra = last, m.shootoutPlayed = played;
        return m.over();
    };
    const auto Unknown = Moment::Unknown, No = Moment::No, Yes = Moment::Yes;
    CHECK(!over(0, 2, 0, No, No) && over(1, 2, 0, Unknown, Unknown) && over(1, 2, 0, Yes, Yes));  // entretiempo; alguien ganó en 90
    CHECK(over(1, 1, 1, No, No) && !over(1, 1, 1, Yes, Yes) && !over(1, 1, 1, No, Yes) && !over(1, 1, 1, Unknown, Unknown));
    CHECK(!over(2, 2, 1, Yes, Yes) && over(3, 2, 1, Yes, Yes) && !over(3, 1, 1, Yes, Yes) && over(3, 1, 1, Yes, No) && !over(3, 2, 1, Yes, Yes, Unknown));
    CHECK(over(4, 1, 1, Unknown, Unknown, Unknown, true));  // tras la tanda

    int cross = 0, down = 0;
    for (int t = 0; t < EndPress::kTurns; ++t) {
        const uint16_t b = EndPress::at(Want::Teams, t), before = t ? EndPress::at(Want::Teams, t - 1) : 0;
        if (b != before && b == 0x40) ++down;
        if (b != before && b == 0x4000) { ++cross; CHECK(down == 2); }
    }
    CHECK(cross == 1);
    return 0;
}
