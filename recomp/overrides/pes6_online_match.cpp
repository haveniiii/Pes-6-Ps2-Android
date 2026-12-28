#include "pes6_online_match.h"
#include "pes6_lang.h"
#include "pes6_camera.h"
#include "pes6_disc_id.h"
#include "pes6_online_final.h"
#include "pes6_online_pause.h"
#include "pes6_pad_card.h"
#include "pes6_replay_limit.h"
#include "pes6_wide.h"
#include "../mods.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#if defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <jni.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

#include "pes6_online.h"
#include "ps2_netplay.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"

extern std::atomic<bool> g_ps2xPaused;  // EeScheduler.cpp

namespace pes6::online {
namespace {

// Sube con cada cambio que mueva el partido: dos versiones distintas se separarían.
constexpr const char *kVersion = "pes6-ps2-10";
std::vector<std::string> g_args;

constexpr uint16_t X = 0x4000u, Down = 0x0040u, Right = 0x0020u;
// De cero a "Select Team" con el mando 1 local y el 2 visitante: idioma de video, avisos de tarjeta (en red no hay), logos, título,
// MATCH, Exhibition, lados. Los vblank son del reloj emulado: valen igual en cualquier equipo.
constexpr ps2x::net::WarmStep kWarm[] = {
    {370, {X, 0}},  {450, {Down, 0}}, {470, {X, 0}},  {550, {X, 0}},  {750, {X, 0}},      {910, {X, 0}},  {1070, {X, 0}},
    {1150, {X, 0}}, {1230, {X, 0}},   {1310, {X, 0}}, {1390, {X, 0}}, {1490, {X, 0}}, {1700, {0, Right}}, {1800, {X, 0}},
};
constexpr uint64_t kReady = 1930u;
bool g_isMatch = false, g_cardsApplied = false;
DiscId g_disc;
std::string g_modId;
std::vector<uint8_t> g_modChanges;
uint32_t modTag() { return static_cast<uint32_t>(std::strtoul(g_modId.c_str(), nullptr, 10)); }  // el crc32 con que empieza la huella
PadCard g_cards[2];  // con lo que entró cada uno
const uint8_t *g_ram = nullptr;  // desde el primer cuadro del partido
MatchPause g_pause;

static_assert(sizeof(PauseNote) <= sizeof(ps2x::net::AsideNote));
PauseNote g_note;       // a solas: los cambios de este lado, tomados en la raíz del menú

MatchPause::Game look() {
    const uint8_t *const flow = g_ram + 0xCBBDE0u;
    uint32_t sub;
    std::memcpy(&sub, g_ram + 0x3AE9D0u, 4);
    MatchPause::Game g;
    g.playing = flow[0] == 4u && (flow[1] == 1u || flow[1] == 14u);  // 14: se prepara la reanudación, como un saque de arco
    g.scene = flow[0] != 4u || flow[1] == 12u;
    g.shootout = flow[0] == 4u && flow[1] == 5u;
    g.dead = g_ram[0x591F24u] != 0u;
    g.paused = g_ram[0x591DB5u] == 1u;
    g.formation = g_ram[0x3EA4ECu] == 4u;
    g.ready[0] = g_ram[0x8EE766u] != 0u;
    g.ready[1] = g_ram[0x8F198Au] != 0u;
    g.sub = sub != 0u;
    return g;
}

// ---- el final del partido (pes6_online_final.h)

EndMenu g_end;
EndMenu::Want g_press = EndMenu::Want::Choosing;  // lo acordado, mientras se aprieta el menú del juego
int g_pressTurn = 0, g_leaving = 0;
bool g_goBack = false;  // salir, pero desde limitReplay: aquí la red está tomada y la pantalla se quedaría esperándola
std::atomic<bool> g_alone{false};  // el rival ya no está
FinalUi g_final;
bool g_chosen = false;  // ya eligieron en este final: no se vuelve a abrir hasta que el juego salga de ahí
bool g_saved = false;  // el resultado de este partido ya está en estadisticas.txt
Touch g_finalTouch;

int teamStat(int team, uint32_t off) { int16_t v; std::memcpy(&v, g_ram + 0xCBD8E0u + static_cast<uint32_t>(team) * 0x2F4u + off, 2); return v; }

// El menú "Result" con "Play again". Apagado sin PES6_FINAL=1 hasta probar en vivo entretiempo, alargue y penales.
bool atFinal() {
    static const bool on = std::getenv("PES6_FINAL") != nullptr;
    uint32_t module;
    std::memcpy(&module, g_ram + 0x8F6004u, 4);
    const uint8_t *const flow = g_ram + 0xCBBDE0u;

    // Alargue y penales, del bloque que el juego reserva al partir: se leen al empezar a jugar, porque al final podría estar libre.
    static Moment rules;
    static int before = 0;
    static bool read = false;
    const int period = g_ram[0x591DCDu];
    if (period < before) read = false;  // otro partido
    before = period;
    if (on && !read && period == Moment::First && flow[0] == 4u && flow[1] == 1u) {
        read = true, g_saved = false;
        rules.rules(g_ram[0x183618Eu], g_ram[0x183618Fu]);
        std::printf("[online] reglas: alargue %u, penales %u\n", g_ram[0x183618Eu], g_ram[0x183618Fu]);
    }
    if (!on || flow[0] != 4u || flow[1] != 12u || flow[2] != 2u || module != 13u) return false;
    Moment m = read ? rules : Moment();
    m.period = period;
    for (int t = 0; t < 2; ++t) m.goals[t] = teamStat(t, 0x8u), m.shootoutGoals[t] = teamStat(t, 0xCu);
    return m.over();
}

FinalScore readScore() {
    // Estadísticas de cada equipo. Goles: pes6-recomp [kilnan]. Lo demás, comparado con la pantalla "Result" del juego.
    const auto at = teamStat;
    FinalScore s;
    s.side = ps2x::net::side();
    for (int t = 0; t < 2; ++t) {
        s.goals[t] = at(t, 0x8u);
        if (g_ram[0x591DCDu] == Moment::Shootout) s.shootout[t] = at(t, 0xCu);
    }
    const auto row = [&](const char *name, auto value) { s.details.push_back({name, std::to_string(value(0)), std::to_string(value(1))}); };
    row(tr("Goles", "Goals"), [&](int t) { return at(t, 0x8u); });
    row(tr("Remates", "Shots"), [&](int t) { return at(t, 0xEu); });
    row(tr("Remates al arco", "Shots on target"), [&](int t) { return at(t, 0x12u); });
    row(tr("Córners", "Corners"), [&](int t) { return at(t, 0x18u) + at(t, 0x1Au); });
    row(tr("Faltas", "Fouls"), [&](int t) { return at(t, 0x14u); });
    row(tr("Fuera de juego", "Offsides"), [&](int t) { return at(t, 0x16u); });
    const int held = at(0, 0x20u), all = held + at(1, 0x20u), home = all > 0 ? 100 * held / all : 50;
    s.details.push_back({tr("Posesión", "Possession"), std::to_string(home) + "%", std::to_string(100 - home) + "%"});
    return s;
}

int today() {
    const std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_r(&now, &t);
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

void openFinal() {
    const char *name = std::getenv("PES6_ONLINE_RIVAL");
    const std::string rival = name && *name ? name : tr("Rival", "Opponent"), path = file("estadisticas.txt");
    const FinalScore score = readScore();
    if (!g_saved) {
        g_saved = true;
        std::ofstream out(path, std::ios::app);
        out << score.played(rival, today()).line() << "\n";
        if (!out) std::printf("[online] no se pudo guardar el resultado\n");
    }
    std::ifstream in(path);
    g_final.open(reinterpret_cast<const char *>(g_cards[score.side].name), rival, score, total(readPlayed(in), rival, today()));
    std::printf("[online] final: %d-%d, tiempo %u, alargue %u, penales %u\n", score.goals[0], score.goals[1], g_ram[0x591DCDu], g_ram[0x183618Eu], g_ram[0x183618Fu]);  // sin nombres
}

Key finalKey() {  // el mando de este teléfono, tal como está: lo que viaja es la elección
    static uint16_t last = 0;
    const ps2x::net::PadInput &raw = ps2x::net::rawPad();
    uint16_t now = static_cast<uint16_t>(~raw.buttons);
    if (raw.ly < 0x40u) now |= 0x0010u;
    if (raw.ly > 0xC0u) now |= 0x0040u;
    const uint16_t hit = static_cast<uint16_t>(now & ~last);
    last = now;
    return hit & 0x0010u ? Key::Up : hit & 0x0040u ? Key::Down : hit & 0x4000u ? Key::Ok : hit & 0x1000u ? Key::Back : Key::None;
}

// Un turno en el menú del final. true: los mandos ya están resueltos. Lo que toca al juego sale solo de `pads`, igual en los dos equipos.
bool finalRule(ps2x::net::PadInput (&pads)[2]) {
    const bool here = atFinal();
    if (g_press != EndMenu::Want::Choosing) {
        const uint16_t button = EndPress::at(g_press, g_pressTurn);
        pads[0] = pads[1] = ps2x::net::PadInput{};
        pads[0].buttons = static_cast<uint16_t>(~button);
        if (++g_pressTurn >= EndPress::kTurns) g_press = EndMenu::Want::Choosing, g_end = EndMenu(), g_chosen = true;
        return true;
    }
    if (!here) {
        if (g_final.isOpen()) {
            g_final.close();
            g_finalTouch.publish("");
            ps2x::net::sendInstead(-1);
        }
        g_end = EndMenu(), g_chosen = false;
        return false;
    }
    if (g_chosen) return false;  // la elección de equipos da los mismos valores que el final: ahí manda el juego
    const int me = ps2x::net::side();
    if (!g_final.isOpen()) openFinal();
    uint16_t pad[2] = {static_cast<uint16_t>(~pads[0].buttons), static_cast<uint16_t>(~pads[1].buttons)};
    const EndMenu::Want agreed = g_end.step(true, pad);
    pads[0] = pads[1] = ps2x::net::PadInput{};
    if (g_end.want(1 - me) == EndMenu::Want::Leave && !g_alone) g_alone = true, ps2x::net::leavePeer();  // no hay a quién esperar
    if (agreed != EndMenu::Want::Choosing) {
        g_press = agreed, g_pressTurn = 0;
        g_final.close();
        g_finalTouch.publish("");
        ps2x::net::sendInstead(-1);
        return true;
    }
    const EndMenu::Want mine = g_final.step(finalKey(), g_finalTouch.pop(), g_end.want(1 - me), g_alone);
    ps2x::net::sendInstead(EndMenu::code(mine));
    g_finalTouch.publish(g_final.describe());
    if (mine == EndMenu::Want::Leave && (g_alone || ++g_leaving > 30)) g_goBack = true;  // medio segundo para que el rival se entere
    return true;
}

void pauseRule(ps2x::net::PadInput (&pads)[2], uint64_t vblank, PS2Runtime &) {
    uint32_t overlay = 0;
    if (g_ram) std::memcpy(&overlay, g_ram + 0x930004u, 4);
    const int me = ps2x::net::side(), t = ps2x::net::asideTurns();
    if (t < 0 && g_ram && finalRule(pads)) return ps2x::net::setNote(0u);
    // Sin game.ovl no hay cancha. La entrada al estadio (escena 9) es otro partido: la revancha no descarga game.ovl.
    if (overlay != 17u || g_ram[0x510FD0u] == 9u) {
        if (t < 0) g_pause.reset();
        ps2x::net::setNote(0u);
        return;
    }
    // MatchActivity.java: bits 0-2 qué (1 pedida, 2 en pausa, 3 no me quedan, 4 listo, falta el rival), bit 3 la pedí yo, bits 4-7 las
    // que le quedan a quien pidió, bits 8+ segundos.
    uint32_t what = 0;
    static bool done = false;
    if (t >= 0) {
        if (!done) {
            uint16_t pad = static_cast<uint16_t>(~pads[me].buttons);
            const uint16_t was = pad;
            done = g_pause.alone(look(), me, t, pad);
            if (pad != was) pads[me] = ps2x::net::PadInput{};
            pads[me].buttons = static_cast<uint16_t>(~pad);
            if (done) {
                std::printf("[online] pausa: listo a los %d turnos, cambios %s\n", t, g_note.valid ? "sí" : "no");
                ps2x::net::AsideNote out{};
                std::memcpy(out.data(), &g_note, sizeof(g_note));
                ps2x::net::asideDone(out);
            }
        }
        what = done ? 4u : 2u;
    } else {
        done = false;
        const int wasAsked = g_pause.asked();
        uint16_t pad[2] = {static_cast<uint16_t>(~pads[0].buttons), static_cast<uint16_t>(~pads[1].buttons)};
        if (g_pause.step(look(), pad)) {
            g_note = {};
            ps2x::net::stepAside();
            std::printf("[online] pausa: abierta, quedan %d y %d, vblank %llu\n", g_pause.left(0), g_pause.left(1), static_cast<unsigned long long>(vblank));
        }
        for (int i = 0; i < 2; ++i) pads[i].buttons = static_cast<uint16_t>(~pad[i]);
        if (g_pause.asked() != wasAsked)
            std::printf("[online] pausa: pedida, mando %d, vblank %llu\n", g_pause.asked() + 1, static_cast<unsigned long long>(vblank));
        what = g_pause.open() ? 2u : g_pause.asked() >= 0 ? 1u : g_pause.denied(me) ? 3u : 0u;
    }
    static uint32_t last = 0;
    if (what != last) last = what, std::fflush(stdout);  // que el registro salga al momento
    const int who = g_pause.asked();
    uint32_t note = what;
    if (who >= 0) note |= (who == me ? 8u : 0u) | static_cast<uint32_t>(g_pause.left(who)) << 4;
    if (what == 2u || what == 4u) note |= static_cast<uint32_t>(MatchPause::seconds(t < 0 ? 0 : t)) << 8;
    ps2x::net::setNote(note);
}

std::string hex(const PadCard &c) {
    const auto *b = reinterpret_cast<const uint8_t *>(&c);
    std::string s;
    for (size_t i = 0; i < PadCard::kSize; ++i) s += "0123456789abcdef"[b[i] >> 4], s += "0123456789abcdef"[b[i] & 15];
    return s;
}

ps2x::net::Card fromHex(const char *text) {
    PadCard c;
    auto *b = reinterpret_cast<uint8_t *>(&c);
    if (text && std::strlen(text) == 2 * PadCard::kSize)
        for (size_t i = 0; i < PadCard::kSize; ++i) b[i] = static_cast<uint8_t>(std::strtoul(std::string(text + 2 * i, 2).c_str(), nullptr, 16));
    ps2x::net::Card out;
    std::memcpy(out.data(), &c, out.size());
    return out;
}

// Los ajustes de este jugador y la huella de su mod, para el primer turno. Otra vez al cargar el mod, que llega después de los hooks.
void shareCard() {
    ps2x::net::Card card = fromHex(std::getenv("PES6_ONLINE_CARD"));
    PadCard::setMod(card.data(), modTag());
    ps2x::net::setCard(card);
}

[[noreturn]] void finish(const char *how) {
    std::ofstream(file("partido.txt")) << how << "\n";
    std::printf("[online] fin del partido: %s\n", how);
    std::fflush(nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));  // el hilo de red repite lo último que al rival le falte
#if defined(__ANDROID__)
    if (auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv())) {
        const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (const jmethodID m = env->GetMethodID(env->GetObjectClass(activity), "endMatch", "()V")) env->CallVoidMethod(activity, m);
        std::this_thread::sleep_for(std::chrono::seconds(2));  // endMatch cierra el proceso
    }
#endif
    std::_Exit(0);
}

bool launch(const std::vector<std::string> &vars) {
#if defined(__ANDROID__)
    auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
    const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) return false;
    const jmethodID m = env->GetMethodID(env->GetObjectClass(activity), "startMatch", "([Ljava/lang/String;)Z");
    if (!m) { env->ExceptionClear(); return false; }
    const jobjectArray list = env->NewObjectArray(static_cast<jsize>(vars.size()), env->FindClass("java/lang/String"), nullptr);
    for (size_t i = 0; i < vars.size(); ++i) {
        const jstring s = env->NewStringUTF(vars[i].c_str());
        env->SetObjectArrayElement(list, static_cast<jsize>(i), s);
        env->DeleteLocalRef(s);
    }
    const bool ok = env->CallBooleanMethod(activity, m, list) == JNI_TRUE;
    if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
    return ok;
#else
    std::vector<char *> argv, envp;
    for (std::string &a : g_args) argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> all(vars);
    for (char **e = environ; *e; ++e) {  // las nuestras mandan
        const std::string line(*e), key = line.substr(0, line.find('=') + 1);
        bool ours = key == "PS2X_LOAD=" || key == "PS2X_SAVE=";
        for (const std::string &v : vars) ours = ours || v.compare(0, key.size(), key) == 0;
        if (!ours) all.push_back(line);
    }
    for (std::string &a : all) envp.push_back(a.data());
    envp.push_back(nullptr);
    pid_t pid = 0;
    if (g_args.empty() || ::posix_spawn(&pid, g_args[0].c_str(), nullptr, nullptr, argv.data(), envp.data()) != 0) return false;
    std::thread([pid] {
        int status = 0;
        ::waitpid(pid, &status, 0);
        g_ps2xPaused = false;
    }).detach();
    return true;
#endif
}

}  // namespace

