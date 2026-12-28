#pragma once
// Suma, resta, producto y división de números de doble precisión (0x11F930, 0x11F988, 0x11F9F0, 0x11FC78). La PS2 no los trae y el juego
// los calcula entero a entero: unas 90.000 llamadas por cuadro en las pausas al ir y volver del descanso. El procesador del teléfono los
// hace de una vez; el juego no redondea sino que corta, así que se corrige el último dígito. Ceros, infinitos, NaN y números muy grandes
// o muy chicos los sigue resolviendo el código del juego (tests/cpp/test_double.cpp).
#include <bit>
#include <cmath>
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

namespace pes6 {

using DoubleFn = void (*)(uint8_t *, R5900Context *, PS2Runtime *);
inline DoubleFn g_doubleOrig[4] = {};  // el código del juego, en el orden de arriba

template <int Op>
void doubleOp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    // Lejos de los extremos, donde el error de cada cuenta también es exacto.
    const auto common = [](uint64_t v) { return ((v >> 52) & 0x7FFu) - 128u < 1792u; };
    const uint64_t a = GPR_U64(ctx, 4), b = GPR_U64(ctx, 5);
    // Al sumar, si uno es más de 2^63 veces menor el juego lo ignora sin cortar: también va por su código.
    const int gap = int((a >> 52) & 0x7FFu) - int((b >> 52) & 0x7FFu);
    if (common(a) && common(b) && (Op > 1 || (gap > -64 && gap < 64))) {
        const double x = std::bit_cast<double>(a), y = Op == 1 ? -std::bit_cast<double>(b) : std::bit_cast<double>(b);
        double r, rest;  // rest: signo de lo que le falta a r para ser exacto
        if constexpr (Op < 2) {
            r = x + y;
            const double t = r - x;
            rest = (x - (r - t)) + (y - t);
        } else if constexpr (Op == 2) {
            r = x * y;
            rest = std::fma(x, y, -r);
        } else {
            r = x / y;
            rest = std::fma(-r, y, x);
            if (y < 0) rest = -rest;
        }
        uint64_t bits = std::bit_cast<uint64_t>(r);
        if (common(bits)) {
            bits -= r > 0 ? rest < 0 : rest > 0;  // el juego no redondea: corta
            SET_GPR_U64(ctx, 2, bits);
            ctx->pc = GPR_U32(ctx, 31);
            return;
        }
    }
    g_doubleOrig[Op](rdram, ctx, runtime);
}

}  // namespace pes6
