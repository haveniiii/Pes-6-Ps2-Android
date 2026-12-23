#!/usr/bin/env python3
"""Config de ps2_recomp para SLES_542.03 a partir de la que genera ps2_analyzer.

- Rutas absolutas (el analizador las deja relativas al cwd).
- Lista `skip` vacía: las 260 funciones que el analizador salta por heurística son 165 falsos
  "self-modifying" (el ELF es un único segmento RWX: cualquier sw a una global cuenta), 93 por
  E/S de hardware (el runtime enruta MMIO en READ/WRITE) y 3 por MMI compleja (soportada).
- `stubs` opcionales (`handler@0xADDR`) para enlazar funciones del SDK con el runtime.
- Mapa de funciones CSV (`ghidra_output`): el analizador no ve las funciones que solo se usan por
  puntero (callbacks de printf, hilos...) y estira algunas hasta los datos (.cpp de 1,7 GB). El mapa
  une sus inicios con los heurísticos de build_overlays y corta el código en el último `jr ra`.

Uso:
  python3 -I recomp/elf_config.py <analyzer.toml> <elf> <outdir/> <salida.toml> [--map csv] [stub ...]
  python3 -I recomp/elf_config.py functions <elf> <salida_ps2_recomp_previa/> <salida.csv>
"""
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # -I quita el dir del script
from build_overlays import JR_RA, VIDEO_STUB, _code_pointers, _elf_load, _j_targets, code_end, delay_slot_returns, find_function_starts, jal_targets, plan_jobs  # noqa: E402

BASE = 0x100000  # SLES_542.03: un único PT_LOAD RWX con texto y datos


def _set_list(text, key, items):
    body = "".join(f'  "{i}",\n' for i in items)
    out, n = re.subn(rf"(?ms)^{key} = \[(?:\]|\n.*?^\])", f"{key} = [\n{body}]", text, count=1)  # `[]` o multilínea
    if n != 1:
        raise ValueError(f"config sin lista '{key}'")
    return out


def make_config(toml_text, elf, out_dir, stubs=(), ghidra_map=""):
    out = toml_text
    for key, val in (("input", elf), ("output", out_dir), ("ghidra_output", ghidra_map)):
        out, n = re.subn(rf'(?m)^{key}\s*=\s*".*"$', f'{key} = "{val}"', out, count=1)
        if n != 1:
            raise ValueError(f"config sin clave '{key}'")
    out = _set_list(out, "skip", [])
    # Mismo falso positivo como parche: el analizador cambia esos `sw` a globales por NOP (0x158284 guarda
    # la prioridad del hilo idle; sin él se crea con prioridad 0 y acapara la CPU).
    out = re.sub(r"(?m)^\s*\{[^}\n]*\}\s*,?\s*# Potential self-modifying code\n", "", out)
    # Se conservan los stubs del analizador (upstream: sce-symbol-scanner, `handler@0xADDR`).
    m = re.search(r"(?ms)^stubs = \[\n(.*?)^\]", out)
    found = re.findall(r'"([^"]+)"', m.group(1)) if m else []
    # Salvo los constructores de paquetes (sceGifPk*/sceVif1Pk*): el juego trae el resto de libpkt y mezclar
    # su código con la versión HLE descuadra los tamaños (DMA con qwords sobrantes que el VIF lee como comandos).
    found = [s for s in found if not re.match(r"sce(Gif|Vif[01])Pk", s)]
    # Ni sceSd*: PES6 inicia libsd con sceSdRemote(rSdInit) y el stub contesta sin avisar al IOP (la SPU2
    # queda sin arrancar y la carga de sonido no termina). El código del juego llama por RPC a SDRDRV.IRX.
    found = [s for s in found if not s.startswith("sceSd")]
    found = [s for s in found if not VIDEO_STUB.match(s)]
    out = _set_list(out, "stubs", list(dict.fromkeys(found + list(stubs))))
    return out


def stub_table_starts(code, base):
    """Tablas de stubs `j x; nop; nop; nop` cada 16 bytes: cada entrada es una función que se llama por
    puntero (bug 006, 0x264D60). Solo rachas de ≥2: un stub suelto puede ser un salto de cola + relleno."""
    stubs = [base + o for o in range(-base % 16, len(code) - 15, 16)
             if code[o + 3] >> 2 == 2 and code[o + 4:o + 16] == bytes(12)]
    s = set(stubs)
    return {a for a in stubs if a - 16 in s or a + 16 in s}


