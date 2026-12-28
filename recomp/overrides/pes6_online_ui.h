// Páginas del menú Multijugador (NETWORK del menú principal), sin nada del juego: del estado del servidor y los botones sale qué mostrar y qué pedir.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "pes6_lang.h"
#include "pes6_lobby.h"

namespace pes6::online {

enum class Key { None, Up, Down, Left, Right, Ok, Back };
enum class Kind { List, Code, Name };  // las dos últimas se escriben letra a letra

struct Screen {
    std::string title, help;
    std::vector<std::string> items;
    int cursor = 0;
    Kind kind = Kind::List;
    int above = 0, below = 0;  // filas que no caben
    bool operator==(const Screen &) const = default;
};

// Lo que las páginas piden al cliente (la prueba pone uno de mentira).
struct Requests {
    virtual ~Requests() = default;
    virtual void askRooms() = 0;
    virtual void enter(const std::string &) = 0;
    virtual void leave() = 0;
    virtual void askCode() = 0;
    virtual void useCode(const std::string &) = 0;
    virtual void invite(const std::string &) = 0;
    virtual void answer(const std::string &, bool) = 0;
    virtual void cancel() = 0;
    virtual void rename(const std::string &) = 0;
    virtual void clearError() = 0;
};

class Ui {
public:
    static constexpr size_t kRows = 9, kCode = 6, kName = 12;
    static constexpr const char *kCodeLetters = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";  // LETTERS de salas.py
    static constexpr const char *kNameLetters = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

    Ui(Requests &r, std::string name, std::string offline = tr("Buscando el servidor...", "Looking for the server..."))
        : m_r(r), m_name(std::move(name)), m_offline(std::move(offline)) {}
    const std::string &name() const { return m_name; }
    void offline(const std::string &text) { m_offline = text; }
    void notice(const std::string &text) { m_notice = text; m_noticeEnd = m_frame + 240; }

    // Toque en una fila: queda como si el cursor estuviera ahí, y el paso siguiente la confirma. `label` es lo que se veía al tocar: si la
    // lista cambió entre medio (alguien entró o salió), no se elige a otro.
    bool tap(int row, const std::string &label) {
        if (m_screen.kind != Kind::List || row < 0 || row >= static_cast<int>(m_screen.items.size()) || nameOf(m_screen.items[static_cast<size_t>(row)]) != nameOf(label)) return false;
        m_cursor = m_top + row;
        return true;
    }

    // Arrastrar una lista que no cabe: la ventana sigue al cursor, así que se mueve el cursor a su última fila.
    void scroll(int rows) {
        if (m_screen.above + m_screen.below > 0) m_cursor = std::clamp(m_top + rows, 0, m_top + m_screen.below) + static_cast<int>(kRows) - 1;
    }

    // Tecla de la pantalla táctil: una letra, o '\b' para borrar.
    void type(char c) {
        if (m_screen.kind == Kind::List || m_edit.empty()) return;
        if (c == '\b') {
            if (m_edit[m_at] == ' ' && m_at > 0) --m_at;
            m_edit[m_at] = ' ';
        } else if (std::string(m_screen.kind == Kind::Code ? kCodeLetters : kNameLetters).find(c) != std::string::npos) {
            m_edit[m_at] = c;
            if (m_at + 1 < m_edit.size()) ++m_at;
        }
    }

    // Fuera de la lista hasta comprobar un partido entero entre dos teléfonos con opciones distintas.
    static constexpr bool kOptionsRow = false;
    bool wantsOptions() const { return m_options; }  // se salió para abrir las opciones del juego

    // Un paso por cuadro. Devuelve false cuando se sale del menú.
    bool step(const lobby::View &v, Key k) {
        ++m_frame;
        if (!v.error.empty()) {
            notice(why(v.error));
            m_waiting = false;
            m_r.clearError();
        }
        if (m_noticeEnd != 0 && m_frame >= m_noticeEnd) { m_notice.clear(); m_noticeEnd = 0; }
        if (v.match.session != 0) {
            show(tr("PARTIDO", "MATCH"), {tr("Rival: ", "Opponent: ") + v.match.name}, tr("Preparando el partido...", "Preparing the match..."));
            return true;
        }
        if (v.invited && !v.rival.id.empty() && muted(v.rival.id, v.rival.name)) {  // ni se ve; se rechaza una vez, no en cada cuadro
            if (m_refused != v.rival.id || (m_frame - m_refusedAt) % 60 == 0) m_r.answer(v.rival.id, false), m_refusedAt = m_frame;
            m_refused = v.rival.id;
        } else if (!v.rival.id.empty()) {
            m_refused.clear();
            return challenge(v, k), true;
        } else {
            m_refused.clear();
        }
        if (m_inChallenge) { m_inChallenge = false; m_cursor = 0; k = Key::None; }  // esa tecla era para el reto
        switch (m_page) {
        case Page::Root: return root(v, k);
        case Page::Create: create(v, k); break;
        case Page::Code: code(k); break;
        case Page::Rooms: rooms(v, k); break;
        case Page::Room: room(v, k); break;
        case Page::Name: editName(k); break;
        }
        return true;
    }

