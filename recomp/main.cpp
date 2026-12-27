// Ejecutable de PES6 recompilado. Basado en ps2xRuntime/src/main.cpp (PS2Recomp v0.4).
// Uso: pes6 <ruta a SLES_542.03> [ruta al ISO]
//   Los archivos del disco se sirven desde la carpeta del ELF; con ISO, también las lecturas por sector.
#include "mods.h"
#include "overrides/pes6_lang.h"
#include "overrides/pes6_online.h"
#include "overrides/pes6_online_match.h"
#include "ps2_runtime.h"
#if __has_include("register_functions.h")  // PS2Recomp v0.4; upstream llena la tabla densa al cargar
#include "register_functions.h"
#define PES6_REGISTER_ALL 1
#endif

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>

#if defined(__ANDROID__)
#include "iso_extract.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <malloc.h>
#include <string>
#include <sys/syscall.h>
#include <sys/time.h>
#include <thread>
#include <ucontext.h>
#include <unistd.h>
#include <vector>
#endif

#if defined(__ANDROID__)
// Minimuestreador (mismo rol que simpleperf, que en este MIUI da Permission denied): PS2X_PROF_HZ=<hz>
// arma ITIMER_PROF + SIGPROF; el handler solo guarda pc y tid; un hilo vuelca pes6.prof cada ~4k muestras.
// En el Mac se simboliza: off = pc - base de libmain.so -> llvm-symbolizer sobre build-android/cmake/libmain.so.
namespace {
constexpr uint32_t kProfCap = 1u << 17;
uint64_t g_profPc[kProfCap];
uint64_t g_profLr[kProfCap];   // LR en la muestra: quien llamo a la funcion muestreada
uint32_t g_profTid[kProfCap];
std::atomic<uint32_t> g_profN{0u};
std::atomic<bool> g_profOn{false};
std::string g_profPath;

extern "C" void Pes6ProfHandler(int, siginfo_t *, void *uc) {
    if (!g_profOn.load(std::memory_order_relaxed))
        return;
    ucontext_t *c = static_cast<ucontext_t *>(uc);
#if defined(__aarch64__)
    const uint64_t pc = static_cast<uint64_t>(c->uc_mcontext.pc);
    const uint64_t lr = static_cast<uint64_t>(c->uc_mcontext.regs[30]);
#else
    const uint64_t pc = 0, lr = 0;
#endif
    const uint32_t i = g_profN.fetch_add(1u, std::memory_order_relaxed);
    if (i < kProfCap) {
        g_profPc[i] = pc;
        g_profLr[i] = lr;
        g_profTid[i] = static_cast<uint32_t>(syscall(SYS_gettid));
    }
}

// Cada muestra: tid, libreria (dladdr) y offset dentro de esa libreria. libmain.so se simboliza con
// llvm-symbolizer sobre build-android/cmake/libmain.so; las demas dicen cuanto pesa cada una.
void Pes6ProfDump() {
    const uint32_t n = std::min<uint32_t>(g_profN.load(std::memory_order_relaxed), kProfCap);
    FILE *f = std::fopen(g_profPath.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "n %u\n", n);
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t pc = g_profPc[i], lr = g_profLr[i];
        Dl_info info{};
        if (dladdr(reinterpret_cast<void *>(pc), &info) && info.dli_fbase) {
            const char *slash = info.dli_fname ? std::strrchr(info.dli_fname, '/') : nullptr;
            const char *nm = slash ? slash + 1 : (info.dli_fname ? info.dli_fname : "?");
            Dl_info linfo{};
            const char *lnm = "?"; unsigned long long loff = 0;
            if (lr && dladdr(reinterpret_cast<void *>(lr), &linfo) && linfo.dli_fbase) {
                const char *lsl = linfo.dli_fname ? std::strrchr(linfo.dli_fname, '/') : nullptr;
                lnm = lsl ? lsl + 1 : (linfo.dli_fname ? linfo.dli_fname : "?");
                loff = static_cast<unsigned long long>(lr - reinterpret_cast<uint64_t>(linfo.dli_fbase));
            }
            std::fprintf(f, "%u %s %llx %s %llx\n", g_profTid[i], nm, static_cast<unsigned long long>(pc - reinterpret_cast<uint64_t>(info.dli_fbase)), lnm, loff);
        } else {
            std::fprintf(f, "%u ? %llx ? 0\n", g_profTid[i], static_cast<unsigned long long>(pc));
        }
    }
    std::fclose(f);
}