std::string finalShown() { return g_finalTouch.shown(); }
void finalTap(Tap t) { g_finalTouch.push(std::move(t)); }

void program(int argc, char **argv) { g_args.assign(argv, argv + argc); }

std::string file(const char *name) {
    const char *dir = std::getenv("PES6_ONLINE_DIR");
    return (dir ? std::string(dir) + "/" : std::string()) + name;
}

bool versionReady() {
    g_disc.start(g_args.size() > 2 ? g_args[2] : "", file("disco.txt"));
    return g_disc.done();
}

// El servidor solo junta a quienes mandan lo mismo (salas, códigos y retos). Sin mod queda como en las versiones que no lo conocen.
std::string version() { return g_disc.id().empty() ? "" : std::string(kVersion) + "-" + g_disc.id() + (g_modId.empty() ? "" : "-m" + g_modId); }

void useMod(const std::string &id, std::vector<uint8_t> changes) {
    g_modId = id, g_modChanges = std::move(changes);
    if (g_isMatch) shareCard();
}

bool start(const lobby::Match &m, const lobby::Link &link, const std::string &name, const uint8_t *rdram) {
    PadCard card = PadCard::read(rdram, 0);
    card.setName(name);
    std::remove(file("partido.txt").c_str());
    g_ps2xPaused = true;  // en Android la quita volver al frente; en el Mac, el fin del proceso
    const bool ok = launch({"PS2X_NET=" + std::to_string(m.side) + ":" + std::to_string(link.localPort) + ":" + m.peer, "PS2X_NET_ALT=" + m.local,
                            "PS2X_NET_RELAY=" + link.server, "PS2X_NET_KEEP=" + link.hello, "PS2X_NET_SESSION=" + std::to_string(m.session),
                            "PS2X_NET_DELAY=" + std::to_string(m.delay), "PS2X_CYCLE_TIMED=1", "PS2X_IOP_THREAD=0", "PES6_SKIP=0", "PES6_MOVIES=0",
                            "PES6_ONLINE_MATCH=1", "PES6_ONLINE_RIVAL=" + m.name, "PES6_ONLINE_MOD=" + g_modId,
                            "PES6_ONLINE_CARD=" + hex(card)});
    if (!ok) g_ps2xPaused = false;
    return ok;
}

