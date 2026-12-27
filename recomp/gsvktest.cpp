// gsvktest: synthetic GS scenes drawn with the CPU backend (reference) and with the Vulkan renderer, compared on the
// VRAM they leave behind (docs/superpowers/plans/2026-12-06-renderizador-vulkan-fases-0-2.md, Tasks 4 and 5).
//   gsvktest [case]     runs every case (or one); prints "<case> OK|FAIL ..." and exits 0 only if all pass
#include "runtime/gs/gs_cpu_backend.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/gs/gs_vk_backend.h"
#include "runtime/ps2_memory.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kFbp = 0, kFbw = 10, kZbp = 0x100;  // 640-wide framebuffer at 0, Z buffer at page 0x100
constexpr uint32_t kW = 640, kH = 448;
constexpr uint64_t kTestAlways = (uint64_t(1) << 16) | (uint64_t(1) << 17);  // ZTE=1, ZTST=ALWAYS (ZTST=NEVER draws nothing)

struct Scene {
    GS gs;
    GSRegisters regs{};
    std::unique_ptr<uint8_t, decltype(&std::free)> vram{static_cast<uint8_t *>(std::aligned_alloc(16384u, PS2_GS_VRAM_SIZE)), std::free};
    GSRasterBackend *backend = nullptr;
    GSVulkanBackend *vk = nullptr;

    explicit Scene(bool useVulkan) {
        std::memset(vram.get(), 0, PS2_GS_VRAM_SIZE);
        gs.init(vram.get(), PS2_GS_VRAM_SIZE, &regs);
        if (useVulkan) {
            auto b = GSVulkanBackend::Create(1);
            if (!b) {
                std::fprintf(stderr, "gsvktest: Vulkan unavailable\n");
                std::exit(1);
            }
            vk = b.get();
            backend = b.get();
            gs.setRasterBackend(std::move(b));
        } else {
            setenv("PS2X_GS_GPU", "0", 1);
            auto b = std::make_unique<GSCpuBackend>();
            backend = b.get();
            gs.setRasterBackend(std::move(b));
        }
        // Context 1: 640x448 CT32 frame, scissor = whole frame, no offset, Z32 buffer, depth test off.
        gs.writeRegister(GS_REG_FRAME_1, uint64_t(kFbp) | (uint64_t(kFbw) << 16) | (uint64_t(GS_PSM_CT32) << 24));
        gs.writeRegister(GS_REG_SCISSOR_1, uint64_t(0) | (uint64_t(kW - 1) << 16) | (uint64_t(0) << 32) | (uint64_t(kH - 1) << 48));
        gs.writeRegister(GS_REG_XYOFFSET_1, 0);
        gs.writeRegister(GS_REG_ZBUF_1, uint64_t(kZbp) | (uint64_t(GS_PSM_Z32 & 0xF) << 24) | (uint64_t(1) << 32));
        gs.writeRegister(GS_REG_TEST_1, kTestAlways);
    }
    // PRIM: type (0 point .. 6 sprite), IIP=0, no texture, context 1.
    void prim(uint32_t type) { gs.writeRegister(GS_REG_PRIM, type); }
    void color(uint8_t r, uint8_t g, uint8_t b) {
        gs.writeRegister(GS_REG_RGBAQ, uint64_t(r) | (uint64_t(g) << 8) | (uint64_t(b) << 16) | (uint64_t(0x80) << 24) |
                                           (uint64_t(0x3F800000) << 32));
    }
    // XYZ2 in pixels (12.4 fixed point) and a 32-bit Z.
    void vertex(float x, float y, uint32_t z = 0) {
        const uint64_t fx = uint64_t(x * 16.0f) & 0xFFFF, fy = uint64_t(y * 16.0f) & 0xFFFF;
        gs.writeRegister(GS_REG_XYZ2, fx | (fy << 16) | (uint64_t(z) << 32));
    }
    void finish() {
        gs.syncVramForDebug(); // also empties the frontend's pending run (PS2X_COALESCE_MERGE)
    }
    uint32_t pixel(uint32_t x, uint32_t y) const { return backend->ReadVram(GS_PSM_CT32, kFbp * 32u, kFbw, x, y) & 0xFFFFFFu; }
    uint32_t depth(uint32_t x, uint32_t y) const { return backend->ReadVram(GS_PSM_Z32, kZbp * 32u, kFbw, x, y); }
};

