// Overrides de WE8 International (SLUS_211.17). Direcciones: docs/build-slus21117.md.
#include "game_overrides.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_stubs.h"
#include "runtime/ee_scheduler.h"
#include "runtime/ps2_savestate.h"
#include "ps2_syscalls.h"
#include "we8_overlays.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <memory>
#include <stdexcept>

#include <unistd.h>

extern const we8::OvlImage *const we8_all_overlay_images[];
extern const size_t we8_all_overlay_images_count;
extern std::atomic<float> g_ps2xWideX, g_ps2xZoom;  // host_sdl3.cpp

extern std::atomic<int64_t> g_we8VblankLateUs;  // EeScheduler.cpp

namespace {

constexpr uint32_t kOvlFinalize = 0x1E8770u;  // ovl_finalize(hdr, bss_off)

// libsif/libcdvd/libpad/libmc del juego (ELF sin símbolos) -> stubs del runtime, que hablan con ps2xIOP.
// El sce-symbol-scanner de upstream enlaza casi todas; estas se verificaron a mano (HANDOFF 7.10).
void sceOpenLogged(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
// Stub hoja: vuelve a $ra como los envoltorios generados. Sin esto, si el planificador corta justo en la
// llamada, ejecuta la función desde arriba (pc = destino), el stub no toca pc y se repite para siempre.
template <void (*F)(uint8_t *, R5900Context *, PS2Runtime *)>
void leaf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    ctx->pc = getRegU32(ctx, 31);
    F(rdram, ctx, runtime);
}

struct Hle { uint32_t addr; PS2Runtime::RecompiledFunction fn; };
const Hle kSifHle[] = {
    // libsif
    {0x108B60u, &leaf<ps2_stubs::sceSifInitRpc>},
    {0x109308u, &leaf<ps2_stubs::sceSifBindRpc>},       // bucle bind con SID 0x80000592 en sceCdInit
    {0x1094E8u, &leaf<ps2_syscalls::sceSifCallRpc>},    // (cd, fno, mode, send, ssize, recv, rsize, endf, endp)
    {0x1096E8u, &leaf<ps2_stubs::sceSifCheckStatRpc>},  // usado por sceCdSync
    // sifdev: reset del IOP, heap y loadfile
    {0x10ECD0u, &leaf<ps2_stubs::sceSifRebootIop>},     // antepone "rom0:UDNL " al img
    {0x10EB00u, &leaf<ps2_stubs::sceSifResetIop>},
    {0x10EC80u, &leaf<ps2_stubs::sceSifSyncIop>},       // espera SMFLAG & 0x40000 (BOOTEND)
    {0x10D850u, &leaf<ps2_stubs::sceSifInitIopHeap>},   // bind 0x80000003
    {0x10D8D8u, &leaf<ps2_stubs::sceSifAllocIopHeap>},  // fno 1
    {0x10D9C8u, &leaf<ps2_stubs::sceSifFreeIopHeap>},   // fno 2
    {0x10DF30u, &leaf<ps2_stubs::sceSifLoadFileReset>},
    {0x10E7A0u, &leaf<ps2_stubs::sceSifLoadModule>},    // (path, argc, args): "cdrom0:\IOP\*.IRX;1"
    {0x10E7C0u, &leaf<ps2_stubs::sceSifLoadModule>},    // misma con *res en a3
    // libcdvd 3000 (cliente N 0x2B25D0, cliente S 0x2B2F80)
    {0x114260u, &leaf<ps2_stubs::sceCdInit>},           // bind 0x80000592
    {0x113F48u, &leaf<ps2_stubs::sceCdSync>},           // CheckStatRpc sobre cliente N
    {0x113FE8u, &leaf<ps2_stubs::sceCdSyncS>},          // ídem cliente S
    {0x113A38u, &leaf<ps2_stubs::sceCdSearchFile>},     // (fp, name, layer): layer ignorado
    {0x113D38u, &leaf<ps2_stubs::sceCdSearchFile>},     // (fp, name) -> 0x113A38(fp, name, 0)
    {0x113EB0u, &leaf<ps2_stubs::sceCdNcmdDiskReady>},  // N fno 0x0E
    {0x114548u, &leaf<ps2_stubs::sceCdDiskReady>},      // bind 0x8000059A
    {0x114980u, &leaf<ps2_stubs::sceCdRead>},           // N fno 0x01
    {0x114B60u, &leaf<ps2_stubs::sceCdSeek>},           // N fno 0x05
    {0x114C30u, &leaf<ps2_stubs::sceCdGetError>},       // S fno 0x04
    {0x114CC8u, &leaf<ps2_stubs::sceCdBreak>},          // S fno 0x16
    {0x114D80u, &leaf<ps2_stubs::sceCdMmode>},          // S fno 0x22
    {0x114E78u, &leaf<ps2_stubs::sceCdReadClock>},      // S fno 0x01
    {0x1152B0u, &leaf<ps2_stubs::sceCdStream>},         // N fno 0x09
    // libpad 3010 (cliente 0x336F80, cmd en el buffer de envío 0x3371C0; números = ps2sdk)
    {0x111890u, &leaf<ps2_stubs::scePadInit>},          // bind 0x80000100/0x80000101
    {0x111B10u, &leaf<ps2_stubs::scePadEnd>},           // cmd 0x0F
    {0x111CB8u, &leaf<ps2_stubs::scePadPortOpen>},      // cmd 0x01
    {0x112108u, &leaf<ps2_stubs::scePadRead>},          // memcpy del área DMA
    {0x112180u, &leaf<ps2_stubs::scePadGetState>},      // el juego compara con 6/7 (STABLE/FINDCTP1)
    {0x1122E8u, &leaf<ps2_stubs::scePadGetReqState>},
    {0x112230u, &leaf<ps2_stubs::scePadSetReqState>},   // escribe +0x71
    {0x112378u, &leaf<ps2_stubs::scePadInfoAct>},       // (port, slot, -1, 0) = nº de actuadores
    {0x1125A8u, &leaf<ps2_stubs::scePadInfoMode>},      // term 1/2/4 = CURID/CUREXID/TABLE
    {0x1126E0u, &leaf<ps2_stubs::scePadSetMainMode>},   // cmd 0x06
    {0x112798u, &leaf<ps2_stubs::scePadSetActDirect>},  // copia 6 bytes
    {0x112860u, &leaf<ps2_stubs::scePadSetActAlign>},   // cmd 0x08
    {0x112938u, &leaf<ps2_stubs::scePadGetButtonMask>},
    {0x1129E8u, &leaf<ps2_stubs::scePadSetButtonInfo>}, // cmd 0x0A
    {0x112A98u, &leaf<ps2_stubs::scePadInfoPressMode>}, // máscara == 0x3FFFF
    {0x112AF8u, &leaf<ps2_stubs::scePadEnterPressMode>},// SetButtonInfo(0xFFF)
    {0x112B50u, &leaf<ps2_stubs::scePadExitPressMode>}, // SetButtonInfo(0)
    {0x112BA8u, &leaf<ps2_stubs::scePadSetVrefParam>},  // cmd 0x0B
    {0x112C78u, &leaf<ps2_stubs::scePadGetPortMax>},    // cmd 0x0C
    {0x112CE0u, &leaf<ps2_stubs::scePadGetSlotMax>},    // cmd 0x0D
    {0x112D48u, &leaf<ps2_stubs::scePadGetModVersion>}, // cmd 0x12
    // sifdev fileio (bind 0x80000001; las de fd pasan por la búsqueda de fd 0x109E80)
    {0x10A428u, &leaf<ps2_stubs::sceFsInit>},
    {0x10A928u, &leaf<sceOpenLogged>},             // (name, flags, ...): reserva fd con 0x109D08
    {0x10ABB8u, &leaf<ps2_stubs::sceClose>},            // fno 1
    {0x10AF70u, &leaf<ps2_stubs::sceRead>},             // fno 2 (fd, buf, size)
    {0x10B1E0u, &leaf<ps2_stubs::sceWrite>},            // fno 3
    {0x10AD30u, &leaf<ps2_stubs::sceLseek>},            // fno 4 (fd, off, whence)
    {0x10B4A0u, &leaf<ps2_stubs::sceIoctl>},            // fno 5
    // libmc 3010 (bind 0x80000400, fno = ps2sdk XMC); asíncronas, resultado vía sceMcSync
    {0x115418u, &leaf<ps2_stubs::sceMcInit>},           // fno 0xFE (+ versión 0x35)
    {0x115640u, &leaf<ps2_stubs::sceMcEnd>},
    {0x115E68u, &leaf<ps2_stubs::sceMcSync>},           // (mode, *cmd, *result), semáforos
    {0x115F88u, &leaf<ps2_stubs::sceMcGetInfo>},        // fno 0x01
    {0x115828u, &leaf<ps2_stubs::sceMcOpen>},           // fno 0x02
    {0x115950u, &leaf<ps2_stubs::sceMcMkdir>},          // Open con modo 0x40
    {0x115988u, &leaf<ps2_stubs::sceMcClose>},          // fno 0x03
    {0x115A48u, &leaf<ps2_stubs::sceMcSeek>},           // fno 0x04
    {0x115BD8u, &leaf<ps2_stubs::sceMcRead>},           // fno 0x05
    {0x115CF0u, &leaf<ps2_stubs::sceMcWrite>},          // fno 0x06
    {0x116688u, &leaf<ps2_stubs::sceMcFlush>},          // fno 0x0A
    {0x1162C8u, &leaf<ps2_stubs::sceMcChdir>},          // fno 0x0C (copia pwd)
    {0x116178u, &leaf<ps2_stubs::sceMcGetDir>},         // fno 0x0D
    {0x116748u, &leaf<ps2_stubs::sceMcSetFileInfo>},    // fno 0x0E
    {0x116918u, &leaf<ps2_stubs::sceMcRename>},         // fno 0x0E con nombre
    {0x116568u, &leaf<ps2_stubs::sceMcDelete>},         // fno 0x0F
    {0x116498u, &leaf<ps2_stubs::sceMcFormat>},         // fno 0x10
    {0x116A70u, &leaf<ps2_stubs::sceMcUnformat>},       // fno 0x11
    {0x116B40u, &leaf<ps2_stubs::sceMcGetEntSpace>},    // fno 0x12
};

// kputs(line) = Deci2Call(0x10, &line): salida TTY del juego (printf hace buffer por líneas en 0x32FE80).
void kputs(uint8_t *rdram, R5900Context *ctx, PS2Runtime *) {
    const uint32_t a = getRegU32(ctx, 4) & 0x01FFFFFFu;
    if (a < 0x02000000u) {
        const char *s = reinterpret_cast<const char *>(rdram + a);
        std::printf("[ee] %.*s", static_cast<int>(strnlen(s, 0x02000000u - a)), s);
        std::fflush(stdout);
    }
    setReturnS32(ctx, 0);
}

// libmtap: sin HLE en el runtime. sceMtapInit exige (versión de mtapman.irx >> 4) == 0x31.
void mtapGetModVersion(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 0x316); }
// sceLseek64(fd, int64 off, whence) (fno 0x1A): sin HLE; ficheros del disco < 2 GB.
void lseek64(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    ps2_syscalls::fioLseek(rdram, ctx, runtime);
}

