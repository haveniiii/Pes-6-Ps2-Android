// gsbench: replays GIF packets recorded by the runtime (PS2X_GS_REC=<dir>, then touch <dir>/go) through
// the GS frontend and the asynchronous CPU rasterizer, and reports the time plus a digest of the VRAM
// left behind, so GS changes can be timed on a fixed stream and checked to draw the same pixels.
//   gsbench <dir> [repeats] [--renderer cpu|metal|vk] [--dump <outdir>]
// --dump writes one PPM per render target (fbp<hex>_<psm>.ppm) decoded from the final VRAM; the vk renderer also
// writes <outdir>/targets.txt, which cpu/metal runs read to dump the same targets (tools/vkcompare.py compares them).
// The recording comes from the game disc and stays out of the repository.
#include "runtime/gs/gs_cpu_backend.h"
#if PS2X_HAS_VULKAN
#include "runtime/gs/gs_vk_backend.h"
#endif
#include "runtime/gs/gs_frontend.h"
#include "runtime/ps2_eeprof.h"
#include "runtime/ps2_memory.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

struct Target {
    uint32_t fbp, fbw, psm, width, height;
};

// RGB of one framebuffer pixel as GS::ReadVram returns it for that PSM.
void toRgb(uint32_t psm, uint32_t v, uint8_t *rgb) {
    if (psm == GS_PSM_CT16 || psm == GS_PSM_CT16S) {
        rgb[0] = uint8_t((v & 0x1F) << 3);
        rgb[1] = uint8_t(((v >> 5) & 0x1F) << 3);
        rgb[2] = uint8_t(((v >> 10) & 0x1F) << 3);
    } else {
        rgb[0] = uint8_t(v);
        rgb[1] = uint8_t(v >> 8);
        rgb[2] = uint8_t(v >> 16);
    }
}

void dumpTargets(GSRasterBackend &backend, const std::vector<Target> &targets, const std::string &outDir) {
    for (const Target &t : targets) {
        char name[64];
        std::snprintf(name, sizeof(name), "/fbp%03x_%u.ppm", t.fbp, t.psm);
        std::ofstream out(outDir + name, std::ios::binary);
        out << "P6\n" << t.width << " " << t.height << "\n255\n";
        std::vector<uint8_t> row(t.width * 3u);
        for (uint32_t y = 0; y < t.height; ++y) {
            for (uint32_t x = 0; x < t.width; ++x)
                toRgb(t.psm, backend.ReadVram(t.psm, t.fbp * 32u, t.fbw, x, y), &row[x * 3u]); // FBP page -> block
            out.write(reinterpret_cast<const char *>(row.data()), (std::streamsize)row.size());
        }
    }
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: gsbench <dir> [repeats]\n");
        return 2;
    }
    const std::string dir = argv[1];
    int repeats = 3;
    std::string renderer = "metal", dumpDir;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--renderer" && i + 1 < argc)
            renderer = argv[++i];
        else if (a == "--dump" && i + 1 < argc)
            dumpDir = argv[++i];
        else
            repeats = std::atoi(argv[i]);
    }
    const std::vector<uint8_t> vramImage = readFile(dir + "/vram.bin");
    const std::vector<uint8_t> stream = readFile(dir + "/gif.bin");
    if (vramImage.size() != PS2_GS_VRAM_SIZE || stream.empty()) {
        std::fprintf(stderr, "%s: needs vram.bin (%zu bytes) and gif.bin\n", dir.c_str(), PS2_GS_VRAM_SIZE);
        return 1;
    }
    std::vector<std::pair<size_t, uint32_t>> packets;
    for (size_t off = 0; off + 4 <= stream.size();) {
        uint32_t size;
        std::memcpy(&size, stream.data() + off, 4);
        if (off + 4 + size > stream.size())
            break;
        packets.emplace_back(off + 4, size);
        off += 4 + size;
    }

    // Aligned like PS2Memory's, so the GPU rasterizer (PS2X_GS_GPU=1) can map it.
    std::unique_ptr<uint8_t, decltype(&std::free)> vramOwner(static_cast<uint8_t *>(std::aligned_alloc(16384u, PS2_GS_VRAM_SIZE)), std::free);
    uint8_t *const vram = vramOwner.get();
    GSRegisters regs{};
    GS gs;
    gs.init(vram, PS2_GS_VRAM_SIZE, &regs);
    GSRasterBackend *backend = nullptr;