std::string outcome(const std::string &rival) {
    std::string how;
    std::getline(std::ifstream(file("partido.txt")), how);
    if (how == "fin") return "";
    if (how == "perdido") return tr("Se perdió la conexión con ", "Connection lost with ") + rival + ".";
    if (how == "mod") return tr("Los dos deben tener el mismo mod, o ninguno.", "Both players need the same mod, or none.");
    if (how == "carga") return tr("No se pudo cargar el mod. Cierra la app y vuelve a abrirla.", "The mod could not be loaded. Close the app and open it again.");
    if (how == "separado") return tr("El partido se cortó: los dos equipos dejaron de coincidir.", "The match was cut: the two devices no longer matched.");
    return tr("El partido se cerró antes de terminar.", "The match closed before it ended.");
}

void prepareMatch() {
    if (!std::getenv("PES6_ONLINE_MATCH")) return;
    g_isMatch = true;
    shareCard();
    ps2x::net::warmUp(kWarm, std::size(kWarm), kReady);
    ps2x::net::onPads(pauseRule);
    ps2x::net::onAside([](bool back) { camera::keep(back), wide::keep(back); });
    ps2x::net::onEnd([](ps2x::net::End e) {
        if (e == ps2x::net::End::Lost && g_final.isOpen()) {  // el partido ya terminó: sigue viendo la pantalla
            g_alone = true;
            return;
        }
        finish(e == ps2x::net::End::Apart ? "separado" : "perdido");
    });
}

