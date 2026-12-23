// Correr con el stick sin apretar R1 (docs/controles.md).
#pragma once
#include <cstdint>

#include "pes6_overlays.h"

namespace pes6::controls {

constexpr uint32_t kCommands = 0x99E470u;  // mando -> órdenes del jugador (game.ovl)
constexpr uint32_t kRun = 0x800u, kSlow = 0x200u;  // bits de "correr" y "control lento", ya traducidos de la config

// Órdenes mantenidas con el gesto del stick (0 nada, 1 correr, 2 lento). Un botón real manda: correr + R2 de verdad daría
// R1+R2, el Super Cancel, y lento + R1 lo mismo.
constexpr uint32_t withGait(uint32_t held, int gait) {
    if (gait == 1 && !(held & kSlow)) return held | kRun;
    if (gait == 2 && !(held & kRun)) return held | kSlow;
    return held;
}

// Función a registrar para `addr` cuando se activa un overlay: envuelve kCommands y deja pasar el resto.
GuestFn wrap(uint32_t addr, GuestFn fn);

}  // namespace pes6::controls