    const Screen &screen() const { return m_screen; }

private:
    enum class Page { Root, Create, Code, Rooms, Room, Name };

    static std::string why(const std::string &e) {
        if (e == "gone") return tr("Ya no está disponible.", "No longer available.");
        if (e == "busy") return tr("Ese jugador está ocupado.", "That player is busy.");
        if (e == "full") return tr("La sala está llena.", "The room is full.");
        if (e == "self") return tr("Ese código es tuyo.", "That is your own code.");
        if (e == "tries") return tr("Demasiados intentos. Espera un minuto.", "Too many attempts. Wait a minute.");
        if (e == "declined") return tr("Tu reto fue rechazado.", "Your challenge was declined.");
        if (e == "wait") return tr("Te rechazó varias veces. Espera unos segundos.", "You were declined several times. Wait a few seconds.");
        if (e == "expired") return tr("Se acabó el tiempo.", "Time ran out.");
        return tr("No se pudo.", "It did not work.");
    }

    // Silenciados mientras la app siga abierta. Sin cuentas, el id cambia al reconectarse: también vale el nombre.
    struct Muted { std::string id, name; };
    static inline std::vector<Muted> s_muted;
    static bool is(const Muted &m, const std::string &id, const std::string &name) { return m.id == id || m.name == name; }
    static bool muted(const std::string &id, const std::string &name) {
        return std::any_of(s_muted.begin(), s_muted.end(), [&](const Muted &m) { return is(m, id, name); });
    }
    static void unmute(const std::string &id, const std::string &name) {
        s_muted.erase(std::remove_if(s_muted.begin(), s_muted.end(), [&](const Muted &m) { return is(m, id, name); }), s_muted.end());
    }

    static std::string nameOf(const std::string &row) { return row.substr(0, row.find("   ")); }  // sin el ping ni los conectados, que cambian solos

    // El servidor las llama "Sala 1"; el nombre se traduce aquí. Uno distinto se muestra tal cual.
    static std::string roomLabel(const std::string &name) { return name.rfind("Sala ", 0) == 0 ? tr("Sala ", "Room ") + name.substr(5) : name; }

    void go(Page p) { m_page = p; m_cursor = 0; m_since = m_frame; }

    void move(Key k, size_t n) {
        const int last = static_cast<int>(n) - 1;
        if (k == Key::Down) m_cursor = m_cursor >= last ? 0 : m_cursor + 1;
        if (k == Key::Up) m_cursor = m_cursor <= 0 ? last : m_cursor - 1;
        m_cursor = std::clamp(m_cursor, 0, std::max(last, 0));
    }

    // Más filas de las que caben: una ventana que sigue al cursor.
    void show(const std::string &title, const std::vector<std::string> &items, const std::string &help, Kind kind = Kind::List) {
        const int n = static_cast<int>(items.size()), top = std::clamp(m_cursor - static_cast<int>(kRows) + 1, 0, std::max(n - 1, 0));
        m_top = top;
        m_screen = {title, m_notice.empty() ? help : m_notice, {items.begin() + top, items.begin() + std::min(n, top + static_cast<int>(kRows))},
                    std::clamp(m_cursor, 0, std::max(n - 1, 0)) - top, kind, top,
                    std::max(n - top - static_cast<int>(kRows), 0)};
    }

    void every(int frames, void (Requests::*f)()) { if ((m_frame - m_since) % frames == 1) (m_r.*f)(); }

