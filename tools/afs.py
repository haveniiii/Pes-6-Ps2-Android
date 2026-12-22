#!/usr/bin/env python3
"""Extractor mínimo de contenedores AFS (PES/WE de PS2).

Formato asumido (verificado en la familia PES 5/6 de PS2):
    +0x00  "AFS\\0"
    +0x04  u32 número de entradas
    +0x08  n * (u32 offset absoluto, u32 tamaño)
    ...    payloads

No hay tabla de nombres utilizable en las versiones de PS2: las entradas se
identifican por índice. En las versiones de PC sí hay nombres (por eso
Kitserver busca "uni000ga.bin"), pero este script no los parsea.

Uso:
    python3 afs.py list    <archivo.afs>
    python3 afs.py extract <archivo.afs> <carpeta_salida>
    python3 afs.py find    <archivo.afs> MWo3
    python3 afs.py selftest
"""

import os
import struct
import sys

MAGIC = b"AFS\0"


def read_entries(path):
    """Devuelve [(indice, offset, tamano)] o lanza ValueError."""
    with open(path, "rb") as f:
        if f.read(4) != MAGIC:
            raise ValueError(f"{path}: no empieza por 'AFS\\0'")
        (count,) = struct.unpack("<I", f.read(4))
        if count > 1_000_000:
            raise ValueError(f"{path}: contador absurdo ({count})")
        entries = []
        for i in range(count):
            raw = f.read(8)
            if len(raw) != 8:
                raise ValueError(f"{path}: tabla truncada en la entrada {i}")
            off, size = struct.unpack("<II", raw)
            entries.append((i, off, size))
    return entries


def iter_payloads(path):
    entries = read_entries(path)
    with open(path, "rb") as f:
        size_file = os.path.getsize(path)
        for i, off, size in entries:
            if off + size > size_file:
                raise ValueError(f"{path}: entrada {i} fuera del archivo")
            f.seek(off)
            yield i, off, size, f.read(size)


def cmd_list(path):
    entries = read_entries(path)
    print(f"{path}: {len(entries)} entradas, {os.path.getsize(path)} bytes")
    for i, off, size in entries[:40]:
        print(f"  {i:5d}  off=0x{off:08x}  size={size}")
    if len(entries) > 40:
        print(f"  ... ({len(entries) - 40} más)")


def cmd_extract(path, outdir):
    os.makedirs(outdir, exist_ok=True)
    n = 0
    for i, _off, _size, data in iter_payloads(path):
        with open(os.path.join(outdir, f"{i:05d}.bin"), "wb") as out:
            out.write(data)
        n += 1
    print(f"extraídas {n} entradas en {outdir}")


def cmd_find(path, magic):
    needle = magic.encode("latin-1")
    hits = 0
    for i, off, size, data in iter_payloads(path):
        pos = data.find(needle)
        if pos != -1:
            hits += 1
            print(f"  entrada {i:5d}  off=0x{off:08x}  size={size}  magic@{pos:#x}")
    print(f"{hits} coincidencias de {magic!r}")


def cmd_selftest():
    import tempfile

    payloads = [b"HELLO" + bytes(11), b"MWo3" + bytes(28), b"WORLD!!!" + bytes(8)]
    header_size = 4 + 4 + 8 * len(payloads)
    offset = header_size
    toc = b""
    for p in payloads:
        toc += struct.pack("<II", offset, len(p))
        offset += len(p)
    blob = MAGIC + struct.pack("<I", len(payloads)) + toc + b"".join(payloads)

    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "test.afs")
        with open(path, "wb") as f:
            f.write(blob)
        got = [(i, data) for i, _o, _s, data in iter_payloads(path)]
        assert got == list(enumerate(payloads)), got
        with open(path, "rb") as f:
            f.seek(4)
            assert struct.unpack("<I", f.read(4))[0] == 3
    print("selftest OK")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    cmd, *args = argv[1:]
    try:
        if cmd == "list" and len(args) == 1:
            cmd_list(args[0])
        elif cmd == "extract" and len(args) == 2:
            cmd_extract(*args)
        elif cmd == "find" and len(args) == 2:
            cmd_find(*args)
        elif cmd == "selftest":
            cmd_selftest()
        else:
            print(__doc__)
            return 1
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
