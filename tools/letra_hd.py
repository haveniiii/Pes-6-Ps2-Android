#!/usr/bin/env python3
"""Convierte la letra de PES6 HD Text en una TTF para los menús de la app (recomp/fonts/letra_hd.ttf).

    pip install fonttools contourpy numpy
    tools/letra_hd.py

Mod PES6 HD Text Original creado por PityCharly.
"""
import struct
import zlib
from pathlib import Path

import numpy as np
from contourpy import contour_generator
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

FONTS = Path(__file__).resolve().parent.parent / "recomp/fonts"
CHARS = [chr(c) for c in (*range(0x20, 0x7F), *range(0xA1, 0x100)) if c != 0xAD]
EM, CELL, BASE = 1024, 64, 52  # celda de 64 píxeles; la línea de base está a 52 del borde de arriba
# El juego la muestra más ancha y con las letras a la misma distancia: ajustado sobre cinco palabras de una captura con el mod. En píxeles.
WIDE, GAP, SPACE = 1.45, 5.5, 26


def read(path):
    """Letra -> cobertura 0..1 de cada píxel. El formato es el de pes6_hdtext.cpp."""
    data = zlib.decompress(path.read_bytes()[32:])
    table, = struct.unpack_from("<I", data, 4)
    out = {}
    for k in range(54):
        count, at = struct.unpack_from("<HxxI", data, table + k * 8)
        for i in range(count):
            code, size, wide, rows, offset = struct.unpack_from("<IHxxBBxxI", data, at + i * 16)
            raw = np.frombuffer(zlib.decompress(data[offset:offset + size]), np.uint8).reshape(rows, wide)
            ink = np.stack([raw >> 4, raw & 15], 2).reshape(rows, wide * 2)
            out[code] = np.where(ink < 8, ink / 7, 0)
    return out


def main():
    source, unit = read(FONTS / "HD_original_font.bin"), EM / CELL
    glyphs, widths, cmap = {".notdef": TTGlyphPen(None).glyph()}, {".notdef": EM // 2}, {}
    for char in CHARS:
        ink = source.get(int.from_bytes(char.encode(), "big"))
        if ink is None:
            continue
        columns = np.flatnonzero(ink.max(0) > .5)
        left, right = (columns[0], columns[-1] + 1) if len(columns) else (0, 0)
        pen, name = TTGlyphPen(None), f"uni{ord(char):04X}"
        for line in contour_generator(z=np.pad(ink, 1)).lines(0.5):  # los huecos salen en sentido contrario al borde
            points = [(round(((x - .5 - left) * WIDE + GAP / 2) * unit), round((BASE - y + .5) * unit)) for x, y in line[:-1]]
            if len(points) < 3:
                continue
            pen.moveTo(points[0])
            for p in points[1:]:
                pen.lineTo(p)
            pen.closePath()
        glyphs[name], cmap[ord(char)] = pen.glyph(), name
        widths[name] = round(((right - left) * WIDE + GAP if len(columns) else SPACE) * unit)
    font = FontBuilder(EM)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    for glyph in glyphs.values():
        glyph.recalcBounds(font.font["glyf"])
    font.setupHorizontalMetrics({n: (w, font.font["glyf"][n].xMin if glyphs[n].numberOfContours else 0) for n, w in widths.items()})
    font.setupHorizontalHeader(ascent=int(BASE * unit), descent=-int((CELL - BASE) * unit))
    font.setupNameTable({"familyName": "PES6 HD Text", "styleName": "Regular",
                         "copyright": "Mod PES6 HD Text Original creado por PityCharly. Basada en Roboto (Apache 2.0)."})
    font.setupOS2(sTypoAscender=int(BASE * unit), sTypoDescender=-int((CELL - BASE) * unit), usWinAscent=int(BASE * unit), usWinDescent=int((CELL - BASE) * unit))
    font.setupPost()
    font.save(FONTS / "letra_hd.ttf")
    print(f"{len(cmap)} letras, {(FONTS / 'letra_hd.ttf').stat().st_size} bytes")


if __name__ == "__main__":
    main()
