// Pantalla ancha de PES6 (docs/pantalla-ancha.md). El cuadro del juego mide 512 de ancho y el presentador lo estira a
// toda la pantalla, así que aquí todo se comprime en x por k = (4/3) / aspecto para que al estirarse quede en proporción:
//  - 3D: se abre la proyección en 0x12A110, que arma todas las matrices de la cámara; el recorte y los cursores la siguen.
//  - 2D: cada objeto (sprite, texto, lista de cuadros) escribe su tramo del paquete GIF; antes del envío (0x1F5040) se
//    corrige la x de sus vértices. La RAM del juego no cambia, salvo esos paquetes.
// Las funciones y estructuras 2D las identificó github.com/kilnan/pes6-recomp (GPL-3.0) [kilnan].
#include "pes6_wide.h"
#include "pes6_camera.h"

#include "ps2_netplay.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

extern std::atomic<bool> g_ps2xTouchUi;  // host_sdl3.cpp: hay botones táctiles en pantalla
extern std::atomic<int> g_ps2xMenu;      // host_sdl3.cpp: 1 = los botones táctiles muestran cruceta y símbolos
extern std::atomic<float> g_ps2xAspect;  // host_sdl3.cpp: ancho / alto de la ventana
extern const float kNetAspect;           // ídem: la proporción con que el juego calcula en red

namespace pes6::wide {
namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu;
constexpr uint32_t kProj = 0x12A110u;       // arma las matrices del módulo de cámara 0x3FB0A0 [kilnan]
constexpr uint32_t kProjEnd = 0x12A6C4u;
constexpr uint32_t kProjDirty = 0x3FB402u;  // en 1, el próximo que lea una matriz llama a kProj [kilnan]
constexpr uint32_t kSend = 0x1F5040u;       // (cursor, inicio, 1): cierra y envía el paquete 2D [kilnan]
constexpr uint32_t kDrawReturn = 0x1EC2B4u; // $ra de las funciones de dibujo llamadas por el recorrido 0x1EC140

float g_k = 1.0f;
uint32_t g_scene = 0;
uint32_t g_texts = 0;  // textos de menú dibujados desde la última cuenta: en el partido, la pausa y el visor

uint32_t rd(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & kRamMask & ~3u), 4); return v; }
float rdf(const uint8_t *ram, uint32_t a) { float v; std::memcpy(&v, ram + (a & kRamMask & ~3u), 4); return v; }

// ---- 3D

PS2Runtime::RecompiledFunction g_origProj = nullptr;
uint32_t g_projBack = 0;  // $ra con que se entró a kProj; la usa un solo hilo del juego

// Fila r de una matriz del juego: aporta m[r][0] a x' y m[r][3] a w'. Comprime x alrededor de cx.
void squeeze(uint8_t *ram, uint32_t at, float cx, float k) {
    float m[16];
    std::memcpy(m, ram + at, sizeof(m));
    for (int r = 0; r < 4; ++r) m[r * 4] = cx * m[r * 4 + 3] + (m[r * 4] - cx * m[r * 4 + 3]) * k;
    std::memcpy(ram + at, m, sizeof(m));
}

float centre(const uint8_t *ram, uint32_t at, uint32_t axis = 0u) {  // fila 2 de una matriz de pantalla: centro * w
    const float w = rdf(ram, at + 0x2Cu);
    return w != 0.0f ? rdf(ram, at + 0x20u + axis * 4u) / w : 0.0f;
}

// En red el 3D se calcula igual en todos los equipos y se escala al dibujar (GS::View): v' = c + (v - c) * s.
struct View { float sx = 1.0f, sy = 1.0f, cx = 256.0f, cy = 256.0f; } g_view;  // centro en puntos de la capa 2D

void sendView(uint8_t *rdram, PS2Runtime *runtime) {
    const float cx = centre(rdram, 0x3FB1B0u), cy = centre(rdram, 0x3FB1B0u, 1u), z = camera::zoom();
    g_view = {g_k * kNetAspect * 0.75f * z, z, cx - 1792.0f, cy - 1792.0f};
    const auto fixed = [](float v, float unit) { return uint64_t(std::clamp(std::lround(v * unit), 0l, 65535l)); };
    const uint64_t packet[4] = {1u | (1u << 15) | (1ull << 60), 0xEu,
                                fixed(g_view.sx, 4096.0f) | fixed(g_view.sy, 4096.0f) << 16 | fixed(cx, 16.0f) << 32 | fixed(cy, 16.0f) << 48, GS::kRegView};
    runtime->memory().submitGifPacket(GifPathId::Path2, reinterpret_cast<const uint8_t *>(packet), sizeof(packet));
}

void projHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    // El planificador puede cortarla a la mitad: vuelve a entrar por un punto intermedio, con otro $ra, y solo al salir por
    // el $ra de la entrada están las matrices listas. Sin eso ese cuadro salía sin abrir, y en la pausa el fondo tiritaba.
    if (ctx->pc == kProj) {
        g_projBack = getRegU32(ctx, 31);
        camera::beforeProjection(rdram);
    }
    g_origProj(rdram, ctx, runtime);
    const bool net = ps2x::net::active();
    const float k = net ? 1.0f / (kNetAspect * 0.75f) : g_k;
    if (ctx->pc != g_projBack || k == 1.0f) return;
    if (net) sendView(rdram, runtime);
    const float c = centre(rdram, 0x3FB1B0u), c0 = centre(rdram, 0x3FB1F0u);
    squeeze(rdram, 0x3FB1B0u, c, k);    // vista -> pantalla
    squeeze(rdram, 0x3FB1F0u, c0, k);   // ídem, centro en 0
    squeeze(rdram, 0x3FB2B0u, c, k);    // mundo -> pantalla
    squeeze(rdram, 0x3FB2F0u, c0, k);
    squeeze(rdram, 0x3FB330u, 0.0f, k); // recorte
}

// ---- 2D

struct Object {
    uint32_t fn, arg, item, start;
};
std::vector<Object> g_objects;  // los del paquete en curso, en orden de dibujo
uint32_t g_cursor = 0;          // estructura del cursor del paquete (en la pila de 0x1EC140)

constexpr uint32_t kDraws[] = {0x1ECAA0u, 0x1DEA50u, 0x1D8750u, 0x1E5970u, 0x1DB050u, 0x1F2110u, 0x1F0C50u};
constexpr size_t kDrawCount = sizeof(kDraws) / sizeof(kDraws[0]);
PS2Runtime::RecompiledFunction g_origDraw[kDrawCount] = {};
PS2Runtime::RecompiledFunction g_origSend = nullptr;

