// boxTest contra la función del juego recompilada (GEN, no va en git): mismos registros, bit a bit, con cajas al azar y valores extremos.
#include GEN
#include "pes6_box_test.h"
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

int main() {
    std::vector<uint8_t> ram(PS2_RAM_SIZE + 64);
    std::mt19937 g(6);
    const uint32_t edge[] = {0u, 0x80000000u, 1u, 0x807FFFFFu, 0x7F7FFFFFu, 0xFF7FFFFFu, 0x7F800000u, 0xFFFFFFFFu, 0x00800000u, 0x3F800000u};
    int in = 0, out = 0;
    for (int n = 0; n < 2000000; ++n) {
        const bool wild = n % 4 == 0;
        for (int i = 0; i < 24; ++i) {  // 4 filas de matriz en 0x1000 y 2 esquinas en 0x1040
            uint32_t bits = g() % 3 ? g() : edge[g() % 10];
            if (!wild) { const float f = (float(g() % 200001) - 100000.f) / 1000.f; std::memcpy(&bits, &f, 4); }
            std::memcpy(&ram[0x1000 + 4 * i], &bits, 4);
        }
        alignas(16) static R5900Context a, b;
        std::memset(static_cast<void *>(&a), 0, sizeof a);
        const float one[4] = {0, 0, 0, 1};
        std::memcpy(&a.vu0_vf[0], one, 16);
        for (int r = 2; r < 4; ++r) for (int k = 0; k < 4; ++k) reinterpret_cast<uint32_t *>(&a.r[r])[k] = g();
        a.vu0_clip_flags = g() & 0xFFFFFFu;
        SET_GPR_U32(&a, 4, 0x1000u); SET_GPR_U32(&a, 5, 0x1040u); SET_GPR_U32(&a, 31, 0x123456u);
        std::memcpy(static_cast<void *>(&b), &a, sizeof a);
        fn_00134120_0x134120(ram.data(), &a, nullptr);
        pes6::boxTest(ram.data(), &b, nullptr);
        if (std::memcmp(&a, &b, sizeof a)) {
            for (size_t i = 0; i < sizeof a; ++i) if (reinterpret_cast<uint8_t *>(&a)[i] != reinterpret_cast<uint8_t *>(&b)[i]) { std::printf("caso %d: byte %zu distinto\n", n, i); break; }
            return 1;
        }
        (GPR_U32(&a, 2) ? out : in)++;
    }
    std::printf("%d dentro, %d fuera\n", in, out);
    return in < 1000 || out < 1000;
}
