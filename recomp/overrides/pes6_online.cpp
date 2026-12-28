// El menú principal de select.ovl guarda en gp-0x58E4 la entrada elegida (NETWORK = 9) y arma su submenú en 0x932720; 0x933180 lo
// maneja en cada cuadro. Con NETWORK los dos son nuestros, y las listas se crean con las mismas funciones del juego.
// Esas funciones pueden cederle el turno al planificador a mitad de camino, así que no se pueden llamar y esperar desde C++: cada
// llamada deja a kResume como dirección de retorno y el resto sigue ahí, como corrutina.
#include "pes6_online.h"

#include <array>
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <thread>

#if defined(__ANDROID__)
#include <jni.h>
#endif

#include "pes6_online_match.h"
#include "pes6_lang.h"
#include "pes6_pad_card.h"
#include "pes6_online_touch.h"
#include "pes6_online_ui.h"
#include "ps2_netplay.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

namespace pes6::online {
namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu, kSelectOverlay = 19u, kNetwork = 9u;
constexpr uint32_t kMainMenu = 0x9333B0u, kPage = 0x931A70u, kBuildSub = 0x932720u, kSubMenu = 0x933180u;
constexpr uint32_t kResume = 0x3FFFF0u;           // zona de datos del ejecutable: nunca fue una función
constexpr uint32_t kMainJump = 0x966400u, kOpensSub = 0x933504u;  // tabla de saltos del menú principal y el caso "abre submenú"
constexpr uint32_t kOptions = 6u;  // la entrada OPTIONS del menú principal
constexpr uint32_t kPadRepeat = 0x8DC230u, kPadChoice = 0x8DC270u;
constexpr uint32_t kText = 0x1F08B0u;             // texto por número; los nuestros son kOurs | desplazamiento en el bloque
constexpr uint32_t kOurs = 0x7E000000u;
// Bloque en la memoria del juego: punteros de la lista, título, ayuda y filas.
constexpr uint32_t kTitleAt = 0x40u, kTitleSize = 0x20u, kHelpAt = 0x80u, kRowsAt = 0x180u, kRowSize = 0x60u, kBlock = kRowsAt + kRowSize * Ui::kRows;

uint8_t *g_ram = nullptr;
R5900Context *g_ctx = nullptr;
uint32_t g_ra = 0u, g_block = 0u, g_titleAt = 0u;
int32_t g_result = 0;  // lo que recibe el juego al terminar
GuestFn g_page = nullptr, g_mainMenu = nullptr, g_buildSub = nullptr, g_subMenu = nullptr, g_text = nullptr;
bool g_leaving = false;
int g_toOptions = 0;  // cuadros que quedan para abrir OPTIONS desde el menú principal

uint32_t rd(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + (a & kRamMask), 4); return v; }
void wr(uint32_t a, uint32_t v) { std::memcpy(g_ram + (a & kRamMask), &v, 4); }
uint32_t gp(int32_t off) { return getRegU32(g_ctx, 28) + static_cast<uint32_t>(off); }