// La clave de orden dice qué texto es: la pausa usa 3575-3650 y el visor de repetición 400; los carteles del juego (gol,
// tarjeta, cambio) usan 3250, 4175 y 12000 en adelante, y no son un menú.
constexpr bool matchSign(float key) { return key == 3250.0f || key >= 4000.0f; }

template <size_t I>
void drawHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kDraws[I]) {
        const bool listed = getRegU32(ctx, 31) == kDrawReturn;  // si no, la dibuja su nodo padre
        const uint32_t item = listed ? getRegU32(ctx, 16) : 0u;
        if (kDraws[I] == 0x1DEA50u && !(listed && matchSign(rdf(rdram, item)))) ++g_texts;
        if (listed) g_cursor = rd(rdram, item + 0x1Cu);
        if (g_cursor) g_objects.push_back({kDraws[I], getRegU32(ctx, 4), item, rd(rdram, g_cursor) & kRamMask});
    }
    g_origDraw[I](rdram, ctx, runtime);
}

const char *kindOf(uint32_t fn) {
    switch (fn) {
    case 0x1ECAA0u: return "lista";
    case 0x1DEA50u: return "texto";
    case 0x1D8750u: return "sprite";
    case 0x1E5970u: return "estado";
    case 0x1DB050u: return "icono";
    default: return "nodo";
    }
}

struct Box { float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; int n = 0; };

// Registros A+D de un tramo: f(dirección, registro).
template <typename F>
void eachReg(const uint8_t *ram, uint32_t from, uint32_t to, F f) {
    for (uint32_t a = (from + 15u) & ~15u; a + 16u <= to; a += 16u) {
        uint64_t hi;
        std::memcpy(&hi, ram + a + 8u, 8);
        if (hi < 0x80u) f(a, static_cast<uint32_t>(hi));
    }
}

Box boxOf(const uint8_t *ram, uint32_t from, uint32_t to) {
    Box b;
    eachReg(ram, from, to, [&](uint32_t a, uint32_t reg) {
        if (reg != 0x05u && reg != 0x0Du) return;
        const uint32_t xy = rd(ram, a);
        const float x = float(xy & 0xFFFFu) / 16.0f - 1792.0f, y = float(xy >> 16) / 16.0f - 1792.0f;
        b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x); b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
        ++b.n;
    });
    return b;
}

// Diagnóstico: con PS2X_SNAP_DIR, el archivo 2d.req pide la lista de objetos del cuadro en 2d.txt.
std::FILE *g_dump = nullptr;
bool g_dumped = false;  // a 30 cuadros/s hay vblanks sin dibujo: se espera al primero que traiga algo

void dump(const uint8_t *ram, uint32_t end) {
    g_dumped = true;
    for (size_t i = 0; i < g_objects.size(); ++i) {
        const Object &o = g_objects[i];
        const uint32_t to = i + 1 < g_objects.size() ? g_objects[i + 1].start : end;
        const Box b = boxOf(ram, o.start, to);
        std::fprintf(g_dump, "%-6s capa=%u clave=%.0f arg=%06x ", kindOf(o.fn), o.item ? ram[(o.item & kRamMask) + 0x14u] : 99u,
                     o.item ? rdf(ram, o.item) : -1.0f, o.arg);
        if (b.n) std::fprintf(g_dump, "x[%.0f,%.0f] y[%.0f,%.0f] v=%d", b.x0, b.x1, b.y0, b.y1, b.n);
        eachReg(ram, o.start, to, [&](uint32_t a, uint32_t reg) {
            if (reg == 0x40u) std::fprintf(g_dump, " scissor[%u,%u %u,%u]", rd(ram, a) & 0x7FFu, (rd(ram, a) >> 16) & 0x7FFu,
                                           rd(ram, a + 4u) & 0x7FFu, (rd(ram, a + 4u) >> 16) & 0x7FFu);
        });
        if (o.fn == 0x1DEA50u) {  // en una línea: lo lee tools/pes6_menu.py
            const char *text = reinterpret_cast<const char *>(ram + (rd(ram, o.arg + 0x18u) & kRamMask));
            std::string s(text, ::strnlen(text, 600));
            std::replace_if(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20u; }, ' ');
            std::fprintf(g_dump, " \"%s\"", s.c_str());
        }
        if (o.fn == 0x1D8750u) std::fprintf(g_dump, " banco=%08x pos=%.0f,%.0f", rd(ram, rd(ram, o.arg)), rdf(ram, o.arg + 0x70u), rdf(ram, o.arg + 0x74u));
        std::fputc('\n', g_dump);
        // una línea por tira: textura, color y caja
        uint32_t tex = 0, rgba = 0, texHi = 0;
        Box t;
        const auto flush = [&] {
            if (t.n) std::fprintf(g_dump, "    tex=%08x:%08x rgba=%08x x[%.1f,%.1f] y[%.1f,%.1f] v=%d\n", texHi, tex, rgba, t.x0, t.x1, t.y0, t.y1, t.n);
            t = Box{};
        };
        eachReg(ram, o.start, to, [&](uint32_t a, uint32_t reg) {
            if (reg == 0x06u) { flush(); tex = rd(ram, a); texHi = rd(ram, a + 4u); }
            if (reg == 0x01u) rgba = rd(ram, a);
            if (reg != 0x05u && reg != 0x0Du) return;
            const uint32_t xy = rd(ram, a);
            const float x = float(xy & 0xFFFFu) / 16.0f - 1792.0f, y = float(xy >> 16) / 16.0f - 1792.0f;
            t.x0 = std::min(t.x0, x); t.x1 = std::max(t.x1, x); t.y0 = std::min(t.y0, y); t.y1 = std::max(t.y1, y); ++t.n;
        });
        flush();
    }
    std::fputs("-- envio\n", g_dump);
}

// Composición. x, y en puntos del juego (0..512); "virtual" es la misma escala sobre el ancho real: 512 / k de lado a
// lado, centrada en 256. Cada tira se coloca con un corrimiento virtual y al final se comprime por k.
struct Strip { Box b; uint32_t first = 0, last = 0; };  // vértices en [first, last] (direcciones de los registros XYZ)

std::vector<Strip> stripsOf(const uint8_t *ram, uint32_t from, uint32_t to) {
    std::vector<Strip> out;
    bool open = false;
    eachReg(ram, from, to, [&](uint32_t a, uint32_t reg) {
        if (reg != 0x05u && reg != 0x0Du) return;
        if (reg == 0x0Du && !open) out.emplace_back();  // cada tira empieza con dos XYZ3 (sin dibujo) y sigue con XYZ2
        open = reg == 0x0Du;
        if (out.empty()) out.emplace_back();
        Strip &s = out.back();
        const uint32_t xy = rd(ram, a);
        const float x = float(xy & 0xFFFFu) / 16.0f - 1792.0f, y = float(xy >> 16) / 16.0f - 1792.0f;
        s.b.x0 = std::min(s.b.x0, x); s.b.x1 = std::max(s.b.x1, x); s.b.y0 = std::min(s.b.y0, y); s.b.y1 = std::max(s.b.y1, y);
        if (!s.b.n++) s.first = a;
        s.last = a;
    });
    return out;
}