#if PS2X_HAS_VULKAN
    GSVulkanBackend *vkBackend = nullptr;
#endif
    if (renderer == "vk") {
#if PS2X_HAS_VULKAN
        auto owned = GSVulkanBackend::Create(std::getenv("PS2X_GS_SCALE") ? uint32_t(std::atoi(std::getenv("PS2X_GS_SCALE"))) : 1u);
        if (!owned) {
            std::fprintf(stderr, "gsbench: Vulkan unavailable\n");
            return 1;
        }
        vkBackend = owned.get();
        backend = owned.get();
        gs.setRasterBackend(std::move(owned));
#else
        std::fprintf(stderr, "gsbench: built without Vulkan\n");
        return 1;
#endif
    } else {
        if (renderer == "cpu")
            setenv("PS2X_GS_GPU", "0", 1);
        auto owned = std::make_unique<GSCpuBackend>();
        owned->SetAsync(true);
        backend = owned.get();
        gs.setRasterBackend(std::move(owned));
    }

    double best = 1e30;
    uint64_t digest = 0;
    for (int r = 0; r < repeats; ++r) {
        std::memcpy(vram, vramImage.data(), PS2_GS_VRAM_SIZE);
        gs.reset();
        const auto t0 = std::chrono::steady_clock::now();
        // PS2X_BENCH_MS: reparte los envios en ese tiempo, como el juego en vivo (la GPU del telefono baja el reloj con carga parcial).
        const char *paceEnv = std::getenv("PS2X_BENCH_MS");
        const double paceMs = paceEnv ? std::atof(paceEnv) : 0.0;
        size_t sent = 0;
        for (const auto &[off, size] : packets) {
            if (paceMs > 0.0 && sent % 64u == 0u)
                std::this_thread::sleep_until(t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                       std::chrono::duration<double, std::milli>(paceMs * double(sent) / double(packets.size()))));
            ++sent;
            gs.processGIFPacket(stream.data() + off, size);
        }
        gs.syncVramForDebug(); // = backend Flush + Sync, y vacia el acumulador de PS2X_COALESCE_MERGE
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < PS2_GS_VRAM_SIZE; ++i)
            h = (h ^ vram[i]) * 1099511628211ull;
        if (r > 0 && h != digest)
            std::printf("  repeat %d digest differs: nondeterministic\n", r);
        digest = h;
    }
    std::printf("%zu packets, %.1f MB, %.1f ms, VRAM digest %016llx\n", packets.size(), stream.size() / 1048576.0,
                best * 1e3, (unsigned long long)digest);
    if (eeprof::Deep()) // PS2X_DEEP=<archivo>: la GPU se mide con marcas de tiempo por envío
        std::printf("GPU %.1f ms por repeticion\n", double(eeprof::g_gpuNs) / 1e6 / repeats);
    if (!dumpDir.empty()) {
        std::vector<Target> targets;
#if PS2X_HAS_VULKAN
        if (vkBackend) {
            std::ofstream list(dumpDir + "/targets.txt");
            for (const GSVkTargetInfo &t : vkBackend->DebugTargets()) {
                targets.push_back({t.fbp, t.fbw, t.psm, t.width, t.height});
                list << t.fbp << " " << t.fbw << " " << t.psm << " " << t.width << " " << t.height << "\n";
            }
        }
#endif
        if (targets.empty()) {
            std::ifstream list(dumpDir + "/targets.txt");
            Target t{};
            while (list >> t.fbp >> t.fbw >> t.psm >> t.width >> t.height)
                targets.push_back(t);
        }
        dumpTargets(*backend, targets, dumpDir);
        std::printf("dumped %zu targets to %s\n", targets.size(), dumpDir.c_str());
    }
    return 0;
}
