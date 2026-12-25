import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import pes6_agent as a  # noqa: E402

BASE = {1: (-50, 0), 12: (50, 0), 9: (40, 0), 10: (30, 10), 13: (0, 0)}


def memory(pos, ball, carrier, team=0, me=9, flip=1):
    """Partido inventado: posiciones en metros vistas por el equipo del mando, que ataca hacia +x."""
    ram = {base: bytearray(n) for base, n in a.ZONES}

    def put(at, data):
        base = next(b for b, n in a.ZONES if b <= at < b + n)
        ram[base][at - base:at - base + len(data)] = data

    put(0xCBBDE0, b"\x04\x01")
    for i in range(8):
        put(0x592800 + i * 0x28, b"\xff")
    put(0x592800, bytes([0, team]))
    put(0x592810, bytes([me]))
    for i in range(1, 23):
        x, z = pos.get(i, (0, 33))
        put(0x58E5B0 + i * 0x240 + 0xE0, struct.pack("<3f", flip * x * a.METER, 0, flip * z * a.METER))
    put(0x5A0BA0, struct.pack("<3f", flip * ball[0] * a.METER, -28, flip * ball[1] * a.METER))
    put(0x591E4C, bytes([carrier]))
    put(0x591E67 + (carrier <= 11), b"\x01")
    return b"".join(bytes(ram[b]) for b, _ in a.ZONES)


def test_both_directions_look_the_same():
    s = [a.scene(memory(BASE, (40, 0), 9, flip=f)) for f in (1, -1)]
    assert all(a.dist(x["pos"], (40, 0)) < .001 for x in s) and s[0]["have"] and s[0]["ours"]
    assert a.steer((0, 0), (10, 0), s[0]["side"]) == a.STICK and a.steer((0, 0), (10, 0), s[1]["side"]) == a.STICK | 128 << 24
    assert a.steer((0, 0), (0, 10), 1) == a.STICK | 64 << 24 and a.steer((0, 0), (0, 0), 1) == 0


def test_shoots_when_clear_and_close():
    o = a.options(a.scene(memory(BASE, (40, 0), 9)))
    assert a.rules(None, o) == "shoot" and "very close" in o["shoot"][0] and a.SQU in [b for b, _ in o["shoot"][2][2]]


def test_second_team_defends():
    s = a.scene(memory({1: (50, 0), 12: (-50, 0), 20: (-20, 0), 9: (-22, 0)}, (-22, 0), 9, team=1, me=20))
    assert not s["have"] and not s["ours"] and {"press", "contain", "double_team", "slide"} <= set(a.options(s))


def test_no_play_outside_the_match():
    m = bytearray(memory(BASE, (0, 0), 9))
    m[-16:-14] = b"\x04\x0c"
    assert a.scene(bytes(m)) is None


def test_no_pass_to_an_offside_teammate():
    s = a.scene(memory({**BASE, 1: (-50, 0), 12: (50, 0), 10: (47, 5), 9: (20, 0), 11: (24, 8), 13: (30, 3), 14: (31, -9), 15: (28, 20)}, (20, 0), 9))
    feet, _ = a.passes(s)
    assert 11 in [p[1] for p in feet] and 10 not in [p[1] for p in feet]


def test_context_is_words_only():
    m = memory(BASE, (40, 0), 9)
    at = sum(n for b, n in a.ZONES if b < a.MATCH)
    m = bytearray(m)
    goals = sum(n for b, n in a.ZONES[:[b for b, _ in a.ZONES].index(a.STATS)]) + 8
    m[goals], m[goals + 0x2F4] = 1, 2
    m[at + 0x591DCD - a.MATCH] = 1
    s = a.scene(bytes(m))
    c = a.situation(s, ["pass_a: lost the ball"])
    assert s["score"] == (1, 2) and "losing by one" in c["score"] and "about to end" in c["time"] and c["my_last_plays"]
    assert not any(ch.isdigit() for ch in json.dumps(c))


def test_every_situation_has_a_play():
    for carrier in (9, 10, 13, 255):
        for dead in range(9):
            for hands in (0, 1):
                s = a.scene(memory(BASE, (40, 20), carrier))
                for ours in (True, False):
                    s.update(dead=dead, hands=hands, ours=ours)
                    for text, score, (kind, _, what) in a.options(s).values():
                        assert text and kind in ("run", "do", "side", "aim") and (isinstance(what, int) if kind == "run" else all(h < 1 for _, h in what))


def test_blocked_lane():
    assert a.lane((0, 0), (10, 0), [(5, 1)]) == 1 and a.lane((0, 0), (10, 0), [(20, 0)]) == 10


def test_after_half_time_my_team_uses_the_other_block():
    s = a.scene(memory({1: (50, 0), 12: (-50, 0), 20: (30, 0)}, (30, 0), 20, team=0, me=20, flip=-1))
    assert s["keeper"] == 12 and s["their_keeper"] == 1 and s["have"]
    assert a.dist(s["pos"], (30, 0)) < .001 and 9 in s["rivals"] and 21 in s["mates"]


def test_shots_go_to_the_corner_away_from_the_keeper():
    kind, corner, _ = a.options(a.scene(memory({**BASE, 12: (50, 2)}, (40, 0), 9)))["shoot"][2]
    assert kind == "aim" and corner == -1


def test_a_goal_in_stoppage_time_is_not_the_end():
    def flow(code):
        m = bytearray(memory(BASE, (0, 0), 9))
        at = sum(n for z, n in a.ZONES[:[z for z, _ in a.ZONES].index(a.FLOW)])
        m[at:at + 4] = bytes.fromhex(code)
        return bytes(m)
    assert not any(a.whistle(flow(c)) for c in ("04010000", "040a0700", "040c0101", "040c0104", "040d0700", "040e1002"))  # vistos en goles y saques
    assert a.whistle(flow("040c0108"))
