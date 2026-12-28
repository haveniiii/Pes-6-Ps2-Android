#pragma once
// 0x134120: ¿la caja (a1: esquina mínima y máxima) queda entera fuera de un mismo lado de la cámara (a0: matriz)? v0 = 1 si queda fuera.
// El juego la llama por cada pieza de cada objeto (4,9 % del hilo del juego con la cámara lejana y mucha gente) y repite las cuentas
// comunes en las 8 esquinas: 32 productos y 24 sumas. Aquí cada una se hace una vez, en el mismo orden de sumas, así que el
// resultado y los registros que quedan son los mismos bit a bit (tests/cpp/test_box.cpp).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

namespace pes6 {

inline uint32_t boxClip(__m128 v) {
#if defined(USE_SSE2NEON)
    const float32x4_t p = vreinterpretq_f32_m128(v), w = vdupq_laneq_f32(p, 3);
    static constexpr uint32_t kBelow[4] = {1u, 4u, 16u, 0u}, kAbove[4] = {2u, 8u, 32u, 0u};
    return vaddvq_u32(vorrq_u32(vandq_u32(vcltq_f32(p, vnegq_f32(w)), vld1q_u32(kBelow)), vandq_u32(vcgtq_f32(p, w), vld1q_u32(kAbove))));
#else
    const __m128 w = _mm_shuffle_ps(v, v, _MM_SHUFFLE(3, 3, 3, 3));
    const uint32_t above = static_cast<uint32_t>(_mm_movemask_ps(_mm_cmpgt_ps(v, w)));
    const uint32_t below = static_cast<uint32_t>(_mm_movemask_ps(_mm_cmplt_ps(v, _mm_xor_ps(w, _mm_castsi128_ps(_mm_set1_epi32(0x80000000))))));
    uint32_t f = 0;
    for (int k = 0; k < 3; ++k) f |= ((below >> k) & 1u) << (2 * k) | ((above >> k) & 1u) << (2 * k + 1);
    return f;
#endif
}

inline void boxTest(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    __m128 *vf = ctx->vu0_vf;
    ctx->pc = 0x134120u;  // por si una dirección es mala: el aviso trae el mismo lugar
    for (uint32_t i = 0; i < 4; ++i) vf[4 + i] = _mm_castsi128_ps(READ128(ADD32(GPR_U32(ctx, 4), 16 * i)));
    for (uint32_t i = 0; i < 2; ++i) vf[8 + i] = _mm_castsi128_ps(READ128(ADD32(GPR_U32(ctx, 5), 16 * i)));
    const __m128 lo = vf[8], hi = vf[9];
    const __m128 w = PS2_VMUL(vf[7], _mm_shuffle_ps(vf[0], vf[0], _MM_SHUFFLE(3, 3, 3, 3)));
    const __m128 z[2] = {PS2_VADD(w, PS2_VMUL(vf[6], _mm_shuffle_ps(lo, lo, _MM_SHUFFLE(2, 2, 2, 2)))),
                         PS2_VADD(w, PS2_VMUL(vf[6], _mm_shuffle_ps(hi, hi, _MM_SHUFFLE(2, 2, 2, 2))))};
    const __m128 y[2] = {PS2_VMUL(vf[5], _mm_shuffle_ps(lo, lo, _MM_SHUFFLE(1, 1, 1, 1))), PS2_VMUL(vf[5], _mm_shuffle_ps(hi, hi, _MM_SHUFFLE(1, 1, 1, 1)))};
    const __m128 x[2] = {PS2_VMUL(vf[4], _mm_shuffle_ps(lo, lo, _MM_SHUFFLE(0, 0, 0, 0))), PS2_VMUL(vf[4], _mm_shuffle_ps(hi, hi, _MM_SHUFFLE(0, 0, 0, 0)))};
    __m128 yz[4], corner = w;
    for (int i = 0; i < 4; ++i) yz[i] = PS2_VADD(z[i & 1], y[i >> 1]);
    uint32_t all = 0x3Fu, last = 0;
    for (int i = 0; i < 8; ++i) {  // el orden de las esquinas del juego: z, y, x
        corner = PS2_VADD(yz[i & 3], x[i >> 2]);
        const uint32_t f = boxClip(corner);
        all &= f;
        last = last << 6 | f;
    }
    vf[1] = corner;
    ctx->vu0_acc = yz[3];
    ctx->vu0_clip_flags = last & 0xFFFFFFu;
    SET_GPR_S32(ctx, 3, 0x3F);
    SET_GPR_U64(ctx, 3, all);
    SET_GPR_U32(ctx, 2, 0u);
    SET_GPR_U64(ctx, 2, all ? 1u : 0u);
    ctx->pc = GPR_U32(ctx, 31);
}

}  // namespace pes6
