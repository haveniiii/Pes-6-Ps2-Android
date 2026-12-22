// gsprobe: replays a gsbench recording (vram.bin + gif.bin) through the CPU rasterizer and lists every primitive
// that covers one pixel of one frame buffer, with its TEX0/CLUT and vertices, so a wrong-looking pixel can be traced
// to the draw and texture that produced it. With --dump <n> <out.ppm> it also writes the texture of the n-th listed
// draw (CLUT applied) as it was in VRAM right before that draw.
//   gsprobe <dir> <fbp hex> <x> <y> [--dump <n> <out.ppm>]
// The recording comes from the game disc and stays out of the repository.
#include "runtime/gs/gs_cpu_backend.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/ps2_memory.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

bool covers(const GSPrimitiveBatch &b, float px, float py) {
    const auto &v = b.vertices;
    if (b.vertexCount == 2) // sprite
        return px >= std::min(v[0].x, v[1].x) && px < std::max(v[0].x, v[1].x) && py >= std::min(v[0].y, v[1].y) &&
               py < std::max(v[0].y, v[1].y);
    if (b.vertexCount != 3)
        return false;
    auto edge = [](const GSVertex &a, const GSVertex &c, float x, float y) {
        return (c.x - a.x) * (y - a.y) - (c.y - a.y) * (x - a.x);
    };
    if (std::fabs(edge(v[0], v[1], v[2].x, v[2].y)) < 1e-3f)
        return false; // degenerate (strip restarts)
    const float e0 = edge(v[0], v[1], px, py), e1 = edge(v[1], v[2], px, py), e2 = edge(v[2], v[0], px, py);
    return (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
}

bool paletted(uint32_t psm) { return psm == GS_PSM_T8 || psm == GS_PSM_T4 || psm == 0x1B || psm == 0x24 || psm == 0x2C; }

// Wraps the CPU backend and watches Submit.
class ProbeBackend final : public GSRasterBackend {
public:
    ProbeBackend(uint32_t fbp, float x, float y, int dumpIndex, std::string dumpPath)
        : m_fbp(fbp), m_x(x + 0.5f), m_y(y + 0.5f), m_dumpIndex(dumpIndex), m_dumpPath(std::move(dumpPath)) {
        m_cpu.SetAsync(false);
    }
    void Initialize(uint8_t *vram, uint32_t size) override { m_cpu.Initialize(vram, size); }
    void Reset() override { m_cpu.Reset(); }
    void Submit(const GSPrimitiveBatch &b) override {
        ++m_index;
        const GSContext &c = b.state.context;
        if (const char *tb = getenv("GSPROBE_TBP"); tb && b.state.prim.tme && c.tex0.tbp0 == std::strtoul(tb, nullptr, 16) &&
            m_index >= std::strtoull(getenv("GSPROBE_FROM"), nullptr, 10) && m_index <= std::strtoull(getenv("GSPROBE_TO"), nullptr, 10)) {
            float x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, s0 = 1e9, s1 = -1e9, t0 = 1e9, t1 = -1e9;
            for (int i = 0; i < b.vertexCount; ++i) {
                const GSVertex &v = b.vertices[i];
                const float px = v.x - c.xyoffset.ofx / 16.0f, py = v.y - c.xyoffset.ofy / 16.0f;
                const float ss = b.state.prim.fst ? v.u / 16.0f / (1u << c.tex0.tw) : v.s / v.q,
                            tt = b.state.prim.fst ? v.v / 16.0f / (1u << c.tex0.th) : v.t / v.q;
                x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
                s0 = std::min(s0, ss); s1 = std::max(s1, ss); t0 = std::min(t0, tt); t1 = std::max(t1, tt);
            }
            std::printf("tri %llu xy %.0f-%.0f,%.0f-%.0f st %.3f-%.3f,%.3f-%.3f\n", (unsigned long long)m_index, x0, x1, y0, y1,
                        s0, s1, t0, t1);
        }
        if (getenv("GSPROBE_STATS") && m_index % 50000 == 1)
            std::printf("stat draw %llu fbp %#x fbw %u psm %#x v0 %.1f,%.1f ofx %u ofy %u\n", (unsigned long long)m_index,
                        c.frame.fbp, c.frame.fbw, c.frame.psm, b.vertices[0].x, b.vertices[0].y, c.xyoffset.ofx,
                        c.xyoffset.ofy);
        if ((c.frame.fbp == m_fbp || c.frame.fbp == m_fbp * 32u) && covers(b, m_x + c.xyoffset.ofx / 16.0f, m_y + c.xyoffset.ofy / 16.0f)) {
            const GSTex0Reg &t = c.tex0;
            std::printf("#%d draw %llu fbp %#x prim %d n%d tme %d fst %d abe %d", m_hits, (unsigned long long)m_index, c.frame.fbp,
                        (int)b.state.prim.type, b.vertexCount, b.state.prim.tme, b.state.prim.fst, b.state.prim.abe);
            if (b.state.prim.tme)
                std::printf(" tbp %#x tbw %u psm %#x %ux%u tcc %u tfx %u cbp %#x cpsm %#x csa %u", t.tbp0, t.tbw, t.psm,
                            1u << t.tw, 1u << t.th, t.tcc, t.tfx, t.cbp, t.cpsm, t.csa);
            std::printf(" zbp %#x test %#llx alpha %#llx\n", c.zbuf.zbp, (unsigned long long)c.test,
                        (unsigned long long)c.alpha);
            for (int i = 0; i < b.vertexCount; ++i) {
                const GSVertex &v = b.vertices[i];
                std::printf("    v%d xy %.1f,%.1f rgba %u,%u,%u,%u st %.6g,%.6g q %.6g s/q %.4f t/q %.4f uv %u,%u\n", i, v.x, v.y, v.r, v.g,
                            v.b, v.a, v.s, v.t, v.q, v.s / v.q, v.t / v.q, v.u >> 4, v.v >> 4);
            }
            if (m_hits == m_dumpIndex && b.state.prim.tme)
                dumpTexture(t);
            ++m_hits;
        }
        m_cpu.Submit(b);
    }
    void LoadClut(const GSTex0Reg &t, const GSTexClutReg &c) override { m_cpu.LoadClut(t, c); }
    void BeginTransfer(const GSTransferCommand &c) override { m_cpu.BeginTransfer(c); }
    void UploadImage(const uint8_t *d, uint32_t n) override { m_cpu.UploadImage(d, n); }
    void Flush() override { m_cpu.Flush(); }
    void TextureFlush() override { m_cpu.TextureFlush(); }
    void Sync(GSSyncReason r) override { m_cpu.Sync(r); }
    PresentationFrame Present(const GSPresentationRequest &r) override { return m_cpu.Present(r); }
    bool ClearFramebuffer(const GSContext &c, uint32_t rgba) override { return m_cpu.ClearFramebuffer(c, rgba); }
    uint32_t ConsumeLocalToHostBytes(uint8_t *d, uint32_t n) override { return m_cpu.ConsumeLocalToHostBytes(d, n); }
    uint32_t ReadVram(uint32_t psm, uint32_t base, uint32_t bw, uint32_t x, uint32_t y) const override {
        return m_cpu.ReadVram(psm, base, bw, x, y);
    }
    void WriteVram(uint32_t psm, uint32_t base, uint32_t bw, uint32_t x, uint32_t y, uint32_t v) override {
        m_cpu.WriteVram(psm, base, bw, x, y, v);
    }
    void SnapshotVram(std::vector<uint8_t> &out) const override { m_cpu.SnapshotVram(out); }
    GSTransferSnapshot GetTransferSnapshot() const override { return m_cpu.GetTransferSnapshot(); }

    int hits() const { return m_hits; }

private:
    // CSM1 CLUT entry i of a PSMT8 palette: entries 8-15 and 16-23 of each group of 32 are swapped in VRAM.
    uint32_t clutEntry(const GSTex0Reg &t, uint32_t i) const {
        const uint32_t bw = t.cpsm == GS_PSM_CT32 || t.cpsm == GS_PSM_CT24 ? 1u : 1u;
        uint32_t idx = i;
        if (t.psm == GS_PSM_T8)
            idx = (i & ~0x18u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);
        else
            idx = i + t.csa * 16u;
        const uint32_t x = idx % (t.cpsm == GS_PSM_CT32 || t.cpsm == GS_PSM_CT24 ? 8u : 16u),
                       y = idx / (t.cpsm == GS_PSM_CT32 || t.cpsm == GS_PSM_CT24 ? 8u : 16u);
        uint32_t c = m_cpu.ReadVram(t.cpsm, t.cbp, bw, x, y);
        if (t.cpsm != GS_PSM_CT32 && t.cpsm != GS_PSM_CT24)
            c = ((c & 0x1F) << 3) | (((c >> 5) & 0x1F) << 11) | (((c >> 10) & 0x1F) << 19);
        return c;
    }
    void dumpTexture(const GSTex0Reg &t) {
        m_cpu.Flush();
        m_cpu.Sync(GSSyncReason::DebugReadback);
        const uint32_t w = 1u << t.tw, h = 1u << t.th, bw = t.tbw ? t.tbw : 1u;
        std::ofstream out(m_dumpPath, std::ios::binary);
        out << "P6\n" << w << " " << h << "\n255\n";
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) {
                uint32_t c = m_cpu.ReadVram(t.psm, t.tbp0, bw, x, y);
                if (paletted(t.psm))
                    c = clutEntry(t, c);
                else if (t.psm == GS_PSM_CT16 || t.psm == GS_PSM_CT16S)
                    c = ((c & 0x1F) << 3) | (((c >> 5) & 0x1F) << 11) | (((c >> 10) & 0x1F) << 19);
                const uint8_t rgb[3] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16)};
                out.write(reinterpret_cast<const char *>(rgb), 3);
            }
        std::printf("    -> texture dumped to %s\n", m_dumpPath.c_str());
    }

    GSCpuBackend m_cpu;
    uint32_t m_fbp;
    float m_x, m_y;
    int m_dumpIndex;
    std::string m_dumpPath;
    uint64_t m_index = 0;
    int m_hits = 0;
};

} // namespace

