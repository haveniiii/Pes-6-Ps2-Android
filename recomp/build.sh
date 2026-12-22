#!/bin/sh
# Pipeline completo: ISO del usuario -> build/cmake/pes6
#   sh recomp/build.sh <ISO de PES6 europeo (SLES-54203)> [gen]     `gen`: solo genera el C++, sin compilarlo
set -eu
ISO="$1"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
RT=third_party/PS2Recomp
TOOLS=build/tools
G=build/recomp
ELF=build/disc/SLES_542.03

if [ ! -x $TOOLS/ps2xRecomp/ps2_recomp ] || [ ! -x $TOOLS/ps2xAnalyzer/ps2_analyzer ]; then
    cmake -S $RT -B $TOOLS -DCMAKE_BUILD_TYPE=Release -DPS2X_BUILD_RUNTIME=OFF -DPS2X_BUILD_TEST=OFF \
        -DPS2X_BUILD_STUDIO=OFF -DFETCHCONTENT_SOURCE_DIR_ELFIO="$ROOT/third_party/elfio"
    cmake --build $TOOLS -j8
fi

python3 -I tools/extract_disc.py "$ISO" build/disc
mkdir -p $G
rm -rf $G/ovl
python3 -I recomp/build_overlays.py build/disc $G $TOOLS > $G/overlays.log 2>&1 &
OVL=$!

"$TOOLS/ps2xAnalyzer/ps2_analyzer" $ELF $G/elf_analyzer.toml > $G/analyzer.log 2>&1
# Pasada 1 (sin mapa) solo para conocer los inicios del analizador; pasada 2 con el mapa CSV.
python3 -I recomp/elf_config.py $G/elf_analyzer.toml "$ROOT/$ELF" "$ROOT/$G/pass1/" $G/elf_pass1.toml
rm -rf $G/pass1
"$TOOLS/ps2xRecomp/ps2_recomp" $G/elf_pass1.toml > $G/recomp_pass1.log 2>&1
python3 -I recomp/elf_config.py functions $ELF $G/pass1 $G/elf_functions.csv
rm -rf $G/pass1
python3 -I recomp/elf_config.py $G/elf_analyzer.toml "$ROOT/$ELF" "$ROOT/$G/output/" $G/elf.toml \
    --map "$ROOT/$G/elf_functions.csv"
rm -rf $G/output
"$TOOLS/ps2xRecomp/ps2_recomp" $G/elf.toml > $G/recomp.log 2>&1
# Tabla densa de funciones: se amplía para que quepan los overlays.
python3 -I recomp/elf_config.py widen-table $G/output/register_functions.cpp 0x1000000
wait $OVL || { tail -20 $G/overlays.log; exit 1; }
[ "${2:-}" = gen ] && exit 0

cmake -S recomp -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake --target pes6 -j8
echo "listo: build/cmake/pes6 $ELF \"$ISO\""
