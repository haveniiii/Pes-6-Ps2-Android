// Lo usa tests/test_mods.py: prepara la carpeta mods y dice qué quedó.
//   mods <disco> <mods>                      tarjeta|nombre|error|imagenes|programa
//   mods imagenes <0_TEXT.AFS> <imagenes.bin> <salida> <bytes por lectura>
//   mods programa <memoria> <programa.bin>   escribe la memoria cambiada
#include "mods.h"
#include <cstdio>
int main(int argc, char **argv) {
    using namespace pes6::mods;
    const std::string what = argv[1];
    try {
        if (what == "imagenes" && argc == 6) {
            const Images images(argv[2], argv[3]);
            std::ofstream out(argv[4], std::ios::binary);
            Bytes b(std::stoul(argv[5]));
            for (uint64_t at = 0; at < images.size(); at += b.size()) {
                if (!images.read(at, b.data(), b.size())) throw std::runtime_error("no se pudo leer");
                out.write(reinterpret_cast<const char *>(b.data()), std::streamsize(std::min<uint64_t>(b.size(), images.size() - at)));
            }
            return 0;
        }
        if (what == "memoria" && argc >= 7) {  // mods memoria <memoria> <partida.bin> <partida> <largo> <dirección> ...
            Bytes ram = readFile(argv[2]);
            std::vector<Place> places;
            for (int i = 4; i + 2 < argc; i += 3) places.push_back({uint32_t(std::stoul(argv[i])), uint32_t(std::stoul(argv[i + 1])), uint32_t(std::stoul(argv[i + 2]))});
            try {
                patchMemory(ram.data(), readFile(argv[3]), places);
            } catch (...) {
                writeFile(argv[2], ram);
                throw;
            }
            writeFile(argv[2], ram);
            return 0;
        }
        if (what == "programa" && argc == 4) {
            Bytes ram = readFile(argv[2]);
            try {
                patchProgram(ram.data(), readFile(argv[3]));
            } catch (...) {
                writeFile(argv[2], ram);
                throw;
            }
            writeFile(argv[2], ram);
            return 0;
        }
    } catch (const std::exception &e) {
        std::printf("%s", e.what());
        return 3;
    }
    const Active a = prepare(argv[1], argv[2]);
    std::printf("%s|%s|%s|%s|%s", a.card.c_str(), a.name.c_str(), a.error.c_str(), a.images.c_str(), a.program.c_str());
}
