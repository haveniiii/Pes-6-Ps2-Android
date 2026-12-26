"""pes6_mod.py <partida original> <partida cambiada> <OVER.AFS> <mod.zip> <nombre>: arma el .zip de la carpeta mods con lo que cambia entre
las dos partidas de opciones. Van enteros solo los registros tocados (un jugador, la plantilla de un equipo, un club...)."""
import struct
import sys
import zipfile
from pathlib import Path

from pes6_data import BLOCKS, KEY_LEN, decode_save

# (posición, bytes por registro, registros)
RECORDS = [(37116, 124, 5000), (657956, 2, 839), (659635, 32, 140), (664372, 2, 1679), (667730, 64, 140), (677202, 364, 204),
           (751472, 88, 140), (763804, 352, 64), (786332, 544, 140), (876620, 608, 80),
           (911144, 164, 1), (911308, 5184, 50)]


def key_of(over):
    with open(over, "rb") as f:
        f.seek(8 + 8 * 19)
        f.seek(struct.unpack("<I", f.read(4))[0] + 0x38A90)
        return f.read(KEY_LEN)


def changes(old, new):
    """[(posición, bytes)] sin pasar de un bloque a otro; lo que no cae en un registro conocido va de a 4 bytes."""
    left, out = {i for s, n in BLOCKS for i in range(s, s + n // 4 * 4) if old[i] != new[i]}, []
    for start, size, count in RECORDS:
        for at in sorted({start + (i - start) // size * size for i in left if start <= i < start + size * count}):
            end = min([at + size] + [s + n // 4 * 4 for s, n in BLOCKS if s <= at < s + n])
            out.append((at, new[at:end]))
            left -= set(range(at, end))
    out += [(at, new[at:at + 4]) for at in sorted({i // 4 * 4 for i in left})]
    return out


def write(path, name, records, base=None):
    """base: carpeta de una partida de opciones en blanco, para los teléfonos que nunca guardaron una."""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr("mod.txt", f"nombre={name}\nformato=1\n")
        z.writestr("partida.bin", b"PES6MOD1" + b"".join(struct.pack("<II", at, len(b)) + b for at, b in records))
        for f in ("BESLES-54203PES6OPT", "icon.sys", "icon_view") if base else ():
            z.write(Path(base, f), f"base/{f}")


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    key = key_of(sys.argv[3])
    records = changes(*(decode_save(Path(p).read_bytes(), key) for p in sys.argv[1:3]))
    write(sys.argv[4], sys.argv[5], records)
    print(f"{len(records)} registros, {sum(len(b) for _, b in records)} bytes; {Path(sys.argv[4]).stat().st_size} comprimidos")
