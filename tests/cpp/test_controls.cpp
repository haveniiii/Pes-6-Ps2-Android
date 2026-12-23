// El stick corre o va lento sin formar R1+R2 (Super Cancel).
#include "pes6_controls.h"

using pes6::controls::withGait;

static_assert(withGait(0x20u, 0) == 0x20u);
static_assert(withGait(0x20u, 1) == 0x820u);
static_assert(withGait(0x8020u, 1) == 0x8820u);
static_assert(withGait(0x220u, 1) == 0x220u);  // R2 de verdad: no corre
static_assert(withGait(0x20u, 2) == 0x220u);
static_assert(withGait(0x820u, 2) == 0x820u);  // R1 de verdad: no va lento
static_assert(withGait(0xA20u, 1) == 0xA20u);  // Super Cancel apretado a mano

int main() { return 0; }