void leaveMatch(PS2Runtime &runtime) {
    if (g_isMatch && !ps2x::net::warming(runtime.eeScheduler().currentVSyncTick())) finish("fin");
}

// Después del primer turno los dos equipos tienen los ajustes de ambos: se ponen en el mismo punto del reloj emulado.
bool applyCards(uint8_t *rdram) {
    ps2x::net::Card cards[2];
    if (g_cardsApplied || !g_isMatch || !ps2x::net::cards(cards)) return false;
    g_cardsApplied = true;
    // El partido lleva el mod con que se armó la sala. Si aquí no cargó, no se juega sin él, ni aunque al rival le pase lo mismo.
    if (const char *agreed = std::getenv("PES6_ONLINE_MOD"); agreed && g_modId != agreed) finish("carga");
    // Las salas ya separan por mod; esto cubre un .zip que cambió o no cargó al abrir el partido.
    if (PadCard::mod(cards[0].data()) != PadCard::mod(cards[1].data())) finish("mod");
    if (!g_modChanges.empty()) {
        try {
            mods::patchMemory(rdram, g_modChanges, mods::kPlaces);  // antes de la pantalla de equipos y en el mismo punto en los dos lados
            std::printf("[online] mod %s aplicado\n", g_modId.c_str());
        } catch (const std::exception &e) {
            std::printf("[online] mod %s: %s\n", g_modId.c_str(), e.what());
            finish("mod");
        }
    }
    for (int pad = 0; pad < 2; ++pad) {
        PadCard c;
        std::memcpy(&c, cards[pad].data(), PadCard::kSize);
        c = c.checked();
        c.write(rdram, pad);
        g_cards[pad] = c;
        std::printf("[online] mando %d: cursor %u, nombre %u, arquero %u\n", pad + 1, c.speed, c.display, c.keeper);
    }
    return true;
}

