// Lo usa tests/test_mods.py: prepara la carpeta mods y dice qué quedó.
#include "mods.h"
#include <cstdio>
int main(int, char **argv) {
    const pes6::mods::Active a = pes6::mods::prepare(argv[1], argv[2]);
    std::printf("%s|%s|%s", a.card.c_str(), a.name.c_str(), a.error.c_str());
}