// Draws the same scene on both backends; returns false (with a reason) if the Vulkan one did not draw on the GPU.
bool runBoth(const std::function<void(Scene &)> &draw, Scene &ref, Scene &vk, std::string &why) {
    draw(ref);
    ref.finish();
    draw(vk);
    vk.finish();
    if (vk.vk->DebugGpuDrawCount() == 0) {
        why = "Vulkan renderer drew nothing on the GPU";
        return false;
    }
    return true;
}

size_t diffPixels(const Scene &a, const Scene &b, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
    size_t n = 0;
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x)
            n += a.pixel(x, y) != b.pixel(x, y);
    return n;
}

bool tri_flat(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        s.prim(3);  // triangle
        s.color(255, 0, 0);
        s.vertex(0, 0);
        s.vertex(100, 0);
        s.vertex(0, 100);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    size_t covered = 0;
    for (uint32_t y = 0; y < 110; ++y)
        for (uint32_t x = 0; x < 110; ++x)
            covered += ref.pixel(x, y) != 0;
    const size_t diff = diffPixels(ref, vk, 0, 0, 110, 110);
    why = std::to_string(diff) + " of " + std::to_string(covered) + " pixels differ";
    return covered > 4000 && diff * 100 <= covered;  // <= 1 % (edge pixels)
}

bool sprite(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        s.prim(6);
        s.color(0, 255, 0);
        s.vertex(10, 10);
        s.vertex(42, 42);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    const size_t diff = diffPixels(ref, vk, 0, 0, 64, 64);
    why = std::to_string(diff) + " pixels differ";
    return diff == 0 && vk.pixel(20, 20) == 0x00FF00u;
}

bool scissor_clip(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        s.gs.writeRegister(GS_REG_SCISSOR_1, uint64_t(50) | (uint64_t(149) << 16) | (uint64_t(50) << 32) | (uint64_t(149) << 48));
        s.gs.writeRegister(GS_REG_XYOFFSET_1, uint64_t(100 * 16) | (uint64_t(100 * 16) << 32));  // XY - 100 → negative coords
        s.prim(3);
        s.color(0, 0, 255);
        s.vertex(60, 60);  // = (-40,-40) after the offset
        s.vertex(400, 100);
        s.vertex(100, 400);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    size_t outside = 0;
    for (uint32_t y = 0; y < 300; ++y)
        for (uint32_t x = 0; x < 300; ++x)
            if ((x < 50 || x > 149 || y < 50 || y > 149) && vk.pixel(x, y) != 0)
                ++outside;
    const size_t diff = diffPixels(ref, vk, 0, 0, 300, 300);
    why = std::to_string(outside) + " pixels outside the scissor, " + std::to_string(diff) + " differ";
    return outside == 0 && diff <= 100;
}

bool zmask(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        s.gs.writeRegister(GS_REG_TEST_1, uint64_t(1) << 16 | uint64_t(1) << 17);  // ZTE=1, ZTST=ALWAYS
        s.gs.writeRegister(GS_REG_ZBUF_1, uint64_t(kZbp) | (uint64_t(GS_PSM_Z32 & 0xF) << 24));  // ZMSK=0
        s.prim(6);
        s.color(255, 255, 0);
        s.vertex(0, 0, 0x1000);
        s.vertex(32, 32, 0x1000);
        s.gs.writeRegister(GS_REG_ZBUF_1, uint64_t(kZbp) | (uint64_t(GS_PSM_Z32 & 0xF) << 24) | (uint64_t(1) << 32));  // ZMSK=1
        s.prim(6);
        s.color(255, 0, 255);
        s.vertex(0, 0, 0x2000);
        s.vertex(32, 32, 0x2000);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    why = "z=" + std::to_string(vk.depth(10, 10)) + " ref=" + std::to_string(ref.depth(10, 10));
    return vk.depth(10, 10) == 0x1000 && ref.depth(10, 10) == 0x1000 && vk.pixel(10, 10) == ref.pixel(10, 10);
}

