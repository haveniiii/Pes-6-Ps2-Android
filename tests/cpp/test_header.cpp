// Lectura de la cabecera MWo3 desde la RAM emulada (32 MB, little-endian).
#include "pes6_overlays.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void put32(std::vector<uint8_t> &ram, uint32_t a, uint32_t v) { std::memcpy(&ram[a], &v, 4); }

int main() {
    std::vector<uint8_t> ram(32u << 20, 0);
    std::memcpy(&ram[0x871000], "MWo3", 4);
    put32(ram, 0x871004, 15);
    put32(ram, 0x871008, 0x871000);

    pes6::HeaderInfo h{};
    CHECK(pes6::read_overlay_header(ram.data(), 0x871000u, &h));
    CHECK(h.id == 15u && h.load == 0x871000u);

    // espejo uncached 0x20000000 -> misma RAM
    CHECK(pes6::read_overlay_header(ram.data(), 0x20871000u, &h));
    CHECK(h.id == 15u);

    // sin magic
    CHECK(!pes6::read_overlay_header(ram.data(), 0x841000u, &h));

    // cabecera que cruzaría el final de la RAM
    CHECK(!pes6::read_overlay_header(ram.data(), 0x01FFFFF0u, &h));

    if (failures) { std::printf("%d fallos\n", failures); return 1; }
    std::printf("header OK\n");
    return 0;
}
