#!/usr/bin/env python3
"""Lee jugadores, equipos y plantillas de PES6 (PS2, SLES-54203). Solo lectura; el mapa está en docs/datos-del-juego.md.

Uso:
    python3 tools/pes6_data.py export <carpeta del disco extraído> <carpeta de salida>
    python3 tools/pes6_data.py compare <carpeta del disco extraído> <BESLES-54203PES6OPT>

La salida sale del juego: no subirla al repo.
"""
import csv
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import afs  # noqa: E402

DEFAULTS = 55  # entrada de 0_TEXT.AFS con jugadores, plantillas y dorsales originales
PLAYER = 124
NATIONAL, CLUBS = 64, 140  # las 7 clásicas están entre las 64
GROUPS = [(0, 57, "Selecciones"), (57, 64, "Selecciones clásicas"), (64, 84, "Inglaterra"), (84, 104, "Francia"),
          (104, 124, "Italia"), (124, 142, "Países Bajos"), (142, 162, "España"), (162, 186, "Otras ligas"),
          (186, 204, "Equipos para crear")]
# (posición en la partida guardada, tamaño) de cada bloque ofuscado; antes de cada uno, a -8, va su suma
BLOCKS = [(5144, 1268), (9544, 4730), (14288, 22816), (37116, 620000), (657956, 93501), (751472, 12320),
          (763804, 147328), (911144, 259364), (1170520, 21032)]
SAVE_SIZE, MAGIC, KEY_LEN = 1191936, 0x7AB3684C, 446
KEY_AT = 0x39A90  # en ovl/memorycard.ovl.elf: un byte por palabra
SAVE_TABLES = (37116, 664372, 667730, 657956, 659635)  # mismo orden que defaults()
POSITIONS = {0: "GK", 2: "CWP", 3: "CBT", 4: "SB", 5: "DM", 6: "WB", 7: "CM", 8: "SM", 9: "AM", 10: "WG", 11: "SS",
             12: "CF"}
ABILITIES = dict(attack=7, defence=8, balance=9, stamina=10, speed=11, accel=12, response=13, agility=14, dribble_acc=15,
                 dribble_speed=16, short_pass_acc=17, short_pass_speed=18, long_pass_acc=19, long_pass_speed=20,
                 shot_acc=21, shot_power=22, shot_tech=23, free_kick=24, swerve=25, heading=26, jump=27, teamwork=28,
                 technique=29, aggression=30, mentality=31, goalkeeping=32)


def unpack(raw):
    """Quita el envoltorio Konami de 32 bytes (con o sin zlib)."""
    if len(raw) < 32 or raw[2] not in (0, 1):
        raise ValueError("no es un envoltorio Konami")
    packed, size = struct.unpack_from("<2I", raw, 4)
    if not raw[2]:
        return raw[32:32 + packed]
    out = zlib.decompress(raw[32:32 + packed])
    if len(out) != size:
        raise ValueError(f"tamaño {len(out)}, se esperaba {size}")
    return out


def unpack_kit(raw):
    """Como unpack(), pero deshace antes el enmascarado de las camisetas (función 0x1B06F0 del juego)."""
    a, b, c, d = struct.unpack_from("<4I", raw, 16)
    w = list(struct.unpack_from("<6I", raw, 32))
    w[0] ^= (c + d) & 0x2DD795AC
    w[1] ^= (d - b) & 0x5D54FC78
    w[3] ^= ((b & 0xF7B5B641) + a) & 0xFFFFFFFF
    w[5] ^= (a - (c & 0x78D50165)) & 0xFFFFFFFF
    return unpack(raw[:32] + struct.pack("<6I", *w) + raw[56:])


def items(container):
    count, table = struct.unpack_from("<2I", container)
    offsets = [*struct.unpack_from(f"<{count}I", container, table), len(container)]
    return [container[a:b] for a, b in zip(offsets, offsets[1:])]


def defaults(disc):
    """[jugadores, plantillas de 23, plantillas de 32, dorsales de 23, dorsales de 32]"""
    path = os.path.join(disc, "0_TEXT.AFS")
    _, offset, size = afs.read_entries(path)[DEFAULTS]
    with open(path, "rb") as f:
        f.seek(offset)
        raw = f.read(size)
    return [unpack(x) for x in items(unpack(raw))[:5]]


def decode_save(raw, key):
    if len(raw) != SAVE_SIZE:
        raise ValueError(f"la partida mide {len(raw)} bytes, se esperaban {SAVE_SIZE}")
    out = bytearray(raw)
    for start, size in BLOCKS:
        words = struct.unpack_from(f"<{size // 4}I", raw, start)
        if sum(words) & 0xFFFFFFFF != struct.unpack_from("<I", raw, start - 8)[0]:
            raise ValueError(f"suma incorrecta en el bloque {start}")
        plain = [(w - key[i % KEY_LEN] & 0xFFFFFFFF) ^ MAGIC for i, w in enumerate(words)]
        struct.pack_into(f"<{len(plain)}I", out, start, *plain)
    return bytes(out)