void join(Box &a, const Box &b) {
    a.x0 = std::min(a.x0, b.x0); a.x1 = std::max(a.x1, b.x1); a.y0 = std::min(a.y0, b.y0); a.y1 = std::max(a.y1, b.y1); a.n += b.n;
}

struct Placed { Box b; float dx; bool fluid; };  // fluid: se ensanchó, y sus columnas se reparten a lo ancho
std::vector<Placed> g_panels;  // paneles ya colocados de la capa en curso: lo que se dibuja encima se mueve con ellos
float g_lastKey = 0.0f;        // cada capa se dibuja de la clave mayor a la menor: si sube, empezó otra

// Aire contra los costados. Con controles táctiles, los menús les dejan libres 150 puntos de cada lado (cruceta y rombo).
float g_edge = 12.0f;
constexpr float kBandPiece = 30.0f;

float sideShift() { return std::max(256.0f / g_k - 256.0f - g_edge, 0.0f); }

// Corrimiento de algo suelto: contra su costado o al centro, con un tramo gradual para lo que se desliza.
float looseShift(const Box &b) {
    const float e = sideShift(), c = (b.x0 + b.x1) * 0.5f;
    if (b.x0 < 45.0f && b.x1 < 340.0f) return -e;
    if (b.x1 > 467.0f && b.x0 > 160.0f) return e;
    const float t = std::clamp((std::fabs(c - 256.0f) - 60.0f) / 40.0f, 0.0f, 1.0f);
    return c < 256.0f ? -e * t : e * t;
}

// Una tabla ancha se estira hasta casi los bordes (es color liso) y cada cosa que lleva encima se corre lo que se corrió
// su punto de apoyo: el borde izquierdo, el centro o el derecho, según cómo esté alineada.
float fluidShift(const Placed &p, float at) {
    const float half = std::max(256.0f / g_k - g_edge - 8.0f, 248.0f), mid = (p.b.x0 + p.b.x1) * 0.5f;
    return 256.0f + (at - mid) * (2.0f * half / (p.b.x1 - p.b.x0)) - at;
}

// El último panel dibujado que contiene b, si hay.
const Placed *panelOf(const Box &b) {
    const float cx = (b.x0 + b.x1) * 0.5f, cy = (b.y0 + b.y1) * 0.5f;
    for (size_t i = g_panels.size(); i-- > 0;) {
        const Placed &p = g_panels[i];
        if (p.b.y1 > 480.0f && b.y0 >= 414.0f) continue;  // lista que sigue fuera de la pantalla: lo de abajo es la barra de ayuda
        if (cx > p.b.x0 - 4.0f && cx < p.b.x1 + 4.0f && cy > p.b.y0 - 4.0f && cy < p.b.y1 + 4.0f && b.x1 - b.x0 <= p.b.x1 - p.b.x0 + 24.0f) return &p;
    }
    return nullptr;
}

uint32_t g_beat = 0;  // vblanks

// Pantallas que no salen con las reglas generales; casi siempre un modelo 3D, que esta capa no corre, dentro de un recuadro 2D.
// Se reconocen por el objeto del fondo (escena, clave y caja) y desde ahí sus zonas mandan sobre las reglas generales.
struct Zone { float x0, x1, y0, y1; int to; };  // to: -1 al costado izquierdo, 0 no se corre, 1 a la ventana 3D (que mira x sin angostar), 2 al costado derecho, 3 lo menor de 1 y 2
struct Page { uint32_t scene; float key; Box sign;  // sign.x0 < 0: de cualquier ancho
              Zone zones[3]; uint32_t at; };
Page g_pages[] = {
    {6u, 4875.0f, {272.0f, 502.0f, 108.0f, 410.0f}, {{268.0f, 506.0f, 76.0f, 414.0f, 0}, {}}, 0u},                                   // Edit boots
    {4u, 3000.0f, {22.0f, 497.0f, 83.0f, 401.0f}, {{18.0f, 320.0f, 80.0f, 405.0f, -1}, {320.0f, 501.0f, 312.0f, 405.0f, 3}, {320.0f, 501.0f, 80.0f, 405.0f, 1}}, 0u},  // tienda: jugadores
    {7u, 3750.0f, {32.0f, 482.0f, 240.0f, 318.0f}, {{320.0f, 450.0f, 238.0f, 320.0f, 0}, {30.5f, 476.0f, 342.0f, 446.0f, 0}}, 0u},  // International Challenge: tarjeta y banderas al centro
    {7u, 4875.0f, {4.0f, 508.0f, 66.0f, 416.0f}, {{3.0f, 260.0f, 95.0f, 440.0f, -1}, {257.0f, 504.0f, 95.0f, 440.0f, 2}}, 0u},     // convocatoria: lista y atributos
    {7u, 4000.0f, {112.0f, 160.0f, 148.0f, 218.0f}, {{0.0f, 512.0f, 68.0f, 440.0f, 0}, {}}, 0u},                                  // calendario: casillas sueltas
    {7u, 4875.0f, {-1.0f, -1.0f, 120.0f, 416.0f}, {{0.0f, 512.0f, 100.0f, 438.0f, 0}, {}}, 0u},                                    // llave de copa: los cruces, de 8 o 16 equipos
};

void spotPage(const Box &all) {
    const auto near = [](float a, float b) { return std::fabs(a - b) < 2.0f; };
    for (Page &p : g_pages)
        if (p.scene == g_scene && p.key == g_lastKey && (p.sign.x0 < 0.0f || (near(p.sign.x0, all.x0) && near(p.sign.x1, all.x1))) && near(p.sign.y0, all.y0) && near(p.sign.y1, all.y1)) p.at = g_beat;
}

const Zone *zoneOf(const Box &b) {
    for (const Page &p : g_pages)
        if (p.scene == g_scene && p.at && g_beat - p.at <= 4u)
            for (const Zone &z : p.zones)
                if (b.x0 >= z.x0 && b.x1 <= z.x1 && b.y0 >= z.y0 && b.y1 <= z.y1) return &z;
    return nullptr;
}