def functions_csv(img, base, entry, known, extra=frozenset(), pointers=frozenset()):
    """CSV Name,Start,End,Size: inicios del analizador (`known`) ∪ heurísticos, en [entry, fin de código).
    `extra`: destinos de jal desde los overlays (funciones del residente que solo ellos llaman).
    `pointers`: constantes que arman los overlays; solo cuentan si caen donde puede empezar una función."""
    end = code_end(img, base)
    starts = set(find_function_starts(img[entry - base:end - base], entry, img[end - base:],
                                     set(extra) | set(pointers)))
    starts |= {a for a in known if entry <= a < end}
    # Un salto desde otra imagen solo puede caer en una entrada real, aunque sea a media función.
    starts |= {a for a in extra if entry <= a < end and a % 4 == 0}
    starts |= stub_table_starts(img[entry - base:end - base], entry)
    starts |= delay_slot_returns(img[entry - base:end - base], entry, starts)
    starts = sorted(starts)
    rows = ["Name,Start,End,Size"]
    for a, b in zip(starts, starts[1:] + [end]):
        rows.append(f"fn_{a:08X},{a:#x},{b:#x},{b - a}")
    return "\n".join(rows) + "\n"


def overlay_references(disc_dir):
    """(destinos de jal y j, punteros armados en el código) de todos los overlays del disco."""
    path = os.path.join(disc_dir, "manifest.json")
    if not os.path.exists(path):
        return set(), set()
    with open(path) as f:
        jobs = plan_jobs(json.load(f), os.path.join(disc_dir, "ovl"), "")
    out, pointers = set(), set()
    for j in jobs:
        vaddr, img = _elf_load(j["elf"])
        code = img[j["code"][0] - vaddr:j["code"][1] - vaddr]
        out |= jal_targets(code, j["code"][0]) | _j_targets(code, j["code"][0])
        pointers |= _code_pointers(code)
    return out, pointers


def widen_table(register_cpp, end):
    """Tabla densa de PS2Recomp upstream: amplía su fin hasta `end` (+ la base) para que los overlays
    registren sus funciones en ella. La base no cambia, así que los índices generados siguen valiendo."""
    m = re.search(r"g_ps2RecompiledFunctionTableBase = (0x[0-9a-fA-F]+)u;", register_cpp)
    if not m:
        raise ValueError("register_functions.cpp sin tabla densa")
    base = int(m.group(1), 16)
    slots = (end - (base & ~0xFFFFF)) >> 2
    out = re.sub(r"(TableEnd = )0x[0-9a-fA-F]+u;", rf"\g<1>{base + (slots << 2):#x}u;", register_cpp)
    out = re.sub(r"(TableSlotCount = )\d+u;", rf"\g<1>{slots}u;", out)
    return re.sub(r"(g_ps2RecompiledFunctionTable\[)\d+u\]", rf"\g<1>{slots}u]", out)


def load_image(elf_bytes):
    """Primer PT_LOAD con datos: (bytes, vaddr, entry)."""
    entry, phoff = struct.unpack_from("<II", elf_bytes, 0x18)
    phnum = struct.unpack_from("<H", elf_bytes, 0x2C)[0]
    for i in range(phnum):
        p_type, off, vaddr, _, filesz = struct.unpack_from("<5I", elf_bytes, phoff + i * 32)
        if p_type == 1 and filesz:
            return elf_bytes[off:off + filesz], vaddr, entry
    raise ValueError("ELF sin PT_LOAD con datos")


def known_starts(recomp_out):
    """Inicios de función de una pasada previa de ps2_recomp (nombres sub_XXXXXXXX_0x...cpp)."""
    return {int(m.group(1), 16) for f in os.listdir(recomp_out) if (m := re.match(r"sub_([0-9A-F]{8})_0x", f))}


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "widen-table":
        with open(sys.argv[2]) as f:
            text = widen_table(f.read(), int(sys.argv[3], 0))
        with open(sys.argv[2], "w") as f:
            f.write(text)
        sys.exit(0)
    if len(sys.argv) == 5 and sys.argv[1] == "functions":
        _, _, elf, prev_out, dst = sys.argv
        with open(elf, "rb") as f:
            img, base, entry = load_image(f.read())
        assert base == BASE, hex(base)
        with open(dst, "w") as f:
            f.write(functions_csv(img, base, entry, known_starts(prev_out),
                                  *overlay_references(os.path.dirname(elf))))
        sys.exit(0)
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    src, elf, out_dir, dst, *rest = sys.argv[1:]
    ghidra_map = ""
    if rest[:1] == ["--map"]:
        ghidra_map, rest = rest[1], rest[2:]
    with open(src) as f:
        cfg = make_config(f.read(), elf, out_dir, rest, ghidra_map)
    with open(dst, "w") as f:
        f.write(cfg)