bool read_after_draw(std::string &why) {
    Scene vk(true);
    vk.prim(6);
    vk.color(12, 34, 56);
    vk.vertex(100, 100);
    vk.vertex(120, 120);
    vk.backend->Flush();  // no Sync: ReadVram itself must bring the GPU target back
    const uint32_t c = vk.pixel(110, 110);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "read %06x, gpu draws %llu", c, (unsigned long long)vk.vk->DebugGpuDrawCount());
    why = buf;
    return c == 0x38220Cu && vk.vk->DebugGpuDrawCount() > 0;
}

bool upload_over_rt(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        s.prim(6);
        s.color(255, 0, 0);
        s.vertex(0, 0);
        s.vertex(64, 64);
        s.backend->Flush();
        // 16x16 CT32 blue block at (8,8) of the frame, host -> local.
        std::vector<uint32_t> blue(16 * 16, 0x80FF0000u);
        const uint64_t bitbltbuf = (uint64_t(kFbp * 32) << 32) | (uint64_t(kFbw) << 48) | (uint64_t(GS_PSM_CT32) << 56);
        const uint64_t trxpos = (uint64_t(8) << 32) | (uint64_t(8) << 48);
        const uint64_t trxreg = uint64_t(16) | (uint64_t(16) << 32);
        s.gs.uploadImageNative(bitbltbuf, trxpos, trxreg, 0, reinterpret_cast<const uint8_t *>(blue.data()),
                               uint32_t(blue.size() * 4));
        s.prim(6);
        s.color(0, 255, 0);
        s.vertex(64, 0);
        s.vertex(96, 32);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "upload %06x (ref %06x), red %06x, green %06x", vk.pixel(10, 10), ref.pixel(10, 10),
                  vk.pixel(40, 40), vk.pixel(70, 10));
    why = buf;
    return vk.pixel(10, 10) == 0xFF0000u && vk.pixel(40, 40) == 0x0000FFu && vk.pixel(70, 10) == 0x00FF00u &&
           diffPixels(ref, vk, 0, 0, 128, 64) == 0;
}

// Uploads w x h pixels (32-bit words, or bytes for T8) host -> local at block `dbp` with width `dbw`.
void upload(Scene &s, uint32_t dbp, uint32_t dbw, uint32_t psm, uint32_t w, uint32_t h, const void *data, uint32_t bytes) {
    const uint64_t bitbltbuf = (uint64_t(dbp) << 32) | (uint64_t(dbw) << 48) | (uint64_t(psm) << 56);
    const uint64_t trxreg = uint64_t(w) | (uint64_t(h) << 32);
    s.gs.uploadImageNative(bitbltbuf, 0, trxreg, 0, static_cast<const uint8_t *>(data), bytes);
}

uint64_t tex0(uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th, uint32_t tcc, uint32_t tfx, uint32_t cbp = 0,
              uint32_t cpsm = 0, uint32_t cld = 0) {
    return uint64_t(tbp) | (uint64_t(tbw) << 14) | (uint64_t(psm) << 20) | (uint64_t(tw) << 26) | (uint64_t(th) << 30) |
           (uint64_t(tcc) << 34) | (uint64_t(tfx) << 35) | (uint64_t(cbp) << 37) | (uint64_t(cpsm) << 51) | (uint64_t(cld) << 61);
}