float shiftOf(const Box &b, int align = 1) {
    if (const Zone *z = zoneOf(b)) {
        const float window = ((z->x0 + z->x1) * 0.5f - 256.0f) * (1.0f / g_k - 1.0f), e = sideShift();
        return z->to < 0 ? -e : z->to == 0 ? 0.0f : z->to == 1 ? window : z->to == 2 ? e : std::min(window, e);
    }
    if (b.y0 >= 438.0f || (g_scene != 5u && b.y1 <= 66.0f && b.x0 < 45.0f)) return 12.0f + 256.0f - 256.0f / g_k;  // pie y título: siempre en la esquina (la formación no tiene título: ahí es el equipo local)
    const Placed *p = panelOf(b);
    if (!p) return looseShift(b);
    return p->fluid ? fluidShift(*p, align == 0 ? b.x0 : align == 2 ? b.x1 : (b.x0 + b.x1) * 0.5f) : p->dx;
}

void setX(uint8_t *ram, uint32_t a, float x) {
    const uint32_t v = static_cast<uint32_t>(std::lround((std::clamp(x, -1700.0f, 2200.0f) + 1792.0f) * 16.0f)) & 0xFFFFu;
    std::memcpy(ram + a, &v, 2);
}
void setY(uint8_t *ram, uint32_t a, float y) {
    const uint32_t v = static_cast<uint32_t>(std::lround((std::clamp(y, -1700.0f, 2200.0f) + 1792.0f) * 16.0f)) & 0xFFFFu;
    std::memcpy(ram + a + 2u, &v, 2);
}

template <typename F>
void eachVertex(uint8_t *ram, const Strip &s, F f) {
    eachReg(ram, s.first, s.last + 16u, [&](uint32_t a, uint32_t reg) {
        if (reg != 0x05u && reg != 0x0Du) return;
        const uint32_t xy = rd(ram, a);
        f(a, float(xy & 0xFFFFu) / 16.0f - 1792.0f, float(xy >> 16) / 16.0f - 1792.0f);
    });
}

void shiftStrip(uint8_t *ram, const Strip &s, float dx) {
    eachVertex(ram, s, [&](uint32_t a, float x, float) { setX(ram, a, 256.0f + (x + dx - 256.0f) * g_k); });
}

// Piezas que el juego deja fuera del cuadro 4:3 (botones de más, paneles por entrar): en el ancho real quedarían a la vista.
bool parked(const Box &b) { return b.x0 > 511.0f || b.x1 < 0.0f || b.y0 > 700.0f || b.y1 < -200.0f; }

// Lo que llega al borde derecho o de abajo termina en 511,5 y 479,5: a más de 1x esa media fila queda sin pintar.
void bleed(uint8_t *ram, const Strip &s) {
    eachVertex(ram, s, [&](uint32_t a, float x, float y) {
        if (x > 511.0f && x < 512.0f) setX(ram, a, 512.5f);
        if (y > 479.0f && y < 480.0f) setY(ram, a, 480.5f);
    });
}

// Portada (escena 3): el logo viene pintado en el fondo, así que cubrir la pantalla lo recortaría; ver widenTitle.
bool onTitle(float key) { return g_scene == 3u && key == 1500.0f; }

void coverStrip(uint8_t *ram, const Strip &s) {  // el fondo cubre la pantalla en proporción
    bleed(ram, s);
    if (onTitle(g_lastKey)) return;
    const float focus = g_lastKey == 20000.0f ? 190.0f : 256.0f;  // en el menú principal, la cara del jugador
    eachVertex(ram, s, [&](uint32_t a, float, float y) { setY(ram, a, 256.0f + (y - focus) / g_k); });
}

constexpr uint32_t kInk = 0x0F1C14u, kInkSoft = 0x24382Bu, kGold = 0x46B4F2u, kGoldDark = 0x1C6CA8u;  // 0xBBGGRR

// Encabezado y pie de los menús: del gris original a la tinta y el filo dorado de la HUD. Son tiras de color liso.
void restyleBar(uint8_t *ram, const Strip &s) {
    if (rd(ram, s.first - 24u) != 1u) return;
    const auto half = [](uint32_t bgr) { return 0x80000000u | ((bgr >> 1) & 0x7F7F7Fu); };  // con textura, 0x80 es 1,0
    uint32_t color;
    switch (rd(ram, s.first - 32u)) {
    case 0x80191919u: color = half(kInkSoft); break;                   // cuerpo del encabezado
    case 0x804C4C4Cu: case 0x801C1C1Cu: color = half(kGold); break;    // borde de abajo del encabezado y de arriba del pie
    default: return;
    }
    std::memcpy(ram + s.first - 32u, &color, 4);
}

constexpr float kWide = 440.0f;  // desde aquí un panel ocupa el ancho entero

