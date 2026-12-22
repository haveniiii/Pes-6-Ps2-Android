// Test del OverlayManager sin el runtime: el registro es un mapa falso.
#include "pes6_overlays.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void gameA(uint8_t*, R5900Context*, PS2Runtime*) {}
static void gameB(uint8_t*, R5900Context*, PS2Runtime*) {}
static void selA(uint8_t*, R5900Context*, PS2Runtime*) {}
static void title(uint8_t*, R5900Context*, PS2Runtime*) {}
static void trap(uint8_t*, R5900Context*, PS2Runtime*) {}

static const pes6::OvlFn kGame[] = {{0x871040u, gameA}, {0x871100u, gameB}};
static const pes6::OvlFn kSelect[] = {{0x871040u, selA}};
static const pes6::OvlFn kTitle[] = {{0x841040u, title}};
static const pes6::OvlImage game{15u, 0x871000u, 0xBF6000u, kGame, 2u};
static const pes6::OvlImage select_{18u, 0x871000u, 0x890000u, kSelect, 1u};
static const pes6::OvlImage title_{7u, 0x841000u, 0x850000u, kTitle, 1u};

static const pes6::OvlImage datos{29u, 0x880000u, 0x900000u, nullptr, 0u};

int main() {
    std::map<uint32_t, pes6::GuestFn> table;
    pes6::OverlayManager m([&](uint32_t a, pes6::GuestFn f) { table[a] = f; }, trap);
    m.add(&game);
    m.add(&select_);
    m.add(&title_);

    // nada activo al principio: no se registra nada
    CHECK(table.empty());
    CHECK(m.activeAt(0x871040u) == nullptr);

    // activar game registra todas sus funciones
    CHECK(m.activate(15u));
    CHECK(table[0x871040u] == gameA);
    CHECK(table[0x871100u] == gameB);
    CHECK(m.activeAt(0x871100u) == &game);

    // una imagen en otra ranura no toca la anterior
    CHECK(m.activate(7u));
    CHECK(table[0x871040u] == gameA);
    CHECK(table[0x841040u] == title);

    // select en la misma ranura: lo que era solo de game pasa a trampa, lo compartido es de select
    CHECK(m.activate(18u));
    CHECK(table[0x871040u] == selA);
    CHECK(table[0x871100u] == trap);
    CHECK(m.activeAt(0x8A0000u) == nullptr);   // era de game, fuera del rango de select
    CHECK(m.activeAt(0x871040u) == &select_);
    CHECK(m.activeAt(0x841040u) == &title_);

    // reactivar la misma imagen es idempotente
    CHECK(m.activate(18u));
    CHECK(table[0x871040u] == selA);

    // solo datos: no registra nada, pero desaloja a la imagen que pisa
    m.add(&datos);
    const size_t antes = table.size();
    CHECK(m.activate(29u));
    CHECK(table.size() == antes);
    CHECK(table[0x871040u] == trap);
    CHECK(m.activeAt(0x880000u) == &datos);

    // id desconocido
    CHECK(!m.activate(99u));

    // id duplicado
    bool threw = false;
    try { m.add(&game); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);

    if (failures) { std::printf("%d fallos\n", failures); return 1; }
    std::printf("overlay manager OK\n");
    return 0;
}
