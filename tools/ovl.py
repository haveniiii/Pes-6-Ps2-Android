#!/usr/bin/env python3
"""Overlays MWo3 de PES6 (PS2): parseo y conversión a ELF32 MIPS.

Cabecera (0x40 bytes; `text` cuenta desde +0x40, pero el código empieza en +0x80 tras un relleno de ceros):
    +0x00 "MWo3"  +0x04 id  +0x08 load  +0x0C text  +0x10 data  +0x14 bss
    +0x18 init_start  +0x1C init_end  +0x20 nombre ASCII (NUL)
Después vienen text + data; el resto de la entrada AFS es padding.

La entrada se carga tal cual EN `load`: la cabecera ocupa load..load+0x3F y el código
empieza en load+0x80 (verificado en los 37 overlays de SLES_542.03: init_start = load+0x40+text+data).
El juego lee la cabecera en RAM.
"""
import struct
from dataclasses import dataclass

HDR = 0x40


@dataclass
class Overlay:
    id: int
    load: int
    text: int
    data: int
    bss: int
    init_start: int
    init_end: int
    name: str
    body: bytes
    header: bytes = b""


def parse_overlay(raw: bytes) -> Overlay:
    if len(raw) < HDR or raw[:4] != b"MWo3":
        raise ValueError("no es un overlay MWo3")
    id_, load, text, data, bss, i0, i1 = struct.unpack_from("<7I", raw, 4)
    if len(raw) < HDR + text + data:
        raise ValueError(f"overlay truncado: declara {text + data:#x} bytes y hay {len(raw) - HDR:#x}")
    name = raw[0x20:HDR].split(b"\0")[0].decode("ascii")
    return Overlay(id_, load, text, data, bss, i0, i1, name, raw[HDR:HDR + text + data], raw[:HDR])


def code_off(ov: Overlay):
    """Offset desde `load` de la primera instrucción: el enlazador de PES6 rellena con ceros de 0x40 a 0x80.
    None si el texto es todo ceros (overlay de solo datos)."""
    for o in range(0, ov.text - 3, 4):
        if ov.body[o:o + 4] != b"\0\0\0\0":
            return HDR + o
    return None


def code_start(ov: Overlay) -> int:
    return ov.load + (code_off(ov) or HDR)


def overlay_to_elf(ov: Overlay) -> bytes:
    """ELF32 LE, EM_MIPS, un PT_LOAD RWX en `load` con cabecera+text+data; BSS en memsz."""
    ehsize, phsize, off = 52, 32, 0x1000  # body alineado a página, como el ELF residente
    image = ov.header + ov.body
    filesz = len(image)
    eh = b"\x7fELF\x01\x01\x01" + b"\0" * 9
    eh += struct.pack("<HHIIIIIHHHHHH", 2, 8, 1, code_start(ov), ehsize, 0, 0, ehsize, phsize, 1, 40, 0, 0)
    ph = struct.pack("<8I", 1, off, ov.load, ov.load, filesz, filesz + ov.bss, 7, 0x10)
    return (eh + ph).ljust(off, b"\0") + image
