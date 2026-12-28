# PES6 (SLES_542.03) recompilado con PS2Recomp v0.4.
#   cmake -S recomp -B build/cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/cmake --target pes6
# Requiere antes: tools/extract_disc.py, ps2_analyzer+ps2_recomp sobre el ELF (build/recomp/output)
# y recomp/build_overlays.py (build/recomp/ovl). Nada generado entra en git.
cmake_minimum_required(VERSION 3.20)
project(pes6recomp LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)  # las cabeceras de ps2xRuntime usan std::filesystem y <bit>
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(PES6_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(PS2RECOMP_DIR "${PES6_ROOT}/third_party/PS2Recomp" CACHE PATH "PS2Recomp v0.4")
set(PES6_GEN_DIR "${PES6_ROOT}/build/recomp" CACHE PATH "Salida de ps2_recomp")
set(FETCHCONTENT_SOURCE_DIR_ELFIO "${PES6_ROOT}/third_party/elfio" CACHE PATH "")

# Igual que el CMakeLists raíz de PS2Recomp: en ARM las intrínsecas SSE van por sse2neon.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64")
    include(FetchContent)
    FetchContent_Declare(sse2neon GIT_REPOSITORY https://github.com/DLTcollab/sse2neon.git GIT_TAG v1.9.1 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(sse2neon)
    include_directories(${sse2neon_SOURCE_DIR})
    add_compile_definitions(USE_SSE2NEON)
endif()

# Android: todo va en libmain.so. Con visibilidad oculta y -Bsymbolic las llamadas internas no pasan por la PLT
# (3,4 % del hilo del juego en un Snapdragon 685); el NDK además activa el stack protector en todas las funciones.
if(ANDROID)
    add_compile_options(-fvisibility=hidden -fvisibility-inlines-hidden -fno-semantic-interposition -fno-stack-protector)
    # Solo el orden de las instrucciones, no cuáles: sirve en cualquier arm64. A73 = núcleos rápidos del Snapdragon 685.
    add_compile_options(-mtune=cortex-a73)
    add_link_options(-Wl,-Bsymbolic)
endif()

# PGO (+5 % en el teléfono, +13-18 % en el Mac en las ventanas pesadas). El perfil no entra en git (~120 MB):
#   1. Mac: configurar con -DCMAKE_{C,CXX,EXE_LINKER}_FLAGS=-fprofile-instr-generate y correr el escenario fijo
#      (PS2X_UNTHROTTLED=1 PS2X_IOP_THREAD=0 PS2X_MTVU=0 PS2X_GIF_STAGE=0 PS2X_PAD_FRAMES=rec.txt
#      LLVM_PROFILE_FILE=pes6-%c%p.profraw) hasta pasar el vblank ~16000.
#   2. xcrun llvm-profdata merge --text -o pes6.proftext *.profraw (el texto lo leen el clang de Apple y el del NDK).
#   3. <ndk>/llvm-profdata merge -o pes6.profdata pes6.proftext, y -DPES6_PGO_PROFILE=pes6.profdata.
# Un perfil viejo no rompe nada, pero las funciones que cambiaron se compilan como sin PGO: tocar ps2_runtime_macros.h
# dejo asi a todo el codigo del juego del 15 al 17-12. Si el build avisa "out of date", regenerar el perfil.
set(PES6_PGO_PROFILE "" CACHE FILEPATH "Perfil de llvm-profdata para -fprofile-instr-use (vacío: sin PGO)")
if(PES6_PGO_PROFILE)
    add_compile_options("-fprofile-instr-use=${PES6_PGO_PROFILE}" -Wno-profile-instr-unprofiled
                        -Wno-backend-plugin)
endif()

# PS2X_ENABLE_LTO solo cubre el runtime: sin esto el enlazador no puede integrar en el código del juego lo que llama
# en cada salto y cada acceso a E/S.
option(PES6_LTO "ThinLTO también en el código recompilado" ON)
if(PES6_LTO)
    add_compile_options(-flto=thin)
    add_link_options(-flto=thin)
endif()

if(EXISTS "${PS2RECOMP_DIR}/ps2xIOP/CMakeLists.txt")  # upstream: emulador de IOP enlazado al runtime
    add_subdirectory("${PS2RECOMP_DIR}/ps2xIOP" ps2xIOP)
endif()
# The aggressive logs wrap every recompiled function in a trace guard and add work to GS hot paths;
# they cost frame time in a normal build, so they are opt-in here.
set(PS2X_ENABLE_AGRESSIVE_LOGS OFF CACHE BOOL "" FORCE)
set(PS2X_ENABLE_IOP_RPC_TRACE OFF CACHE BOOL "" FORCE)
add_subdirectory("${PS2RECOMP_DIR}/ps2xRuntime" ps2xRuntime)

# Residente
file(GLOB PES6_ELF_SRC CONFIGURE_DEPENDS "${PES6_GEN_DIR}/output/*.cpp")
if(NOT PES6_ELF_SRC)
    message(FATAL_ERROR "No hay código generado en ${PES6_GEN_DIR}/output")
endif()
add_library(pes6_elf STATIC ${PES6_ELF_SRC})
target_include_directories(pes6_elf PRIVATE "${PES6_GEN_DIR}/output")
target_link_libraries(pes6_elf PUBLIC ps2_runtime)
set_target_properties(pes6_elf PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 16)

# Overlays: una biblioteca por imagen, cada una con sus propias cabeceras generadas
file(GLOB PES6_OVL_DIRS LIST_DIRECTORIES true "${PES6_GEN_DIR}/ovl/ovl_*")
set(PES6_OVL_LIBS "")
foreach(dir ${PES6_OVL_DIRS})
    if(IS_DIRECTORY "${dir}")
        get_filename_component(name "${dir}" NAME)
        file(GLOB src CONFIGURE_DEPENDS "${dir}/*.cpp")
        add_library(pes6_${name} STATIC ${src})
        target_include_directories(pes6_${name} PRIVATE "${dir}" "${CMAKE_CURRENT_SOURCE_DIR}/overrides")
        target_link_libraries(pes6_${name} PUBLIC ps2_runtime)
        set_target_properties(pes6_${name} PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 16)
        list(APPEND PES6_OVL_LIBS pes6_${name})
    endif()
endforeach()

# pes6_game.cpp va en el ejecutable: su registro estático no debe descartarlo el enlazador
set(PES6_MAIN_SRC
    main.cpp
    overrides/pes6_camera.cpp
    overrides/pes6_controls.cpp
    overrides/pes6_game.cpp
    overrides/pes6_hdtext.cpp
    overrides/pes6_hdtext_hook.cpp
    overrides/pes6_lobby.cpp
    overrides/pes6_online.cpp
    overrides/pes6_online_match.cpp
    overrides/pes6_overlays.cpp
    overrides/pes6_wide.cpp
    "${PES6_GEN_DIR}/ovl/pes6_ovl_images.cpp"
)
if(ANDROID)  # SDLActivity carga libmain.so y llama a SDL_main (main.cpp)
    add_library(pes6 SHARED ${PES6_MAIN_SRC} android/unwind_phdr.cpp)
    set_target_properties(pes6 PROPERTIES OUTPUT_NAME main)
    # Configure with -DANDROID_STL=c++_static so the unwinder is in libmain.so and sees the wrapper.
    target_link_options(pes6 PRIVATE -Wl,--wrap=dl_iterate_phdr)
else()
    add_executable(pes6 ${PES6_MAIN_SRC})
endif()
target_include_directories(pes6 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/overrides")
target_link_libraries(pes6 PRIVATE pes6_elf ${PES6_OVL_LIBS} ps2_runtime z)
# Letra de los textos en HD (docs/textos-hd.md): cualquier HD_*.bin de PES6 HD Text.
set(PES6_HD_FONT "${CMAKE_CURRENT_SOURCE_DIR}/fonts/HD_original_font.bin" CACHE FILEPATH "Fuente de los textos en HD")
# Sin LTO: el archivo lleva la fuente en ensamblador (.incbin).
set_source_files_properties(overrides/pes6_hdtext_hook.cpp PROPERTIES COMPILE_DEFINITIONS "PES6_HD_FONT=\"${PES6_HD_FONT}\""
                            COMPILE_OPTIONS "-fno-lto" OBJECT_DEPENDS "${PES6_HD_FONT}")

# Banco de pruebas del VU1 (instantáneas grabadas con PS2X_VU1_SNAP); no forma parte del juego.
# Microprogramas VU1 traducidos por adelantado (vu1bench --gen), si se generaron.
file(GLOB PES6_VU1_AOT_SRC CONFIGURE_DEPENDS "${PES6_GEN_DIR}/vu1/*.cpp")
target_sources(pes6 PRIVATE ${PES6_VU1_AOT_SRC})
# el código traducido incluye la semántica inline de src/lib/vu (ps2_vu1_upper.inl)
# Sin stack protector: cada par es una función pequeña y la guarda costaba carga y comprobación por par.
set_source_files_properties(${PES6_VU1_AOT_SRC} PROPERTIES INCLUDE_DIRECTORIES "${PS2RECOMP_DIR}/ps2xRuntime/src/lib/vu"
                            COMPILE_OPTIONS "-fno-stack-protector;-g")
add_executable(vu1bench EXCLUDE_FROM_ALL vu1bench.cpp ${PES6_VU1_AOT_SRC})
target_link_libraries(vu1bench PRIVATE ps2_runtime)
# Autocomprobación de iso_extract.h (extracción del ISO en Android): isotest <iso> <dir>, comparar con build/disc.
add_executable(isotest EXCLUDE_FROM_ALL isotest.cpp)
add_executable(gsbench EXCLUDE_FROM_ALL gsbench.cpp)
target_link_libraries(gsbench PRIVATE ps2_runtime)
add_executable(gsprobe EXCLUDE_FROM_ALL gsprobe.cpp)
target_link_libraries(gsprobe PRIVATE ps2_runtime)
# Renderizador Vulkan (docs/superpowers/specs/2026-12-06-renderizador-vulkan-design.md): sonda y pruebas.
if(PS2X_VULKAN)
    add_executable(vkprobe EXCLUDE_FROM_ALL vkprobe.cpp "${PS2RECOMP_DIR}/ps2xRuntime/src/lib/gs/gs_vk_device.cpp")
    target_include_directories(vkprobe PRIVATE "${PS2RECOMP_DIR}/ps2xRuntime/include")
    target_link_libraries(vkprobe PRIVATE Vulkan::Vulkan)
    ps2x_add_spirv(vkprobe "${PS2RECOMP_DIR}/ps2xRuntime/shaders/vk/probe.frag")
    add_executable(gsvktest EXCLUDE_FROM_ALL gsvktest.cpp)
    target_link_libraries(gsvktest PRIVATE ps2_runtime)
endif()
