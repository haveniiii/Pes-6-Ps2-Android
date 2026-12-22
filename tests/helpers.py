"""Datos sintéticos para los tests: nunca se usan archivos del juego."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))


def make_mwo3(id, load, text, data, bss, name, pad=0):
    """Overlay MWo3 de PES6: cabecera de 0x40 + text + data + padding."""
    hdr = b"MWo3" + struct.pack("<7I", id, load, len(text), len(data), bss, 0, 0)
    hdr += name.encode("ascii").ljust(0x20, b"\0")
    assert len(hdr) == 0x40
    return hdr + text + data + b"\0" * pad


def make_afs(entries):
    """AFS: 'AFS\\0', contador, tabla (offset, size), payloads alineados a 0x800."""
    off = 0x800
    toc, body = [], b""
    for e in entries:
        toc.append((off + len(body), len(e)))
        body += e + b"\0" * (-len(e) % 0x800)
    head = b"AFS\0" + struct.pack("<I", len(entries)) + b"".join(struct.pack("<II", *t) for t in toc)
    return head.ljust(off, b"\0") + body