void Pes6ProfStart(const std::string &path) {
    const char *hzEnv = std::getenv("PS2X_PROF_HZ");
    const int hz = hzEnv ? std::atoi(hzEnv) : 0;
    if (hz <= 0) return;
    const char *dly = std::getenv("PS2X_PROF_START_S");
    const int startS = dly ? std::atoi(dly) : 0;
    g_profPath = path;
    struct sigaction sa{};
    sa.sa_sigaction = Pes6ProfHandler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, nullptr);
    struct itimerval it{};
    it.it_interval.tv_usec = 1000000 / hz;
    it.it_value = it.it_interval;
    setitimer(ITIMER_PROF, &it, nullptr);
    std::thread([startS] {
        if (startS > 0)
            std::this_thread::sleep_for(std::chrono::seconds(startS));
        g_profOn.store(true, std::memory_order_relaxed);
        uint32_t done = 0;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            const uint32_t n = std::min<uint32_t>(g_profN.load(std::memory_order_relaxed), kProfCap);
            if (n >= done + 3000u) {
                Pes6ProfDump();
                done = n;
            }
        }
    }).detach();
}
}  // namespace
#endif

int main(int argc, char *argv[]) {
    if (argc < 2) {
        std::cerr << "uso: " << argv[0] << " <SLES_542.03> [iso]" << std::endl;
        return 2;
    }
    pes6::online::program(argc, argv);
    try {
        const std::filesystem::path elf(argv[1]);
        PS2Runtime runtime;
        if (!runtime.initialize("PES6 (recomp)")) {
            std::cerr << "Failed to initialize PS2 runtime" << std::endl;
            return 1;
        }
#ifdef PES6_REGISTER_ALL
        registerAllFunctions(runtime);
#endif
        if (!runtime.loadELF(elf.string())) {  // aplica también los overrides de pes6_game.cpp
            std::cerr << "Failed to load ELF file: " << elf << std::endl;
            return 1;
        }
        if (argc >= 3) {
            PS2Runtime::IoPaths paths = PS2Runtime::getIoPaths();
            paths.cdImage = std::filesystem::path(argv[2]);
            PS2Runtime::setIoPaths(paths);
            std::cout << "[pes6] cdImage = " << paths.cdImage << std::endl;
        }
        {
            const bool match = std::getenv("PES6_ONLINE_MATCH") != nullptr;  // no usa tarjeta: escribe los cambios en la memoria (pes6_online_match.cpp)
            const char *folder = std::getenv("PES6_MODS"), *agreed = std::getenv("PES6_ONLINE_MOD");
            if (match && agreed && !*agreed) folder = "";  // la sala se armó sin mod: el partido tampoco lo lleva
            pes6::mods::Active mod = pes6::mods::prepare(elf.parent_path(), folder ? folder : "mods");
            std::shared_ptr<const pes6::mods::Images> images;
            pes6::mods::Bytes changes;
            if (mod.error.empty()) try {
                if (!mod.id.empty()) changes = pes6::mods::readFile(mod.changes);
                if (!mod.images.empty()) images = std::make_shared<pes6::mods::Images>(elf.parent_path() / "0_TEXT.AFS", mod.images);
                if (!mod.program.empty()) pes6::mods::patchProgram(runtime.memory().getRDRAM(), pes6::mods::readFile(mod.program));
            } catch (const std::exception &e) {
                mod.error = e.what();
            }
            if (!mod.error.empty()) {
                std::cout << "[mods] " << mod.name << ": " << mod.error << "; se juega sin el mod" << std::endl;
#if defined(__ANDROID__)
                if (!match) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "PES6", ("No se pudo cargar el mod \"" + mod.name + "\": " + mod.error + ". Se juega sin él, también en el online.").c_str(), nullptr);
#endif
            } else if (!mod.card.empty()) {
                PS2Runtime::IoPaths paths = PS2Runtime::getIoPaths();
                if (!match) paths.mcRoot = mod.card;
                if (images)  // el disco no se toca: cada lectura de 0_TEXT.AFS toma del mod lo que cambia
                    paths.cdVirtual["0_text.afs"] = {images->size(), [images](uint64_t at, uint8_t *dst, size_t n) { return images->read(at, dst, n); }};
                PS2Runtime::setIoPaths(paths);
                if (!mod.id.empty()) pes6::online::useMod(mod.id, std::move(changes));
#if defined(__ANDROID__)
                else if (!match) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "PES6", ("El mod \"" + mod.name + "\" todavía no está puesto. Guarda las opciones en el juego y vuelve a abrir la app.").c_str(), nullptr);
#endif
                std::cout << "[mods] " << mod.name << ": tarjeta " << mod.card << std::endl;
            }
        }
        runtime.run();
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(0);
    } catch (const std::exception &e) {
        std::cerr << "[main] fatal exception: " << e.what() << std::endl;
    }
    std::cout.flush();
    std::cerr.flush();
    std::_Exit(1);
}

