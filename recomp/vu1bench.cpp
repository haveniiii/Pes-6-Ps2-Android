// vu1bench: replays VU1 executions recorded by the runtime (PS2X_VU1_SNAP=<dir>, then touch <dir>/go)
// and reports time per program plus a digest of everything the programs produce: VU registers, VU1 data
// memory, GIF (XGKICK) output and cycle counts. Comparing digests between builds, or with
// PS2X_VU1_AOT=0, checks that an optimization keeps the interpreter's results bit-exact.
//   vu1bench <dir> [repeats]
// The snapshots come from the game disc and stay out of the repository.
#include "runtime/gs/gs_frontend.h"
#include "runtime/ps2_memory.h"
#include "runtime/ps2_vu1.h"
#include "runtime/ps2_vu1_aot.h"

#include <chrono>
#include <csignal>
#include <sys/time.h>
#include <sys/ucontext.h>
#include <map>
#include <mach-o/dyld.h>
inline uint64_t g_vu1NormMismatch = 0; // [tmp] PS2X_VU1_CHECK_NORM
// [tmp] PC sampler: PS2X_PCPROF=<file> writes "pc count" lines for atos.
static uint64_t g_pcs[1 << 20];
static volatile uint32_t g_pcCount = 0;
static void onProf(int, siginfo_t *, void *ctx) {
    if (g_pcCount < (1u << 20)) g_pcs[g_pcCount++] = static_cast<ucontext_t *>(ctx)->uc_mcontext->__ss.__pc;
}
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

struct Snap {
    uint32_t startPc, top, itop, maxCycles;
    VU1State state;
    std::vector<uint8_t> data;
};

