import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import pes6_stats_find as f  # noqa: E402


def dump(shots, held, noise):
    mem = bytearray(0x2000000)
    for team in (0, 1):
        base = f.STATS + team * f.SIZE
        struct.pack_into("<h", mem, base + 0x20, shots[team])
        struct.pack_into("<i", mem, base + 0x40, held[team])
        struct.pack_into("<h", mem, base + 0x60, noise[team])
    return bytes(mem)


def test_a_second_match_leaves_only_the_real_place():
    one = (dump((11, 8), (5400, 4600), (11, 8)), {"remates": (11, 8), "posesion": (54, 46)})
    two = (dump((4, 9), (3000, 7000), (7, 7)), {"remates": (4, 9), "posesion": (30, 70)})
    assert (0x60, "h", "valor") in f.search([one])["remates"]
    both = f.search([one, two])
    assert (0x20, "h", "valor") in both["remates"] and all(off == 0x20 for off, _, _ in both["remates"])
    assert (0x40, "i", "proporción") in both["posesion"]
    assert f.search([one, (two[0], {"faltas": (77, 78)})])["faltas"] == set()
