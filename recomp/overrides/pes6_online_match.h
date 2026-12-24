// El partido online corre en un proceso aparte del mismo programa: arranca de cero con los mismos botones en los dos equipos, así
// parten iguales, y las partidas guardadas y el menú de cada uno no participan.
#pragma once
#include <cstdint>
#include <string>

#include "pes6_lobby.h"

class PS2Runtime;

namespace pes6::online {

std::string file(const char *name);  // archivo propio del online
std::string version();               // solo juegan entre sí los equipos con el mismo programa y el mismo disco

// En el juego normal: abre el partido y deja este proceso en pausa hasta que termine.
bool start(const lobby::Match &m, const lobby::Link &link);
std::string outcome(const std::string &rival);  // qué contar a la vuelta; vacío si terminó bien

// En el proceso del partido.
void prepareMatch();
void leaveMatch(PS2Runtime &runtime);  // se llama cuando el juego muestra el menú principal: el partido terminó

// Orden de las pantallas del partido: config (solo quien reta) -> equipos -> formación. Una vez por cuadro, antes de la página.
// Con true, las camisetas ya se eligieron: en vez de la página toca el fundido a negro y, al terminar, toFormation.
bool orderPages(uint8_t *rdram, uint32_t gp, PS2Runtime &runtime);
void toFormation(uint8_t *rdram, uint32_t gp);

void limitReplay(const uint8_t *rdram, PS2Runtime &runtime);  // una vez por cuadro: a los 10 s de repetición, START vale desde cualquiera de los dos mandos

}  // namespace pes6::online
