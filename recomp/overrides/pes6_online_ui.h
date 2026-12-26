// Páginas del menú NETWORK, sin nada del juego: del estado del servidor y los botones sale qué mostrar y qué pedir.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "pes6_lobby.h"

namespace pes6::online {

enum class Key { None, Up, Down, Left, Right, Ok, Back };

struct Screen {
    std::string title, help;
    std::vector<std::string> items;
    int cursor = 0;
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

    Ui(Requests &r, std::string name, std::string offline = "Buscando el servidor...")
        : m_r(r), m_name(std::move(name)), m_offline(std::move(offline)) {}
    const std::string &name() const { return m_name; }
    void offline(const std::string &text) { m_offline = text; }
    void notice(const std::string &text) { m_notice = text; m_noticeEnd = m_frame + 240; }

    // Un paso por cuadro. Devuelve false cuando se sale del menú NETWORK.
    bool step(const lobby::View &v, Key k) {
        ++m_frame;
        if (!v.error.empty()) {
            notice(why(v.error));
            m_waiting = false;
            m_r.clearError();
        }
        if (m_noticeEnd != 0 && m_frame >= m_noticeEnd) { m_notice.clear(); m_noticeEnd = 0; }
        if (v.match.session != 0) {
            show("PARTIDO", {"Rival: " + v.match.name}, "Preparando el partido...");
            return true;
        }
        if (!v.rival.id.empty()) return challenge(v, k), true;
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
        if (e == "gone") return "Ya no está disponible.";
        if (e == "busy") return "Ese jugador está ocupado.";
        if (e == "full") return "La sala está llena.";
        if (e == "self") return "Ese código es tuyo.";
        if (e == "tries") return "Demasiados intentos. Espera un minuto.";
        if (e == "declined") return "Tu reto fue rechazado.";
        if (e == "expired") return "Se acabó el tiempo.";
        return "No se pudo.";
    }

    void go(Page p) { m_page = p; m_cursor = 0; m_since = m_frame; }

    void move(Key k, size_t n) {
        const int last = static_cast<int>(n) - 1;
        if (k == Key::Down) m_cursor = m_cursor >= last ? 0 : m_cursor + 1;
        if (k == Key::Up) m_cursor = m_cursor <= 0 ? last : m_cursor - 1;
        m_cursor = std::clamp(m_cursor, 0, std::max(last, 0));
    }

    // Más filas de las que caben: una ventana que sigue al cursor.
    void show(const std::string &title, const std::vector<std::string> &items, const std::string &help) {
        const int n = static_cast<int>(items.size()), top = std::clamp(m_cursor - static_cast<int>(kRows) + 1, 0, std::max(n - 1, 0));
        m_screen = {title, m_notice.empty() ? help : m_notice, {items.begin() + top, items.begin() + std::min(n, top + static_cast<int>(kRows))},
                    std::clamp(m_cursor, 0, std::max(n - 1, 0)) - top};
    }

    void every(int frames, void (Requests::*f)()) { if ((m_frame - m_since) % frames == 1) (m_r.*f)(); }

    bool root(const lobby::View &v, Key k) {
        move(k, 4);
        if (k == Key::Back) return false;
        if (k == Key::Ok && m_cursor == 3) { m_edit = m_name; m_edit.resize(kName, ' '); m_at = 0; go(Page::Name); return true; }
        if (k == Key::Ok && v.online) {
            const int c = m_cursor;
            if (c == 1) { m_edit.assign(kCode, ' '); m_at = 0; }
            go(c == 0 ? Page::Create : c == 1 ? Page::Code : Page::Rooms);
            if (c == 0) m_r.askCode();
            return true;
        }
        const char *help[] = {"Crea una partida y comparte el código con un amigo.", "Escribe el código que te pasó tu amigo.",
                              "Entra a una sala y reta a otro jugador.", "Cambia el nombre que ven los demás."};
        show("NETWORK", {"Crear partida", "Entrar con código", "Salas públicas", "Nombre: " + m_name},
             v.online || m_cursor == 3 ? help[m_cursor] : v.off ? "El online de esta versión de prueba terminó." : m_offline);
        return true;
    }