void placeObject(uint8_t *ram, const Object &o, uint32_t to, const Box &next) {
    const bool mainMenu = g_scene == 4u && g_lastKey > 19000.0f && g_lastKey < 20000.0f;  // logo y modos: una columna a la izquierda
    const float menuColumn = g_edge > 20.0f ? std::min(150.0f - 56.0f + 256.0f - 256.0f / g_k, 0.0f) : -118.0f;
    std::vector<Strip> strips = stripsOf(ram, o.start, to);
    eachReg(ram, o.start, to, [&](uint32_t a, uint32_t reg) {
        if (reg != 0x40u) return;  // SCISSOR: la ventana de una lista se mueve con su panel
        const uint32_t x = rd(ram, a), y = rd(ram, a + 4u);
        Box b;
        b.x0 = float(x & 0x7FFu); b.x1 = float((x >> 16) & 0x7FFu); b.y0 = float(y & 0x7FFu) * 1.0f + 32.0f; b.y1 = float((y >> 16) & 0x7FFu) + 32.0f;
        if (b.x0 < 2.0f && b.x1 > 508.0f) return;
        const Placed *p = panelOf(b);
        if (!p && b.x1 - b.x0 >= kWide) {  // llega antes que su tabla: solo importa el corte de arriba y abajo
            const uint32_t full = 511u << 16;
            std::memcpy(ram + a, &full, 4);
            return;
        }
        const bool whole = p && p->fluid;  // dentro de una tabla ensanchada, cada borde se corre como lo que hay en él
        const float dx = shiftOf(b);
        const auto at = [&](float v) { return uint32_t(std::clamp(std::lround(256.0f + (v + (whole ? fluidShift(*p, v) : dx) - 256.0f) * g_k), 0l, 511l)); };
        const uint32_t v = at(b.x0) | (at(b.x1) << 16);
        std::memcpy(ram + a, &v, 4);
    });
    // Grupos de tiras separados por más de 60 puntos: una misma lista puede traer lo de los dos equipos.
    std::vector<const Strip *> order;
    for (const Strip &s : strips) {
        if (parked(s.b)) eachVertex(ram, s, [&](uint32_t a, float, float) { setX(ram, a, 2200.0f); });
        else order.push_back(&s);
    }
    // Fondo con cosas encima en un mismo objeto (Liga Máster): cubre la pantalla solo lo que llega de arriba abajo.
    Box all;
    for (const Strip *t : order) join(all, t->b);
    spotPage(all);
    if (o.fn != 0x1DEA50u && all.x0 <= 1.0f && all.x1 >= 511.0f)
        std::erase_if(order, [&](const Strip *t) {
            if (t->b.y1 - t->b.y0 < 400.0f || (t->b.x0 > 1.0f && t->b.x1 < 511.0f)) return false;
            coverStrip(ram, *t);
            return true;
        });
    // Si el objeto trae además una franja que nace en un costado (el título), esa banda va por su lado.
    Box bar;
    for (const Strip *t : order)
        if (t->b.y1 - t->b.y0 < 60.0f && (t->b.x0 <= 1.0f) != (t->b.x1 >= 511.0f) && t->b.x1 - t->b.x0 >= kBandPiece) join(bar, t->b);
    const auto inBar = [&bar](const Strip *t) { return bar.n && t->b.y0 > bar.y0 - 2.0f && t->b.y1 < bar.y1 + 2.0f; };
    // Una caja centrada que pisa una tarjeta de un costado (Liga Máster): cada una por su lado.
    const auto centred = [](const Strip *t) { const float w = t->b.x1 - t->b.x0; return std::fabs(t->b.x0 + t->b.x1 - 512.0f) < 3.0f && w >= 90.0f && w < kWide; };
    Box mid, rest;
    for (const Strip *t : order)
        if (!inBar(t)) join(centred(t) ? mid : rest, t->b);
    const bool split = mid.n && rest.x1 - rest.x0 >= 90.0f &&
                       ((rest.x0 < 45.0f && rest.x0 < mid.x0 && rest.x1 < 340.0f) || (rest.x1 > 467.0f && rest.x1 > mid.x1 && rest.x0 > 160.0f));
    const auto part = [&](const Strip *t) { return inBar(t) ? 0 : split && centred(t) ? 1 : 2; };
    std::sort(order.begin(), order.end(), [&](const Strip *a, const Strip *b) {
        const int pa = part(a), pb = part(b);
        return pa != pb ? pa < pb : a->b.x0 < b->b.x0;
    });
    for (size_t i = 0; i < order.size();) {
        Box g = order[i]->b;
        bool band = false;  // una banda toca el costado con una pieza ancha; el resalte de un botón, al latir, con sus esquinas
        const auto touch = [&band](const Box &b) { band |= (b.x0 <= 1.0f || b.x1 >= 511.0f) && b.x1 - b.x0 >= kBandPiece; };
        touch(g);
        float hole = 0.0f;  // el mayor hueco entre piezas: una tabla no tiene, una hilera de tarjetas sí
        size_t j = i + 1;
        while (j < order.size() && order[j]->b.x0 <= g.x1 + 60.0f && part(order[j]) == part(order[i]) && zoneOf(order[j]->b) == zoneOf(order[i]->b)) {
            hole = std::max(hole, order[j]->b.x0 - g.x1);
            touch(order[j]->b);
            join(g, order[j++]->b);
        }
        const float w = g.x1 - g.x0, h = g.y1 - g.y0;
        const bool text = o.fn == 0x1DEA50u;
        const bool across = !text && g.x0 <= 1.0f && g.x1 >= 511.0f;
        if (across && h >= 400.0f) {  // fondo: cubre la pantalla en proporción, se recorta arriba y abajo
            for (; i < j; ++i) coverStrip(ram, *order[i]);
            continue;
        }
        if (across) {
            for (; i < j; ++i) bleed(ram, *order[i]), restyleBar(ram, *order[i]);
            continue;
        }  // franja de lado a lado: es color liso, ya llega a los bordes
        if (!text && band) {  // franja que nace en un costado: solo se alarga la punta que lo toca
            const bool left = g.x0 <= 1.0f;
            const float inner = left ? g.x1 : g.x0;
            const float dx = mainMenu ? menuColumn : std::fabs(inner - 256.0f) < 40.0f ? 0.0f : (left ? -1.0f : 1.0f) * sideShift();
            for (; i < j; ++i) {
                const Strip &t = *order[i];
                const float edge = left ? t.b.x0 : t.b.x1;
                const bool touches = left ? edge <= 1.0f : edge >= 511.0f;
                eachVertex(ram, t, [&](uint32_t a, float x, float) {
                    setX(ram, a, touches && std::fabs(x - edge) < 0.6f ? (left ? -2.0f : 514.0f) : 256.0f + (x + dx - 256.0f) * g_k);
                });
            }
            continue;
        }
        const Placed *table = text ? nullptr : panelOf(g);
        const bool row = table && table->fluid && w >= 0.9f * (table->b.x1 - table->b.x0);  // va de lado a lado de su tabla
        if (!text && (w >= kWide || row) && hole < 5.0f) {  // tabla ancha, o una fila suya
            const Placed fluid{row ? Box{table->b.x0, table->b.x1, g.y0, g.y1, g.n} : g, 0.0f, true};
            for (; i < j; ++i) eachVertex(ram, *order[i], [&](uint32_t a, float x, float) { setX(ram, a, 256.0f + (x + fluidShift(fluid, x) - 256.0f) * g_k); });
            g_panels.push_back(fluid);
            continue;
        }
        if (text && (g.x0 < 2.0f || g.x1 > 510.0f)) {  // texto deslizante: el juego lo corta a 512 de ancho; aquí se desvanece antes
            for (size_t n = i; n < j; ++n) {
                const Strip &t = *order[n];
                const uint32_t at = t.first - 32u;
                if (rd(ram, at + 8u) != 1u) continue;
                const float c = (t.b.x0 + t.b.x1) * 0.5f, fade = std::clamp(std::min(c, 512.0f - c) / 48.0f, 0.0f, 1.0f);
                ram[at + 3u] = uint8_t(float(ram[at + 3u]) * fade);
            }
        }
        const int align = text ? ram[(o.arg & kRamMask) + 0x75u] & 0xFu : 1;  // TextObject: 0 izquierda, 1 centro, 2 derecha [kilnan]
        // Una barra de desplazamiento suelta va con la lista de su izquierda. Si se dibuja antes que ella, es el objeto que sigue.
        Box where = g;
        if (!text && w <= 12.0f && h >= 150.0f && !panelOf(g)) {
            if (next.n && std::fabs(next.x1 - g.x0) < 6.0f) where = next;
            else where.x0 -= 110.0f, where.x1 = g.x0;
        }
        const float dx = mainMenu ? menuColumn : shiftOf(where, align);
        if (g_dump) std::fprintf(g_dump, "@ %s arg=%06x x[%.0f,%.0f] y[%.0f,%.0f] dx=%.0f al=%d\n", kindOf(o.fn), o.arg, g.x0, g.x1, g.y0, g.y1, dx, align);
        for (; i < j; ++i) shiftStrip(ram, *order[i], dx);
        if (!text && !mainMenu && w >= 90.0f && h >= 26.0f) g_panels.push_back({g, dx, false});
    }
}

