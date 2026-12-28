// El partido online corre en un proceso aparte del mismo programa: arranca de cero con los mismos botones en los dos equipos, así
// parten iguales, y las partidas guardadas y el menú de cada uno no participan.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "pes6_lobby.h"
#include "pes6_pad_card.h"

class PS2Runtime;

namespace pes6::online {

std::string file(const char *name);  // archivo propio del online
bool versionReady();                 // false mientras se lee el disco para saber cuál es; la primera llamada empieza
std::string version();               // solo juegan entre sí los equipos con el mismo programa, el mismo disco y el mismo mod (o ninguno)

// El mod con que se abrió este proceso; sin llamarla, ninguno. id: su huella; changes: su partida.bin, que el partido escribe en la memoria.
void useMod(const std::string &id, std::vector<uint8_t> changes);

// En el juego normal: abre el partido y deja este proceso en pausa hasta que termine.
bool start(const lobby::Match &m, const lobby::Link &link, const std::string &name, const uint8_t *rdram);  // rdram: de ahí salen los ajustes del mando 1
std::string outcome(const std::string &rival);  // qué contar a la vuelta; vacío si terminó bien

// La pantalla del final (FinalPartido.java), desde cualquier hilo.
struct Tap;
std::string finalShown();
void finalTap(Tap t);

// En el proceso del partido.
void prepareMatch();
void leaveMatch(PS2Runtime &runtime);  // se llama cuando el juego muestra el menú principal: el partido terminó

// Una vez por partido devuelve true: los ajustes de los dos ya están en los registros de los mandos, y toca pasarlos al partido.
bool applyCards(uint8_t *rdram);

// Orden de las pantallas del partido: config (solo quien reta) -> equipos -> formación. Una vez por cuadro, antes de la página.
// Con true, las camisetas ya se eligieron: en vez de la página toca el fundido a negro y, al terminar, toFormation.
bool orderPages(uint8_t *rdram, uint32_t gp, PS2Runtime &runtime);
void toFormation(uint8_t *rdram, uint32_t gp);

// Una vez por cuadro: a los 10 s de repetición, START vale desde cualquiera de los dos mandos, y nadie cambia de lado.
void limitReplay(uint8_t *rdram, PS2Runtime &runtime);

// Lo que un jugador trae de su pausa. `team` es el paquete que el propio juego armaba para su online: formación, táctica y cambios.
struct PauseNote {
    static constexpr uint32_t kTeam = 0x17Au;
    uint8_t valid = 0, unused = 0, team[kTeam] = {};
    PadCard card;
    PadButtons buttons;
};
PauseNote *pauseToKeep();                // a solas y en la raíz del menú: dónde guardar lo de este lado; si no, nullptr
bool pauseBack(PauseNote (&both)[2]);    // una vez al volver de la pausa: lo que trae cada uno

}  // namespace pes6::online
