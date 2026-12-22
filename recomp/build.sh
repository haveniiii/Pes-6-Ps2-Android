#!/bin/sh
# Pipeline completo: ISO del usuario -> $B/cmake/pes6
#   sh recomp/build.sh "<ruta al ISO de PES6 (SLES_542.03)>"
set -eu
ISO="$1"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
# Árbol local (out/build apunta a la copia vieja de iCloud): ver HANDOFF 7.6.
# PS2RECOMP / PES6_BUILD permiten un árbol paralelo (p. ej. upstream en third_party/PS2Recomp-up -> build-up).
PS2RECOMP=${PS2RECOMP:-third_party/PS2Recomp}
TOOLS=$PS2RECOMP/out/build-local
B=${PES6_BUILD:-build}

python3 -I tools/extract_disc.py "$ISO" build/disc

mkdir -p $B/recomp
"$TOOLS/ps2xAnalyzer/ps2_analyzer" build/disc/SLES_542.03 $B/recomp/elf_analyzer.toml > $B/recomp/analyzer.log 2>&1
# Pasada 1 (sin mapa) solo para conocer los inicios del analizador; pasada 2 con el mapa CSV.
python3 -I recomp/elf_config.py $B/recomp/elf_analyzer.toml \
    "$ROOT/build/disc/SLES_542.03" "$ROOT/$B/recomp/pass1/" $B/recomp/elf_pass1.toml
rm -rf $B/recomp/pass1
"$TOOLS/ps2xRecomp/ps2_recomp" $B/recomp/elf_pass1.toml > $B/recomp/recomp_pass1.log 2>&1
python3 -I recomp/elf_config.py functions build/disc/SLES_542.03 $B/recomp/pass1 $B/recomp/elf_functions.csv
rm -rf $B/recomp/pass1
python3 -I recomp/elf_config.py $B/recomp/elf_analyzer.toml \
    "$ROOT/build/disc/SLES_542.03" "$ROOT/$B/recomp/output/" $B/recomp/elf.toml \
    --map "$ROOT/$B/recomp/elf_functions.csv"
rm -rf $B/recomp/output
"$TOOLS/ps2xRecomp/ps2_recomp" $B/recomp/elf.toml > $B/recomp/recomp.log 2>&1
# PS2Recomp upstream genera una tabla densa de funciones: se amplía para que quepan los overlays.
if grep -q g_ps2RecompiledFunctionTableBase $B/recomp/output/register_functions.cpp; then
    python3 -I recomp/elf_config.py widen-table $B/recomp/output/register_functions.cpp 0x1000000
fi

rm -rf $B/recomp/ovl
python3 -I recomp/build_overlays.py build/disc $B/recomp "$TOOLS"

cmake -S recomp -B $B/cmake -DCMAKE_BUILD_TYPE=Release -DPS2RECOMP_DIR="$ROOT/$PS2RECOMP" -DPES6_GEN_DIR="$ROOT/$B/recomp"
cmake --build $B/cmake --target pes6 -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
echo "listo: $B/cmake/pes6 build/disc/SLES_542.03 \"$ISO\""
