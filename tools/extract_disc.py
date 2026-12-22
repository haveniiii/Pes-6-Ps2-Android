#!/usr/bin/env python3
"""Extrae del ISO de PES6 el ELF y los overlays (como ELF) con un manifiesto.

Uso:
    python3 -I tools/extract_disc.py "<ruta ISO>" build/disc
"""
import hashlib
import json
import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import afs  # noqa: E402
import ovl  # noqa: E402

ELF_NAME = "SLES_542.03"
ELF_SHA1 = "ea3bad52bcc53acc5f007d0d286644245946260c"
OVER_SHA1 = "14c351d2805b2072887ea4b044af92419f03bd6d"
NETWORK = {"netlib.ovl", "lobby.ovl", "connect.ovl", "https.ovl"}  # el online de Konami ya no existe
RAM_END = 0x02000000  # 32 MB retail; lo que carga más arriba es resto de devkit


def ram_safe_elf(data):
    """PT_LOAD vacíos (filesz=0) por encima de los 32 MB -> PT_NULL.

    SLES_542.03 reserva en 0x03000000 la ranura de filelist.ovl (resto de devkit) y el
    cargador de ps2xRuntime rechaza todo el ELF por ese segmento. No se pierde ningún byte.
    """
    out = bytearray(data)
    phoff, = struct.unpack_from("<I", out, 28)
    phentsize, phnum = struct.unpack_from("<HH", out, 42)
    for i in range(phnum):
        o = phoff + i * phentsize
        p_type, _, vaddr, _, filesz, memsz = struct.unpack_from("<6I", out, o)
        if p_type == 1 and vaddr + memsz > RAM_END:
            if filesz:
                raise ValueError(f"segmento {i} con datos fuera de la RAM (vaddr={vaddr:#x})")
            struct.pack_into("<I", out, o, 0)
    return bytes(out)


def check_sha1(path, want):
    with open(path, "rb") as f:
        got = hashlib.sha1(f.read()).hexdigest()
    if got != want:
        sys.exit(f"{path}: SHA-1 {got}, se esperaba {want} (PES6 europeo, SLES-54203). ISO equivocada o dañada.")


def extract_overlays(afs_path, out_dir):
    entries = afs.read_entries(afs_path)  # ValueError con la ruta si no es AFS
    os.makedirs(out_dir, exist_ok=True)
    manifest = []
    with open(afs_path, "rb") as f:
        for idx, off, size in entries:
            f.seek(off)
            raw = f.read(size)
            try:
                ov = ovl.parse_overlay(raw)
            except ValueError as e:
                raise ValueError(f"{afs_path}: entrada {idx}: {e}") from None
            with open(os.path.join(out_dir, ov.name + ".elf"), "wb") as o:
                o.write(ovl.overlay_to_elf(ov))
            manifest.append({
                "index": idx, "id": ov.id, "name": ov.name, "load": ov.load,
                "text": ov.text, "data": ov.data, "bss": ov.bss,
                "init_start": ov.init_start, "init_end": ov.init_end,
                "sha256": hashlib.sha256(raw).hexdigest(),
                "code_off": ovl.code_off(ov),
                "recompile": ov.load < RAM_END and ovl.code_off(ov) is not None and ov.name not in NETWORK,
            })
    return manifest


def main(iso, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    subprocess.run(["bsdtar", "-xf", iso, "-C", out_dir, ELF_NAME, "OVER.AFS"], check=True)
    elf = os.path.join(out_dir, ELF_NAME)
    check_sha1(elf, ELF_SHA1)
    check_sha1(os.path.join(out_dir, "OVER.AFS"), OVER_SHA1)
    # Resto del disco: el runtime resuelve cdrom0:\ contra el directorio del ELF (sceOpen de CRI/SRD).
    # -k: no reescribe lo ya extraído (2 GB) en cada build.
    subprocess.run(["bsdtar", "-xkf", iso, "-C", out_dir], check=True)
    with open(elf, "rb") as f:
        orig = f.read()
    os.chmod(elf, 0o644)  # bsdtar respeta los permisos del ISO (solo lectura)
    with open(elf, "wb") as f:  # lo que ejecuta el runtime; el original sigue en el ISO
        f.write(ram_safe_elf(orig))
    m = extract_overlays(os.path.join(out_dir, "OVER.AFS"), os.path.join(out_dir, "ovl"))
    with open(os.path.join(out_dir, "manifest.json"), "w") as f:
        json.dump(m, f, indent=1)
    print(f"{len(m)} overlays ({sum(e['recompile'] for e in m)} a recompilar) -> {out_dir}/ovl, manifest.json escrito")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
