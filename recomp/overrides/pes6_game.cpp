// Capa de PES6 europeo (SLES_542.03) sobre el runtime: enlaces del SDK de Sony, overlays y lo que falta de la consola.
// Adaptado de we8 (recomp/overrides/we8_game.cpp). Las direcciones del SDK salen de comparar el código con el de WE8
// (mismas librerías, 100 % de coincidencia); las que llevan [kilnan] las identificó github.com/kilnan/pes6-recomp (GPL-3.0).
#include "game_overrides.h"
#include "pes6_box_test.h"
#include "pes6_camera.h"
#include "pes6_controls.h"
#include "pes6_double.h"
#include "pes6_kit_icon.h"
#include "pes6_online.h"
#include "pes6_online_match.h"
#include "pes6_overlays.h"
#include "pes6_hdtext.h"
#include "pes6_wide.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_stubs.h"
#include "ps2_syscalls.h"
#include "runtime/ee_scheduler.h"
#include "runtime/ps2_savestate.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <unistd.h>

extern const pes6::OvlImage *const pes6_all_overlay_images[];
extern const size_t pes6_all_overlay_images_count;
extern std::atomic<int64_t> g_we8VblankLateUs;  // EeScheduler.cpp
extern std::atomic<float> g_ps2xMovieRows;      // gs_vk_present.cpp

namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu;
constexpr uint32_t kOvlFinalize = 0x1FCEE0u;  // ovl_finalize(hdr, bss_off): BSS a cero + inicializadores [kilnan]

// Stub hoja: vuelve a $ra como los envoltorios generados. Sin esto, si el planificador corta justo en la
// llamada, ejecuta la función desde arriba (pc = destino), el stub no toca pc y se repite para siempre.
template <void (*Fn)(uint8_t *, R5900Context *, PS2Runtime *)>
void leaf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    ctx->pc = getRegU32(ctx, 31);
    Fn(rdram, ctx, runtime);
}

void ret0(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 0); }
void ret1(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 1); }
void retMinus1(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, -1); }

// kputs(line) = Deci2Call(0x10, &line): salida TTY del juego.
void kputs(uint8_t *rdram, R5900Context *ctx, PS2Runtime *) {
    const uint32_t a = getRegU32(ctx, 4) & kRamMask;
    const char *s = reinterpret_cast<const char *>(rdram + a);
    std::printf("[ee] %.*s", static_cast<int>(strnlen(s, kRamMask + 1u - a)), s);
    std::fflush(stdout);
    setReturnS32(ctx, 0);
}

// libmtap: sin HLE en el runtime. sceMtapInit exige (versión de mtapman.irx >> 4) == 0x31.
void mtapGetModVersion(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 0x316); }

// sceLseek64(fd, int64 off, whence) (fno 0x1A): sin HLE; ficheros del disco < 2 GB.
void lseek64(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { ps2_syscalls::fioLseek(rdram, ctx, runtime); }

// sceOpen con traza (una vez por ruta distinta).
void sceOpenLogged(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    static std::string last;
    const char *name = reinterpret_cast<const char *>(rdram + (getRegU32(ctx, 4) & kRamMask));
    const uint32_t flags = getRegU32(ctx, 5);
    ps2_stubs::sceOpen(rdram, ctx, runtime);
    if (last != name) {
        last = name;
        std::printf("[pes6] sceOpen(\"%s\", 0x%x) = %d\n", name, flags, static_cast<int>(getRegU32(ctx, 2)));
        std::fflush(stdout);
    }
}

// vsync_count() (0x14AAA0: lw v0, -0x5B40(gp)). The frame loop in 0x13E310 polls it until the vblank handler bumps
// it; each poll costs a host checkpoint per ~32 EE cycles. While the value is unchanged, let EE time jump ahead (the
// vblank still waits for its host deadline, so pacing is unchanged).
void sceneTick(uint8_t *rdram);
uint32_t g_vsyncLast = ~0u;  // savestate: decides the next poll's cycle skip

void vsyncCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    constexpr uint32_t kSpinStepCycles = 16384u;  // ~56 us of EE time: the vblank fires at most that late
    uint32_t value;
    std::memcpy(&value, rdram + ((getRegU32(ctx, 28) - 0x5B40u) & kRamMask), sizeof(value));
    const uint32_t ra = getRegU32(ctx, 31);
    if (value == g_vsyncLast && ra >= 0x13E310u && ra < 0x13E690u)
        runtime->eeScheduler().accountCycles(kSpinStepCycles);
    if (value != g_vsyncLast) {
        sceneTick(rdram);
        pes6::online::limitReplay(rdram, *runtime);
    }
    g_vsyncLast = value;
    setReturnS32(ctx, static_cast<int32_t>(value));
}