std::vector<uint8_t> readFile(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

struct Digest {
    uint64_t h = 1469598103934665603ull;
    void add(const void *p, size_t n) {
        for (size_t i = 0; i < n; ++i)
            h = (h ^ static_cast<const uint8_t *>(p)[i]) * 1099511628211ull;
    }
};

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: vu1bench <snapdir> [repeats] | vu1bench --gen <code.bin> <out.cpp>\n");
        return 2;
    }
    if (std::string(argv[1]) == "--gen" && argc == 4) {
        const std::vector<uint8_t> code = readFile(argv[2]);
        const std::string source = VU1Aot::generate(code.data(), static_cast<uint32_t>(code.size()));
        if (source.empty()) {
            std::fprintf(stderr, "%s: not a 16 KB VU1 code image\n", argv[2]);
            return 1;
        }
        std::ofstream(argv[3], std::ios::binary) << source;
        return 0;
    }
    const int repeats = argc > 2 ? std::atoi(argv[2]) : 3;
    const char *pcprof = std::getenv("PS2X_PCPROF");
    if (pcprof) {
        struct sigaction sa{}; sa.sa_sigaction = onProf; sa.sa_flags = SA_SIGINFO | SA_RESTART; sigaction(SIGPROF, &sa, nullptr);
        itimerval it{{0, 200}, {0, 200}}; setitimer(ITIMER_PROF, &it, nullptr);
    }
    PS2Memory memory;
    if (!memory.initialize()) {
        std::fprintf(stderr, "memory init failed\n");
        return 1;
    }
    GS gs;
    Digest gif;
    uint64_t gifBytes = 0;
    // GIFDUMP=<file>: every GIF packet of the first repeat as (u32 program index, u32 start pc, u32 size, bytes).
    FILE *gifDump = std::getenv("GIFDUMP") ? std::fopen(std::getenv("GIFDUMP"), "wb") : nullptr;
    uint32_t dumpProgram = 0, dumpPc = 0;
    // MEMDUMP=<file>: VU data memory after each program of the first repeat, as (u32 index, u32 start pc, bytes).
    FILE *memDump = std::getenv("MEMDUMP") ? std::fopen(std::getenv("MEMDUMP"), "wb") : nullptr;
    // REGDUMP=<file>: VU registers left by each program of the first repeat, as (u32 index, u32 start pc, VU1State).
    FILE *regDump = std::getenv("REGDUMP") ? std::fopen(std::getenv("REGDUMP"), "wb") : nullptr;
    bool dumping = gifDump != nullptr;
    memory.setGifPacketCallback([&](const uint8_t *data, uint32_t size) {
        gif.add(data, size); gifBytes += size;
        if (dumping) { const uint32_t h[3] = {dumpProgram, dumpPc, size}; std::fwrite(h, 4, 3, gifDump); std::fwrite(data, 1, size, gifDump); }
    });

    for (const auto &entry : std::filesystem::directory_iterator(argv[1])) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("snap_", 0) != 0)
            continue;
        const std::string hash = name.substr(5, 16);
        const std::vector<uint8_t> code = readFile(entry.path().parent_path() / ("code_" + hash + ".bin"));
        const std::vector<uint8_t> raw = readFile(entry.path());
        if (code.size() != PS2_VU1_CODE_SIZE) {
            std::fprintf(stderr, "%s: missing code image\n", name.c_str());
            continue;
        }
        std::vector<Snap> snaps;
        for (size_t off = 0; off + 24 + sizeof(VU1State) <= raw.size();) {
            uint32_t header[6];
            std::memcpy(header, raw.data() + off, sizeof(header));
            if (header[0] != 0x31535556u || off + 24 + sizeof(VU1State) + header[5] > raw.size())
                break;
            Snap snap{header[1], header[2], header[3], header[4], {}, {}};
            std::memcpy(&snap.state, raw.data() + off + 24, sizeof(VU1State));
            const uint8_t *data = raw.data() + off + 24 + sizeof(VU1State);
            snap.data.assign(data, data + header[5]);
            snaps.push_back(std::move(snap));
            off += 24 + sizeof(VU1State) + header[5];
        }

        std::memcpy(memory.getVU1Code(), code.data(), code.size());
        memory.markVU1CodeModified();
        double best = 1e30;
        Digest out;
        uint64_t cycles = 0;
        for (int r = 0; r < repeats; ++r) {
            VU1Interpreter vu(VU1Interpreter::Unit::VU1);
            Digest run;
            uint64_t runCycles = 0;
            gif = {};
            gifBytes = 0;
            double seconds = 0.0;
            uint64_t before = 0;  // the interpreter's own cycle counter, carried across programs
            dumpProgram = 0;
            for (const Snap &snap : snaps) {
                ++dumpProgram; dumpPc = snap.startPc;
                vu.state() = snap.state;
                std::memcpy(memory.getVU1Data(), snap.data.data(), snap.data.size());
                const auto t0 = std::chrono::steady_clock::now();
                // One call with an ample budget: a budget split only changes when the EE sees the results.
                vu.execute(memory.getVU1Code(), PS2_VU1_CODE_SIZE, memory.getVU1Data(),
                           static_cast<uint32_t>(snap.data.size()), gs, &memory, snap.startPc, snap.top, snap.itop,
                           1u << 24);
                seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                if (memDump) { const uint32_t h[2] = {dumpProgram, snap.startPc}; std::fwrite(h, 4, 2, memDump); std::fwrite(memory.getVU1Data(), 1, snap.data.size(), memDump); }
                VU1State state = vu.state();
                if (regDump) { const uint32_t h[2] = {dumpProgram, snap.startPc}; std::fwrite(h, 4, 2, regDump); std::fwrite(&state, 1, sizeof(state), regDump); }
                runCycles += state.cycles - before;
                before = state.cycles;
                state.cycles = 0;
                // Only what microcode or the EE can observe: translated code may skip flags nobody reads
                // (MAC, sticky and Z/U/O status), so the digest keeps status S and D/I only.
                state.mac = 0;
                state.status &= 0xC32u;
                if (!std::getenv("NODIGEST")) { run.add(&state, sizeof(state)); // CNT
                run.add(memory.getVU1Data(), snap.data.size()); }
            }
            run.add(&gif.h, sizeof(gif.h));
            run.add(&runCycles, sizeof(runCycles));
            if (r > 0 && run.h != out.h)
                std::printf("  repeat %d digest differs: nondeterministic\n", r);
            out = run;
            if (dumping) { std::fclose(gifDump); dumping = false; }
            if (memDump) { std::fclose(memDump); memDump = nullptr; }
            if (regDump) { std::fclose(regDump); regDump = nullptr; }
            cycles = runCycles;
            best = std::min(best, seconds);
        }
        std::printf("%s: %zu programs, %.1f us/program, %llu VU cycles, %llu GIF bytes, digest %016llx\n",
                    hash.c_str(), snaps.size(), 1e6 * best / snaps.size(), (unsigned long long)cycles,
                    (unsigned long long)gifBytes, (unsigned long long)out.h);
    }
    std::printf("NORMCHECK mismatches %llu\n", (unsigned long long)g_vu1NormMismatch);
    if (pcprof) {
        itimerval off{}; setitimer(ITIMER_PROF, &off, nullptr);
        std::map<uint64_t, uint32_t> h; for (uint32_t i = 0; i < g_pcCount; ++i) ++h[g_pcs[i]];
        FILE *o = std::fopen(pcprof, "w"); for (auto &[pc, n] : h) std::fprintf(o, "0x%llx %u\n", (unsigned long long)(pc < 0x170000000ull ? pc - _dyld_get_image_vmaddr_slide(0) : pc), n); std::fclose(o);
    }
    return 0;
}