// HUD del partido, rediseñada: marcador y reloj en una sola placa arriba a la izquierda, un panel por jugador en las
// esquinas de abajo y el radar enmarcado al centro. Las cifras, escudos, nombres y puntos siguen siendo los del juego
// (dos listas, claves 4251 y 4250; las posiciones originales son fijas); los fondos los ponen las placas de aquí.
struct Vtx { float x, y; uint32_t rgba; };  // x virtual desde el borde izquierdo de la pantalla
std::vector<Vtx> g_plates;                  // de a cuatro: arriba izq., arriba der., abajo izq., abajo der.

constexpr float kHudEdge = 34.0f, kPlateTop = 42.0f, kPlateBottom = 69.0f;
constexpr float kScoreAt = kHudEdge + 12.0f, kClockAt = kHudEdge + 126.0f;  // donde empiezan los escudos (x 377) y el período (x 26)
constexpr float kPanelWidth = 160.0f, kPanelTop = 432.0f, kPanelBottom = 456.0f;

uint32_t tint(uint32_t bgr, float alpha) { return bgr | uint32_t(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 128.0f)) << 24; }

// Placa entre x0 y x1; `slant` corre el canto de arriba, de cada lado.
void plate(float x0, float x1, float y0, float y1, float slant0, float slant1, uint32_t left, uint32_t right) {
    g_plates.push_back({x0 + slant0, y0, left});
    g_plates.push_back({x1 + slant1, y0, right});
    g_plates.push_back({x0, y1, left});
    g_plates.push_back({x1, y1, right});
}

// Una cifra angostada toma por la derecha un borde de la vecina en la textura: se lee un texel menos.
void trimRight(uint8_t *ram, const Strip &s) {
    eachVertex(ram, s, [&](uint32_t a, float x, float) {
        if (rd(ram, a - 8u) != 3u || x < s.b.x1 - 0.1f) return;  // UV del vértice, en 1/16 de texel
        const uint32_t uv = rd(ram, a - 16u) - 16u;
        std::memcpy(ram + a - 16u, &uv, 4);
    });
}

float hudShift(float from, float to) { return to - from + 256.0f - 256.0f / g_k; }  // lleva la x original `from` a la virtual `to`

void placeHud(uint8_t *ram, const Object &o, uint32_t to, bool frames) {
    const float width = 512.0f / g_k;
    const float leftPanel = hudShift(29.0f, kHudEdge + 5.0f), rightPanel = hudShift(482.0f, width - kHudEdge - 5.0f);
    float score = 0.0f, radar = 0.0f, panel[2] = {};
    for (const Strip &s : stripsOf(ram, o.start, to)) {
        const float c = (s.b.x0 + s.b.x1) * 0.5f, w = s.b.x1 - s.b.x0;
        uint32_t color = 0;  // el RGBAQ de cada elemento va dos registros antes de su primer vértice
        if (rd(ram, s.first - 24u) == 1u) color = rd(ram, s.first - 32u);
        const float alpha = float(color >> 24) / 128.0f;
        if (s.b.y0 < 70.0f && w <= 12.0f) trimRight(ram, s);
        if (s.b.y0 > 366.0f && s.b.x0 >= 185.0f && s.b.x1 <= 325.0f) {
            shiftStrip(ram, s, 0.0f);
            if (frames) radar = std::max(radar, alpha);
        } else if (s.b.y0 < 70.0f && s.b.y1 < 72.0f && c > 352.0f) {
            shiftStrip(ram, s, hudShift(377.0f, kScoreAt));
            if (frames) score = std::max(score, alpha);
        } else if (s.b.y0 < 70.0f && s.b.y1 < 72.0f && c < 160.0f) {
            shiftStrip(ram, s, hudShift(26.0f, kClockAt));
            if (frames) score = std::max(score, alpha);
        } else if (s.b.y0 > 415.0f) {
            const bool right = c > 256.0f;
            float dx = right ? rightPanel : leftPanel;
            if (frames && s.b.y0 > 431.0f && (color & 0xFFFFFFu) == 0x090909u) {  // marco original del panel: lo reemplaza la placa
                panel[right] = 1.0f;
                eachVertex(ram, s, [&](uint32_t a, float, float) { setX(ram, a, 0.0f); });
                continue;
            }
            if (!frames && s.b.y1 - s.b.y0 == 16.0f && w >= 24.0f) dx += right ? 428.0f - s.b.x1 : 83.0f - s.b.x0;  // el nombre, junto al puesto
            shiftStrip(ram, s, dx);
        } else {  // cursor y flechas: van sobre el 3D, solo se angostan
            float to = c, dy = 0.0f;
            if (ps2x::net::active()) {  // siguen al 3D, que se escala al dibujar
                const float side = std::clamp(w * 0.5f * g_k + 2.0f, 8.0f, 250.0f);  // el nombre entero, aunque el futbolista esté en el borde
                to = std::clamp(g_view.cx + (c - g_view.cx) * g_view.sx, side, 512.0f - side);
                dy = std::clamp(g_view.cy + (s.b.y1 - g_view.cy) * g_view.sy, 48.0f, 470.0f) - s.b.y1;
            }
            eachVertex(ram, s, [&](uint32_t a, float x, float y) {
                setX(ram, a, to + (x - c) * g_k);
                if (dy != 0.0f) setY(ram, a, y + dy);
            });
        }
    }
    if (!frames) return;
    const auto line = [](float x0, float x1, float y, float a) { plate(x0, x1, y, y + 2.0f, 0.0f, 0.0f, tint(kGold, a), tint(kGoldDark, a)); };
    if (score > 0.0f) {
        const float mid = kHudEdge + 126.0f, end = kHudEdge + 232.0f;
        plate(kHudEdge, mid, kPlateTop, kPlateBottom, 5.0f, 5.0f, tint(kInk, 0.88f * score), tint(kInk, 0.88f * score));
        plate(mid, end, kPlateTop, kPlateBottom, 5.0f, 5.0f, tint(kInkSoft, 0.80f * score), tint(kInkSoft, 0.62f * score));
        plate(kHudEdge - 4.0f, kHudEdge, kPlateTop, kPlateBottom, 5.0f, 5.0f, tint(kGold, score), tint(kGold, score));
        line(kHudEdge, mid, kPlateBottom, score);
    }
    if (radar > 0.0f) {
        const float x0 = width * 0.5f - 65.5f, x1 = width * 0.5f + 64.0f;
        plate(x0, x1, 367.0f, 466.0f, 0.0f, 0.0f, tint(kInk, 0.42f * radar), tint(kInk, 0.42f * radar));
        line(x0, x1, 466.0f, radar);
    }
    if (panel[0] > 0.0f) {
        plate(kHudEdge, kHudEdge + kPanelWidth, kPanelTop, kPanelBottom, 0.0f, 0.0f, tint(kInk, 0.88f), tint(kInk, 0.45f));
        line(kHudEdge, kHudEdge + kPanelWidth, kPanelBottom, 1.0f);
    }
    if (panel[1] > 0.0f) {
        const float x1 = width - kHudEdge, x0 = x1 - kPanelWidth;
        plate(x0, x1, kPanelTop, kPanelBottom, 0.0f, 0.0f, tint(kInk, 0.45f), tint(kInk, 0.88f));
        plate(x0, x1, kPanelBottom, kPanelBottom + 2.0f, 0.0f, 0.0f, tint(kGoldDark, 1.0f), tint(kGold, 1.0f));
    }
}

