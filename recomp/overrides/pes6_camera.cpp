// Cámara lejana del partido (docs/camara.md). El juego sigue calculando su cámara (sigue la pelota, amortigua, corta a
// repeticiones); aquí solo se mueve el ojo cuando ya pasó al módulo 0x3FB0A0: más lejos y más alto, mirando al mismo
// punto y con más ángulo. CameraWork no se toca, así que ni la amortiguación ni la dirección del stick cambian.
// El método y las direcciones son de github.com/kilnan/pes6-recomp, pes6_camera.cpp (GPL-3.0) [kilnan].
#include "pes6_camera.h"
#include "ps2_netplay.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <tuple>

extern std::atomic<int> g_ps2xCam;  // host_sdl3.cpp: 0 Normal, 1 Lejana, 2 Muy lejana (editor de controles, PS2X_CAM)

namespace pes6::camera {
namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu;
constexpr uint32_t kMenuCam = 0x200080u;     // la cámara elegida en el menú; no corre en repeticiones ni primeros planos
constexpr uint32_t kApply = 0x1A3940u;       // CameraWork -> módulo de cámara
constexpr uint32_t kStadium = 0x20E3A0u;     // esconde las tribunas que la cámara original no alcanza a ver
constexpr uint32_t kHideGroup = 0x181FE0u;   // (grupo, visible)
constexpr uint32_t kHidePart = 0x181F20u;    // (grupo, parte, visible)
constexpr uint32_t kEnabled = 0x520560u, kCurrent = 0x5203B4u;
constexpr uint32_t kModule = 0x3FB0A0u;
constexpr uint32_t kFocal = kModule + 0x50u, kFar = kModule + 0x70u, kMatrix = kModule + 0x190u;

// En red el juego calcula siempre con la más abierta: lo que se ve cambia lo que procesa, y dos cámaras separan los partidos.
// La elegida aquí se logra al dibujar (zoom).
int chosen() { return std::clamp(g_ps2xCam.load(std::memory_order_relaxed), 0, 2); }
int level() { return ps2x::net::active() ? 2 : chosen(); }
float g_zoom = 1.0f;

struct Level { float dist, height, fov; };
constexpr Level kLevels[3] = {{1.0f, 1.0f, 1.0f}, {1.05f, 1.12f, 1.2f}, {1.1f, 1.25f, 1.4f}};
constexpr float kRamp = 12.0f;  // cuadros para pasar de la cámara del juego a esta

PS2Runtime::RecompiledFunction g_menuCam, g_apply, g_stadium, g_group, g_part;
int g_seen = 0;
float g_blend = 0.0f;
bool g_inStadium = false, g_nearSide = false, g_pending = false;
float g_last[7] = {};  // la última vista que llegó

struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

template <class T> T rd(const uint8_t *ram, uint32_t a) { T v; std::memcpy(&v, ram + (a & kRamMask), sizeof(T)); return v; }
template <class T> void wr(uint8_t *ram, uint32_t a, const T &v) { std::memcpy(ram + (a & kRamMask), &v, sizeof(T)); }

void move(uint8_t *ram, const Level &to, float s) {
    const uint32_t work = rd<uint32_t>(ram, kCurrent);
    if ((work & kRamMask) < 0x100000u) return;
    const V3 aim = rd<V3>(ram, work + 0x30u);
    const V3 target{-0.2f * aim.x, 0.2f * aim.y, 0.2f * aim.z};  // unidades del juego -> unidades del módulo
    float m[4][4];
    std::memcpy(m, ram + kMatrix, sizeof(m));
    V3 axis[3];  // ejes de la cámara en el mundo: columnas de la rotación
    for (int c = 0; c < 3; ++c) axis[c] = {m[0][c], m[1][c], m[2][c]};
    const V3 eye = (axis[0] * m[3][0] + axis[1] * m[3][1] + axis[2] * m[3][2]) * -1.0f;
    const V3 from = eye - target;
    const float dist = 1.0f + (to.dist - 1.0f) * s, high = 1.0f + (to.height - 1.0f) * s;
    const V3 back{from.x * dist, from.y * high, from.z * dist};  // y es la vertical
    const float len = std::sqrt(dot(from, from)), len2 = std::sqrt(dot(back, back));
    if (!(len > 1.0f) || !(len2 > 1.0f) || !std::isfinite(len + len2)) return;
    // Giro mínimo que lleva la mirada anterior a la nueva (Rodrigues): conserva la inclinación.
    const V3 look = from * (-1.0f / len), look2 = back * (-1.0f / len2), k = cross(look, look2);
    const float sn = std::sqrt(dot(k, k)), cs = dot(look, look2);
    const V3 eye2 = target + back;
    for (int c = 0; c < 3; ++c) {
        V3 a = axis[c];
        if (sn > 1e-6f) {
            const V3 u = k * (1.0f / sn);
            a = a * cs + cross(u, a) * sn + u * (dot(u, a) * (1.0f - cs));
        }
        m[0][c] = a.x, m[1][c] = a.y, m[2][c] = a.z;
        m[3][c] = -dot(eye2, a);
    }
    std::memcpy(ram + kMatrix, m, sizeof(m));
    const Level &own = kLevels[chosen()];
    const float od = 1.0f + (own.dist - 1.0f) * s, oh = 1.0f + (own.height - 1.0f) * s;
    const V3 mine{from.x * od, from.y * oh, from.z * od};
    g_zoom = (1.0f + (to.fov - 1.0f) * s) / (1.0f + (own.fov - 1.0f) * s) * len2 / std::sqrt(dot(mine, mine));
    wr(ram, kFar, rd<float>(ram, kFar) + std::max(0.0f, len2 - len));  // la tribuna de enfrente sigue dentro
    wr(ram, kFocal, rd<float>(ram, kFocal) / (1.0f + (to.fov - 1.0f) * s));
}

void menuCamHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kMenuCam) g_seen = 2;
    g_menuCam(rdram, ctx, runtime);
}

