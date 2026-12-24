// Seno y coseno propios: cerca del valor exacto y con los mismos bits en Mac y Android.
#include <cstdio>
#include <initializer_list>

#include "ps2_libm.h"

int main() {
    namespace m = ps2x::libm;
    uint32_t hash = 2166136261u;
    double worst = 0.0;
    for (int i = -400000; i <= 400000; ++i) {
        const float x = static_cast<float>(i) * 0.0001f;
        const float s = m::sin(x), c = m::cos(x);
        worst = std::fmax(worst, std::fmax(std::fabs(s - std::sin(static_cast<double>(x))), std::fabs(c - std::cos(static_cast<double>(x)))));
        for (const float v : {s, c}) hash = (hash ^ std::bit_cast<uint32_t>(v)) * 16777619u;
    }
    std::printf("error=%g huella=%08x\n", worst, hash);
    if (worst > 1.2e-7 || m::sin(0.0f) != 0.0f || m::cos(0.0f) != 1.0f) return 1;
    // La cola y cuenta: sin(x + y) con y demasiado chico para sumarlo antes en float.
    if (std::fabs(m::kernelSin(0.5f, 1e-8f, 1) - std::sin(0.5 + 1e-8)) > 6e-8) return 1;
    return 0;
}