    bool root(const lobby::View &v, Key k) {
        move(k, kOptionsRow ? 5 : 4);
        if (k == Key::Back) return false;
        if (k == Key::Ok && m_cursor == 3) { m_edit = m_name; m_edit.resize(kName, ' '); m_at = std::min(m_name.size(), kName - 1); go(Page::Name); return true; }
        if (k == Key::Ok && m_cursor == 4) { m_options = true; return false; }
        if (k == Key::Ok && v.online) {
            const int c = m_cursor;
            if (c == 1) { m_edit.assign(kCode, ' '); m_at = 0; }
            go(c == 0 ? Page::Create : c == 1 ? Page::Code : Page::Rooms);
            if (c == 0) m_r.askCode();
            return true;
        }
        const char *help[] = {tr("Crea una partida y comparte el código con un amigo.", "Create a match and share the code with a friend."), tr("Escribe el código que te pasó tu amigo.", "Enter the code your friend gave you."),
                              tr("Reta a otro jugador. Solo ves a quienes tienen el mod igual que tú.", "Challenge another player. You only see players with the same mod setting."), tr("Cambia el nombre que ven los demás.", "Change the name others see."), tr("Abre las opciones del juego.", "Open the game options.")};
        std::vector<std::string> rows{tr("Crear partida", "Create match"), tr("Entrar con código", "Enter a code"), tr("Salas públicas", "Public rooms"), tr("Nombre: ", "Name: ") + m_name};
        if (kOptionsRow) rows.push_back(tr("Opciones del juego", "Game options"));
        show(tr("MULTIJUGADOR", "MULTIPLAYER"), rows,
             v.online || m_cursor >= 3 ? help[m_cursor] : v.off ? tr("Esta versión ya no tiene online. Actualiza la app.", "This version no longer has online play. Update the app.") : m_offline);
        return true;
    }

    void create(const lobby::View &v, Key k) {
        if (k == Key::Back || (k == Key::Ok && m_cursor == 1)) { m_r.cancel(); go(Page::Root); return; }
        if (!v.online || (v.code.empty() && !m_notice.empty())) { go(Page::Root); return; }  // se venció
        if (v.code.empty()) every(180, &Requests::askCode);
        move(k, 2);
        show(tr("CREAR PARTIDA", "CREATE MATCH"), {v.code.empty() ? tr("Pidiendo código...", "Getting a code...") : tr("Código: ", "Code: ") + v.code, tr("Cancelar", "Cancel")},
             tr("Pásale este código a tu amigo. El partido empieza cuando lo escriba.", "Give this code to your friend. The match starts once it is entered."));
    }

    // Una rueda por letra: arriba y abajo cambian la letra, izquierda y derecha la posición.
    bool wheel(Key k, const std::string &letters) {
        char &c = m_edit[m_at];
        const size_t n = letters.size(), i = letters.find(c);
        if (k == Key::Down) c = i == std::string::npos ? letters[0] : letters[(i + 1) % n];
        if (k == Key::Up) c = i == std::string::npos ? letters[n - 1] : letters[(i + n - 1) % n];
        if (k == Key::Left && m_at > 0) --m_at;
        if (k == Key::Right && m_at + 1 < m_edit.size()) ++m_at;
        return k == Key::Ok;
    }

    std::string spelled() const {
        std::string s;
        for (size_t i = 0; i < m_edit.size(); ++i) {
            const char c = m_edit[i] == ' ' ? '_' : m_edit[i];
            s += i == m_at ? std::string("[") + c + "]" : std::string(" ") + c + " ";
        }
        return s;
    }

    void code(Key k) {
        if (k == Key::Back) { go(Page::Root); return; }
        if (wheel(k, kCodeLetters)) {
            if (const size_t gap = m_edit.find(' '); gap != std::string::npos) m_at = gap;
            else m_r.useCode(m_edit);
        }
        show(tr("ENTRAR CON CÓDIGO", "ENTER A CODE"), {spelled()}, tr("Toca las letras, o cámbialas con la cruceta. Confirma para entrar.", "Tap the letters, or change them with the d-pad. Confirm to join."), Kind::Code);
    }

    void editName(Key k) {
        if (k == Key::Back) { go(Page::Root); m_cursor = 3; return; }
        if (wheel(k, kNameLetters)) {
            std::string s = m_edit;
            const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
            if (a != std::string::npos) { m_name = s.substr(a, b - a + 1); m_r.rename(m_name); }
            go(Page::Root);
            m_cursor = 3;
            return;
        }
        show(tr("MI NOMBRE", "MY NAME"), {spelled()}, tr("Toca las letras, o cámbialas con la cruceta. Confirma para guardar.", "Tap the letters, or change them with the d-pad. Confirm to save."), Kind::Name);
    }

