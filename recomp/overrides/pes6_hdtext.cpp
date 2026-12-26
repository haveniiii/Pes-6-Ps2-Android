// Las letras HD vienen de "PES6 HD Text" (github.com/angelballay/pes6-hd-text).
// Mod PES6 HD Text Original creado por PityCharly.
// El formato de las fuentes y las funciones de texto las identificó github.com/kilnan/pes6-recomp (GPL-3.0) [kilnan].
#include "pes6_hdtext.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace pes6::hdtext {
namespace {

struct Plane {  // cobertura 0..1
    int w = 0, h = 0;
    std::vector<float> v;
    Plane() = default;
    Plane(int w_, int h_) : w(w_), h(h_), v(size_t(w_) * h_) {}
    float &at(int x, int y) { return v[size_t(y) * w + x]; }
    float get(int x, int y) const { return v[size_t(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)]; }
    float bilinear(float x, float y) const {  // en píxeles, con el centro del primero en 0,5
        x -= 0.5f, y -= 0.5f;
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
        const float fx = x - x0, fy = y - y0;
        return (get(x0, y0) * (1 - fx) + get(x0 + 1, y0) * fx) * (1 - fy) + (get(x0, y0 + 1) * (1 - fx) + get(x0 + 1, y0 + 1) * fx) * fy;
    }
    float bicubic(float x, float y) const {  // Catmull-Rom
        x -= 0.5f, y -= 0.5f;
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
        const auto weights = [](float t, float *k) {
            k[0] = ((-0.5f * t + 1.0f) * t - 0.5f) * t, k[1] = (1.5f * t - 2.5f) * t * t + 1.0f;
            k[2] = ((-1.5f * t + 2.0f) * t + 0.5f) * t, k[3] = (0.5f * t - 0.5f) * t * t;
        };
        float kx[4], ky[4], sum = 0.0f;
        weights(x - x0, kx), weights(y - y0, ky);
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i) sum += get(x0 + i - 1, y0 + j - 1) * kx[i] * ky[j];
        return sum;
    }
};

struct Box { float x0, y0, x1, y1; };

// Caja de la tinta con decimales: un borde a medio cubrir cuenta por la mitad.
bool inkBox(const Plane &p, Box &b) {
    std::vector<float> col(p.w), row(p.h);
    float top = 0.0f;
    for (int y = 0; y < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const float v = p.v[size_t(y) * p.w + x];
            col[x] = std::max(col[x], v), row[y] = std::max(row[y], v), top = std::max(top, v);
        }
    const auto span = [top](const std::vector<float> &v, float &a, float &z) {
        int i = 0, j = int(v.size()) - 1;
        while (i < j && v[i] <= 0.12f) ++i;
        while (j > i && v[j] <= 0.12f) --j;
        a = i + 1.0f - v[i] / top, z = j + v[j] / top;
        if (z <= a) a = float(i), z = j + 1.0f;  // un solo píxel de tinta
    };
    if (top <= 0.12f) return false;
    span(col, b.x0, b.x1), span(row, b.y0, b.y1);
    return true;
}

uint32_t rd32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint16_t rd16(const uint8_t *p) { uint16_t v; std::memcpy(&v, p, 2); return v; }

struct Glyph { uint32_t offset; uint16_t size; uint8_t bytes, rows; };
std::vector<uint8_t> g_font;
std::unordered_map<uint32_t, Glyph> g_glyphs;

bool hdGlyph(uint32_t code, Plane &out) {
    const auto it = g_glyphs.find(code);
    if (it == g_glyphs.end()) return false;
    const Glyph &g = it->second;
    std::vector<uint8_t> raw(size_t(g.bytes) * g.rows);
    uLongf n = uLongf(raw.size());
    if (raw.empty() || uncompress(raw.data(), &n, &g_font[g.offset], g.size) != Z_OK || n != raw.size()) return false;
    out = Plane(g.bytes * 2, g.rows);
    for (size_t i = 0; i < raw.size(); ++i) {  // en el archivo, el primer píxel es la mitad alta
        const int a = raw[i] >> 4, b = raw[i] & 15;
        out.v[i * 2] = a < 8 ? a / 7.0f : 0.0f, out.v[i * 2 + 1] = b < 8 ? b / 7.0f : 0.0f;
    }
    return true;
}