// select.ovl 0x930CB0 (página 5, Exhibition) lleva su paso en gp-0x498C: 0 lados, 1 equipos, 4 camisetas, 5 General Settings, y
// de ahí a la página 3 (formación). Aquí, entre cuadros, General Settings pasa a ir antes de los equipos.
bool orderPages(uint8_t *rdram, uint32_t gp, PS2Runtime &runtime) {
    if (!g_isMatch) return false;
    enum : uint32_t { kSides = 0, kTeams = 1, kStrips = 4, kSettings = 5 };
    constexpr int16_t kExhibition = 5, kFormation = 3;
    static uint32_t shown = kSides;  // el paso del cuadro anterior
    uint8_t *const stepAt = rdram + ((gp - 0x498Cu) & 0x01FFFFFFu), *const pageAt = rdram + 0x53C302u;
    uint32_t step;
    int16_t page;
    std::memcpy(&step, stepAt, 4);
    std::memcpy(&page, pageAt, 2);
    if (page == kExhibition) {
        if (shown == kSides && step == kTeams) {
            step = kSettings;
            // Su botón de confirmar ya no lleva a la formación. shortcut: solo el texto en inglés, el único idioma que se usa.
            constexpr char kOld[] = "To formation settings", kNew[] = "To team selection";
            if (std::memcmp(rdram + 0xB21C6Eu, kOld, sizeof(kOld)) == 0) std::memcpy(rdram + 0xB21C6Eu, kNew, sizeof(kNew));
        }
        else if (shown == kTeams && step == kSides) step = kSettings;  // volver desde los equipos
        else if (shown == kSettings && step == kStrips) leaveMatch(runtime);  // volver desde la configuración: no hay partido
        else if (shown == kStrips && step == kSettings) return true;
    } else if (page == kFormation && shown == kSettings) {
        page = kExhibition;
        step = kTeams;
    }
    std::memcpy(stepAt, &step, 4);
    std::memcpy(pageAt, &page, 2);
    shown = page == kExhibition ? step : kSides;
    ps2x::net::onlyHost(shown == kSettings);
    return false;
}