    void rooms(const lobby::View &v, Key k) {
        if (k == Key::Back || !v.online) { go(Page::Root); m_cursor = 2; return; }
        every(120, &Requests::askRooms);
        if (!v.room.empty() && m_waiting) { m_waiting = false; go(Page::Room); return; }
        std::vector<std::string> items;
        for (const lobby::Room &r : v.rooms) items.push_back(roomLabel(r.name) + "   " + std::to_string(r.count) + "/" + std::to_string(r.max));
        move(k, items.size());
        if (k == Key::Ok && !v.rooms.empty()) { m_waiting = true; m_r.enter(v.rooms[static_cast<size_t>(m_cursor)].id); }
        show(tr("SALAS PÚBLICAS", "PUBLIC ROOMS"), items.empty() ? std::vector<std::string>{tr("Buscando salas...", "Looking for rooms...")} : items, tr("Elige una sala para ver quién está conectado.", "Choose a room to see who is online."));
    }

    void room(const lobby::View &v, Key k) {
        if (k == Key::Back) { m_r.leave(); go(Page::Rooms); return; }
        if (v.room.empty()) { go(Page::Rooms); return; }  // se perdió la conexión o la sala
        std::vector<std::string> items;
        std::vector<const lobby::Player *> who;
        for (const lobby::Player &p : v.players) {
            if (p.id == v.self) continue;
            who.push_back(&p);
            items.push_back(p.name + "   " + (muted(p.id, p.name) ? std::string(tr("Silenciado", "Muted")) : p.busy ? std::string(tr("Jugando", "Playing")) : std::to_string(p.ping + v.ping) + " ms"));
        }
        move(k, items.size());
        if (k == Key::Ok && !who.empty()) {
            if (const lobby::Player &p = *who[static_cast<size_t>(m_cursor)]; muted(p.id, p.name)) {
                unmute(p.id, p.name);
                notice(p.name + tr(" ya puede retarte otra vez.", " can challenge you again."));
            } else if (!p.busy) m_r.invite(p.id);
            else notice(why("busy"));
        }
        show(roomLabel(v.roomName), items.empty() ? std::vector<std::string>{tr("Nadie más por ahora", "Nobody else yet")} : items,
             items.empty() ? tr("Espera aquí: los que entren aparecerán en la lista.", "Wait here: anyone who joins will show up in the list.") : tr("Elige a quién retar.", "Choose who to challenge."));
    }

    void challenge(const lobby::View &v, Key k) {
        if (!m_inChallenge) { m_inChallenge = true; m_cursor = 0; k = Key::None; }
        if (v.invited) {
            move(k, 3);
            if (k == Key::Ok && m_cursor == 2) {
                s_muted.push_back({v.rival.id, v.rival.name});
                notice(v.rival.name + tr(" ya no puede retarte. Tócalo en la sala para deshacerlo.", " can no longer challenge you. Tap them in the room to undo it."));
            }
            if (k == Key::Ok || k == Key::Back) m_r.answer(v.rival.id, k == Key::Ok && m_cursor == 0);
            show(tr("RETO", "CHALLENGE"), {tr("Aceptar", "Accept"), tr("Rechazar", "Decline"), tr("Silenciar a ", "Mute ") + v.rival.name}, v.rival.name + tr(" te reta a un partido. Ping: ", " challenges you to a match. Ping: ") + std::to_string(v.rival.ping) + " ms.");
        } else {
            if (k == Key::Ok || k == Key::Back) m_r.cancel();
            show(tr("RETO", "CHALLENGE"), {tr("Cancelar", "Cancel")}, tr("Esperando la respuesta de ", "Waiting for a reply from ") + v.rival.name + "...");
        }
    }

    Requests &m_r;
    std::string m_name, m_offline, m_edit, m_notice, m_refused;
    Page m_page = Page::Root;
    Screen m_screen;
    int m_cursor = 0, m_top = 0, m_frame = 0, m_since = 0, m_noticeEnd = 0, m_refusedAt = 0;
    size_t m_at = 0;
    bool m_waiting = false, m_inChallenge = false, m_options = false;
};

}  // namespace pes6::online
