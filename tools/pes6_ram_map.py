"""pes6_ram_map.py <ram> <partida> <OVER.AFS> [--mod mod.zip]: dónde queda en la memoria del juego cada parte de la partida de opciones.

<ram> es la memoria del EE (PS2X_SNAP_DIR y snap.req, 32 MB) y <partida> el archivo de opciones o un .zip de mod con base/. Sirve para llevar
el mod al partido online, que no lee tarjetas (docs/mods.md). Escribe tramos "partida largo memoria copias" y, con --mod, si cada cambio del
mod cae entero dentro de un tramo."""
import argparse
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pes6_data as data  # noqa: E402

BLOCKS = [(5144, 1268), (9544, 4730), (14288, 22816), (37116, 620000), (657956, 93501), (751472, 12320), (763804, 147328), (911144, 259364), (1170520, 21032)]
PROBE = 48
SAVE = "base/BESLES-54203PES6OPT"


def same(a, i, b, j, end):
    """Cuántos bytes coinciden desde a[i] y b[j], sin pasar de a[end]."""
    n, step = 0, 4096
    while i + n < end:
        k = min(step, end - i - n)
        if a[i + n:i + n + k] == b[j + n:j + n + k]:
            n += k
        elif k == 1:
            break
        else:
            step = max(1, k // 2)
    return n


def segments(save, ram, blocks=BLOCKS):
    """[(posición en la partida, largo, dirección, copias)], de los tramos más largos que se encuentran."""
    out = []
    for at, size in blocks:
        p, end = at, at + size // 4 * 4
        floor = at
        while p < end:
            probe = save[p:min(p + PROBE, end)]
            if len(probe) < 16 or len(set(probe)) < 8:  # muy repetido: estaría en cualquier parte
                p += 4
                continue
            hits, j = [], ram.find(probe)
            while j >= 0 and len(hits) < 64:
                hits.append((same(save, p, ram, j, end), j))
                j = ram.find(probe, j + 1)
            if not hits:
                p += 4
                continue
            n, j = max(hits)
            copies = sum(m == n for m, _ in hits)
            back = 0
            while p - back > floor and j - back > 0 and save[p - back - 1] == ram[j - back - 1]:
                back += 1
            out.append((p - back, n + back, j - back, copies))
            p = floor = p + n
    return out


def save_key(over):
    """La clave de la partida, del archivo 19 de OVER.AFS (memorycard.ovl), como en recomp/mods.h."""
    with open(over, "rb") as f:
        f.seek(8 + 8 * 19)
        f.seek(struct.unpack("<I", f.read(4))[0] + 0x38A90)
        return f.read(data.KEY_LEN)


def changes(blob):
    at = 8
    while at < len(blob):
        to, n = struct.unpack_from("<II", blob, at)
        yield to, n
        at += 8 + n


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("ram", type=Path), ap.add_argument("save", type=Path), ap.add_argument("over", type=Path), ap.add_argument("--mod", type=Path)
    a = ap.parse_args()
    raw = zipfile.ZipFile(a.save).read(SAVE) if a.save.suffix == ".zip" else a.save.read_bytes()
    save = data.decode_save(raw, save_key(a.over))
    ram = a.ram.read_bytes()
    found = segments(save, ram)
    for at, n, addr, copies in found:
        print("%8d %7d 0x%07X %d  delta %d" % (at, n, addr, copies, addr - at))
    if a.mod:
        missing = [(to, n) for to, n in changes(zipfile.ZipFile(a.mod).read("partida.bin")) if not any(s <= to and to + n <= s + k for s, k, _, _ in found)]
        print("cambios fuera de los tramos: %d" % len(missing), missing[:20])


if __name__ == "__main__":
    main()
