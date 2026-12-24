// NETWORK del menú principal: en vez del online de Konami, un submenú con las piezas del juego (lista, título, barra de ayuda, sonidos).
#pragma once
#include <cstdint>

struct R5900Context;
class PS2Runtime;

namespace pes6::online {

using GuestFn = void (*)(uint8_t *, R5900Context *, PS2Runtime *);
GuestFn wrap(uint32_t addr, GuestFn fn);  // funciones de select.ovl, al activar un overlay
bool pauseFrame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);  // al fin de cada cuadro del partido; true: se hizo cargo de la llamada
void install(PS2Runtime &runtime);
void program(int argc, char **argv);  // main: lo que hay que volver a abrir para el partido

}  // namespace pes6::online