// Solo anota que llegó una cámara nueva; se mueve en beforeProjection, que corre aunque el planificador corte esta función.
void applyHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kApply) {
        float view[7] = {};
        const uint32_t work = rd<uint32_t>(rdram, kCurrent);
        std::memcpy(view, rdram + ((work + 0x20u) & kRamMask), 12);
        std::memcpy(view + 3, rdram + ((work + 0x30u) & kRamMask), 12);
        view[6] = rd<float>(rdram, work + 8u);
        const bool frozen = std::memcmp(view, g_last, sizeof(view)) == 0;  // en pausa la cámara del menú no corre: se queda
        std::memcpy(g_last, view, sizeof(view));
        const bool menu = g_seen > 0;
        if (g_seen) --g_seen;
        if (level() == 0 || (!menu && !frozen)) g_blend = 0.0f;  // corte a otra cámara
        else if (menu) g_blend = std::min(1.0f, g_blend + 1.0f / kRamp);
        g_inStadium = false;
        g_pending = g_blend > 0.0f && rd<uint32_t>(rdram, kEnabled) != 0u;
    }
    g_apply(rdram, ctx, runtime);
}

void stadiumHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const bool entry = ctx->pc == kStadium;
    const uint32_t ra = getRegU32(ctx, 31);
    if (entry) g_inStadium = g_blend > 0.0f, g_nearSide = false;
    g_stadium(rdram, ctx, runtime);
    if (entry && ctx->pc == ra) g_inStadium = false;
}

template <uint32_t At, int VisibleReg, PS2Runtime::RecompiledFunction *Orig>
void hideHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == At && g_inStadium && getRegU32(ctx, VisibleReg) == 0u) {
        // Cada costado empieza por sus dos grupos enteros (8 a 11 y 23 a 26) y sigue con piezas sueltas. El 11 es el de la
        // cámara: esconderlo está bien, sus columnas taparían la cancha.
        const uint32_t g = getRegU32(ctx, 4);
        if (VisibleReg == 5 && ((g >= 8u && g <= 11u) || (g >= 23u && g <= 26u))) g_nearSide = g == 11u || g == 26u;
        if (g_nearSide) return (*Orig)(rdram, ctx, runtime);
        ctx->pc = getRegU32(ctx, 31);
        return;
    }
    (*Orig)(rdram, ctx, runtime);
}

void hook(PS2Runtime &runtime, uint32_t at, PS2Runtime::RecompiledFunction fn, PS2Runtime::RecompiledFunction &orig) {
    orig = runtime.lookupFunction(at);
    runtime.registerFunction(at, fn);
}

}  // namespace

void install(PS2Runtime &runtime) {
    if (runtime.lookupFunction(kApply) == applyHook) return;
    hook(runtime, kMenuCam, menuCamHook, g_menuCam);
    hook(runtime, kApply, applyHook, g_apply);
    hook(runtime, kStadium, stadiumHook, g_stadium);
    hook(runtime, kHideGroup, hideHook<kHideGroup, 5, &g_group>, g_group);
    hook(runtime, kHidePart, hideHook<kHidePart, 6, &g_part>, g_part);
}

float zoom() { return g_zoom; }

void keep(bool back) {
    const auto all = [] { return std::tie(g_zoom, g_seen, g_blend, g_inStadium, g_nearSide, g_pending); };
    static std::tuple<float, int, float, bool, bool, bool> kept;
    static float view[7];
    if (back) {
        std::printf("[camara] pausa: mezcla %.2f -> %.2f, menu %d -> %d, pendiente %d -> %d, vista igual %d\n", g_blend, std::get<2>(kept), g_seen, std::get<1>(kept),
                    g_pending, std::get<5>(kept), std::memcmp(view, g_last, sizeof(view)) == 0);
        all() = kept;
    } else kept = all();
    std::memcpy(back ? g_last : view, back ? view : g_last, sizeof(view));
}

void beforeProjection(uint8_t *rdram) {
    if (g_blend == 0.0f) g_zoom = 1.0f;
    if (!g_pending) return;
    g_pending = false;
    move(rdram, kLevels[level()], g_blend);
}

}  // namespace pes6::camera
