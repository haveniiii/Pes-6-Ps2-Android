// El juego guarda en cada jugador tres palabras: +0xB0 botones mantenidos, +0xB4 recién apretados y +0xB8 la copia de los
// mantenidos. Correr sale de los mantenidos; el tiro controlado y los demás toques, de los recién apretados. El stick solo
// agrega a los mantenidos, así que nunca forma una combinación.
#include "pes6_controls.h"

#include <cstring>

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

int ps2PadGait(int pad);  // ps2_pad.cpp: 0 nada, 1 correr, 2 lento

namespace pes6::controls {
namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu;
constexpr uint32_t kFirstOp = 0x27BDFFE0u;  // addiu sp, -0x20: el overlay de red tiene otra función en esta dirección
GuestFn g_commands = nullptr;

uint32_t rd(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + a, 4); return v; }

void commandsHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const bool entry = ctx->pc == kCommands && rd(rdram, kCommands) == kFirstOp;
    const uint32_t player = getRegU32(ctx, 4) & kRamMask, ra = getRegU32(ctx, 31);
    g_commands(rdram, ctx, runtime);
    const uint8_t pad = rdram[player + 0x47u];  // qué mando lo maneja
    if (!entry || ctx->pc != ra || pad > 1u) return;
    const int gait = ps2PadGait(pad);
    if (gait == 0) return;
    for (const uint32_t at : {player + 0xB0u, player + 0xB8u}) {
        const uint32_t held = withGait(rd(rdram, at), gait);
        std::memcpy(rdram + at, &held, 4);
    }
}

}  // namespace

GuestFn wrap(uint32_t addr, GuestFn fn) {
    if (addr != kCommands) return fn;
    g_commands = fn;
    return commandsHook;
}

}  // namespace pes6::controls