struct Steps {
    struct promise_type {
        Steps get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
    std::coroutine_handle<promise_type> h;
};
std::coroutine_handle<Steps::promise_type> g_steps;

struct call {  // co_await call{funcion, {argumentos}} -> v0
    uint32_t fn;
    std::array<uint32_t, 4> a{};
    bool await_ready() const { return false; }
    void await_suspend(std::coroutine_handle<>) const {
        for (int i = 0; i < 4; ++i) SET_GPR_U32(g_ctx, 4 + i, a[static_cast<size_t>(i)]);
        SET_GPR_U32(g_ctx, 31, kResume);
        g_ctx->pc = fn;
    }
    uint32_t await_resume() const { return getRegU32(g_ctx, 2); }
};

void resume(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_ram = rdram;
    g_ctx = ctx;
    g_steps.resume();
    if (!g_steps.done()) return;
    g_steps.destroy();
    g_steps = nullptr;
    SET_GPR_U32(ctx, 31, g_ra);
    if (g_leaving) {  // el juego hace el resto: suena, borra la lista y vuelve al menú principal
        g_leaving = false;
        wr(kPadChoice, 2u);  // salir con un toque, o por "Opciones del juego", no deja un "volver" apretado en el mando
        ctx->pc = kSubMenu;
        g_subMenu(rdram, ctx, runtime);
        return;
    }
    setReturnS32(ctx, g_result);
    ctx->pc = g_ra;
}

void begin(int32_t result, Steps s, uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_ra = getRegU32(ctx, 31);
    g_result = result;
    g_steps = s.h;
    resume(rdram, ctx, runtime);
}

// ---- el cliente

struct Net final : Requests {
    std::unique_ptr<lobby::Client> c;
    void askRooms() override { if (c) c->askRooms(); }
    void enter(const std::string &r) override { if (c) c->enter(r); }
    void leave() override { if (c) c->leave(); }
    void askCode() override { if (c) c->askCode(); }
    void useCode(const std::string &s) override { if (c) c->useCode(s); }
    void invite(const std::string &p) override { if (c) c->invite(p); }
    void answer(const std::string &p, bool yes) override { if (c) c->answer(p, yes); }
    void cancel() override { if (c) c->cancel(); }
    void clearError() override { if (c) c->clearError(); }
    void rename(const std::string &n) override {
        std::ofstream(file("online.txt")) << n << "\n";
        if (c) c->rename(n);
    }
} g_net;
std::unique_ptr<Ui> g_ui;
Screen g_shown;
Touch g_touch;
Stats g_stats;

void loadStats() { std::ifstream in(file("estadisticas.txt")); g_stats = total(readPlayed(in)); }

// Partido en curso o recién terminado: el juego queda en pausa mientras corre el otro proceso, así que el cuadro que sigue al
// de abrirlo ya es la vuelta.
struct { lobby::Link link; uint32_t session = 0u; std::string rival; bool open = false; int back = 0; } g_match;

std::unique_ptr<lobby::Client> client(const std::string &name, uint16_t localPort, std::string token) {
    const char *at = std::getenv("PS2X_LOBBY");  // <servidor>[,<otro si el nombre no resuelve>]:<puerto>
    const std::string server = at ? at : "";
    const size_t colon = server.rfind(':');
    const int port = colon == std::string::npos ? 0 : std::atoi(server.c_str() + colon + 1);
    if (port <= 0 || port > 65535) return nullptr;
    return std::make_unique<lobby::Client>(server.substr(0, colon), static_cast<uint16_t>(port), localPort, name, version(), std::move(token));
}

// Entra al servidor cuando ya se sabe qué disco es: solo juegan entre sí los que tienen el mismo.
bool g_joined = false;
void join() {
    if (g_joined || !versionReady()) return;
    g_joined = true;
    if (version().empty()) return g_ui->offline(tr("No se pudo leer el disco del juego.", "The game disc could not be read."));
    g_net.c = client(g_ui->name(), 0, "");
    g_ui->offline(g_net.c ? tr("Buscando el servidor...", "Looking for the server...") : tr("Aún no hay un servidor configurado.", "No server is set up yet."));
}

void connect() {
    std::string name;
    std::getline(std::ifstream(file("online.txt")), name);
    if (name.empty()) name = tr("JUGADOR ", "PLAYER ") + std::to_string(std::random_device{}() % 900u + 100u);
    g_ui = std::make_unique<Ui>(g_net, name, tr("Revisando el disco del juego...", "Checking the game disc..."));
    g_joined = false;
    loadStats();
    join();
}

void disconnect() {
    if (g_net.c) {
        g_net.c->bye();
        std::thread([c = std::move(g_net.c)] {}).detach();  // cerrar puede esperar al DNS
    }
    g_ui.reset();
    g_touch.publish("");
}

// Lo que ven las páginas. false: todavía volviendo de un partido, la pantalla queda como está.
bool look(lobby::View &v) {
    if (g_match.open) {
        g_match.open = false;
        g_match.back = 1;
        loadStats();
        g_net.c = client(g_ui->name(), g_match.link.localPort, g_match.link.token);
        g_ui->notice(outcome(g_match.rival));
    }
    if (!g_net.c) join();
    if (!g_net.c) return true;
    v = g_net.c->view();
    if (v.match.session != 0u && v.match.session == g_match.session) {  // el que ya se jugó
        g_net.c->over();
        v.match = {};
    }
    if (g_match.back != 0) {
        if (++g_match.back < 300 && (!v.online || (v.room.empty() && g_match.back < 90))) return false;
        g_match.back = 0;
    }
    if (v.match.session == 0u || g_match.session == v.match.session) return true;
    g_match.link = g_net.c->link();
    g_match.session = v.match.session;
    g_match.rival = v.match.name;
    g_net.c.reset();  // el partido usa el mismo puerto
    if (start(v.match, g_match.link, g_ui->name(), g_ram)) g_match.open = true;
    else { g_net.c = client(g_ui->name(), g_match.link.localPort, g_match.link.token); g_ui->notice(tr("No se pudo abrir el partido.", "The match could not be opened.")); }
    return true;
}

// ---- dibujo

void put(uint32_t at, const std::string &s, uint32_t room) {
    size_t n = std::min<size_t>(s.size(), room - 1u);
    while (n > 0 && n < s.size() && (static_cast<uint8_t>(s[n]) & 0xC0u) == 0x80u) --n;  // sin cortar una letra UTF-8
    std::memcpy(g_ram + ((g_block + at) & kRamMask), s.data(), n);
    g_ram[(g_block + at + n) & kRamMask] = 0;
}

Steps sync(Screen want, bool first) {  // por valor: la corrutina dura más que quien la llama
    if (first) g_block = co_await call{0x154070u, {kBlock}};
    if (first || want.items != g_shown.items) {
        const uint32_t old = rd(gp(-0x4970));
        if (old != 0u) co_await call{0x2133E0u, {old}};
        const uint32_t list = co_await call{0x213450u, {}};
        wr(gp(-0x4970), list);
        for (uint32_t i = 0; i < want.items.size(); ++i) {
            put(kRowsAt + i * kRowSize, want.items[i], kRowSize);
            wr(g_block + i * 4u, g_block + kRowsAt + i * kRowSize);
        }
        co_await call{0x213F20u, {list, g_block, 0u, static_cast<uint32_t>(want.items.size())}};
        co_await call{0x212E00u, {list, static_cast<uint32_t>(want.cursor)}};
    } else if (want.cursor != g_shown.cursor) {
        co_await call{0x212E00u, {rd(gp(-0x4970)), static_cast<uint32_t>(want.cursor)}};
    }
    if (first || want.help != g_shown.help) {
        put(kHelpAt, want.help, kRowsAt - kHelpAt);
        co_await call{0x23EA10u, {kOurs | kHelpAt}};
    }
    if (first || want.title != g_shown.title) {
        g_titleAt = g_titleAt == kTitleAt ? kTitleAt + kTitleSize : kTitleAt;  // con el mismo número el juego no lo redibuja
        put(g_titleAt, want.title, kTitleSize);
        co_await call{0x23E780u, {kOurs | g_titleAt}};
    }
    if (first) {  // lo demás que hace 0x932720 al abrir un submenú
        wr(gp(-0x496C), 1u);
        co_await call{0x1B8380u, {1u}};
        co_await call{0x23E0E0u, {2u}};
        std::memset(g_ram + 0x966CF0u, 6, 11);
        g_ram[0x966CF0u + kNetwork] = 8;
        co_await call{0x23F510u, {2u}};
        wr(gp(-0x4930), 1u);
    }
    g_shown = std::move(want);
}

Steps play(uint32_t sound, Screen want) {
    if (sound != 0u) co_await call{0x26E840u, {sound}};
    Steps s = sync(std::move(want), false);
    // shortcut: una corrutina dentro de otra, a mano; con más niveles convendría un awaitable
    for (s.h.resume(); !s.h.done(); s.h.resume()) co_await std::suspend_always{};
    s.h.destroy();
}

Steps leave() {
    co_await call{0x153FA0u, {g_block}};
    g_block = 0u;
    g_leaving = true;
}

Key pressed() {
    const uint32_t choice = rd(kPadChoice), dir = rd(kPadRepeat);
    if (choice == 1u) return Key::Ok;
    if (choice == 2u) return Key::Back;
    return dir == 0x10u ? Key::Up : dir == 0x20u ? Key::Down : dir == 0x40u ? Key::Left : dir == 0x80u ? Key::Right : Key::None;
}

bool ours(uint8_t *rdram, R5900Context *ctx, uint32_t entry) {
    g_ram = rdram;
    g_ctx = ctx;
    return ctx->pc == entry && rd(0x930004u) == kSelectOverlay && rd(gp(-0x58E4)) == kNetwork;
}

void mainMenuHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_ram = rdram;
    g_ctx = ctx;
    leaveMatch(*runtime);
    if (ctx->pc == kMainMenu && rd(0x930004u) == kSelectOverlay) {
        wr(kMainJump + kNetwork * 4u, kOpensSub);
        if (g_toOptions > 0) {  // el cursor en OPTIONS y su X, hasta que el menú la acepta
            --g_toOptions;
            wr(gp(-0x58E4), kOptions);
            wr(kPadChoice, 1u);
        }
    }
    g_mainMenu(rdram, ctx, runtime);
}