// Una vez por vuelta del bucle principal. Pila de escenas en 0x510FD0, 3 niveles de {id, cuadros} [kilnan]:
// 1 = diálogo 50/60 Hz, 2 arranque, 3 título, 4 menús, 9 previa, 8 partido.
// El runtime da siempre 59,94 vblank/s, así que el juego tiene que ir en NTSC (30 cuadros/s en partido; en PAL iría
// un 20 % rápido): antes de armar el diálogo se entra a su propio paso "Set NTSC" (bootset.ovl 0x8F85EC) [kilnan].
uint32_t g_skipCount = 0;

void sceneTick(uint8_t *rdram) {
    const auto word = [rdram](uint32_t a) { uint32_t v; std::memcpy(&v, rdram + a, 4); return v; };
    static uint32_t last[3] = {~0u, ~0u, ~0u};
    const uint32_t now[3] = {word(0x510FD0u), word(0x510FD8u), word(0x510FE0u)};
    if (std::memcmp(last, now, sizeof(now)) != 0) {
        std::memcpy(last, now, sizeof(now));
        std::printf("[pes6] escena %u/%u/%u\n", now[0], now[1], now[2]);
        std::fflush(stdout);
    }
    // Pasos de lógica reales: 0x510FD4 cuenta las vueltas de la escena. Un partido a 60 dibujos/s puede ir lento igual.
    static uint32_t ticks = 0, steps = 0;
    static auto since = std::chrono::steady_clock::now();
    if (++ticks == 300u) {
        const auto t = std::chrono::steady_clock::now();
        const uint32_t frames = word(0x510FD4u);
        if (frames >= steps)
            std::printf("[pes6] logica/s=%.1f saltos=%u reloj=%u\n",
                        (frames - steps) / std::chrono::duration<double>(t - since).count(), g_skipCount, word(0x591E0Cu));
        std::fflush(stdout);
        ticks = 0; steps = frames; since = t; g_skipCount = 0;
    }
    pes6::wide::tick(rdram, now[0]);
    // El diálogo sobra: se pone NTSC solo y, cuando vuelve a esperar al jugador (paso 2), se entra a su "Start Game" (14).
    if (now[0] != 1u || word(0x8FA0A8u) != 4u) return;
    const auto dialogStep = [rdram](uint32_t s) { std::memcpy(rdram + 0x8FA9E8u, &s, 4); };
    if (word(0x8FA9E8u) == 2u) return dialogStep(14u);
    static bool ntscDone = false;
    if (ntscDone || word(0x8FA9E8u) != 0u) return;
    ntscDone = true;
    if (word(0x529AA8u) != 1u) return;  // ya no está en PAL
    dialogStep(9u);
    std::printf("[pes6] modo de video: NTSC 60 Hz\n");
}

// Salto de dibujo (idea de we8): el partido avanza un paso por cuadro, así que un cuadro tarde frena el juego. PES6 ya sabe
// simular un cuadro sin dibujarlo, pero solo lo usa en las escenas 9, 12 y 13 (0x121180): con gp-0x5BEC = 1, 0x120E80 corre
// solo las tareas que la lógica necesita, y con el bit 0 de 0x3FAE65, 0x1210E0 espera el vblank (0x13EA20) en vez de enviar
// la imagen (0x13E310). Aquí se decide para la escena 8 cuando el último vblank llegó tarde, desde su fin de cuadro
// (0x121310), que solo hace algo si 0x591BCF está puesto. PES6_SKIP: 0 nunca, 1 si va tarde (por defecto), 2 uno de cada dos.
constexpr uint32_t kFrameEnd = 0x121310u, kNoSend = 0x3FAE65u, kModeChange = 0x591BCFu;
PS2Runtime::RecompiledFunction g_origFrameEnd = nullptr;

void frameEndHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    static const int mode = [] {
        const char *v = std::getenv("PES6_SKIP"), *u = std::getenv("PS2X_UNTHROTTLED");
        return v ? std::atoi(v) : (u && *u && *u != '0' ? 0 : 1);  // sin límite de velocidad no existe "tarde"
    }();
    constexpr int kMaxRun = 3;
    constexpr int64_t kLateUs = 4000;
    static bool skipping = false;
    static int run = 0;
    // Aquí ya salió todo lo del cuadro anterior y el siguiente reutiliza su memoria; con retraso caben dos cuadros en un vblank.
    if (ctx->pc == kFrameEnd) runtime->memory().finishDmaCopies();
    if (ctx->pc == kFrameEnd && pes6::online::pauseFrame(rdram, ctx, runtime)) return;
    if (ctx->pc != kFrameEnd || mode == 0) return g_origFrameEnd(rdram, ctx, runtime);
    uint32_t scene;
    std::memcpy(&scene, rdram + 0x510FD0u, sizeof(scene));
    const bool wasSkip = skipping;
    rdram[kNoSend] = 0;
    skipping = scene == 8u && rdram[kModeChange] == 0 &&
               (mode == 2 ? !wasSkip : run < kMaxRun && g_we8VblankLateUs.load(std::memory_order_relaxed) > kLateUs);
    run = skipping ? run + 1 : 0;
    if (!wasSkip && !skipping) return g_origFrameEnd(rdram, ctx, runtime);
    if (wasSkip) {  // este cuadro no se armó: no hay nada que enviar
        rdram[kNoSend] = 1;
        ++g_skipCount;
    }
    if (skipping) {
        const uint32_t one = 1;
        std::memcpy(rdram + ((getRegU32(ctx, 28) - 0x5BECu) & kRamMask), &one, sizeof(one));
    }
    ctx->pc = getRegU32(ctx, 31);  // si había un cambio de modo pendiente, el original lo atiende en el cuadro siguiente
}

struct Hle { uint32_t addr; PS2Runtime::RecompiledFunction fn; };