// sceOpen con traza (una vez por ruta distinta).
void sceOpenLogged(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    static std::string last;
    const char *name = reinterpret_cast<const char *>(rdram + (getRegU32(ctx, 4) & 0x01FFFFFFu));
    const uint32_t flags = getRegU32(ctx, 5);
    ps2_stubs::sceOpen(rdram, ctx, runtime);
    if (last != name) {
        last = name;
        std::printf("[we8] sceOpen(\"%s\", 0x%x) = %d\n", name, flags, static_cast<int>(getRegU32(ctx, 2)));
        std::fflush(stdout);
    }
}


// vsync_count() (0x144D90: lw v0, -0x7530(gp)). The frame loop in 0x138740 polls it until the vblank
// handler bumps it; each poll here costs a host checkpoint per ~32 EE cycles, about a quarter of the
// frame's host time. While the value is unchanged, let EE time jump ahead (the vblank still waits for
// its host deadline, so pacing is unchanged).
uint32_t g_vsyncLast = ~0u;  // savestate: decides the next poll's cycle skip

void vsyncCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    constexpr uint32_t kSpinStepCycles = 16384u;  // ~56 us of EE time: the vblank fires at most that late
    uint32_t value;
    std::memcpy(&value, rdram + ((getRegU32(ctx, 28) - 0x7530u) & 0x1FFFFFFu), sizeof(value));
    const uint32_t ra = getRegU32(ctx, 31);
    if (value == g_vsyncLast && ra >= 0x138740u && ra < 0x138F90u)
        runtime->eeScheduler().accountCycles(kSpinStepCycles);
    g_vsyncLast = value;
    setReturnS32(ctx, static_cast<int32_t>(value));
}

