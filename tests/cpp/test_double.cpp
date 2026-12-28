// doubleOp contra el código del juego recompilado (GEN, no va en git): mismo resultado, bit a bit, con valores al azar y extremos.
#include "ps2_runtime.h"
static bool call(uint8_t *rdram, R5900Context *ctx, uint32_t target);
#include GEN
#include "pes6_double.h"
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

static bool call(uint8_t *m, R5900Context *c, uint32_t t) {
    switch (t) {
        case 0x11F538u: fn_0011F538_0x11f538(m, c, nullptr); break;
        case 0x11F610u: fn_0011F610_0x11f610(m, c, nullptr); break;
        case 0x11F6D0u: fn_0011F6D0_0x11f6d0(m, c, nullptr); break;
        case 0x11D6A0u: fn_0011D6A0_0x11d6a0(m, c, nullptr); break;
        default: break;  // la vuelta
    }
    return true;
}

int main() {
    std::vector<uint8_t> ram(PS2_RAM_SIZE + 64);
    const pes6::DoubleFn orig[4] = {fn_0011F930_0x11f930, fn_0011F988_0x11f988, fn_0011F9F0_0x11f9f0, fn_0011FC78_0x11fc78};
    const pes6::DoubleFn fast[4] = {pes6::doubleOp<0>, pes6::doubleOp<1>, pes6::doubleOp<2>, pes6::doubleOp<3>};
    static int slow = 0;
    static pes6::DoubleFn real[4];
    std::memcpy(real, orig, sizeof real);
    pes6::g_doubleOrig[0] = [](uint8_t *m, R5900Context *c, PS2Runtime *r) { ++slow; real[0](m, c, r); };
    pes6::g_doubleOrig[1] = [](uint8_t *m, R5900Context *c, PS2Runtime *r) { ++slow; real[1](m, c, r); };
    pes6::g_doubleOrig[2] = [](uint8_t *m, R5900Context *c, PS2Runtime *r) { ++slow; real[2](m, c, r); };
    pes6::g_doubleOrig[3] = [](uint8_t *m, R5900Context *c, PS2Runtime *r) { ++slow; real[3](m, c, r); };
    std::mt19937_64 g(6);
    const uint64_t edge[] = {0, 1ull << 63, 1, 0x000FFFFFFFFFFFFFull, 0x0010000000000000ull, 0x7FEFFFFFFFFFFFFFull, 0x7FF0000000000000ull, 0x7FF8000000000001ull, 0x3FF0000000000000ull, 0x3FEFFFFFFFFFFFFFull};
    const auto value = [&](uint64_t near) -> uint64_t {
        switch (g() % 8) {
            case 0: return g();
            case 1: return edge[g() % 10] | (g() & 1) << 63;
            case 2: return near ^ (g() & 0x8000000000000003ull);                                            // casi iguales: se cancelan
            case 3: return (g() & 1) << 63 | (1023 + g() % 60) << 52 | (g() & 0xFFFFFull) << (g() % 32);     // pocos bits: empates al redondear
            case 4: return std::bit_cast<uint64_t>(double(float(int(g() % 2000001) - 1000000) / 997.f));
            default: return (g() & 1) << 63 | (1023 - 40 + g() % 80) << 52 | (g() >> 12);
        }
    };
    const int n = 4000000;
    for (int i = 0; i < n; ++i) {
        alignas(16) static R5900Context a, b;
        std::memset(static_cast<void *>(&a), 0, sizeof a);
        const uint64_t x = value(g()), y = value(x);
        for (int r = 16; r < 24; ++r) SET_GPR_U64(&a, r, g());
        SET_GPR_U64(&a, 4, x); SET_GPR_U64(&a, 5, y); SET_GPR_U32(&a, 29, 0x8000u); SET_GPR_U32(&a, 31, 0x123456u);
        std::memcpy(static_cast<void *>(&b), &a, sizeof a);
        const int op = i & 3;
        orig[op](ram.data(), &a, nullptr);
        b.pc = 0;
        fast[op](ram.data(), &b, nullptr);
        bool same = a.pc == b.pc && GPR_U64(&a, 2) == GPR_U64(&b, 2);
        for (int r : {16, 17, 18, 19, 20, 21, 22, 23, 28, 29, 30, 31}) same = same && GPR_U64(&a, r) == GPR_U64(&b, r);
        if (!same) {
            std::printf("op %d %016llx %016llx: juego %016llx, directo %016llx, pc %x %x\n", op, (unsigned long long)x, (unsigned long long)y,
                        (unsigned long long)GPR_U64(&a, 2), (unsigned long long)GPR_U64(&b, 2), a.pc, b.pc);
            return 1;
        }
    }
    std::printf("%d casos iguales, %d por el código del juego\n", n, slow);
    return slow < 1000 || slow > n / 2;
}