    void create(const lobby::View &v, Key k) {
        if (k == Key::Back || (k == Key::Ok && m_cursor == 1)) { m_r.cancel(); go(Page::Root); return; }
        if (!v.online || (v.code.empty() && !m_notice.empty())) { go(Page::Root); return; }  // se venció
        if (v.code.empty()) every(180, &Requests::askCode);
        move(k, 2);
        show("CREAR PARTIDA", {v.code.empty() ? "Pidiendo código..." : "Código: " + v.code, "Cancelar"},
             "Pásale este código a tu amigo. El partido empieza cuando lo escriba.");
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
        show("ENTRAR CON CÓDIGO", {spelled()}, "Arriba y abajo: letra. Izquierda y derecha: posición. Confirma para entrar.");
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
        show("MI NOMBRE", {spelled()}, "Arriba y abajo: letra. Izquierda y derecha: posición. Confirma para guardar.");
    }

    void rooms(const lobby::View &v, Key k) {
        if (k == Key::Back || !v.online) { go(Page::Root); m_cursor = 2; return; }
        every(120, &Requests::askRooms);
        if (!v.room.empty() && m_waiting) { m_waiting = false; go(Page::Room); return; }
        std::vector<std::string> items;
        for (const lobby::Room &r : v.rooms) items.push_back(r.name + "   " + std::to_string(r.count) + "/" + std::to_string(r.max));
        move(k, items.size());
        if (k == Key::Ok && !v.rooms.empty()) { m_waiting = true; m_r.enter(v.rooms[static_cast<size_t>(m_cursor)].id); }
        show("SALAS PÚBLICAS", items.empty() ? std::vector<std::string>{"Buscando salas..."} : items, "Elige una sala para ver quién está conectado.");
    }

    void room(const lobby::View &v, Key k) {
        if (k == Key::Back) { m_r.leave(); go(Page::Rooms); return; }
        if (v.room.empty()) { go(Page::Rooms); return; }  // se perdió la conexión o la sala
        std::vector<std::string> items;
        std::vector<const lobby::Player *> who;
        for (const lobby::Player &p : v.players) {
            if (p.id == v.self) continue;
            who.push_back(&p);
            items.push_back(p.name + "   " + (p.busy ? std::string("Jugando") : std::to_string(p.ping + v.ping) + " ms"));
        }
        move(k, items.size());
        if (k == Key::Ok && !who.empty()) {
            if (const lobby::Player &p = *who[static_cast<size_t>(m_cursor)]; !p.busy) m_r.invite(p.id);
            else notice(why("busy"));
        }
        show(v.roomName, items.empty() ? std::vector<std::string>{"Nadie más por ahora"} : items,
             items.empty() ? "Espera aquí: los que entren aparecerán en la lista." : "Elige a quién retar.");
    }

    void challenge(const lobby::View &v, Key k) {
        if (!m_inChallenge) { m_inChallenge = true; m_cursor = 0; k = Key::None; }
        if (v.invited) {
            move(k, 2);
            if (k == Key::Ok || k == Key::Back) m_r.answer(v.rival.id, k == Key::Ok && m_cursor == 0);
            show("RETO", {"Aceptar", "Rechazar"}, v.rival.name + " te reta a un partido. Ping: " + std::to_string(v.rival.ping) + " ms.");
        } else {
            if (k == Key::Ok || k == Key::Back) m_r.cancel();
            show("RETO", {"Cancelar"}, "Esperando la respuesta de " + v.rival.name + "...");
        }
    }

    Requests &m_r;
    std::string m_name, m_offline, m_edit, m_notice;
    Page m_page = Page::Root;
    Screen m_screen;
    int m_cursor = 0, m_frame = 0, m_since = 0, m_noticeEnd = 0;
    size_t m_at = 0;
    bool m_waiting = false, m_inChallenge = false;
};

}  // namespace pes6::online
