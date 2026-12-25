// Cámara lejana del partido: el juego calcula su cámara y aquí se aleja el ojo.
#pragma once
#include <cstdint>

class PS2Runtime;

namespace pes6::camera {

// Engancha la cámara del partido. Llamar una vez.
void install(PS2Runtime &runtime);
// Al entrar a 0x12A110, antes de que arme las matrices: mueve la cámara recién aplicada.
void beforeProjection(uint8_t *rdram);
float zoom();  // en red: cuánto acercar la imagen para que la cámara común se vea como la elegida aquí

void keep(bool back);  // pausa online: guarda las variables de aquí, o las repone cuando el partido vuelve a ese punto

}  // namespace pes6::camera