// Textured sprite (FST) of 32x32 at (8,8) with UV 0..32, then compare a 48x48 area.
bool texturedSprite(std::string &why, const std::function<void(Scene &)> &setup, uint32_t prim) {
    Scene ref(false), vk(true);
    auto draw = [&](Scene &s) {
        setup(s);
        s.prim(prim);
        s.color(128, 128, 128);
        s.gs.writeRegister(GS_REG_UV, 0);
        s.vertex(8, 8);
        s.gs.writeRegister(GS_REG_UV, uint64_t(32 * 16) | (uint64_t(32 * 16) << 16));
        s.vertex(40, 40);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    size_t far = 0;
    for (uint32_t y = 0; y < 48; ++y)
        for (uint32_t x = 0; x < 48; ++x) {
            const uint32_t a = ref.pixel(x, y), b = vk.pixel(x, y);
            for (int c = 0; c < 24; c += 8)
                far += std::abs(int((a >> c) & 0xFF) - int((b >> c) & 0xFF)) > 2;
        }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%zu channels off by >2; center %06x ref %06x", far, vk.pixel(20, 20), ref.pixel(20, 20));
    why = buf;
    return far == 0 && ref.pixel(20, 20) != 0;
}

constexpr uint32_t kTexBlock = 0x2000;  // block address of the test textures (page 256)
constexpr uint32_t kClutBlock = 0x2800;

bool tex_ct32(std::string &why) {
    return texturedSprite(why, [](Scene &s) {
        std::vector<uint32_t> tex(32 * 32);
        for (uint32_t y = 0; y < 32; ++y)
            for (uint32_t x = 0; x < 32; ++x)
                tex[y * 32 + x] = (x * 8) | ((y * 8) << 8) | (((x ^ y) * 8 & 0xFF) << 16) | (0x80u << 24);
        upload(s, kTexBlock, 1, GS_PSM_CT32, 32, 32, tex.data(), uint32_t(tex.size() * 4));
        s.gs.writeRegister(GS_REG_TEX0_1, tex0(kTexBlock, 1, GS_PSM_CT32, 5, 5, 1, 1));  // DECAL
    }, 6u | (1u << 4) | (1u << 8));
}

bool tex_t8_modulate(std::string &why) {
    return texturedSprite(why, [](Scene &s) {
        std::vector<uint8_t> idx(32 * 32);
        for (uint32_t y = 0; y < 32; ++y)
            for (uint32_t x = 0; x < 32; ++x)
                idx[y * 32 + x] = uint8_t(x * 8 + y);
        upload(s, kTexBlock, 1, GS_PSM_T8, 32, 32, idx.data(), uint32_t(idx.size()));
        std::vector<uint32_t> clut(256);
        for (uint32_t i = 0; i < 256; ++i)
            clut[i] = i | ((255 - i) << 8) | (((i * 7) & 0xFF) << 16) | (0x80u << 24);
        upload(s, kClutBlock, 1, GS_PSM_CT32, 16, 16, clut.data(), uint32_t(clut.size() * 4));
        s.gs.writeRegister(GS_REG_TEX0_1, tex0(kTexBlock, 1, GS_PSM_T8, 5, 5, 1, 0, kClutBlock, GS_PSM_CT32, 1));  // MODULATE
    }, 6u | (1u << 4) | (1u << 8));
}

bool blended(std::string &why, bool fba) {
    Scene ref(false), vk(true);
    auto draw = [fba](Scene &s) {
        s.prim(6);
        s.color(255, 0, 0);
        s.vertex(0, 0);
        s.vertex(32, 32);
        s.gs.writeRegister(GS_REG_COLCLAMP, 1);    // without it the blend goes to the CPU
        s.gs.writeRegister(GS_REG_ALPHA_1, 0x44);  // (Cs - Cd) * As + Cd
        s.gs.writeRegister(GS_REG_FBA_1, fba);      // the written alpha gets its MSB: 0x40 -> 0xC0
        s.prim(6u | (1u << 6));                     // ABE
        s.gs.writeRegister(GS_REG_RGBAQ, uint64_t(0) | (uint64_t(255) << 8) | (uint64_t(0x40) << 24) | (uint64_t(0x3F800000) << 32));
        s.vertex(8, 8);
        s.vertex(24, 24);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    if (vk.vk->DebugGpuDrawCount() < 2)
        return why = "the blended sprite did not reach the GPU", false;
    const auto rgba = [](const Scene &s) { return s.backend->ReadVram(GS_PSM_CT32, kFbp * 32u, kFbw, 16, 16); };
    const uint32_t a = rgba(ref), b = rgba(vk);
    int off = 0;
    // The alpha too: As, not the blend factor. With FBA only its MSB is promised (PS2X_GS_NODUAL=1).
    if (fba && ((a ^ b) >> 31) != 0u)
        off = 255;
    for (int c = 0; c < (fba ? 24 : 32); c += 8)
        off = std::max(off, std::abs(int((a >> c) & 0xFF) - int((b >> c) & 0xFF)));
    char buf[64];
    std::snprintf(buf, sizeof(buf), "vk %08x ref %08x (max diff %d)", b, a, off);
    why = buf;
    return off <= 2 && (a & 0xFFFFFFu) != 0x0000FFu;
}

bool blend_alpha(std::string &why) { return blended(why, false); }
bool blend_fba(std::string &why) { return blended(why, true); }

}  // namespace

// A draw renders into a texture page, and the next primitive samples it before the first draw was recorded.
bool render_to_texture(std::string &why) {
    return texturedSprite(why, [](Scene &s) {
        constexpr uint32_t kRtPage = 0x180;
        s.gs.writeRegister(GS_REG_FRAME_1, uint64_t(kRtPage) | (uint64_t(1) << 16) | (uint64_t(GS_PSM_CT32) << 24));
        s.gs.writeRegister(GS_REG_SCISSOR_1, uint64_t(0) | (uint64_t(63) << 16) | (uint64_t(0) << 32) | (uint64_t(31) << 48));
        s.prim(6);
        s.color(200, 40, 10);
        s.vertex(0, 0);
        s.vertex(32, 32);
        s.gs.writeRegister(GS_REG_FRAME_1, uint64_t(kFbp) | (uint64_t(kFbw) << 16) | (uint64_t(GS_PSM_CT32) << 24));
        s.gs.writeRegister(GS_REG_SCISSOR_1, uint64_t(0) | (uint64_t(kW - 1) << 16) | (uint64_t(0) << 32) | (uint64_t(kH - 1) << 48));
        s.gs.writeRegister(GS_REG_TEX0_1, tex0(kRtPage * 32u, 1, GS_PSM_CT32, 5, 5, 1, 1));  // DECAL
    }, 6u | (1u << 4) | (1u << 8));
}

// A 1x1 texture of width 0 on the frame being drawn (PES 6's Catalonia Stadium, TEX0 = 0): it reads the frame's first texel.
bool one_texel_of_frame(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        for (uint32_t i = 0; i < 2; ++i) {  // the second time the texel has changed
            s.gs.writeRegister(GS_REG_TEX0_1, 0);
            s.prim(6);
            s.color(i ? 10 : 200, 40, i ? 220 : 10);
            s.vertex(0, 0);
            s.vertex(32, 32);
            s.gs.writeRegister(GS_REG_TEX0_1, tex0(kFbp * 32u, 0, GS_PSM_CT32, 0, 0, 1, 1));  // DECAL
            s.gs.writeRegister(GS_REG_TEXFLUSH, 0);
            s.prim(3u | (1u << 4));
            const float y = 40.0f + i * 40.0f;
            s.vertex(0, y);
            s.vertex(32, y);
            s.vertex(0, y + 32);
        }
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    const size_t diff = diffPixels(ref, vk, 0, 0, 40, 120);
    why = std::to_string(diff) + " differ; " + std::to_string(vk.pixel(4, 44)) + " " + std::to_string(vk.pixel(4, 84));
    return diff == 0 && ref.pixel(4, 44) == 0x0A28C8u && ref.pixel(4, 84) == 0xDC280Au;
}

// A draw without Z between two with Z shares their render pass: it must ignore the depth and leave it as it was.
bool z_off_between(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        const uint64_t zbuf = uint64_t(kZbp) | (uint64_t(GS_PSM_Z32 & 0xF) << 24);
        const auto quad = [&](uint32_t r, uint32_t g, uint32_t b, uint32_t x, uint32_t z, uint64_t ztst, bool mask) {
            s.gs.writeRegister(GS_REG_TEST_1, uint64_t(1) << 16 | ztst << 17);
            s.gs.writeRegister(GS_REG_ZBUF_1, zbuf | uint64_t(mask) << 32);
            s.prim(6);
            s.color(r, g, b);
            s.vertex(x, 0, z);
            s.vertex(x + 32, 32, z);
        };
        quad(255, 0, 0, 0, 0x2000, 1, false);  // ALWAYS, writes
        quad(0, 255, 0, 16, 0x1000, 1, true);  // no Z
        quad(0, 0, 255, 8, 0x1800, 2, false);  // GEQUAL: behind the first, in front of nothing
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    const size_t diff = diffPixels(ref, vk, 0, 0, 64, 40);
    why = std::to_string(diff) + " differ; z " + std::to_string(vk.depth(20, 10)) + " ref " + std::to_string(ref.depth(20, 10));
    return diff == 0 && vk.depth(20, 10) == ref.depth(20, 10) && vk.depth(36, 10) == ref.depth(36, 10);
}

// DATE: left half has alpha MSB set, right half clear; a DATM=0 draw over both must only paint the right half.
bool date_mask(std::string &why) {
    Scene ref(false), vk(true);
    auto draw = [](Scene &s) {
        auto rgba = [&](uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
            s.gs.writeRegister(GS_REG_RGBAQ, uint64_t(r) | (uint64_t(g) << 8) | (uint64_t(b) << 16) | (uint64_t(a) << 24) |
                                                 (uint64_t(0x3F800000) << 32));
        };
        s.prim(6);
        rgba(200, 0, 0, 0x80);
        s.vertex(0, 0);
        s.vertex(32, 32);
        rgba(0, 0, 200, 0x00);
        s.vertex(32, 0);
        s.vertex(64, 32);
        s.gs.writeRegister(GS_REG_TEST_1, kTestAlways | (1u << 14));  // DATE, DATM=0
        rgba(0, 200, 0, 0x00);
        s.vertex(0, 0);
        s.vertex(64, 32);
    };
    if (!runBoth(draw, ref, vk, why))
        return false;
    size_t diff = 0;
    for (uint32_t y = 0; y < 32; ++y)
        for (uint32_t x = 0; x < 64; ++x)
            diff += ref.pixel(x, y) != vk.pixel(x, y);
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%zu differ; left %06x (ref %06x), right %06x (ref %06x)", diff, vk.pixel(10, 10), ref.pixel(10, 10),
                  vk.pixel(50, 10), ref.pixel(50, 10));
    why = buf;
    return diff == 0 && ref.pixel(50, 10) != ref.pixel(10, 10);
}

int main(int argc, char **argv) {
    setenv("PS2X_COALESCE_MERGE", "0", 0);  // los casos leen el backend directo: sin primitivas esperando en el frontend
    const std::vector<std::pair<const char *, bool (*)(std::string &)>> cases = {
        {"tri_flat", tri_flat},         {"sprite", sprite},
        {"scissor_clip", scissor_clip}, {"zmask", zmask},
        {"read_after_draw", read_after_draw}, {"upload_over_rt", upload_over_rt},
        {"tex_ct32", tex_ct32},         {"tex_t8_modulate", tex_t8_modulate},
        {"blend_alpha", blend_alpha},   {"blend_fba", blend_fba},   {"render_to_texture", render_to_texture},
        {"date_mask", date_mask},     {"z_off_between", z_off_between},
        {"one_texel_of_frame", one_texel_of_frame}};
    int failed = 0;
    for (const auto &[name, fn] : cases) {
        if (argc > 1 && std::strcmp(argv[1], name) != 0)
            continue;
        std::string why;
        const bool ok = fn(why);
        std::printf("%-14s %s  %s\n", name, ok ? "OK" : "FAIL", why.c_str());
        failed += !ok;
    }
    return failed ? 1 : 0;
}