// Las camisetas terminan con la pantalla a medio fundir hacia General Settings, y la formación (escena 5) espera un fundido a negro.
// Se hacen los dos que haría General Settings: cerrar aquel (0x1B68B0) y lanzar el negro (0x1B6A30, distinto de 0 al terminar).
Steps fadeToFormation() {
    const uint32_t state = rd(gp(-0x5A64)) & 0xFFu, kind = rd(gp(-0x5A60));
    if (state != 0u && kind != 1u) co_await call{0x1B68B0u, {}};
    else if (co_await call{0x1B6A30u, {0u}} != 0u) toFormation(g_ram, getRegU32(g_ctx, 28));
}

// Lo que hace la pantalla de lados al confirmar: los registros de los mandos pasan al partido (cursores, velocidad, arquero y
// nombres) y a las opciones, de donde los vuelve a leer "Player Settings" en la pausa.
Steps usePadRecords() {
    co_await call{0x24D1B0u, {PadCard::kRecords}};
    co_await call{0x24CF50u, {PadCard::kRecords}};
    co_await call{0x2209A0u, {PadCard::kRecords + 4u}};  // el del mando 1 se relee del nombre de usuario; aquí no hay tarjeta que lo traiga
}

void pageHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_ram = rdram;
    if (ctx->pc == kPage && applyCards(rdram)) return begin(0, usePadRecords(), rdram, ctx, runtime);
    if (ctx->pc == kPage && rd(0x930004u) == kSelectOverlay && orderPages(rdram, getRegU32(ctx, 28), *runtime))
        return begin(0, fadeToFormation(), rdram, ctx, runtime);
    g_page(rdram, ctx, runtime);
}

void buildSubHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_toOptions = 0;
    if (!ours(rdram, ctx, kBuildSub)) return g_buildSub(rdram, ctx, runtime);
    connect();
    g_ui->step({}, Key::None);
    begin(1, sync(g_ui->screen(), true), rdram, ctx, runtime);
}

void subMenuHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    leaveMatch(*runtime);
    if (!ours(rdram, ctx, kSubMenu) || !g_ui || g_block == 0u) return g_subMenu(rdram, ctx, runtime);
    Key k = pressed();
    if (k == Key::None) k = apply(*g_ui, g_touch.pop());
    lobby::View v;
    if (!look(v)) {
        setReturnS32(ctx, 0);
        ctx->pc = getRegU32(ctx, 31);
        return;
    }
    if (!g_ui->step(v, k)) {
        if (g_ui->wantsOptions()) g_toOptions = 120;
        disconnect();
        return begin(0, leave(), rdram, ctx, runtime);
    }
    const Screen &want = g_ui->screen();
    g_touch.publish(Touch::describe(want, g_ui->name(), g_stats));
    const uint32_t sound = k == Key::Ok ? 0x84028400u : k == Key::Back ? 0x84008401u : k != Key::None && want != g_shown ? 0x8400F802u : 0u;
    if (sound == 0u && want == g_shown) {
        setReturnS32(ctx, 0);
        ctx->pc = getRegU32(ctx, 31);
        return;
    }
    begin(0, play(sound, want), rdram, ctx, runtime);
}

void textHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const uint32_t id = getRegU32(ctx, 4);
    if (ctx->pc != kText || (id & 0xFF000000u) != kOurs) return g_text(rdram, ctx, runtime);
    setReturnS32(ctx, static_cast<int32_t>(g_block + (id & 0xFFFFu)));
    ctx->pc = getRegU32(ctx, 31);
}

}  // namespace

namespace {
// 0x361A20 (lado, paquete) lo arma y 0x361B80 lo aplica: son del online de Konami, y siguen en el ejecutable.
// shortcut: el paquete pasa por la pila libre del hilo principal, 8 KB más abajo; ninguna de las dos llega ahí.
uint32_t scratch() { return (getRegU32(g_ctx, 29) - 0x2000u) & kRamMask & ~0xFu; }

Steps keepSide(PauseNote *to) {
    const uint32_t at = scratch(), side = static_cast<uint32_t>(ps2x::net::side());
    co_await call{0x361A20u, {side, at}};
    std::memcpy(to->team, g_ram + at, PauseNote::kTeam);
    to->card = PadCard::read(g_ram, static_cast<int>(side));
    to->buttons = PadButtons::read(g_ram, static_cast<int>(side));
    to->valid = 1;
}

Steps applySides(std::array<PauseNote, 2> both) {
    const uint32_t at = scratch();
    for (uint32_t side = 0; side < 2u; ++side) {
        if (!both[side].valid) continue;
        std::memcpy(g_ram + at, both[side].team, PauseNote::kTeam);
        co_await call{0x361B80u, {side, at}};
        both[side].card.write(g_ram, static_cast<int>(side));
        both[side].buttons.write(g_ram, static_cast<int>(side));
    }
    co_await call{0x24D1B0u, {PadCard::kRecords}};
    co_await call{0x24CF50u, {PadCard::kRecords}};
    co_await call{0x2209A0u, {PadCard::kRecords + 4u}};
    // Lo que hace el menú de pausa al cerrarse: si hay cambios o se eligió otro pateador, rearma la jugada con ellos.
    uint32_t loaded;
    std::memcpy(&loaded, g_ram + 0x8FC480u, 4);
    if (loaded == 0x27BDFFC0u) co_await call{0x8FC480u, {}};
}
}  // namespace

