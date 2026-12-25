// Pantalla ancha de PES6: proyección 3D abierta al aspecto de la pantalla y 2D recolocado objeto por objeto.
#pragma once
#include <cstdint>

class PS2Runtime;

namespace pes6::wide {

// Engancha la cámara y las funciones de dibujo 2D. Llamar una vez, con los enlaces del juego ya puestos.
void install(PS2Runtime &runtime);
// Una vez por cuadro del juego: si cambió el aspecto de la pantalla, el juego rearma su proyección.
void tick(uint8_t *rdram, uint32_t scene);

void keep(bool back);  // como camera::keep

}  // namespace pes6::wide