def encode_save(plain, key):
    """Lo contrario de decode_save: cifra los bloques y rehace sus sumas."""
    out = bytearray(plain)
    for start, size in BLOCKS:
        words = [((v ^ MAGIC) + key[i % KEY_LEN]) & 0xFFFFFFFF for i, v in enumerate(struct.unpack_from(f"<{size // 4}I", plain, start))]
        struct.pack_into(f"<{len(words)}I", out, start, *words)
        struct.pack_into("<I", out, start - 8, sum(words) & 0xFFFFFFFF)
    return bytes(out)


def player(data, index):
    r = data[index * PLAYER:(index + 1) * PLAYER]

    def bits(offset, shift, mask):  # numeración de los editores de PC: relativa a +48, palabra que termina en offset
        return struct.unpack_from("<H", r, 47 + offset)[0] >> shift & mask

    out = {"id": index, "name": r[:32].decode("utf-16le").split("\0")[0],
           "shirt": r[32:48].split(b"\0")[0].decode("latin-1"), "commentary": bits(1, 0, 0xFFFF),
           "position": POSITIONS.get(bits(6, 4, 15), "?"), "foot": "L" if bits(5, 0, 1) else "R",
           "age": bits(65, 9, 31) + 15, "height": bits(41, 0, 63) + 148, "weight": bits(41, 8, 127),
           "nation": bits(65, 0, 127), "face_type": bits(55, 0, 3), "face": bits(53, 5, 511), "hair": bits(45, 0, 0x7FF),
           "skin": bits(41, 6, 3)}
    out.update((k, bits(v, 0, 127)) for k, v in ABILITIES.items())
    return out


def names(disc):
    """Nombre y sigla originales de los 204 equipos; están seguidos en el ejecutable."""
    with open(os.path.join(disc, "SLES_542.03"), "rb") as f:
        exe = f.read()
    start = exe.index(b"Austria\0\0\0\0\0\0\0\0\0AUT\0")
    words = [w for w in exe[start:start + 0x2000].split(b"\0") if w]
    n = NATIONAL + CLUBS
    out = [(words[2 * i].decode(), words[2 * i + 1].decode()) for i in range(n)]
    if out[64] != ("Arsenal", "ASN") or out[203][0] != "Team R":
        raise ValueError("la lista de equipos no está donde se esperaba")
    return out


def squad(tables, team):
    """[(id de jugador, dorsal)]; 23 lugares en selecciones y 32 en clubes."""
    if team < NATIONAL:
        size, ids, numbers, i = 23, tables[1], tables[3], team
    else:
        size, ids, numbers, i = 32, tables[2], tables[4], team - NATIONAL
    who = struct.unpack_from(f"<{size}H", ids, i * size * 2)
    return [(p, n + 1) for p, n in zip(who, numbers[i * size:(i + 1) * size]) if p]


def export(disc, out):
    tables, teams = defaults(disc), names(disc)
    players = [player(tables[0], i) for i in range(1, len(tables[0]) // PLAYER)]
    os.makedirs(out, exist_ok=True)

    def write(name, header, rows):
        with open(os.path.join(out, name), "w", newline="", encoding="utf-8") as f:
            w = csv.writer(f)
            w.writerow(header)
            w.writerows(rows)

    write("jugadores.csv", list(players[0]), [list(p.values()) for p in players])
    group = [g for a, b, g in GROUPS for _ in range(a, b)]
    write("equipos.csv", ["id", "nombre", "sigla", "grupo", "jugadores", "lugares"],
          [[t, *teams[t], group[t], len(squad(tables, t)), 23 if t < NATIONAL else 32] for t in range(len(teams))])
    write("plantillas.csv", ["equipo_id", "equipo", "orden", "dorsal", "jugador_id", "jugador"],
          [[t, teams[t][0], i, n, p, players[p - 1]["name"]] for t in range(len(teams))
           for i, (p, n) in enumerate(squad(tables, t))])
    print(f"{len(players)} jugadores y {len(teams)} equipos en {out}")


def compare(disc, save):
    with open(os.path.join(disc, "ovl", "memorycard.ovl.elf"), "rb") as f:
        f.seek(KEY_AT)
        key = f.read(KEY_LEN)
    with open(save, "rb") as f:
        data = decode_save(f.read(), key)
    for label, table, at in zip(("jugadores", "plantillas 23", "plantillas 32", "dorsales 23", "dorsales 32"),
                                defaults(disc), SAVE_TABLES):
        diff = sum(a != b for a, b in zip(table, data[at:at + len(table)]))
        print(f"{label}: {diff} bytes distintos de {len(table)}")


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("export", "compare"):
        sys.exit(__doc__)
    {"export": export, "compare": compare}[sys.argv[1]](*sys.argv[2:])