// Mete las placas delante de la lista de marcos, dentro de su mismo paquete: [etiqueta DMA + DIRECT][GIF][registros].
// Devuelve cuántos bytes creció. El juego reserva 8 KB por paquete y este usa menos de 4.
uint32_t insertPlates(uint8_t *ram, uint32_t base, uint32_t start, uint32_t end) {
    const uint32_t regs = uint32_t(g_plates.size()) * 2u, grow = (regs + 1u) * 16u;
    const uint32_t direct = rd(ram, start + 12u);
    if (g_plates.empty() || (direct >> 24) != 0x50u || end + grow + 64u > base + 0x2000u) { g_plates.clear(); return 0u; }
    std::memmove(ram + start + 16u + grow, ram + start + 16u, end - start - 16u);
    const auto put = [&](uint32_t at, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { const uint32_t q[4] = {a, b, c, d}; std::memcpy(ram + at, q, 16); };
    const uint32_t count = direct + regs + 1u;
    std::memcpy(ram + start + 12u, &count, 4);
    uint32_t at = start + 16u;
    put(at, regs, (1u << 28) | (0x4Cu << 15) | (1u << 14), 0xEu, 0u);  // A+D; PRIM = tira de triángulos, degradado, transparencia
    for (size_t i = 0; i < g_plates.size(); ++i) {
        const Vtx &v = g_plates[i];
        put(at += 16u, v.rgba, 0x3F800000u, 0x01u, 0u);
        put(at += 16u, 0u, 0u, (i & 3u) < 2u ? 0x0Du : 0x05u, 0u);
        setX(ram, at, v.x * g_k);
        setY(ram, at, v.y);
    }
    g_plates.clear();
    return grow;
}

// La portada entera, con el centro (el logo y los textos) en proporción; los costados, que son rayas horizontales, se
// estiran cada vez más hacia el borde. Cambia la tira de cuatro vértices del fondo por una de columnas; devuelve cuánto creció.
constexpr int kSideCols = 8;
constexpr float kSide = 60.0f;  // puntos de cada costado que se estiran
float titleX(float u, float k) {  // de la imagen (0..512) a la pantalla (0..512)
    const float d = std::fabs(u - 256.0f), mid = 256.0f - kSide, t = std::max(d - mid, 0.0f) / kSide;
    const float v = std::min(d, mid) + t * kSide + t * t * (256.0f / k - 256.0f);
    return 256.0f + std::copysign(v * k, u - 256.0f);
}
uint32_t widenTitle(uint8_t *ram, uint32_t cursor, uint32_t base, uint32_t from, uint32_t end) {
    const std::vector<Strip> strips = stripsOf(ram, from, end);
    if (strips.empty() || strips[0].b.n != 4 || strips[0].first < from + 80u) return 0u;
    // Antes del primer vértice: DIRECT, GIFtag A+D, TEX0, RGBAQ y su UV; después, los otros tres pares UV + XYZ.
    constexpr uint32_t kVerts = 4u * (kSideCols + 1u), kOld = 8u * 16u, grow = kVerts * 32u - kOld;
    const uint32_t start = strips[0].first - 80u, direct = rd(ram, start + 12u), tag = start + 16u, at = start + 64u;
    if ((direct >> 24) != 0x50u || rd(ram, at + 8u) != 0x03u || rd(ram, at + 24u) != 0x0Du || at + kOld > end || end + grow + 64u > base + 0x2000u) return 0u;
    uint32_t uv[2] = {rd(ram, at), rd(ram, at + 64u)}, pos[4];
    std::memcpy(pos, ram + at + 16u, 16);
    const uint32_t y[2] = {pos[0] >> 16, rd(ram, at + 80u) >> 16};
    std::memmove(ram + at + kOld + grow, ram + at + kOld, end - at - kOld);
    for (uint32_t i = 0; i < kVerts; ++i) {
        const int c = int(i / 2u);
        const float u = c <= kSideCols ? kSide * float(c) / kSideCols : 512.0f - kSide * float(2 * kSideCols + 1 - c) / kSideCols;
        const uint32_t q[8] = {uint32_t(std::lround(u * 16.0f)) | (uv[i & 1u] & 0xFFFF0000u), 0u, 0x03u, 0u, y[i & 1u] << 16, pos[1], i < 2u ? 0x0Du : 0x05u, 0u};
        std::memcpy(ram + at + i * 32u, q, 32);
        setX(ram, at + i * 32u + 16u, titleX(u, g_k) + (u < 512.0f ? -0.5f : 0.5f));
    }
    const auto bump = [&](uint32_t a, uint32_t n) { const uint32_t v = rd(ram, a) + n; std::memcpy(ram + a, &v, 4); };
    bump(start + 12u, grow / 16u);
    bump(tag, grow / 16u);
    // Con algo dibujado detrás (el diálogo), la etiqueta DMA de la portada ya está cerrada y la abierta, que el juego
    // completa al enviar, se corrió. Sola, la abierta es la de la portada y todavía dice 0.
    if (rd(ram, start) & 0xFFFFu) bump(start, grow / 16u);
    if ((rd(ram, cursor + 8u) & kRamMask) > start) bump(cursor + 8u, grow);
    return grow;
}

// El editor de emblemas guarda la imagen copiándola del cuadro, dos veces con distinto fondo (0x2601A0, pasos 1 a 3).
// Mientras, lo que toca ese rectángulo se queda donde lo dibuja el juego: corrido, guardaba un pedazo de fondo.
Box copyOf(const uint8_t *ram) {
    Box b;
    const uint32_t step = rd(ram, 0x58D320u);
    if (step < 1u || step > 3u) return b;
    const uint32_t at = rd(ram, 0x58D344u), size = rd(ram, 0x58D34Cu);  // x, y; ancho, alto (16 bits cada uno)
    b.x0 = float(at & 0xFFFFu); b.y0 = float(at >> 16) + 32.0f;
    b.x1 = b.x0 + float(size & 0xFFFFu); b.y1 = b.y0 + float(size >> 16);
    b.n = 1;
    return b;
}

void place(uint8_t *ram, uint32_t end, const Box &copy) {
    for (size_t i = 0; i < g_objects.size(); ++i) {
        const Object &o = g_objects[i];
        const uint32_t to = i + 1 < g_objects.size() ? g_objects[i + 1].start : end;
        if (copy.n) {
            const Box b = boxOf(ram, o.start, to);
            if (!b.n) continue;  // sin vértices: trae el recorte de la vista previa
            if (b.x0 < copy.x1 && b.x1 > copy.x0 && b.y0 < copy.y1 && b.y1 > copy.y0) continue;
        }
        const float key = o.item ? rdf(ram, o.item) : g_lastKey;  // lo que dibuja un nodo va con su clave
        if (key > g_lastKey) g_panels.clear();
        g_lastKey = key;
        const bool hud = (g_scene == 8u || g_scene == 14u) && o.fn == 0x1ECAA0u && (key == 4250.0f || key == 4251.0f);
        if (hud) placeHud(ram, o, to, key == 4251.0f);
        else placeObject(ram, o, to, i + 1 < g_objects.size() ? boxOf(ram, to, i + 2 < g_objects.size() ? g_objects[i + 2].start : end) : Box{});
    }
}

void sendHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kSend && !g_objects.empty()) {
        const uint32_t end = rd(rdram, getRegU32(ctx, 4)) & kRamMask;
        if (g_dump) dump(rdram, end);
        uint32_t grow = 0u;
        if (g_k != 1.0f || ps2x::net::active()) {  // en red siempre: agranda el paquete, y eso sí lo cuenta el juego
            const uint32_t cursor = getRegU32(ctx, 4) & kRamMask, base = getRegU32(ctx, 5) & kRamMask;
            const Object &first = g_objects.front();
            place(rdram, end, copyOf(rdram));
            if (!g_plates.empty()) grow = insertPlates(rdram, base, g_objects.back().start, end);
            else if (first.item && onTitle(rdf(rdram, first.item))) grow = widenTitle(rdram, cursor, base, first.start, end);
        }
        if (grow) {
            const uint32_t cursor = getRegU32(ctx, 4) & kRamMask, next = rd(rdram, cursor) + grow;
            std::memcpy(rdram + cursor, &next, 4);
        }
        g_objects.clear();
        g_cursor = 0;
    }
    g_origSend(rdram, ctx, runtime);
}