const Hle kHle[] = {
    // libsif: cliente RPC, IOP y carga de módulos
    {0x108920u, &leaf<ps2_stubs::sceSifInitRpc>},
    {0x1090C8u, &leaf<ps2_stubs::sceSifBindRpc>},
    {0x1092A8u, &leaf<ps2_syscalls::sceSifCallRpc>},
    {0x1094A8u, &leaf<ps2_stubs::sceSifCheckStatRpc>},
    {0x10EA90u, &leaf<ps2_stubs::sceSifRebootIop>},
    {0x10E8C0u, &leaf<ps2_stubs::sceSifResetIop>},
    {0x10EA40u, &leaf<ps2_stubs::sceSifSyncIop>},
    {0x10D610u, &leaf<ps2_stubs::sceSifInitIopHeap>},
    {0x10D698u, &leaf<ps2_stubs::sceSifAllocIopHeap>},
    {0x10D788u, &leaf<ps2_stubs::sceSifFreeIopHeap>},
    {0x10DCF0u, &leaf<ps2_stubs::sceSifLoadFileReset>},
    {0x10E560u, &leaf<ps2_stubs::sceSifLoadModule>},
    {0x10E580u, &leaf<ps2_stubs::sceSifLoadModule>},
    // libcdvd
    {0x114090u, &leaf<ps2_stubs::sceCdInit>},
    {0x113D78u, &leaf<ps2_stubs::sceCdSync>},
    {0x113E18u, &leaf<ps2_stubs::sceCdSyncS>},
    {0x113868u, &leaf<ps2_stubs::sceCdSearchFile>},  // (fp, name, layer): layer ignorado
    {0x113B68u, &leaf<ps2_stubs::sceCdSearchFile>},  // (fp, name) -> 0x113868(fp, name, 0)
    {0x113CE0u, &leaf<ps2_stubs::sceCdNcmdDiskReady>},
    {0x114378u, &leaf<ps2_stubs::sceCdDiskReady>},
    {0x1147B0u, &leaf<ps2_stubs::sceCdRead>},
    {0x114990u, &leaf<ps2_stubs::sceCdSeek>},
    {0x114A60u, &leaf<ps2_stubs::sceCdGetDiskType>},  // mismo código que GetError, comando S 3 [kilnan]
    {0x114B20u, &leaf<ps2_stubs::sceCdGetError>},     // comando S 4 [kilnan]
    {0x114BB8u, &leaf<ps2_stubs::sceCdBreak>},
    {0x114D28u, &leaf<ps2_stubs::sceCdMmode>},
    {0x114E20u, &leaf<ps2_stubs::sceCdReadClock>},
    {0x115258u, &leaf<ps2_stubs::sceCdStream>},
    // libpad (scePadInit y las tres de tamaño y versión: [kilnan], por comportamiento)
    {0x111650u, &leaf<ps2_stubs::scePadInit>},
    {0x111AA8u, &leaf<ps2_stubs::scePadPortOpen>},
    {0x111C90u, &leaf<ps2_stubs::scePadPortClose>},
    {0x111EF8u, &leaf<ps2_stubs::scePadRead>},
    {0x111F70u, &leaf<ps2_stubs::scePadGetState>},
    {0x112020u, &leaf<ps2_stubs::scePadSetReqState>},
    {0x1120D8u, &leaf<ps2_stubs::scePadGetReqState>},
    {0x112168u, &leaf<ps2_stubs::scePadInfoAct>},
    {0x112280u, &leaf<ps2_stubs::scePadInfoComb>},
    {0x112398u, &leaf<ps2_stubs::scePadInfoMode>},
    {0x1124D0u, &leaf<ps2_stubs::scePadSetMainMode>},
    {0x112588u, &leaf<ps2_stubs::scePadSetActDirect>},
    {0x112650u, &leaf<ps2_stubs::scePadSetActAlign>},
    {0x112728u, &leaf<ps2_stubs::scePadGetButtonMask>},
    {0x1127D8u, &leaf<ps2_stubs::scePadSetButtonInfo>},
    {0x112888u, &leaf<ps2_stubs::scePadInfoPressMode>},
    {0x112908u, &leaf<ps2_stubs::scePadEnterPressMode>},
    {0x112960u, &leaf<ps2_stubs::scePadExitPressMode>},
    {0x1129B8u, &leaf<ps2_stubs::scePadSetVrefParam>},
    {0x112A88u, &leaf<ps2_stubs::scePadGetPortMax>},
    {0x112AF0u, &leaf<ps2_stubs::scePadGetSlotMax>},
    {0x112B58u, &leaf<ps2_stubs::scePadGetModVersion>},
    // sifdev fileio
    {0x10A1E8u, &leaf<ps2_stubs::sceFsInit>},
    {0x10A6E8u, &leaf<sceOpenLogged>},
    {0x10A978u, &leaf<ps2_stubs::sceClose>},
    {0x10AD30u, &leaf<ps2_stubs::sceRead>},
    {0x10AFA0u, &leaf<ps2_stubs::sceWrite>},
    {0x10AAF0u, &leaf<ps2_stubs::sceLseek>},
    {0x10B260u, &leaf<ps2_stubs::sceIoctl>},
    {0x10B5E8u, &leaf<lseek64>},
    // libmc: asíncronas, resultado por sceMcSync
    {0x1153C0u, &leaf<ps2_stubs::sceMcInit>},  // [kilnan]
    {0x115ED8u, &leaf<ps2_stubs::sceMcSync>},
    {0x115FF8u, &leaf<ps2_stubs::sceMcGetInfo>},
    {0x115898u, &leaf<ps2_stubs::sceMcOpen>},
    {0x1159C0u, &leaf<ps2_stubs::sceMcMkdir>},
    {0x1159F8u, &leaf<ps2_stubs::sceMcClose>},
    {0x115AB8u, &leaf<ps2_stubs::sceMcSeek>},
    {0x115C48u, &leaf<ps2_stubs::sceMcRead>},
    {0x115D60u, &leaf<ps2_stubs::sceMcWrite>},
    {0x1166F8u, &leaf<ps2_stubs::sceMcFlush>},
    {0x1163C8u, &leaf<ps2_stubs::sceMcChdir>},  // [kilnan]; 0x116338 es la que guarda el directorio
    {0x1161E8u, &leaf<ps2_stubs::sceMcGetDir>},
    {0x1167B8u, &leaf<ps2_stubs::sceMcSetFileInfo>},
    {0x116988u, &leaf<ps2_stubs::sceMcRename>},
    {0x1165D8u, &leaf<ps2_stubs::sceMcDelete>},
    {0x116508u, &leaf<ps2_stubs::sceMcFormat>},
    {0x116AE0u, &leaf<ps2_stubs::sceMcUnformat>},
    {0x116BB0u, &leaf<ps2_stubs::sceMcGetEntSpace>},
    // libmtap: sin multitap
    {0x155078u, &leaf<mtapGetModVersion>},
    {0x154DD8u, &leaf<ret1>},  // sceMtapPortOpen(port): el juego repite hasta que devuelve 1
    {0x154E48u, &leaf<ret1>},  // sceMtapPortClose(port)
    {0x154F98u, &leaf<ret0>},  // sceMtapGetConnection(port)
    // Consola que no existe acá
    {0x10F5C8u, &leaf<ret0>},       // libkernl busca patrones en el kernel de la BIOS y no termina nunca [kilnan]
    // Enlace USB con una PSP: abrirlo, cargar su módulo y descargarlo reintentaban para siempre. Queda "sin PSP conectada".
    {0x2FAA70u, &leaf<ret0>},
    {0x2FAA80u, &leaf<ret0>},
    {0x2FAA90u, &leaf<ret0>},
    {0x10E1C8u, &leaf<retMinus1>},  // sceSifSearchModuleByName("dev9"): sin adaptador de red [kilnan]
    {0x106850u, &leaf<kputs>},
    {0x14AAA0u, &leaf<vsyncCount>},
};