int main(int argc, char **argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: gsprobe <dir> <fbp hex> <x> <y> [--dump <n> <out.ppm>]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const uint32_t fbp = std::strtoul(argv[2], nullptr, 16);
    const float x = std::atof(argv[3]), y = std::atof(argv[4]);
    int dumpIndex = -1;
    std::string dumpPath;
    for (int i = 5; i + 2 < argc + 0 && i < argc; ++i)
        if (std::string(argv[i]) == "--dump" && i + 2 < argc) {
            dumpIndex = std::atoi(argv[i + 1]);
            dumpPath = argv[i + 2];
            i += 2;
        }
    setenv("PS2X_GS_GPU", "0", 1);
    const std::vector<uint8_t> vramImage = readFile(dir + "/vram.bin"), stream = readFile(dir + "/gif.bin");
    if (vramImage.size() != PS2_GS_VRAM_SIZE || stream.empty()) {
        std::fprintf(stderr, "%s: needs vram.bin and gif.bin\n", dir.c_str());
        return 1;
    }
    std::unique_ptr<uint8_t, decltype(&std::free)> owner(static_cast<uint8_t *>(std::aligned_alloc(16384u, PS2_GS_VRAM_SIZE)),
                                                         std::free);
    std::memcpy(owner.get(), vramImage.data(), PS2_GS_VRAM_SIZE);
    GSRegisters regs{};
    GS gs;
    gs.init(owner.get(), PS2_GS_VRAM_SIZE, &regs);
    auto probe = std::make_unique<ProbeBackend>(fbp, x, y, dumpIndex, dumpPath);
    ProbeBackend *p = probe.get();
    gs.setRasterBackend(std::move(probe));
    gs.reset();
    for (size_t off = 0; off + 4 <= stream.size();) {
        uint32_t size;
        std::memcpy(&size, stream.data() + off, 4);
        if (off + 4 + size > stream.size())
            break;
        gs.processGIFPacket(stream.data() + off + 4, size);
        off += 4 + size;
    }
    std::printf("%d draws cover fbp %#x (%g,%g)\n", p->hits(), fbp, x, y);
    return 0;
}
