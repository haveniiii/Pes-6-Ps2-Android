import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from online_soak import differ


def line(vblank, ram):
    return b"[statehash] vblank=%d cycle=%d ram=%s spr=0\n" % (vblank, vblank * 10, ram)


def test_differ_ignores_what_each_side_does_alone():
    saved, back = b"[net] pausa guardada: turno=9 vblank=350 ciclo=1\n", b"[online] pausa: de vuelta, cambios del local 1\n"
    a = line(300, b"aa") + saved + line(600, b"b1") + line(900, b"b2") + back + line(600, b"cc")
    b = line(300, b"aa") + saved + line(600, b"d1") + back + line(600, b"cc")
    assert differ(a, b) == (2, [])
    assert differ(a, b.replace(b"cc", b"ee")) == (2, [600])
