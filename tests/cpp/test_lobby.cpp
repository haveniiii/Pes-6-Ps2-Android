// Dos clientes contra el servidor de verdad (server/salas.py), por UDP local. Uso: t <puerto> <acceso.json> <otro>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>

#include "pes6_lobby.h"

using namespace pes6::lobby;

static void until(const char *what, const std::function<bool()> &f) {
    for (int i = 0; i < 400; ++i) {
        if (f()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::printf("no llego: %s\n", what);
    std::exit(1);
}

int main(int, char **argv) {
    const uint16_t port = static_cast<uint16_t>(std::atoi(argv[1]));
    Client a("127.0.0.1", port, 0, "Ana", "v1"), b("127.0.0.1", port, 0, "Beto", "v1");
    until("conexion", [&] { return a.view().online && b.view().online && !a.link().token.empty(); });

    a.askRooms();
    until("salas", [&] { return a.view().rooms.size() == 2 && a.view().rooms[1].name == "Dos" && a.view().rooms[0].max == 16; });
    a.enter("0");
    b.enter("0");
    until("los dos en la sala", [&] { return a.view().players.size() == 2 && b.view().players.size() == 2 && a.view().roomName == "Uno"; });

    a.invite(b.view().self);
    until("reto", [&] { return b.view().invited && b.view().rival.name == "Ana" && a.view().rival.name == "Beto" && !a.view().invited; });
    b.answer(a.view().self, false);
    until("rechazo", [&] { return a.view().error == "declined" && a.view().rival.id.empty(); });
    a.clearError();
    b.invite(a.view().self);
    until("segundo reto", [&] { return a.view().invited; });
    a.answer(b.view().self, true);
    until("partido", [&] { return a.view().match.session != 0 && a.view().match.session == b.view().match.session; });
    if (a.view().match.side == b.view().match.side || a.view().match.name != "Beto" || a.view().match.peer.empty() || a.view().match.local.empty())
        return std::puts("datos del partido"), 1;
    a.over();
    until("vuelta a la sala", [&] { return b.view().match.session == 0 && b.view().players.size() == 2; });
    a.leave();
    until("fuera de la sala", [&] { return a.view().room.empty() && b.view().players.size() == 1; });

    a.askCode();
    until("codigo", [&] { return a.view().code.size() == 6; });
    b.useCode("ZZZZZZ");
    until("codigo malo", [&] { return b.view().error == "gone"; });
    b.useCode(a.view().code);
    until("partido por codigo", [&] { return b.view().match.session != 0 && a.view().match.session == b.view().match.session && a.view().code.empty(); });

    // APK de prueba sin online: el servidor no la deja entrar y, al activarla otra vez, vuelve sola. argv[2] es su archivo y argv[3] el que la activa.
    setenv("PES6_ACCESO", "clave.telefono", 1);
    Client c("127.0.0.1", port, 0, "Caro", "v1");
    until("sin online", [&] { return c.view().off && !c.view().online && c.link().token.empty(); });
    std::rename(argv[3], argv[2]);
    until("activa de nuevo", [&] { return c.view().online && !c.view().off && !c.link().token.empty(); });
    return 0;
}