#if defined(__ANDROID__)
// Android: SDLActivity llama a SDL_main sin argumentos. Menú con los ISO de la carpeta de la app
// (Android/data/<paquete>/files), extracción del disco la primera vez y arranque con Vulkan.
// raylib (enlazado para los otros caminos) también referencia main, así que main sigue existiendo.
extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char *argv[]) {
    const char *base = SDL_GetAndroidExternalStoragePath();
    if (!base) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "PES6", SDL_GetError(), nullptr);
        return 1;
    }
    const std::filesystem::path dir(base);
    const bool match = argc > 1;  // MatchActivity: el partido online, con sus variables como argumentos
    std::freopen((dir / (match ? "partido.log" : "pes6.log")).c_str(), "w", stdout);  // stdout y stderr al mismo archivo (adb pull)
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    dup2(fileno(stdout), fileno(stderr));

    std::vector<std::filesystem::path> isos;
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(dir, ec)) {
        std::string ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (e.is_regular_file() && ext == ".iso") isos.push_back(e.path());
    }
    std::sort(isos.begin(), isos.end());
    if (isos.empty()) {
        const std::string msg = pes6::tr("Copia el ISO de PES6 (SLES-54203) a:\n", "Copy the PES6 ISO (SLES-54203) to:\n") + dir.string();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "PES6", msg.c_str(), nullptr);
        return 1;
    }
    // Con un solo ISO no se pregunta: el dialogo era un paso de mas en el telefono.
    size_t choiceIdx = 0;
    if (isos.size() > 1) {
        std::vector<std::string> names;
        for (const auto &p : isos) names.push_back(p.filename().string());
        std::vector<SDL_MessageBoxButtonData> buttons;
        for (size_t i = 0; i < isos.size(); ++i) buttons.push_back({0, int(i), names[i].c_str()});
        buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, -1, pes6::tr("Salir", "Exit")});
        const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION, nullptr, "PES6", pes6::tr("Elige el ISO", "Choose the ISO"), int(buttons.size()),
                                     buttons.data(), nullptr};
        int choice = -1;
        if (!SDL_ShowMessageBox(&box, &choice) || choice < 0) return 0;
        choiceIdx = size_t(choice);
    }
    const std::filesystem::path iso = isos[choiceIdx];

    // Una carpeta por ISO; la marca guarda el tamaño para re-extraer si el archivo cambia.
    const std::filesystem::path disc = dir / ("disc_" + iso.stem().string());
    const std::string stamp = std::to_string(std::filesystem::file_size(iso, ec));
    std::string have;
    std::getline(std::ifstream(disc / ".extraido"), have);
    if (have != stamp) {
        std::cout << "[pes6] extrayendo " << iso << " -> " << disc << std::endl;
        if (!pes6iso::extractIso(iso, disc)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "PES6", pes6::tr("No se pudo leer el ISO (¿es PES6?)", "The ISO could not be read (is it PES6?)"), nullptr);
            return 1;
        }
        std::ofstream(disc / ".extraido") << stamp;
    }
    std::filesystem::create_directories(disc / "mc0", ec);
    std::filesystem::create_directories(disc / "mc1", ec);
    std::filesystem::create_directories(dir / "mods", ec);  // aquí se deja el .zip del mod
    setenv("PES6_MODS", (dir / "mods").c_str(), 0);
    chdir(disc.c_str());
    // Mando por archivo (máscara hex, ver ps2_pad.cpp): permite manejar el juego por adb sin mando conectado.
    const std::string pad = (dir / "pad.txt").string();
    if (!std::filesystem::exists(pad)) std::ofstream(pad) << "0\n";
    // env.txt (opcional, líneas CLAVE=VALOR): variables de diagnóstico sin recompilar; mandan sobre los valores de abajo
    {
        std::ifstream env(dir / "env.txt");
        for (std::string line; std::getline(env, line);)
            if (const auto eq = line.find('='); eq != std::string::npos && eq > 0)
                setenv(line.substr(0, eq).c_str(), line.substr(eq + 1).c_str(), 1);
    }
    for (int i = 1; i < argc; ++i)
        if (const char *eq = std::strchr(argv[i], '=')) setenv(std::string(argv[i], static_cast<size_t>(eq - argv[i])).c_str(), eq + 1, 1);
    if (match) unsetenv("PS2X_LOAD");
    // La ventana es RESIZABLE: sin este hint SDLActivity pide FULL_USER y pisa el landscape del manifiesto.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    setenv("PS2X_PAD_SCRIPT", pad.c_str(), 0);
    setenv("PS2X_PERF_LOG", "1", 0);  // una línea [perf] cada 5 s en pes6.log
    setenv("PS2X_GS_RENDERER", "vk", 0);
    setenv("PS2X_GS_SCALE", "2", 0);  // docs/perf/2026-12-22-gpu-2x.md. shortcut: escala fija; hacerla elegible cuando haya opciones en el menú
    setenv("PS2X_GS_VARIANTS", "1", 0);  // shader por estado: +-1 nivel de color, pero la GPU deja de ser el limite
    setenv("PS2X_GS_HWLINEAR", "1", 0);  // filtro del sampler y cuentas en 16 bits: hasta 4 niveles de color, ~30 % menos de GPU
    setenv("PS2X_GS_NOINPUT", "1", 0);  // pasadas sin leer el propio target: ~8 % menos de GPU en partido
    setenv("PS2X_PIPE_CACHE", (dir / "pipelines.bin").c_str(), 0);  // sin esto cada estado nuevo frena ~400 ms
    setenv("PS2X_PRESENT_H", "1080", 0);
    mallopt(M_DECAY_TIME, 1);  // sin esto el asignador hace un madvise por cada buffer liberado (4 % del hilo GS)
    Pes6ProfStart((dir / "pes6.prof").string());
    std::string elf = (disc / "SLES_542.03").string(), isoStr = iso.string();
    char exe[] = "pes6";
    char *args[] = {exe, elf.data(), isoStr.data(), nullptr};
    return main(3, args);
}
#endif
