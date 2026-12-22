// Autocomprobación de iso_extract.h: isotest <iso> <dir> extrae; luego comparar con build/disc (tools/extract_disc.py).
#include "iso_extract.h"
#include <cstdio>
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const bool ok = pes6iso::extractIso(argv[1], argv[2]);
    std::printf("%s\n", ok ? "ok" : "FALLO");
    return ok ? 0 : 1;
}
