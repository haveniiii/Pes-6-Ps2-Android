#!/usr/bin/env python3
"""Inspector mínimo de ELF32 LE (PS2 EE) sin dependencias.

Uso:
    python3 -I elfinfo.py <elf>                 # cabecera, segmentos, secciones, resumen de símbolos
    python3 -I elfinfo.py <elf> syms [filtro]   # lista símbolos FUNC/OBJECT (filtro = subcadena)
"""
import struct
import sys


def parse(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("no es ELF32 little-endian")
    (e_type, e_machine, _, e_entry, e_phoff, e_shoff, e_flags, _, phsz, phn, shsz, shn, shstr) = \
        struct.unpack_from("<HHIIIIIHHHHHH", data, 16)
    phs = [struct.unpack_from("<8I", data, e_phoff + i * phsz) for i in range(phn)]
    shs = [struct.unpack_from("<10I", data, e_shoff + i * shsz) for i in range(shn)]
    strtab_off = shs[shstr][4] if shn else 0

    def cstr(off):
        return data[off:data.index(b"\0", off)].decode("latin-1")

    secs = [(cstr(strtab_off + s[0]), s) for s in shs]
    syms = []
    for name, s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        link_off = shs[s[6]][4]
        for i in range(s[5] // 16):
            st_name, val, size, info, _, shndx = struct.unpack_from("<IIIBBH", data, s[4] + i * 16)
            syms.append((cstr(link_off + st_name), val, size, info & 0xF, info >> 4, shndx))
    return dict(entry=e_entry, machine=e_machine, flags=e_flags, phs=phs, secs=secs, syms=syms)


def main(argv):
    e = parse(argv[1])
    if len(argv) > 2 and argv[2] == "syms":
        flt = argv[3] if len(argv) > 3 else ""
        for n, v, sz, t, b, _ in sorted(e["syms"], key=lambda s: s[1]):
            if t in (1, 2) and flt in n:
                print(f"{v:08x} {sz:7d} {'FUNC' if t == 2 else 'OBJ '} {n}")
        return
    print(f"entry=0x{e['entry']:08x} machine={e['machine']} flags=0x{e['flags']:08x}")
    for p in e["phs"]:
        print(f"PH type={p[0]} off=0x{p[1]:x} vaddr=0x{p[2]:08x} filesz=0x{p[4]:x} memsz=0x{p[5]:x} flags={p[6]}")
    for n, s in e["secs"]:
        if n:
            print(f"SEC {n:20s} addr=0x{s[3]:08x} size=0x{s[5]:x}")
    funcs = [s for s in e["syms"] if s[3] == 2]
    objs = [s for s in e["syms"] if s[3] == 1]
    print(f"símbolos: {len(e['syms'])} total, {len(funcs)} FUNC, {len(objs)} OBJECT")


if __name__ == "__main__":
    main(sys.argv)
