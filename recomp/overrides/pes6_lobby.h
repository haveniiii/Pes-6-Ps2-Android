// Cliente del servidor de salas (server/salas.py): un hilo con un socket UDP que mantiene viva la conexión y guarda lo último que dijo
// el servidor. Los menús leen view() y piden cosas; nada aquí toca el juego.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pes6::lobby {

struct Room { std::string id, name; int count = 0, max = 0; };
struct Player { std::string id, name; bool busy = false; int ping = 0; };
struct Match { uint32_t session = 0; int side = 0, delay = 0; std::string peer, local, name; };

struct View {
    bool online = false;       // el servidor contestó hace poco
    std::string self;          // id propio
    std::vector<Room> rooms;
    std::string room, roomName;  // sala en la que está; vacío = ninguna
    std::vector<Player> players;  // de esa sala, incluido uno mismo
    std::string code;
    Player rival;              // con quien hay un reto; id vacío = ninguno
    bool invited = false;      // el reto lo mandó el rival
    Match match;               // session 0 = sin partido
    bool off = false;          // esta APK de prueba ya no tiene online (server/acceso.py)
    std::string error;         // último "why"; lo borra clearError()
    int ping = 0;
};

// Lo que necesita el proceso del partido para seguir con la misma conexión.
struct Link { std::string server, hello, token; uint16_t localPort = 0; };  // server = ip:puerto; hello = saludo listo para mandar

class Client {
public:
    // Con el token de una conexión anterior se vuelve a la misma sala.
    Client(const std::string &host, uint16_t port, uint16_t localPort, std::string name, std::string game, std::string token = "");
    ~Client();  // cierra el socket sin despedirse: el partido sigue con el mismo puerto y token
    bool ok() const;
    View view() const;
    Link link() const;
    void rename(const std::string &name);
    void clearError();

    void askRooms();
    void enter(const std::string &room);
    void leave();
    void askCode();
    void useCode(const std::string &code);
    void invite(const std::string &player);
    void answer(const std::string &player, bool yes);
    void cancel();
    void over();
    void bye();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

}  // namespace pes6::lobby