// Vídeo (0x135C40): el hilo principal (prioridad 21) alimenta al decodificador (41) sin ceder nunca. En la consola se
// bloquea leyendo el disco [kilnan]; acá la lectura es inmediata y el decodificador no corría. Durante el bucle el
// principal baja a 41, y sus RotateThreadReadyQueue(41) reparten el tiempo de verdad.
constexpr uint32_t kMovieLoop = 0x135840u, kMovieCleanup = 0x135370u;  // [kilnan] el bucle
constexpr int kMoviePriority = 41;
PS2Runtime::RecompiledFunction g_origMovieLoop = nullptr, g_origMovieCleanup = nullptr;
int g_moviePriority = -1;  // la que tenía el principal; -1 = sin vídeo

void movieLoopHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kMovieLoop && g_moviePriority < 0) {
        runtime->eeScheduler().changePriority(0, kMoviePriority, true, g_moviePriority);
        runtime->eeScheduler().setRotateSkipLimit(8000u);  // ~27 us: saltar al próximo evento dejaría sin tiempo a la decodificación
        g_ps2xMovieRows.store(320.0f / 448.0f, std::memory_order_relaxed);  // 640x320 centrado en 640x448
    }
    g_origMovieLoop(rdram, ctx, runtime);
}

void movieCleanupHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kMovieCleanup && g_moviePriority >= 0) {
        int old = 0;
        runtime->eeScheduler().changePriority(0, g_moviePriority, true, old);
        runtime->eeScheduler().setRotateSkipLimit(UINT32_MAX);
        g_ps2xMovieRows.store(0.0f, std::memory_order_relaxed);
        g_moviePriority = -1;
    }
    g_origMovieCleanup(rdram, ctx, runtime);
}

PS2Runtime::RecompiledFunction g_origFinalize = nullptr;
std::unique_ptr<pes6::OverlayManager> g_overlays;

void overlayTrap(uint8_t *, R5900Context *ctx, PS2Runtime *runtime) {
    std::fprintf(stderr, "[pes6] llamada a una dirección de un overlay inactivo: pc=0x%08x ra=0x%08x\n",
                 ctx->pc, getRegU32(ctx, 31));
    runtime->requestStop();
}

// Savestate section GAME: vsyncCount's last value and the active overlays, in order.
void saveGameState(ps2x::state::Writer &w) {
    w.u32(g_vsyncLast);
    const std::vector<uint32_t> ids = g_overlays->activeIds();
    w.podVector(ids);
}

void loadGameState(PS2Runtime &, ps2x::state::Reader &r) {
    g_vsyncLast = r.u32();
    std::vector<uint32_t> ids;
    r.podVector(ids);
    if (!g_overlays->restore(ids))
        throw std::runtime_error("savestate: overlay id sin recompilar");
}

void ovlFinalizeHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const uint32_t hdr = getRegU32(ctx, 4);
    pes6::HeaderInfo h{};
    if (!pes6::read_overlay_header(rdram, hdr, &h)) {
        std::fprintf(stderr, "[pes6] ovl_finalize: sin cabecera MWo3 en 0x%08x\n", hdr);
        runtime->requestStop();
        return;
    }
    const pes6::OvlImage *img = g_overlays->find(h.id);
    if (!img || (hdr & kRamMask) != img->lo || h.load != img->lo) {
        std::fprintf(stderr, "[pes6] ovl_finalize: overlay id %u en 0x%08x (cabecera 0x%08x) no está en el build\n",
                     h.id, hdr, h.load);
        runtime->requestStop();
        return;
    }
    g_overlays->activate(h.id);
    std::printf("[pes6] activate %u (0x%08x-0x%08x, %zu funciones%s)\n", h.id, img->lo, img->hi, img->count,
                img->count ? "" : ": solo datos o modo de red");
    std::fflush(stdout);
    g_origFinalize(rdram, ctx, runtime);
}

void applyPes6(PS2Runtime &runtime) {
    if (!g_overlays) {
        g_overlays = std::make_unique<pes6::OverlayManager>(
            [&runtime](uint32_t a, pes6::GuestFn f) {
                runtime.registerFunction(a, f == overlayTrap ? f : pes6::online::wrap(a, pes6::controls::wrap(a, f)));
            }, overlayTrap);
        for (size_t i = 0; i < pes6_all_overlay_images_count; ++i) g_overlays->add(pes6_all_overlay_images[i]);
    }
    // Nunca capturar el propio hook como "original" (recursión infinita si se aplica dos veces).
    if (runtime.lookupFunction(kOvlFinalize) != ovlFinalizeHook) g_origFinalize = runtime.lookupFunction(kOvlFinalize);
    runtime.registerFunction(kOvlFinalize, ovlFinalizeHook);
    ps2x::state::setGameHooks({saveGameState, loadGameState});
    for (const Hle &h : kHle) runtime.registerFunction(h.addr, h.fn);
    runtime.registerFunction(0x134120u, &pes6::boxTest);
    const auto directDouble = [&](int op, uint32_t addr, pes6::DoubleFn fast) {
        if (runtime.lookupFunction(addr) != fast) pes6::g_doubleOrig[op] = runtime.lookupFunction(addr);
        runtime.registerFunction(addr, fast);
    };
    directDouble(0, 0x11F930u, &pes6::doubleOp<0>);
    directDouble(1, 0x11F988u, &pes6::doubleOp<1>);
    directDouble(2, 0x11F9F0u, &pes6::doubleOp<2>);
    directDouble(3, 0x11FC78u, &pes6::doubleOp<3>);
    const char *movies = std::getenv("PES6_MOVIES");  // 0: sin vídeo de introducción (pruebas de menús)
    if (movies && movies[0] == '0') {
        runtime.registerFunction(kMovieLoop, &leaf<ret0>);
    } else {
        if (runtime.lookupFunction(kMovieLoop) != movieLoopHook) g_origMovieLoop = runtime.lookupFunction(kMovieLoop);
        if (runtime.lookupFunction(kMovieCleanup) != movieCleanupHook) g_origMovieCleanup = runtime.lookupFunction(kMovieCleanup);
        runtime.registerFunction(kMovieLoop, movieLoopHook);
        runtime.registerFunction(kMovieCleanup, movieCleanupHook);
    }
    if (runtime.lookupFunction(kFrameEnd) != frameEndHook) g_origFrameEnd = runtime.lookupFunction(kFrameEnd);
    runtime.registerFunction(kFrameEnd, frameEndHook);
    // El hilo gráfico copia las listas de dibujo. El juego las conserva todo el cuadro (modelos y listas dobles, 96 % de los
    // bytes) salvo las variables de más abajo, que reescribe entre un envío y otro: docs/perf/2026-12-23-hilo-principal.md.
    if (const char *v = std::getenv("PES6_DMA_DEFER"); !v || v[0] != '0')
        runtime.memory().deferDmaCopies(0x100000u, 0x5F0000u);
    pes6::wide::install(runtime);
    pes6::hdtext::install(runtime);
    pes6::kiticon::install(runtime);
    pes6::camera::install(runtime);
    pes6::online::install(runtime);
    std::printf("[pes6] capa del juego aplicada (pid %d): %zu overlays, %zu enlaces\n", static_cast<int>(getpid()),
                pes6_all_overlay_images_count, sizeof(kHle) / sizeof(kHle[0]));
    std::fflush(stdout);
}

}  // namespace

PS2_REGISTER_GAME_OVERRIDE("PES6", "SLES_542.03", 0x00100008u, 0u, &applyPes6);
