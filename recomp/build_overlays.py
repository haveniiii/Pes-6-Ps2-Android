#!/usr/bin/env python3
"""Recompila los overlays MWo3 de PES6 con PS2Recomp, uno por imagen.

PS2Recomp v0.4 no soporta overlays (ver docs/build-elf21117.md y la ruling de Task 4):
  1. mapa de funciones CSV por overlay con nombres '<prefijo>f_<addr>' (no automáticos),
  2. ps2_analyzer + ps2_recomp sobre el ELF del overlay (tools/ovl.py),
  3. register_functions.cpp -> tabla estática 'pes6_ovl_image_<id>' que usa OverlayManager.

Uso:
    python3 -I recomp/build_overlays.py build/disc build/recomp third_party/PS2Recomp/out/build
"""
import json
import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HDR = 0x40
JR_RA = 0x03E00008


def _w(b, o):
    return struct.unpack_from("<I", b, o)[0]


def _is_prologue(w):
    return (w & 0xFFFF8000) == 0x27BD8000  # addiu $sp,$sp,-N


def _jal_targets(code, base):
    out = set()
    for o in range(0, len(code) - 3, 4):
        w = _w(code, o)
        if w >> 26 == 3:
            out.add(((base + o + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
    return out


def jal_targets(code, base):
    """Destinos de todos los jal de un bloque de código (para alimentar 'extra' de otras imágenes)."""
    return _jal_targets(code, base)


def find_function_starts(code, code_lo, data, extra):
    """Inicios de función en [code_lo, code_lo+len(code)).

    - code_lo siempre;
    - destinos de jal del propio código;
    - prólogo 'addiu sp,sp,-N' justo tras un retorno ('jr ra' o tail call 'j') + delay slot (+ nops);
    - punteros (palabras de `data` o pares lui+addiu/ori del código) que caen en un prólogo o justo
      tras un retorno: callbacks, incluidas hojas sin marco de pila;
    - `extra` (jal desde otras imágenes) solo si es plausible: prólogo o justo tras un retorno.
      Un jal a una ranura compartida puede ser de OTRO overlay; por eso no se acepta a ciegas.
    """
    hi = code_lo + len(code)
    inr = lambda a: code_lo <= a < hi and a % 4 == 0  # noqa: E731
    word = lambda a: _w(code, a - code_lo)  # noqa: E731

    after_ret = set()
    for o in range(0, len(code) - 7, 4):
        w = _w(code, o)
        if w == JR_RA or w >> 26 == 2:  # jr ra | j (tail call)
            a = code_lo + o + 8
            while a < hi and word(a) == 0:
                a += 4
            if a < hi:
                after_ret.add(a)
    plausible = lambda a: inr(a) and (_is_prologue(word(a)) or a in after_ret)  # noqa: E731

    starts = {code_lo}
    starts |= {a for a in _jal_targets(code, code_lo) if inr(a)}
    starts |= {a for a in after_ret if _is_prologue(word(a))}
    # trampoline `j X` right after a return: reached only by a pointer the scan misses (select.ovl 0x8814b0,
    # picking a country in the International Cup froze the game); it is the only such case in the disc.
    starts |= {a for a in after_ret if word(a) >> 26 == 2}
    pointers = _data_words(data) | _code_pointers(code)
    starts |= {a for a in pointers if plausible(a)}
    starts |= {a for a in extra if plausible(a)}
    starts |= {a for a in _j_targets(code, code_lo) if plausible(a)}  # tail calls
    starts |= delay_slot_returns(code, code_lo, starts)
    return sorted(starts)


def _falls_through_after_slot(w):
    """jal/jalr (the callee returns past the delay slot) or a conditional branch (not taken, it goes on)."""
    op = w >> 26
    return (op == 3 or (op == 0 and (w & 0x3F) == 9) or 4 <= op <= 7 or 0x14 <= op <= 0x17 or op == 1
            or (op in (0x11, 0x12) and (w >> 21) & 0x1F == 8))


def delay_slot_returns(code, code_lo, starts):
    """A start in the delay slot of a call or conditional branch splits that instruction from where it
    continues: the code goes on at start+4 from the previous function, so start+4 must be an entry too.
    (fn_00242760 ended in `jal` with its delay slot at 0x242bfc, a start: returning to 0x242c00 found no
    entry and killed the main thread in a match.)"""
    hi = code_lo + len(code)
    out = set()
    for a in starts:
        if code_lo <= a - 4 and a + 4 < hi and _falls_through_after_slot(_w(code, a - 4 - code_lo)):
            out.add(a + 4)
    return out


def _data_words(data):
    return {_w(data, o) for o in range(0, len(data) - 3, 4)}


def _j_targets(code, base):
    out = set()
    for o in range(0, len(code) - 3, 4):
        w = _w(code, o)
        if w >> 26 == 2:
            out.add(((base + o + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
    return out


def _code_pointers(code, window=16):
    """Constantes de 32 bits armadas con lui rX,hi + addiu/ori rY,rX,lo (hasta `window` instrucciones)."""
    out, hi = set(), {}
    for i in range(0, len(code) - 3, 4):
        w = _w(code, i)
        op, rs, rt, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        if op == 0x0F:  # lui
            hi[rt] = (imm << 16, i)
        elif op in (0x09, 0x0D) and rs in hi and i - hi[rs][1] <= window * 4:  # addiu | ori
            lo = (imm - 0x10000 if imm & 0x8000 else imm) if op == 0x09 else imm
            out.add((hi[rs][0] + lo) & 0xFFFFFFFF)
    return out


def functions_csv(starts, code_hi, prefix):
    rows = ["Name,Start,End,Size"]
    for a, b in zip(starts, starts[1:] + [code_hi]):
        rows.append(f"{prefix}f_{a:06x},{a:#x},{b:#x},{b - a}")
    return "\n".join(rows) + "\n"


# libmpeg/libipu: el runtime trae sustitutos parciales (y con direcciones de otro juego) que nunca decodifican;
# el código del disco corre bien sobre el IPU emulado (ps2_ipu.cpp).
VIDEO_STUB = re.compile(r"_?sce(Mpeg|Ipu)")


def patch_config(toml_text, input_path, output_dir, csv_path):
    out = re.sub(rf'(?m)^\s*"{VIDEO_STUB.pattern}\w*@0x\w+",\n', "", toml_text)
    for key, val in (("input", input_path), ("output", output_dir), ("ghidra_output", csv_path)):
        out, n = re.subn(rf'(?m)^{key}\s*=\s*".*"$', f'{key} = "{val}"', out, count=1)
        if n != 1:
            raise ValueError(f"config sin clave '{key}'")
    return out


_REG = re.compile(r"runtime\.registerFunction\((0x[0-9a-fA-F]+),\s*([A-Za-z_][A-Za-z0-9_]*)\);")


# PS2Recomp upstream: tabla densa `g_ps2RecompiledFunctionTable[i] = fn; // 0xADDR` (incluye puntos de reanudación)
_DENSE = re.compile(r"g_ps2RecompiledFunctionTable\[\d+\]\s*=\s*([A-Za-z_][A-Za-z0-9_]*);\s*//\s*(0x[0-9a-fA-F]+)")


def table_cpp(register_cpp, ovl_id, lo, hi):
    regs = [(int(a, 16), n) for a, n in _REG.findall(register_cpp)]
    regs += [(int(a, 16), n) for n, a in _DENSE.findall(register_cpp)]
    if not regs:
        raise ValueError(f"overlay {ovl_id}: register_functions.cpp sin registros")
    bad = [hex(a) for a, _ in regs if not lo <= a < hi]
    if bad:
        raise ValueError(f"overlay {ovl_id}: direcciones fuera de [{lo:#x},{hi:#x}): {bad[:5]}")
    body = ",\n".join(f"    {{{a:#x}u, {n}}}" for a, n in regs)
    return (
        '#include "ps2_recompiled_functions.h"\n#include "pes6_overlays.h"\n\n'
        f"static const pes6::OvlFn kFns[] = {{\n{body}\n}};\n\n"
        f"extern const pes6::OvlImage pes6_ovl_image_{ovl_id} = "
        f"{{{ovl_id}u, {lo:#x}u, {hi:#x}u, kFns, {len(regs)}u}};\n"
    )


def images_cpp(ids, empty=()):
    """`empty`: (id, lo, hi) de los overlays sin código recompilado; al cargarse desalojan a los que pisan."""
    if not ids:
        raise ValueError("sin overlays")
    decl = "".join(f"extern const pes6::OvlImage pes6_ovl_image_{i};\n" for i in sorted(ids))
    decl += "".join(f"extern const pes6::OvlImage pes6_ovl_image_{i} = {{{i}u, {lo:#x}u, {hi:#x}u, nullptr, 0u}};\n"
                    for i, lo, hi in empty)
    ids = sorted([*ids, *(e[0] for e in empty)])
    refs = ", ".join(f"&pes6_ovl_image_{i}" for i in ids)
    return ('#include "pes6_overlays.h"\n\n' + decl +
            f"\nextern const pes6::OvlImage *const pes6_all_overlay_images[] = {{{refs}}};\n"
            f"extern const size_t pes6_all_overlay_images_count = {len(ids)};\n")


def empty_ranges(manifest):
    return [(e["id"], e["load"], e["load"] + HDR + e["text"] + e["data"] + e["bss"])
            for e in manifest if not e["recompile"] and e["load"] < 0x02000000]


def plan_jobs(manifest, elf_dir, out_dir):
    jobs = []
    for e in manifest:
        if not e["recompile"]:
            continue
        lo = e["load"]
        jobs.append({
            "id": e["id"], "name": e["name"], "prefix": f"ovl{e['id']}_",
            "code": (lo + e["code_off"], lo + HDR + e["text"]),
            "image": (lo, lo + HDR + e["text"] + e["data"] + e["bss"]),
            "elf": os.path.join(elf_dir, e["name"] + ".elf"),
            "out": os.path.join(out_dir, f"ovl_{e['id']}") + os.sep,
        })
    return jobs


def code_end(img, base):
    """Fin del código: tras el último `jr ra` + delay slot (lo que sigue son datos)."""
    for o in range(len(img) - 8, -1, -4):
        if _w(img, o) == JR_RA:
            return base + o + 8
    raise ValueError("sin 'jr ra' en la imagen")


def outside_references(code, base):
    """Lo que el código de una imagen puede invocar en otra: jal, saltos de cola `j` y punteros lui+addiu.
    (La pausa del partido es `j 0x99d3c0` de training_free a game: sin entrada, moría el hilo principal.)"""
    return jal_targets(code, base) | _j_targets(code, base) | _code_pointers(code)


def resident_targets(elf, base):
    """Destinos de jal y j de todo el código del residente: las tablas de stubs (`j x; nop...`) entran
    a funciones de overlay que nadie más llama (bug 003, 0x264B20 -> 0xB5A6A0)."""
    code = elf[:code_end(elf, base) - base]
    return jal_targets(code, base) | _j_targets(code, base)


def _elf_load(path):
    with open(path, "rb") as f:
        d = f.read()
    phoff = _w(d, 28)
    _, off, vaddr, _, filesz = struct.unpack_from("<5I", d, phoff)
    return vaddr, d[off:off + filesz]


def main(disc_dir, out_root, tools_build):
    with open(os.path.join(disc_dir, "manifest.json")) as f:
        manifest = json.load(f)
    jobs = plan_jobs(manifest, os.path.join(disc_dir, "ovl"), os.path.join(out_root, "ovl"))
    analyzer = os.path.join(tools_build, "ps2xAnalyzer", "ps2_analyzer")
    recomp = os.path.join(tools_build, "ps2xRecomp", "ps2_recomp")

    # llamadas, saltos de cola y punteros desde el residente y desde todos los overlays
    base, elf = _elf_load(os.path.join(disc_dir, "SLES_542.03"))
    extra = resident_targets(elf, base) | _code_pointers(elf[:code_end(elf, base) - base])
    images = {}
    for j in jobs:
        vaddr, img = _elf_load(j["elf"])
        images[j["id"]] = (vaddr, img)
        extra |= outside_references(img[j["code"][0] - vaddr:j["code"][1] - vaddr], j["code"][0])
        extra |= _data_words(img[j["code"][1] - vaddr:])
    # tablas de callbacks del residente que apuntan a funciones de overlay (p. ej. 0xBC2E50 de game)
    extra |= _data_words(elf[code_end(elf, base) - base:])

    def recompile(j):
        vaddr, img = images[j["id"]]
        c0, c1 = j["code"]
        code = img[c0 - vaddr:c1 - vaddr]
        data = img[c1 - vaddr:]
        starts = find_function_starts(code, c0, data, extra)
        os.makedirs(j["out"], exist_ok=True)
        csv = j["out"].rstrip(os.sep) + ".csv"
        with open(csv, "w") as f:
            f.write(functions_csv(starts, c1, j["prefix"]))
        toml = j["out"].rstrip(os.sep) + ".toml"
        subprocess.run([analyzer, j["elf"], toml], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        with open(toml) as f:
            cfg = patch_config(f.read(), os.path.abspath(j["elf"]), os.path.abspath(j["out"]), os.path.abspath(csv))
        with open(toml, "w") as f:
            f.write(cfg)
        log = j["out"].rstrip(os.sep) + ".log"
        with open(log, "w") as lf:
            subprocess.run([recomp, toml], check=True, stdout=lf, stderr=subprocess.STDOUT)
        reg = os.path.join(j["out"], "register_functions.cpp")
        with open(reg) as f:
            cpp = table_cpp(f.read(), j["id"], *j["image"])
        os.remove(reg)
        with open(os.path.join(j["out"], f"pes6_ovl_table_{j['id']}.cpp"), "w") as f:
            f.write(cpp)
        print(f"{j['name']:24s} id={j['id']:2d} starts={len(starts):6d}", flush=True)
        return j["name"], len(starts)

    # Cada imagen es independiente: la mayor primero para que no quede sola al final.
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
        summary = list(ex.map(recompile, sorted(jobs, key=lambda j: j["code"][0] - j["code"][1])))
    with open(os.path.join(out_root, "ovl", "pes6_ovl_images.cpp"), "w") as f:
        f.write(images_cpp([j["id"] for j in jobs], empty_ranges(manifest)))
    return summary


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
