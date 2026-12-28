// Las páginas de NETWORK sin juego ni red: qué muestran y qué piden.
#include <cstdio>
#include <cstdlib>

#include "pes6_online_ui.h"

using namespace pes6;
using online::Key;

struct Fake : online::Requests {
    std::string log;
    void askRooms() override { log += "salas "; }
    void enter(const std::string &r) override { log += "entrar" + r + " "; }
    void leave() override { log += "salir "; }
    void askCode() override { log += "codigo "; }
    void useCode(const std::string &c) override { log += "usar" + c + " "; }
    void invite(const std::string &p) override { log += "retar" + p + " "; }
    void answer(const std::string &p, bool y) override { log += (y ? "si" : "no") + p + " "; }
    void cancel() override { log += "cancelar "; }
    void rename(const std::string &n) override { log += "nombre" + n + " "; }
    void clearError() override { log += "visto "; }
};

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s | %s | %s\n", __FILE__, __LINE__, #c, f.log.c_str(), ui.screen().title.c_str()); std::exit(1); } } while (0)

int main() {
    Fake f;
    online::Ui ui(f, "VICE");
    lobby::View v;
    v.self = "yo";
    CHECK(ui.step(v, Key::None) && ui.screen().items.size() == (online::Ui::kOptionsRow ? 5 : 4) && ui.screen().help == "Buscando el servidor...");
    ui.step(v, Key::Ok);
    CHECK(ui.screen().title == "MULTIJUGADOR" && f.log.empty());  // sin servidor no se entra
    v.off = true;
    ui.step(v, Key::Ok);
    CHECK(ui.screen().title == "MULTIJUGADOR" && f.log.empty() && ui.screen().help == "Esta versión ya no tiene online. Actualiza la app.");
    v.off = false;
    v.online = true;

    // código: rueda, huecos y envío
    ui.step(v, Key::Down); ui.step(v, Key::Ok); ui.step(v, Key::None);
    CHECK(ui.screen().title == "ENTRAR CON CÓDIGO" && ui.screen().items[0] == "[_] _  _  _  _  _ ");
    for (int i = 0; i < 6; ++i) { ui.step(v, i % 2 ? Key::Up : Key::Down); ui.step(v, Key::Ok); }
    CHECK(ui.screen().items[0].find('_') == std::string::npos);  // el sexto OK ya lo envía
    CHECK(f.log == "usarA9A9A9 ");
    f.log.clear();
    v.error = "gone"; ui.step(v, Key::None); v.error.clear();
    CHECK(f.log == "visto " && ui.screen().help == "Ya no está disponible.");
    ui.step(v, Key::Back);
    for (int i = 0; i < 250; ++i) ui.step(v, Key::None);
    CHECK(ui.screen().title == "MULTIJUGADOR" && ui.screen().help != "Ya no está disponible.");

    // salas, reto propio y reto ajeno
    f.log.clear();
    ui.step(v, Key::Down); ui.step(v, Key::Down); ui.step(v, Key::Ok);
    for (int i = 0; i < 3; ++i) ui.step(v, Key::None);
    CHECK(ui.screen().title == "SALAS PÚBLICAS" && f.log == "salas ");
    v.rooms = {{"0", "Sala 1", 5, 16}, {"1", "Sala 2", 2, 16}};
    ui.step(v, Key::Down);
    CHECK(ui.screen().cursor == 1 && ui.screen().items[1] == "Sala 2   2/16");
    ui.step(v, Key::Ok);
    v.room = "1"; v.roomName = "Sala 2"; v.ping = 10;
    for (int i = 0; i < 20; ++i) v.players.push_back({"p" + std::to_string(i), "J" + std::to_string(i), i == 1, 20});
    v.players.push_back({"yo", "VICE", false, 10});
    ui.step(v, Key::None); ui.step(v, Key::None);
    CHECK(ui.screen().title == "Sala 2" && ui.screen().items.size() == online::Ui::kRows && ui.screen().items[0] == "J0   30 ms");
    f.log.clear();
    ui.step(v, Key::Down); ui.step(v, Key::Ok);
    CHECK(f.log.empty() && ui.screen().help == "Ese jugador está ocupado.");
    ui.step(v, Key::Up); ui.step(v, Key::Up);
    CHECK(ui.screen().items.back() == "J19   30 ms" && ui.screen().cursor == static_cast<int>(online::Ui::kRows) - 1);
    CHECK(ui.screen().above == 11 && ui.screen().below == 0);
    ui.scroll(-4); ui.step(v, Key::None);
    CHECK(ui.screen().above == 7 && ui.screen().below == 4 && ui.screen().items[0] == "J7   30 ms");
    ui.scroll(99); ui.step(v, Key::None);
    CHECK(ui.screen().above == 11 && ui.screen().items.back() == "J19   30 ms");
    ui.step(v, Key::Ok);
    CHECK(f.log == "retarp19 ");
    v.rival = {"p19", "J19", false, 30};
    ui.step(v, Key::Ok);  // el mismo cuadro en que aparece no decide nada
    CHECK(f.log == "retarp19 " && ui.screen().items.size() == 1);
    ui.step(v, Key::Back);
    CHECK(f.log == "retarp19 cancelar ");
    v.rival = {}; ui.step(v, Key::Back);
    CHECK(ui.screen().title == "Sala 2");
    v.rival = {"p3", "J3", false, 30}; v.invited = true; f.log.clear();
    ui.step(v, Key::None); ui.step(v, Key::Ok);
    CHECK(f.log == "sip3 ");
    ui.step(v, Key::Down); f.log.clear(); ui.step(v, Key::Ok);
    CHECK(f.log == "nop3 ");
    v.rival = {}; v.match.session = 7; v.match.name = "J3";
    ui.step(v, Key::Back);
    CHECK(ui.screen().title == "PARTIDO");
    v.match = {}; ui.step(v, Key::None);
    CHECK(ui.screen().title == "Sala 2");

    // silenciar a quien reta sin parar, y deshacerlo
    v.rival = {"p3", "J3", false, 30}; v.invited = true; f.log.clear();
    ui.step(v, Key::None);
    CHECK(ui.screen().items.size() == 3 && ui.tap(2, "Silenciar a J3"));
    ui.step(v, Key::Ok);
    CHECK(f.log == "nop3 ");
    v.rival = {}; ui.step(v, Key::None);
    f.log.clear();
    v.rival = {"p99", "J3", false, 30};  // volvió con otro id
    for (int i = 0; i < 30; ++i) ui.step(v, Key::None);
    CHECK(f.log == "nop99 " && ui.screen().title == "Sala 2");
    v.rival = {"p4", "J4", false, 30}; ui.step(v, Key::None);
    CHECK(ui.screen().title == "RETO");  // los demás sí pueden
    v.rival = {}; v.invited = false; ui.step(v, Key::None);
    ui.scroll(-99); ui.step(v, Key::None);
    f.log.clear();
    CHECK(ui.screen().items[3] == "J3   Silenciado" && ui.tap(3, "J3   Silenciado"));
    ui.step(v, Key::Ok); ui.step(v, Key::None);
    CHECK(f.log.empty() && ui.screen().items[3] == "J3   30 ms" && ui.screen().help == "J3 ya puede retarte otra vez.");

    // crear partida y salir
    f.log.clear();
    ui.step(v, Key::Back); v.room.clear(); v.players.clear();
    ui.step(v, Key::Back); ui.step(v, Key::Down); ui.step(v, Key::Down); if (online::Ui::kOptionsRow) ui.step(v, Key::Down);
    ui.step(v, Key::None);
    CHECK(ui.screen().title == "MULTIJUGADOR" && ui.screen().cursor == 0);
    f.log.clear();
    ui.step(v, Key::Ok); v.code = "K7M4Q2"; ui.step(v, Key::None);
    CHECK(f.log == "codigo " && ui.screen().items[0] == "Código: K7M4Q2");
    ui.step(v, Key::Back); v.code.clear();
    CHECK(ui.step(v, Key::Back) == false);

    // tocar en vez de usar los botones
    ui.step(v, Key::None);
    CHECK(!ui.tap(9, "x") && !ui.tap(1, "Crear partida") && ui.tap(1, "Entrar con código"));
    ui.step(v, Key::Ok); ui.step(v, Key::None);
    CHECK(ui.screen().kind == online::Kind::Code && !ui.tap(0, ui.screen().items[0]));
    for (char c : std::string("K7M0\b4Q22")) ui.type(c);  // el 0 no existe en los códigos; al final se queda en el último hueco
    f.log.clear(); ui.step(v, Key::Ok);
    CHECK(f.log == "usarK74Q22 " || (std::puts(f.log.c_str()), false));
    ui.type('\b'); ui.type('\b'); ui.step(v, Key::None);
    CHECK(ui.screen().items[0] == " K  7  4  Q [_] _ ");
    ui.step(v, Key::Back); ui.step(v, Key::None);
    CHECK(ui.tap(3, "Nombre: VICE"));
    ui.step(v, Key::Ok); ui.step(v, Key::None); ui.type('N'); ui.type('A'); f.log.clear(); ui.step(v, Key::Ok); ui.step(v, Key::None);
    CHECK(f.log == "nombreVICENA " && ui.screen().kind == online::Kind::List);
    CHECK(ui.tap(2, "Salas públicas")); ui.step(v, Key::Ok); ui.step(v, Key::None);
    CHECK(ui.tap(1, "Sala 2   9/16") && !ui.tap(1, "Sala 1   5/16"));  // cambió la gente, no la sala
    ui.step(v, Key::Back); ui.step(v, Key::None);
    CHECK(!ui.wantsOptions() && ui.tap(4, "Opciones del juego") == online::Ui::kOptionsRow);
    if (online::Ui::kOptionsRow) CHECK(!ui.step(v, Key::Ok) && ui.wantsOptions());
    else CHECK(ui.screen().items.size() == 4);
    setenv("PES6_LANG", "en", 1);
    online::Ui en(f, "VICE");
    en.step({}, Key::None);
    if (en.screen().help != "Looking for the server..." || en.screen().items[0] != "Create match" || en.screen().items[3] != "Name: VICE") return std::puts("inglés"), 1;
    lobby::View w;
    w.online = true;
    w.rooms = {{"0", "Sala 1", 5, 16}, {"1", "Amigos", 2, 16}};  // un nombre propio no se toca
    en.step(w, Key::Down); en.step(w, Key::Down); en.step(w, Key::Ok); en.step(w, Key::None);
    if (en.screen().items != std::vector<std::string>{"Room 1   5/16", "Amigos   2/16"}) return std::puts("salas en inglés"), 1;
    en.step(w, Key::Ok);
    w.room = "0"; w.roomName = "Sala 1";
    en.step(w, Key::None); en.step(w, Key::None);
    if (en.screen().title != "Room 1") return std::puts("título en inglés"), 1;
    return 0;
}
