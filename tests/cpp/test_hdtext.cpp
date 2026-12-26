// Prueba de los textos en HD con una letra inventada. Con argumentos <HD_*.bin> <salida.raw> además carga la fuente real.
#include "pes6_hdtext.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

using namespace pes6::hdtext;
#define CHECK(c) do { if (!(c)) { std::printf("falla en la línea %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

constexpr int W = 128, H = 128;
std::vector<uint8_t> packedOf(const std::vector<uint8_t> &p) {
    std::vector<uint8_t> r(p.size() / 2);
    for (size_t i = 0; i < p.size(); ++i) r[i / 2] |= uint8_t(p[i] << (i % 2 * 4));
    return r;
}

int main(int argc, char **argv) {
    CHECK(!loadFont(nullptr, 0));
    const std::vector<uint8_t> junk(64, 0x55);
    CHECK(!loadFont(junk.data(), junk.size()));

    uint32_t clut[16];
    for (int i = 0; i < 16; ++i) clut[i] = i < 8 ? 0x00FFFFFFu | uint32_t(i * 128 / 7) << 24 : 0x80000000u;
    std::vector<uint8_t> page(W * H);
    std::vector<uint32_t> out(size_t(W) * H * kZoom * kZoom);
    const auto at = [&](int x, int y) { return out[size_t(y * kZoom + kZoom / 2) * W * kZoom + x * kZoom + kZoom / 2]; };
    const auto alpha = [&](int x, int y) { return at(x, y) >> 24; };
    CHECK(!render(page.data(), W, H, clut, out.data()));  // página desconocida: la dibuja el juego

    for (int y = 4; y < 14; ++y) for (int x = 6; x < 9; ++x) page[y * W + x] = 7;  // una "l"
    note(1, packedOf(page).data(), W, H, {0, 0, 20, 20, 'l', true, true});
    CHECK(render(page.data(), W, H, clut, out.data()));
    CHECK(alpha(7, 9) >= 126 && (at(7, 9) & 0xFFFFFFu) == 0xFFFFFFu);        // cuerpo blanco
    CHECK(alpha(5, 9) >= 120 && (at(5, 9) & 0xFFu) < 10u);         // contorno negro
    CHECK(alpha(2, 9) == 0 && alpha(16, 9) == 0);

    const std::vector<uint8_t> before = page;
    page[3 * W + 40] = 7;
    note(1, packedOf(page).data(), W, H, {32, 0, 16, 16, '.', false, false});
    CHECK(render(before.data(), W, H, clut, out.data()));  // el dibujo puede ir atrasado
    CHECK(render(page.data(), W, H, clut, out.data()));
    page[100 * W + 100] = 3;
    CHECK(!render(page.data(), W, H, clut, out.data()));
    note(1, packedOf(page).data(), W, H, {120, 0, 16, 16, 'x', false, false});  // se sale de la página: se ignora
    CHECK(!render(page.data(), W, H, clut, out.data()));

    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        const std::vector<uint8_t> font((std::istreambuf_iterator<char>(f)), {});
        CHECK(loadFont(font.data(), font.size()));
        CHECK(!loadFont(font.data(), font.size() / 2));
        CHECK(loadFont(font.data(), font.size()));
    }
    std::puts("ok");
}