// Letra del mod llevada a la caja de la del disco. El ancho no se aparta mucho del normal (1,36): una i o una l
// estiradas engordan.
bool fitted(const Plane &disc, uint32_t code, Plane &out) {
    Plane hd;
    Box a, b;
    if (!hdGlyph(code, hd) || !inkBox(disc, a) || !inkBox(hd, b)) return false;
    const float sx = 1.0f / std::clamp((a.x1 - a.x0) * kZoom / (b.x1 - b.x0), 1.22f, 1.5f);
    const float sy = (b.y1 - b.y0) / ((a.y1 - a.y0) * kZoom);
    const float ax = (a.x0 + a.x1) * 0.5f * kZoom, bx = (b.x0 + b.x1) * 0.5f;
    out = Plane(disc.w * kZoom, disc.h * kZoom);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const float u = bx + (x + 0.5f - ax) * sx, v = b.y0 + (y + 0.5f - a.y0 * kZoom) * sy;
            if (u >= 0.0f && v >= 0.0f && u <= hd.w && v <= hd.h) out.at(x, y) = std::clamp(hd.bicubic(u, v), 0.0f, 1.0f);
        }
    return true;
}

// Sin letra HD: se interpola la del disco y se corta a la mitad de la altura local, que conserva el grueso del trazo [kilnan].
Plane smooth(const Plane &p) {
    Plane top(p.w, p.h), out(p.w * kZoom, p.h * kZoom);
    for (int y = 0; y < p.h; ++y)
        for (int x = 0; x < p.w; ++x)
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) top.at(x, y) = std::max(top.at(x, y), p.get(x + i, y + j));
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const float u = (x + 0.5f) / kZoom, v = (y + 0.5f) / kZoom, m = top.bilinear(u, v);
            if (m > 0.02f) out.at(x, y) = std::clamp((p.bicubic(u, v) / m - 0.5f) * kZoom + 0.5f, 0.0f, 1.0f);
        }
    return out;
}

// Contorno: la tabla 5x5 del juego es un círculo de dos píxeles sin las esquinas.
Plane dilate(const Plane &p) {
    constexpr int r = kZoom * 8 / 5;
    Plane out(p.w, p.h);
    for (int y = 0; y < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const float v = p.v[size_t(y) * p.w + x];
            if (v <= 0.0f) continue;
            for (int j = std::max(-r, -y); j <= std::min(r, p.h - 1 - y); ++j)
                for (int i = std::max(-r, -x); i <= std::min(r, p.w - 1 - x); ++i)
                    if (i * i + j * j <= r * r) out.at(x + i, y + j) = std::max(out.at(x + i, y + j), v);
        }
    return out;
}

uint64_t hashStep(uint64_t h, uint64_t v) { return (h ^ v) * 0x100000001B3ull; }

uint64_t hashRect(const uint8_t *index, int stride, int x, int y, int w, int h) {
    uint64_t k = 0xCBF29CE484222325ull;
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) k = hashStep(k, index[size_t(j) * stride + i]);
    return k;
}

struct Drawn {
    Plane body;
    std::vector<uint16_t> mix;  // cuerpo y contorno por píxel, un byte cada uno
};
constexpr size_t kMaxDrawn = 2048, kMaxStates = 1024;
std::mutex g_lock;  // note() llega del hilo del juego y render() del que dibuja
std::unordered_map<uint32_t, std::vector<Cell>> g_pages;    // por página del juego
std::unordered_map<uint64_t, std::vector<Cell>> g_states;   // por contenido: el dibujo va atrasado respecto del juego
std::vector<uint64_t> g_order;                              // para olvidar los estados más viejos
size_t g_next = 0;
std::unordered_map<uint64_t, Drawn> g_drawn;                // letras ya hechas