template <size_t... I>
void hookDraws(PS2Runtime &runtime, std::index_sequence<I...>) {
    ((g_origDraw[I] = runtime.lookupFunction(kDraws[I]), runtime.registerFunction(kDraws[I], &drawHook<I>)), ...);
}

}  // namespace

void install(PS2Runtime &runtime) {
    if (runtime.lookupFunction(kProj) == projHook) return;  // ya puesto: no tomarse a sí mismo como original
    g_origProj = runtime.lookupFunction(kProj);
    for (uint32_t at = kProj; at < kProjEnd; at += 4u)  // la entrada y los puntos donde se reanuda
        if (runtime.hasFunction(at) && runtime.lookupFunction(at) == g_origProj) runtime.registerFunction(at, projHook);
    g_origSend = runtime.lookupFunction(kSend);
    runtime.registerFunction(kSend, sendHook);
    hookDraws(runtime, std::make_index_sequence<kDrawCount>{});
}

void keep(bool back) {
    const auto all = [] { return std::tie(g_projBack, g_objects, g_cursor, g_plates, g_panels, g_lastKey, g_beat, g_texts); };
    static std::tuple<uint32_t, std::vector<Object>, uint32_t, std::vector<Vtx>, std::vector<Placed>, float, uint32_t, uint32_t> kept;
    if (back) {
        std::printf("[ancha] pausa: objetos %zu -> %zu, placas %zu -> %zu\n", g_objects.size(), std::get<1>(kept).size(), g_plates.size(), std::get<3>(kept).size());
        all() = kept;
    } else kept = all();
}

void tick(uint8_t *rdram, uint32_t scene) {
    g_scene = scene;
    if ((++g_beat & 3u) == 0u) {  // cuatro vblanks: siempre cae al menos un cuadro dibujado
        // 8 partido, 9 entrada al estadio, 14 entrenamiento: este ultimo solo mientras se juega (0xCBBDE0 = 4, 1).
        const bool field = scene == 8u || scene == 9u || (scene == 14u && rdram[0xCBBDE0u] == 4u && rdram[0xCBBDE1u] == 1u);
        g_ps2xMenu.store(!field || g_texts >= 6u, std::memory_order_relaxed);
        g_texts = 0;
    }
    static const bool off = [] { const char *e = std::getenv("PES6_WIDE"); return e && e[0] == '0'; }();
    const float screen = g_ps2xAspect.load(std::memory_order_relaxed), ar = ps2x::net::active() ? std::min(screen, kNetAspect) : screen;
    const float k = off || ar <= 4.0f / 3.0f ? 1.0f : (4.0f / 3.0f) / ar;
    g_edge = g_ps2xTouchUi.load(std::memory_order_relaxed) ? 150.0f : 12.0f;
    if (k != g_k) {
        g_k = k;
        if (!ps2x::net::active()) rdram[kProjDirty] = 1u;  // en red la memoria del juego no sabe de esta pantalla
        std::printf("[pes6] pantalla %.3f:1, k=%.4f\n", ar, k);
    }
    static const char *dir = std::getenv("PS2X_SNAP_DIR");
    if (!dir) return;
    if (g_dump && g_dumped) {
        std::fclose(g_dump);
        g_dump = nullptr;
        std::rename((std::string(dir) + "/2d.tmp").c_str(), (std::string(dir) + "/2d.txt").c_str());
    } else if (!g_dump && std::remove((std::string(dir) + "/2d.req").c_str()) == 0) {
        g_dump = std::fopen((std::string(dir) + "/2d.tmp").c_str(), "w");
        g_dumped = false;
    }
}

}  // namespace pes6::wide