PauseNote *pauseToKeep() {
    if (!g_isMatch || !g_ram || ps2x::net::asideTurns() < 0) return nullptr;
    const MatchPause::Game g = look();
    return g.paused && !g.formation && !g.sub ? &g_note : nullptr;
}

bool pauseBack(PauseNote (&both)[2]) {
    ps2x::net::AsideNote in[2];
    if (!g_isMatch || !ps2x::net::asideBack(in)) return false;
    g_pause.back();
    for (int i = 0; i < 2; ++i) {
        std::memcpy(&both[i], in[i].data(), sizeof(both[i]));
        both[i].valid = both[i].valid == 1u;
        both[i].card = both[i].card.checked();
    }
    std::printf("[online] pausa: de vuelta, cambios del local %d, del visitante %d\n", both[0].valid, both[1].valid);
    return true;
}

void limitReplay(uint8_t *rdram, PS2Runtime &runtime) {
    if (!g_isMatch) return;
    if (g_goBack) finish("fin");
    g_ram = rdram;
    if (g_cardsApplied) lockSides(rdram, g_cards);  // antes, el arranque guionado elige los lados
    static ReplayLimit limit;
    uint32_t module;
    std::memcpy(&module, rdram + 0x8F6004u, 4);
    ps2x::net::anySkips(limit.step(rdram + 0xCBBDE0u, module, runtime.eeScheduler().currentVSyncTick()));
}

void toFormation(uint8_t *rdram, uint32_t gp) {
    const uint32_t step = 0;
    const int16_t page = 3;
    std::memcpy(rdram + ((gp - 0x498Cu) & 0x01FFFFFFu), &step, 4);
    std::memcpy(rdram + 0x53C302u, &page, 2);
}

}  // namespace pes6::online