// Salto de dibujo: el reloj del partido avanza un paso por vblank, asi que un cuadro tarde frena el juego. Si el vblank
// llego tarde, el cuadro siguiente se simula sin preparar la imagen (~37 % del EE y casi todo VU1 y GS) y en pantalla
// queda el anterior. 0x172E60 es "mostrar la escena" (0x46AB80, lo preguntan los pases 0x16FAD0 y 0x16FBE0; el juego
// lo apaga en sus cargas) y 0x177020 dibuja un modelo articulado: ninguno escribe estado del partido.
// PS2X_SIM_SKIP: 0 = nunca, 1 = si va tarde (por defecto), 2 = uno de cada dos (prueba). PS2X_SIM_SKIP_US = atraso minimo.
constexpr uint32_t kSwapList = 0x121380u, kModel = 0x177020u;
bool g_newFrame = false, g_skipFrame = false;
PS2Runtime::RecompiledFunction g_origSwapList = nullptr, g_origModel = nullptr;

bool skipFrame(const uint8_t *rdram, PS2Runtime *runtime) {
    static const int mode = [] {
        const char *v = std::getenv("PS2X_SIM_SKIP"), *u = std::getenv("PS2X_UNTHROTTLED");
        return v ? std::atoi(v) : (u && *u && *u != '0' ? 0 : 1);  // sin limite de velocidad no existe "tarde"
    }();
    static const int64_t lateUs = [] { const char *v = std::getenv("PS2X_SIM_SKIP_US"); return v ? std::atoll(v) : 4000ll; }();
    constexpr int kMaxRun = 3;  // seguidos: con carga, 2 daba 52 vps, 3 daba 58 y 4 lo mismo
    static int run = 0;
    if (g_newFrame) {
        g_newFrame = false;
        // 0x32A681: 1..11 en partido (7 = festejo, 11 = repeticion); 0 = fuera: en la previa saltar cambia que jugador hace cada papel.
        const uint8_t st = rdram[0x32A681u];
        const bool playing = rdram[0x32A680u] == 5u && st >= 1u && st <= 11u;
        g_skipFrame = playing && (mode == 2 ? !g_skipFrame
                                            : mode == 1 && run < kMaxRun &&
                                                  g_we8VblankLateUs.load(std::memory_order_relaxed) > lateUs);
        run = g_skipFrame ? run + 1 : 0;
        if (g_skipFrame) {  // GIFtag PACKED A+D: NOP con la marca kWe8SkipFrame de gs_frontend.cpp, en orden con el dibujo
            const uint64_t pkt[4] = {0x1000000000008001ull, 0xEull, 0x3850494B53384557ull, 0x0Full};
            runtime->memory().submitGifPacket(GifPathId::Path3, reinterpret_cast<const uint8_t *>(pkt), sizeof(pkt), false);
        }
    }
    return g_skipFrame;
}

void swapListHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kSwapList && getRegU32(ctx, 31) == 0x138764u) g_newFrame = true;  // entrada del cambio de cuadro 0x138740
    g_origSwapList(rdram, ctx, runtime);
}

void sceneVisible(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    int32_t on;
    std::memcpy(&on, rdram + 0x46AB80u, sizeof(on));
    setReturnS32(ctx, skipFrame(rdram, runtime) ? 0 : on);
}
void modelHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kModel && skipFrame(rdram, runtime)) ctx->pc = getRegU32(ctx, 31);
    else g_origModel(rdram, ctx, runtime);
}

void ret1(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 1); }
void ret0(uint8_t *, R5900Context *ctx, PS2Runtime *) { setReturnS32(ctx, 0); }

// Vídeo de intro (title.ovl 0x84C1E0: prepara el IPU, reproduce cdrom0:\WE8U_OP.PSS y lo cierra) se ve
// con glitches; se salta entero. Se entra por el stub exportado 0x84C1C0 (`j 0x84C1E0`), que pasa por el
// despacho del runtime. shortcut: sin vídeo de intro, quitar cuando el IPU/MPEG quede bien.
constexpr uint32_t kTitleOvl = 7u, kIntroMovieStub = 0x84C1C0u, kIntroMovie = 0x84C1E0u;
void skipIntroMovie(uint8_t *, R5900Context *, PS2Runtime *) {}