const Drawn &menuLetter(const uint8_t *index, int stride, const Cell &c) {
    if (g_drawn.size() >= kMaxDrawn) g_drawn.clear();
    const auto [it, fresh] = g_drawn.try_emplace(hashStep(hashStep(c.pixels, c.code), c.outline));
    if (fresh) {
        Plane disc(c.w, c.h);
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const int n = index[size_t(c.y + y) * stride + c.x + x];
                disc.at(x, y) = n < 8 ? n / 7.0f : 0.0f;
            }
        if (!c.menu || !fitted(disc, c.code, it->second.body)) it->second.body = smooth(disc);
        const Plane &body = it->second.body, ring = c.outline ? dilate(body) : Plane(body.w, body.h);
        it->second.mix.resize(body.v.size());
        for (size_t i = 0; i < body.v.size(); ++i)
            it->second.mix[i] = uint16_t(std::lround(body.v[i] * 255.0f) | std::lround(ring.v[i] * (1.0f - body.v[i]) * 255.0f) << 8);
    }
    return it->second;
}

uint32_t pack(const float *rgba) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(std::clamp(std::lround(rgba[i]), 0l, 255l)) << (8 * i);
    return v;
}
float channel(uint32_t c, int i) { return float((c >> (8 * i)) & 0xFFu); }

// Cuerpo sobre contorno, con los colores de la paleta (el juego la recolorea por texto).
void paintMenu(const Drawn &d, const Cell &c, int stride, const uint32_t *clut, uint32_t *out) {
    const uint32_t bodyColor = clut[7], ringColor = clut[8];
    uint32_t last = ~0u, color = 0;  // casi todo es fondo o cuerpo lleno: el color se repite
    for (int y = 0; y < d.body.h; ++y) {
        const uint16_t *mix = &d.mix[size_t(y) * d.body.w];
        uint32_t *row = out + size_t(c.y * kZoom + y) * stride * kZoom + c.x * kZoom;
        for (int x = 0; x < d.body.w; ++x) {
            if (mix[x] != last) {
                last = mix[x];
                const float b = float(last & 255u) / 255.0f, o = float(last >> 8) / 255.0f, sum = b + o;
                float px[4];
                for (int k = 0; k < 3; ++k)  // lo transparente lleva el color vecino: el filtro no deja halo
                    px[k] = sum > 0.0f ? (channel(bodyColor, k) * b + channel(ringColor, k) * o) / sum : channel(c.outline ? ringColor : bodyColor, k);
                px[3] = channel(bodyColor, 3) * b + channel(ringColor, 3) * o;
                color = pack(px);
            }
            row[x] = color;
        }
    }
}

// Fuentes con paleta propia (degradados, borde incluido): se suaviza el alfa y se interpola el color.
void paintColor(const uint8_t *index, const Cell &c, int stride, const uint32_t *clut, uint32_t *out) {
    Plane alpha(c.w, c.h), tint[3] = {alpha, alpha, alpha};
    float top = 0.0f;
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            const uint32_t v = clut[index[size_t(c.y + y) * stride + c.x + x] & 15u];
            const float a = channel(v, 3) / 128.0f;
            alpha.at(x, y) = a, top = std::max(top, a);
            for (int k = 0; k < 3; ++k) tint[k].at(x, y) = channel(v, k) * a;
        }
    // La forma no cambia cuando el texto aparece o se desvanece: se recuerda por el alfa relativo.
    uint64_t shape = hashStep(c.pixels, 0x636F6C6Full);
    for (const float a : alpha.v) shape = hashStep(shape, uint64_t(top > 0.0f ? std::lround(a / top * 15.0f) : 0l));
    if (g_drawn.size() >= kMaxDrawn) g_drawn.clear();
    const auto [it, fresh] = g_drawn.try_emplace(shape);
    if (fresh) it->second.body = smooth(alpha);
    const Plane &cut = it->second.body;
    for (int y = 0; y < cut.h; ++y)
        for (int x = 0; x < cut.w; ++x) {
            const float u = (x + 0.5f) / kZoom, v = (y + 0.5f) / kZoom, a = alpha.bilinear(u, v);
            float px[4];
            for (int k = 0; k < 3; ++k) px[k] = a > 0.0f ? tint[k].bilinear(u, v) / a : channel(clut[0], k);
            px[3] = cut.v[size_t(y) * cut.w + x] * top * 128.0f;
            out[size_t(c.y * kZoom + y) * stride * kZoom + c.x * kZoom + x] = pack(px);
        }
}

}  // namespace

