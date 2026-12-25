#include "pes6_online_pause.h"

#undef NDEBUG
#include <cassert>

using P = pes6::online::MatchPause;

struct Menu {  // el menú de pausa de un equipo, a solas
    P::Game g;
    int side, t = 0, depth = 0;
    uint16_t last = 0;
    explicit Menu(int s) : side(s) { g.playing = g.dead = true; }
    bool tick(P &p, uint16_t pad = 0) {
        if (p.alone(g, side, t++, pad)) return true;
        const uint16_t hit = static_cast<uint16_t>(pad & ~last);
        last = pad;
        if (!g.paused) g.paused = (hit & P::kStart) != 0;
        else if (g.formation) {
            if ((hit & P::kTriangle) && depth) --depth;
            else if ((hit & P::kCross) && !depth) g.formation = false;
        } else if (g.sub) { if (hit & P::kTriangle) g.sub = false; }
        else if (hit & P::kStart) g.paused = false;
        return false;
    }
    int run(P &p, int most) { int n = 0; while (n < most && !tick(p)) ++n; return n; }
};

int main() {
    P p;
    P::Game g;
    g.playing = true, g.scene = false;
    const auto step = [&](uint16_t a, uint16_t b) { uint16_t pad[2] = {a, b}; const bool r = p.step(g, pad); assert(g.scene || !((pad[0] | pad[1]) & P::kStart)); return r; };
    g.playing = false, g.scene = true;
    step(0, P::kStart), step(0, 0);  // salta la presentación y se pasa por un toque
    g.playing = true, g.scene = false;
    step(0, P::kStart);
    assert(p.asked() == -1);
    for (int i = 0; i < 120; ++i) step(0, 0);
    assert(!step(0, P::kStart));  // con el balón en juego solo queda pedida
    for (int i = 0; i < 300; ++i) assert(!step(0, 0));
    assert(p.asked() == 1 && !p.open() && p.left(1) == 3);
    step(P::kStart, 0);
    assert(p.asked() == 1);  // la del otro no cambia nada
    g.dead = true;
    assert(step(0, 0) && p.open() && p.left(1) == 2 && p.left(0) == 3);
    assert(!step(0, 0));  // una sola vez

    P a = p, b = p;  // cada equipo sigue con lo suyo
    Menu ma(0), mb(1);
    assert(ma.run(a, 100) == 100 && ma.g.paused);
    ma.g.formation = true, ma.depth = 3;  // el local, tres menús adentro, no toca nada más
    mb.run(b, 100);
    mb.g.sub = true;  // el visitante mira otra cosa y sale solo
    assert(mb.run(b, 1000) == 1000 && mb.g.sub);
    mb.g.sub = false;
    mb.tick(b, P::kStart);
    assert(!mb.g.paused && mb.tick(b));
    const int n = ma.run(a, 6000);
    assert(ma.t > P::kLimit && ma.t < P::kLimit + 600 && n < 6000 && !ma.g.paused);  // a los 70 s se cierra sola

    p.back();
    assert(p.asked() == -1 && !p.open());
    step(0, P::kStart);  // sigue apretado desde el menú: no pide otra
    assert(p.asked() == -1);
    for (int k = 0; k < 2; ++k) {
        step(0, 0);
        assert(step(0, P::kStart));
        p.back();
    }
    step(0, 0);
    assert(!step(0, P::kStart) && p.left(1) == 0 && p.denied(1) && p.left(0) == 3);

    uint16_t pad[2] = {P::kStart, 0};  // en una repetición START sigue siendo del juego
    g.playing = false, g.scene = true;
    assert(!p.step(g, pad) && pad[0] == P::kStart);

    p = P(), g = P::Game();
    g.scene = false, g.dead = true;  // el balón salió y se prepara el saque: START queda pedido, no llega al juego ni abre todavía
    for (int i = 0; i < 120; ++i) step(0, 0);
    assert(!step(P::kStart, 0) && p.asked() == 0 && p.left(0) == 3);
    g.playing = true;
    assert(step(0, 0) && p.left(0) == 2);
    p.back(), step(0, 0);
    g.playing = false, g.shootout = true;
    assert(!step(P::kStart, 0) && p.asked() == -1);
}
