// Dibujito del uniforme en los menús. El juego usa una imagen de 2006 si el club tiene camiseta propia en el disco (byte 0x3A de
// su registro), y no trae ninguna para 27 clubes: con el mod salían vacíos. Con el mod, el dibujito sale de los colores del registro.
#pragma once
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <cstdint>
#include <cstring>

namespace pes6::kiticon {

constexpr uint32_t kFindStrip = 0x2F82B0u;                 // (equipo, uniforme) -> registro de 62 bytes
constexpr uint32_t kFromRecord[] = {0x2CEF20u, 0x2CFAD0u};  // (objeto, registro, equipo, uniforme)
constexpr uint32_t kIconsLo = 0x2CE000u, kIconsHi = 0x2D0E20u;  // funciones que arman los dibujitos
constexpr uint32_t kListPtr = 0x3B1168u, kOldList = 0x3B1060u;  // lista de clubes con imagen: el mod la muda y deja libre la original (220 bytes)
constexpr uint32_t kSize = 62u, kImageFlag = 0x3Au, kRam = 0x01FFFFFFu;

// Copia del registro sin la marca de imagen, o el mismo si no hay mod o no es un club.
inline uint32_t plain(uint8_t *rdram, uint32_t record, uint32_t team, uint32_t strip) {
    uint32_t list;
    std::memcpy(&list, rdram + kListPtr, 4);
    const uint32_t at = record & kRam;
    const bool club = (team >= 64u && team < 184u) || team == 0x126u || team == 0x127u;  // los dos últimos, el propio en la Liga Máster
    if (list == kOldList || !club || !at || at > kRam - kSize || !rdram[at + kImageFlag]) return record;
    const uint32_t to = kOldList + 64u * (strip % 3u);
    std::memcpy(rdram + to, rdram + at, kSize);
    rdram[to + kImageFlag] = 0;
    return to;
}

inline PS2Runtime::RecompiledFunction g_find = nullptr, g_draw[2] = {};

inline void findHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const uint32_t entry = ctx->pc, team = getRegU32(ctx, 4) & 0xFFFFu, strip = getRegU32(ctx, 5), ra = getRegU32(ctx, 31);
    g_find(rdram, ctx, runtime);
    if (entry == kFindStrip && ctx->pc == ra && ra >= kIconsLo && ra < kIconsHi) SET_GPR_U32(ctx, 2, plain(rdram, getRegU32(ctx, 2), team, strip));
}

template <int I> void drawHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kFromRecord[I]) SET_GPR_U32(ctx, 5, plain(rdram, getRegU32(ctx, 5), getRegU32(ctx, 6) & 0xFFFFu, getRegU32(ctx, 7)));
    g_draw[I](rdram, ctx, runtime);
}

inline void install(PS2Runtime &runtime) {
    if (runtime.lookupFunction(kFindStrip) == findHook) return;
    g_find = runtime.lookupFunction(kFindStrip);
    g_draw[0] = runtime.lookupFunction(kFromRecord[0]), g_draw[1] = runtime.lookupFunction(kFromRecord[1]);
    runtime.registerFunction(kFindStrip, findHook);
    runtime.registerFunction(kFromRecord[0], drawHook<0>);
    runtime.registerFunction(kFromRecord[1], drawHook<1>);
}

}  // namespace pes6::kiticon
