// Un panel simulado de 120 y de 60 Hz: cuántos cuadros duran otra cosa que un cuadro del juego.
#include "runtime/ps2_cadence.h"
#include <algorithm>
#include <cstdio>
#include <random>

struct Seen { int uneven = 0, frames = 0; double wait = 0; };

template <class Next>
Seen play(uint64_t refresh, uint64_t phase, double jitterMs, int lateEvery, Next next)
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> jitter(0, jitterMs * 1e6);
    Seen s;
    const uint64_t step = (16683333u + refresh / 2) / refresh;
    uint64_t last = 0, known = 0;
    for (int i = 1; i < 18000; ++i)
    {
        const uint64_t now = 1000000000ull + uint64_t(i * 16683333.0 + jitter(rng)) + (lateEvery && i % lateEvery == 0 ? 14000000u : 0u);
        const uint64_t desired = next(now, known, refresh);
        uint64_t at = (std::max(desired, now + 5000000u) - phase + refresh - 1) / refresh * refresh + phase;
        at = std::max(at, last + refresh);
        if (i > 100)
            ++s.frames, s.uneven += (at - last) / refresh != step, s.wait += (at - now) / 1e6;
        last = known = at;
    }
    return s;
}

int main()
{
    int bad = 0;
    for (uint64_t refresh : {8350000ull, 8333333ull, 16666667ull})
        for (uint64_t phase : {0ull, 2000000ull, 5000000ull})
            for (int late : {0, 600})
            for (double jitter : {3.0, 7.0})
            {
                FrameCadence c;
                const Seen s = play(refresh, phase, jitter, late, [&](uint64_t n, uint64_t k, uint64_t r) { return c.next(n, k, r); });
                // la deriva obliga a uno cada (refresco / 17 us) cuadros; cada tardío, a dos
                const int limit = 60 + (late ? 3 * s.frames / late : 0);
                std::printf("%.2f ms fase %llu tarde %d variación %.0f ms: %d de %d desparejos, espera %.1f ms\n", refresh / 1e6, (unsigned long long)phase, late, jitter, s.uneven, s.frames, s.wait / s.frames);
                bad += s.uneven > limit || s.wait / s.frames > (refresh > 10000000 ? 60 : 32);
            }
    // 90 Hz no se ajusta a la cuadrícula, pero no se atrasa
    FrameCadence c;
    const Seen s = play(11111111, 0, 1, 0, [&](uint64_t n, uint64_t k, uint64_t r) { return c.next(n, k, r); });
    bad += s.wait / s.frames > 50;
    // lo de antes: seguía el período medido
    uint64_t period = 16683333, target = 0, prev = 0;
    const Seen old = play(8350000, 0, 7, 600, [&](uint64_t now, uint64_t, uint64_t r) {
        const uint64_t dt = now - prev;
        if (prev && dt > 10000000u && dt < 25000000u) period = (period * 31u + dt) / 32u;
        prev = now, target += period;
        if (target < now + r || target > now + 3 * period) target = now + 2 * r;
        return target;
    });
    std::printf("antes: %d desparejos, espera %.1f ms\n", old.uneven, old.wait / old.frames);
    return bad;
}