bool loadFont(const uint8_t *file, size_t size) {
    const std::lock_guard<std::mutex> hold(g_lock);
    g_glyphs.clear(), g_drawn.clear();
    if (size <= 32u) return false;
    uLongf n = rd32(file + 8);  // envoltura de Konami: 32 bytes, tamaños en +4 y +8, y zlib
    if (n < 16u || n > (16u << 20)) return false;
    g_font.assign(n, 0);
    if (uncompress(g_font.data(), &n, file + 32, uLong(size - 32u)) != Z_OK || n != g_font.size()) return false;
    const uint8_t *f = g_font.data();
    const size_t table = rd32(f + 4);
    if (table + 54u * 8u > n) return false;
    for (size_t k = 0; k < 54u; ++k) {
        const size_t count = rd16(f + table + k * 8u), at = rd32(f + table + k * 8u + 4u);
        if (at + count * 16u > n) return g_glyphs.clear(), false;
        for (size_t i = 0; i < count; ++i) {
            const uint8_t *g = f + at + i * 16u;
            const Glyph glyph{rd32(g + 12), rd16(g + 4), g[8], g[9]};
            if (size_t(glyph.offset) + glyph.size <= n) g_glyphs[rd32(g)] = glyph;
        }
    }
    return !g_glyphs.empty();
}

void note(uint32_t page, const uint8_t *packed, int w, int h, Cell cell) {
    if (cell.x < 0 || cell.y < 0 || cell.w <= 0 || cell.h <= 0 || cell.x + cell.w > w || cell.y + cell.h > h) return;
    std::vector<uint8_t> index(size_t(w) * h);
    for (size_t i = 0; i < index.size(); ++i) index[i] = (packed[i / 2] >> (i % 2 * 4)) & 15u;
    const auto pixels = [&](const Cell &c) { return hashRect(index.data(), w, c.x, c.y, c.w, c.h); };
    const uint64_t state = hashRect(index.data(), w, 0, 0, w, h);
    const std::lock_guard<std::mutex> hold(g_lock);
    std::vector<Cell> &cells = g_pages[page];
    cells.erase(std::remove_if(cells.begin(), cells.end(), [&](const Cell &c) {
        const bool apart = c.x + c.w <= cell.x || cell.x + cell.w <= c.x || c.y + c.h <= cell.y || cell.y + cell.h <= c.y;
        return !apart || c.x + c.w > w || c.y + c.h > h || pixels(c) != c.pixels;  // tapada, o de una página que ya no existe
    }), cells.end());
    cell.pixels = pixels(cell);
    cells.push_back(cell);
    if (g_states.count(state) == 0u) {
        if (g_order.size() < kMaxStates) g_order.push_back(state);
        else g_states.erase(g_order[g_next]), g_order[g_next] = state, g_next = (g_next + 1u) % kMaxStates;
    }
    g_states[state] = cells;
}

bool render(const uint8_t *index, int w, int h, const uint32_t *clut, uint32_t *out) {
    const uint64_t state = hashRect(index, w, 0, 0, w, h);
    const std::lock_guard<std::mutex> hold(g_lock);
    const auto it = g_states.find(state);
    if (it == g_states.end()) return false;
    const size_t wide = size_t(w) * kZoom;
    for (int y = 0; y < h; ++y) {
        uint32_t *row = out + size_t(y) * kZoom * wide;
        for (int x = 0; x < w; ++x) std::fill_n(row + size_t(x) * kZoom, kZoom, clut[index[size_t(y) * w + x] & 15u]);
        for (int j = 1; j < kZoom; ++j) std::memcpy(row + size_t(j) * wide, row, wide * 4u);
    }
    for (const Cell &c : it->second)
        if (c.menu || c.outline) paintMenu(menuLetter(index, w, c), c, w, clut, out);
        else paintColor(index, c, w, clut, out);
    return true;
}

}  // namespace pes6::hdtext