// Selector de candidatos de escena C06140 (overlay 24): v1 = contador *(0x629DBC), jalr tabla[v1] (0xC14880),
// contador++ y, al llegar a 5, se retira y lo pone en 0. Con C12BB0 viva a la vez (bug 008) el contador
// compartido llega a 5 antes de la llamada y tabla[5] = 0: salto a 0 y el hilo 1 termina (pantalla congelada).
// shortcut: parche defensivo del bug 008, tabla[contador]==0 en vez de una escena válida; causa raíz sin
// confirmar (¿juego o emulación?), retirar si PCSX2 muestra que el juego no llega a este estado.
// Solo en ese caso hace lo que haría el juego si el candidato devolviera 0 en el último índice: prólogo de
// C06140, contador en 4, v0 = 0 y entrada tras el jalr (0xC06180); el propio código lo sube a 5 y se retira.
constexpr uint32_t kSceneOvl = 24u, kSelector = 0xC06140u, kSelectorAfterCall = 0xC06180u;
constexpr uint32_t kSelectorState = 0x6299D0u + 0x3C4u;  // s1 de C06140 (2AEA20 devuelve 0x6299D0)
constexpr uint32_t kSelectorCounter = kSelectorState + 0x28u, kSelectorTable = 0xC14880u;
PS2Runtime::RecompiledFunction g_origSelector = nullptr;

void guardedSelector(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kSelector) {
        uint32_t idx = 0u, fn = 0u;
        std::memcpy(&idx, rdram + kSelectorCounter, sizeof(idx));
        if (idx < 64u)
            std::memcpy(&fn, rdram + kSelectorTable + idx * 4u, sizeof(fn));
        if (fn == 0u) {
            std::fprintf(stderr, "[we8] bug 008: C06140 con tabla[%u] = 0, se retira en vez de saltar a 0\n", idx);
            SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 4294967248u));  // addiu sp, sp, -0x30
            WRITE64(ADD32(GPR_U32(ctx, 29), 32), GPR_U64(ctx, 31));                 // sd ra, 0x20(sp)
            WRITE128(ADD32(GPR_U32(ctx, 29), 16), GPR_VEC(ctx, 17));                // sq s1, 0x10(sp)
            WRITE128(ADD32(GPR_U32(ctx, 29), 0), GPR_VEC(ctx, 16));                 // sq s0, 0x0(sp)
            SET_GPR_U32(ctx, 17, kSelectorState);
            SET_GPR_U32(ctx, 16, 0u);  // daddu s0, zero, zero (ranura de retardo del jalr)
            SET_GPR_U32(ctx, 2, 0u);   // el candidato "devolvió" 0
            const uint32_t four = 4u;
            std::memcpy(rdram + kSelectorCounter, &four, sizeof(four));
            ctx->pc = kSelectorAfterCall;
        }
    }
    g_origSelector(rdram, ctx, runtime);
}

// Pantalla ancha y camara (docs/pantalla-ancha.md). 0x125C50 arma las matrices de proyeccion: pantalla 0x34C9F0
// y 0x34CA30, sus productos con la camara 0x34CAF0 / 0x34CB30 y el recorte 0x34CB70. Al volver, la x de las cinco
// se comprime alrededor del centro de pantalla (g_ps2xWideX) y x, y se alejan con el zoom (g_ps2xZoom): el recorte
// del EE, el clipper de la VU1 y lo que el EE proyecta en 2D siguen a la imagen. Con los dos en 1 no toca nada.
constexpr uint32_t kProj = 0x125C50u;
PS2Runtime::RecompiledFunction g_origProj = nullptr;

