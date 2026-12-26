#pragma once
// Textos en HD: letras a 2x en el lugar y con el tamaño de las del disco (docs/textos-hd.md).
#include <cstddef>
#include <cstdint>
#include <vector>

class PS2Runtime;

namespace pes6::hdtext {

// Engancha las letras del juego. Llamar una vez, con los enlaces ya puestos. PES6_HDTEXT=0 lo apaga.
void install(PS2Runtime &runtime);

constexpr int kZoom = 2;  // lo que se dibuja con PS2X_GS_SCALE=2; igual a kHdZoom de gs_vk_texcache.cpp

struct Cell {
    int x = 0, y = 0, w = 0, h = 0;  // píxeles de la página
    uint32_t code = 0;               // bytes UTF-8, el primero en la parte alta
    bool menu = false;               // fuente wkm: tiene letra HD
    bool outline = false;            // el juego le pintó contorno (índices 8 a 15)
    uint64_t pixels = 0;             // huella de sus píxeles; la pone note()
};

bool loadFont(const uint8_t *file, size_t size);  // un HD_*.bin del mod

// El juego acaba de pintar `cell` en su página de letras (4 bits por píxel, primero la mitad baja del byte).
void note(uint32_t page, const uint8_t *packed, int w, int h, Cell cell);

// Página a kZoom, si es una de letras tal como el juego la pintó. index: un byte por píxel; clut: 16 colores RGBA, alfa 128 = 1.
bool render(const uint8_t *index, int w, int h, const uint32_t *clut, uint32_t *out);

}  // namespace pes6::hdtext