bool pauseFrame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    g_ram = rdram;
    g_ctx = ctx;
    PauseNote both[2];
    if (pauseBack(both)) return begin(0, applySides({both[0], both[1]}), rdram, ctx, runtime), true;
    if (PauseNote *to = pauseToKeep()) return begin(0, keepSide(to), rdram, ctx, runtime), true;
    return false;
}

GuestFn wrap(uint32_t addr, GuestFn fn) {
    if (addr == kPage) { g_page = fn; return pageHook; }
    if (addr == kMainMenu) { g_mainMenu = fn; return mainMenuHook; }
    if (addr == kBuildSub) { g_buildSub = fn; return buildSubHook; }
    if (addr == kSubMenu) { g_subMenu = fn; return subMenuHook; }
    return fn;
}

void install(PS2Runtime &runtime) {
    if (runtime.lookupFunction(kText) != textHook) g_text = runtime.lookupFunction(kText);
    runtime.registerFunction(kText, textHook);
    runtime.registerFunction(kResume, resume);
    prepareMatch();
}

}  // namespace pes6::online

#if defined(__ANDROID__)
// Multijugador.java y FinalPartido.java. Bytes y no String: NewStringUTF exige UTF-8 modificado.
namespace {
jbyteArray bytes(JNIEnv *env, const std::string &s) {
    const jbyteArray out = env->NewByteArray(static_cast<jsize>(s.size()));
    if (out) env->SetByteArrayRegion(out, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte *>(s.data()));
    return out;
}
std::string text(JNIEnv *env, jbyteArray in) {
    std::string s(static_cast<size_t>(env->GetArrayLength(in)), '\0');
    env->GetByteArrayRegion(in, 0, static_cast<jsize>(s.size()), reinterpret_cast<jbyte *>(s.data()));
    return s;
}
bool known(jint what) { return what > pes6::online::Tap::None && what <= pes6::online::Tap::Scroll; }
}  // namespace

extern "C" JNIEXPORT jbyteArray JNICALL Java_org_ps2recomp_pes6_Multijugador_nativeShown(JNIEnv *env, jclass) { return bytes(env, pes6::online::g_touch.shown()); }

extern "C" JNIEXPORT void JNICALL Java_org_ps2recomp_pes6_Multijugador_nativeTap(JNIEnv *env, jclass, jint what, jint row, jbyteArray in) {
    if (known(what)) pes6::online::g_touch.push({static_cast<pes6::online::Tap::What>(what), row, text(env, in)});
}

extern "C" JNIEXPORT jbyteArray JNICALL Java_org_ps2recomp_pes6_FinalPartido_nativeShown(JNIEnv *env, jclass) { return bytes(env, pes6::online::finalShown()); }

extern "C" JNIEXPORT void JNICALL Java_org_ps2recomp_pes6_FinalPartido_nativeTap(JNIEnv *env, jclass, jint what, jint row, jbyteArray in) {
    if (known(what)) pes6::online::finalTap({static_cast<pes6::online::Tap::What>(what), row, text(env, in)});
}

// El ping y después el chat: "1<tab>texto" lo propio, "0<tab>texto" lo del rival. Nada de esto va a un registro.
extern "C" JNIEXPORT jbyteArray JNICALL Java_org_ps2recomp_pes6_FinalPartido_nativeChat(JNIEnv *env, jclass) {
    std::string s = std::to_string(ps2x::net::pingMs());
    for (const ps2x::net::ChatLine &l : ps2x::net::chat()) s += std::string(l.mine ? "\n1\t" : "\n0\t") + l.text;
    return bytes(env, s);
}

extern "C" JNIEXPORT jboolean JNICALL Java_org_ps2recomp_pes6_FinalPartido_nativeSay(JNIEnv *env, jclass, jbyteArray in) { return ps2x::net::say(text(env, in)); }
#endif