void scaleProj(uint8_t *rdram, uint32_t m, float cx, float cy, float sx, float sy) {
    float a[16];
    std::memcpy(a, rdram + m, sizeof(a));
    for (int r = 0; r < 4; ++r) {  // fila r: aporta a[r][0] a x', a[r][1] a y', a[r][3] a w'
        const float w = a[r * 4 + 3];
        a[r * 4 + 0] = cx * w + (a[r * 4 + 0] - cx * w) * sx;
        a[r * 4 + 1] = cy * w + (a[r * 4 + 1] - cy * w) * sy;
    }
    std::memcpy(rdram + m, a, sizeof(a));
}

void projHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const bool entry = ctx->pc == kProj;
    const uint32_t ra = getRegU32(ctx, 31);
    g_origProj(rdram, ctx, runtime);
    const float z = g_ps2xZoom.load(std::memory_order_relaxed), sx = g_ps2xWideX.load(std::memory_order_relaxed) * z;
    if (!entry || ctx->pc != ra || (sx == 1.0f && z == 1.0f)) return;  // cortada a mitad: queda el cuadro sin ajustar
    float c[4];
    std::memcpy(c, rdram + 0x34CA10u, sizeof(c));  // fila 2 de la pantalla: centro (x, y) * w
    const float cx = c[3] != 0.0f ? c[0] / c[3] : 0.0f, cy = c[3] != 0.0f ? c[1] / c[3] : 0.0f;
    std::memcpy(c, rdram + 0x34CA50u, sizeof(c));
    const float cx2 = c[3] != 0.0f ? c[0] / c[3] : 0.0f, cy2 = c[3] != 0.0f ? c[1] / c[3] : 0.0f;
    scaleProj(rdram, 0x34C9F0u, cx, cy, sx, z);
    scaleProj(rdram, 0x34CAF0u, cx, cy, sx, z);
    scaleProj(rdram, 0x34CA30u, cx2, cy2, sx, z);
    scaleProj(rdram, 0x34CB30u, cx2, cy2, sx, z);
    scaleProj(rdram, 0x34CB70u, 0.0f, 0.0f, sx, z);
}

PS2Runtime::RecompiledFunction g_origFinalize = nullptr;

std::unique_ptr<we8::OverlayManager> g_overlays;

void overlayTrap(uint8_t *, R5900Context *ctx, PS2Runtime *runtime) {
    std::fprintf(stderr, "[we8] llamada a una dirección de un overlay inactivo: pc=0x%08x ra=0x%08x\n",
                 ctx->pc, getRegU32(ctx, 31));
    runtime->requestStop();
}

// Overrides that go on top of an overlay's functions each time it is activated.
void patchActivated(PS2Runtime &runtime, uint32_t id) {
    if (id == kTitleOvl) {
        runtime.registerFunction(kIntroMovieStub, &leaf<skipIntroMovie>);
        runtime.registerFunction(kIntroMovie, &leaf<skipIntroMovie>);
    }
    if (id == kSceneOvl) {
        const PS2Runtime::RecompiledFunction cur = runtime.lookupFunction(kSelector);
        if (cur != guardedSelector) g_origSelector = cur;
        runtime.registerFunction(kSelector, guardedSelector);
    }
}

// Savestate section GAME: vsyncCount's last value and the active overlays, in order.
void saveGameState(ps2x::state::Writer &w) {
    w.u32(g_vsyncLast);
    const std::vector<uint32_t> ids = g_overlays->activeIds();
    w.podVector(ids);
}

void loadGameState(PS2Runtime &runtime, ps2x::state::Reader &r) {
    g_vsyncLast = r.u32();
    std::vector<uint32_t> ids;
    r.podVector(ids);
    if (!g_overlays->restore(ids))
        throw std::runtime_error("savestate: overlay id sin recompilar");
    for (uint32_t id : ids) patchActivated(runtime, id);
}

void ovlFinalizeHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const uint32_t hdr = getRegU32(ctx, 4);
    we8::HeaderInfo h{};
    if (!we8::read_overlay_header(rdram, hdr, &h)) {
        std::fprintf(stderr, "[we8] ovl_finalize: sin cabecera MWo3 en 0x%08x\n", hdr);
        runtime->requestStop();
        return;
    }
    const we8::OvlImage *img = g_overlays->find(h.id);
    if (!img) {
        std::fprintf(stderr, "[we8] ovl_finalize: overlay id %u sin recompilar (hdr 0x%08x)\n", h.id, hdr);
        runtime->requestStop();
        return;
    }
    if ((hdr & 0x01FFFFFFu) != img->lo || h.load != img->lo) {
        std::fprintf(stderr, "[we8] ovl_finalize: id %u cargado en 0x%08x, recompilado para 0x%08x\n", h.id, hdr, img->lo);
        runtime->requestStop();
        return;
    }
    g_overlays->activate(h.id);
    patchActivated(*runtime, h.id);
    std::printf("[we8] activate %u (0x%08x-0x%08x, %zu funciones)\n", h.id, img->lo, img->hi, img->count);
    std::fflush(stdout);
    g_origFinalize(rdram, ctx, runtime);  // BSS a cero + inicializadores, como el original
}

void applyWe8(PS2Runtime &runtime) {
    if (!g_overlays) {
        g_overlays = std::make_unique<we8::OverlayManager>(
            [&runtime](uint32_t a, we8::GuestFn f) { runtime.registerFunction(a, f); }, overlayTrap);
        for (size_t i = 0; i < we8_all_overlay_images_count; ++i) g_overlays->add(we8_all_overlay_images[i]);
    }
    // Nunca capturar el propio hook como "original" (recursión infinita si se aplica dos veces).
    const PS2Runtime::RecompiledFunction cur = runtime.lookupFunction(kOvlFinalize);
    if (cur != ovlFinalizeHook) g_origFinalize = cur;
    runtime.registerFunction(kOvlFinalize, ovlFinalizeHook);
    if (runtime.lookupFunction(kProj) != projHook) g_origProj = runtime.lookupFunction(kProj);
    runtime.registerFunction(kProj, projHook);
    ps2x::state::setGameHooks({saveGameState, loadGameState});
    for (const Hle &h : kSifHle) runtime.registerFunction(h.addr, h.fn);
    runtime.registerFunction(0x144D90u, &leaf<vsyncCount>);
    runtime.registerFunction(0x172E60u, &leaf<sceneVisible>);
    if (runtime.lookupFunction(kModel) != modelHook) g_origModel = runtime.lookupFunction(kModel);
    runtime.registerFunction(kModel, modelHook);
    if (runtime.lookupFunction(kSwapList) != swapListHook) g_origSwapList = runtime.lookupFunction(kSwapList);
    runtime.registerFunction(kSwapList, swapListHook);
    runtime.registerFunction(0x106A90u, &leaf<kputs>);
    runtime.registerFunction(0x14EEB8u, &leaf<mtapGetModVersion>);  // RPC 0x80000900 fno 5
    runtime.registerFunction(0x10B828u, &leaf<lseek64>);
    runtime.registerFunction(0x14EC18u, &leaf<ret1>);  // sceMtapPortOpen(port), fno 1: el juego hace while(!=1)
    runtime.registerFunction(0x14EC88u, &leaf<ret1>);  // sceMtapPortClose(port), fno 2
    runtime.registerFunction(0x14EDD8u, &leaf<ret0>);  // sceMtapGetConnection(port), fno 3: sin multitap
    std::printf("[we8] overrides aplicados (pid %d): %zu overlays, hook ovl_finalize 0x%08x\n",
                static_cast<int>(getpid()), we8_all_overlay_images_count, kOvlFinalize);
    std::fflush(stdout);
}

}  // namespace

PS2_REGISTER_GAME_OVERRIDE("WE8 International", "SLUS_211.17", 0x00100008u, 0u, &applyWe8);
