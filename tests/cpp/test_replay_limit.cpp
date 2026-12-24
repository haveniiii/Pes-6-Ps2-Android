// Online: a los 10 s de repetición cualquiera puede saltarla, y no antes. Tiempo del reloj emulado.
#include <cstdio>
#include <cstdlib>

#include "pes6_replay_limit.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main() {
    const uint8_t play[3] = {4, 1, 0}, party[3] = {4, 12, 1}, replay[3] = {4, 12, 2};
    pes6::online::ReplayLimit r;
    CHECK(!r.step(play, 15, 0) && !r.step(party, 15, 100));
    CHECK(!r.step(replay, 15, 1000) && !r.step(replay, 15, 1599));   // el festejo no cuenta
    CHECK(!r.step(party, 15, 1600));
    CHECK(r.step(replay, 15, 1601) && r.step(replay, 15, 9000));     // sigue hasta que salgan; pasar por otra escena no reinicia
    CHECK(!r.step(play, 15, 9001) && !r.step(replay, 15, 9002) && r.step(replay, 15, 9602));  // la siguiente empieza de cero
    CHECK(!r.step(replay, 13, 9700) && !r.step(replay, 13, 20000));   // el menú del entretiempo no es una repetición
    return 0;
}
