"""pes6_stats_find.py <volcado> remates=11,8 faltas=3,5 [-- <otro volcado> remates=4,9 faltas=2,2]: dónde guarda el juego un dato del partido.

El volcado es la memoria del juego (32 MB) en el menú del final; los números, los que muestra la pantalla (local,visitante). Busca en el bloque de
cada equipo, que empieza en 0xCBD8E0 y mide 0x2F4 (ahí ya se conoce el marcador, en +8). Con otro partido quedan solo los que calzan en los dos.
La posesión en pantalla es un porcentaje: se busca también como dos cuentas cuya proporción lo da."""
import struct
import sys

STATS, SIZE = 0xCBD8E0, 0x2F4
KINDS = {"B": 1, "h": 2, "i": 4, "f": 4}


def values(mem, team, kind):
    step, base = KINDS[kind], STATS + team * SIZE
    return {off: struct.unpack_from("<" + kind, mem, base + off)[0] for off in range(0, SIZE, step)}


def find(mem, home, away):
    """{(desplazamiento, tipo, "valor" o "proporción")} que da esos dos números."""
    out = set()
    for kind in KINDS:
        a, b = values(mem, 0, kind), values(mem, 1, kind)
        out |= {(off, kind, "valor") for off in a if a[off] == home and b[off] == away}
        if home + away == 100:
            out |= {(off, kind, "proporción") for off in a if a[off] > 0 and b[off] > 0 and a[off] + b[off] > 100 and abs(100 * a[off] / (a[off] + b[off]) - home) <= 1}
    return out


def search(matches):
    """matches: [(memoria, {dato: (local, visitante)})] -> {dato: candidatos que calzan en todos}"""
    names = {n for _, shown in matches for n in shown}
    return {n: set.intersection(*(find(mem, *shown[n]) for mem, shown in matches if n in shown)) for n in sorted(names)}


def main(args):
    matches = []
    while args:
        end = args.index("--") if "--" in args else len(args)
        path, *pairs = args[:end]
        args = args[end + 1:]
        with open(path, "rb") as f:
            mem = f.read()
        if len(mem) < STATS + 2 * SIZE:
            sys.exit(f"{path}: muy corto para ser la memoria del juego")
        matches.append((mem, {k: tuple(map(int, v.split(","))) for k, v in (p.split("=") for p in pairs)}))
    if not matches:
        sys.exit(__doc__)
    for name, found in search(matches).items():
        print(name, "; ".join(f"+0x{off:X} {kind} {how}" for off, kind, how in sorted(found)) or "no está en el bloque del equipo")


if __name__ == "__main__":
    main(sys.argv[1:])
