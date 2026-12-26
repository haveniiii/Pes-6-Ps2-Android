// Engancha los textos en HD al juego. Solo lee la memoria del juego: en red debe quedar igual en todos los equipos.
#include "pes6_hdtext.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <cstdlib>
#include <cstring>

extern bool (*g_ps2xHdPage)(const uint8_t *, int, int, const uint32_t *, uint32_t *);  // gs_vk_texcache.cpp

// La fuente va dentro del ejecutable; para cambiarla, -DPES6_HD_FONT=<otro HD_*.bin> al configurar.
#ifdef __APPLE__
#define SYM(n) "_" n
__asm__(".section __TEXT,__const\n"
#else
#define SYM(n) n
__asm__(".section .rodata\n"
#endif
        ".globl " SYM("g_pes6HdFont") "\n.globl " SYM("g_pes6HdFontEnd") "\n.balign 16\n"
        SYM("g_pes6HdFont") ":\n.incbin \"" PES6_HD_FONT "\"\n" SYM("g_pes6HdFontEnd") ":\n.byte 0\n"
#ifdef __APPLE__
        ".text\n");
#else
        ".previous\n");
#endif
extern "C" const uint8_t g_pes6HdFont[], g_pes6HdFontEnd[];

namespace pes6::hdtext {
namespace {

constexpr uint32_t kRamMask = 0x01FFFFFFu;
constexpr uint32_t kStorePage = 0x151080u;   // (textura, píxeles): devuelve la página a la textura
constexpr uint32_t kFromGlyph = 0x1E17B0u;   // $ra cuando la llama 0x1E14C0, que pinta una letra
constexpr uint32_t kMenuFont = 0x52AE18u;    // ranuras de fuentes: {datos, descriptor, ...} de 16 bytes [kilnan]
constexpr uint32_t kMenuDescriptor = 23u;    // wkm, la de los menús [kilnan]
PS2Runtime::RecompiledFunction g_origStore = nullptr;

uint32_t rd(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & kRamMask & ~3u), 4); return v; }

// La letra es de wkm si su registro cae dentro de los datos de esa fuente: antes de la paleta, que cierra el archivo.
bool fromMenuFont(const uint8_t *ram, uint32_t glyph) {
    for (uint32_t slot = 0; slot < 32u; ++slot) {
        const uint32_t at = kMenuFont + slot * 16u, data = rd(ram, at);
        if (data && rd(ram, at + 4u) == kMenuDescriptor && glyph >= data && glyph < data + rd(ram, data + 8u)) return true;
    }
    return false;
}

void storeHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    if (ctx->pc == kStorePage && getRegU32(ctx, 31) == kFromGlyph) {
        // Registros y pila de 0x1E14C0: $s5 celda, $s7 caché de la fuente, x (en bytes), y, modo de contorno.
        const uint32_t cell = getRegU32(ctx, 21) & kRamMask, cache = getRegU32(ctx, 23) & kRamMask, sp = getRegU32(ctx, 29) & kRamMask;
        const uint32_t pixels = getRegU32(ctx, 5) & kRamMask, w = rdram[cache + 0x2Cu];
        if (rd(rdram, cache + 0x28u) != 2u && w == 128u && pixels + 128u * 64u <= kRamMask) {  // 2 = 256 colores: iconos
            const bool outline = rdram[sp + 0xB7u] != 0u;
            note(getRegU32(ctx, 4), rdram + pixels, 128, 128,
                 {int(rd(rdram, sp + 0xBCu) * 2u), int(rd(rdram, sp + 0xB8u)), rdram[cell + 0x3Au] * 2, rdram[cell + 0x3Bu],
                  rd(rdram, cell + 0x30u), fromMenuFont(rdram, rd(rdram, cell + 8u)), outline});
        }
    }
    g_origStore(rdram, ctx, runtime);
}

}  // namespace

void install(PS2Runtime &runtime) {
    static const bool off = [] { const char *e = std::getenv("PES6_HDTEXT"); return e && e[0] == '0'; }();
    if (off || runtime.lookupFunction(kStorePage) == storeHook) return;
    if (!loadFont(g_pes6HdFont, size_t(g_pes6HdFontEnd - g_pes6HdFont))) return;
    g_origStore = runtime.lookupFunction(kStorePage);
    runtime.registerFunction(kStorePage, storeHook);
    g_ps2xHdPage = render;
}

}  // namespace pes6::hdtext
