"""pes6_agent.py --live <archivo> --pad <archivo> [--cerebro reglas|azar|jev|jev_elige] [--mando 0] [--segundos 60]: juega un partido de PES6 en curso.

El juego publica su memoria (PS2X_LIVE, PS2X_LIVE_MAP=MAP) y lee los botones de un archivo (PS2X_PAD_SCRIPT). El código calcula distancias, marcas y
líneas de pase y arma las jugadas posibles; el cerebro las juzga; el código elige y ejecuta. Jev (typesafe.ai) no calcula: por eso recibe palabras.
La clave de Jev se lee de ~/.config/pes6/jev.key y nunca se imprime. Solo viajan datos del partido, sin nombres.
Marcador, tiempo, energía, velocidades y escala de la cancha: direcciones publicadas en pes6-recomp [kilnan], GPL-3.0."""
import argparse
import http.client
import json
import math
import mmap
import os
import random
import ssl
import struct
import sys
import threading
import time
from pathlib import Path

PLAYERS, MATCH, CURSORS, SQUADS, BALL, STATS, FLOW = 0x58E5B0, 0x591D00, 0x592800, 0x592980, 0x5A0B90, 0xCBD8E0, 0xCBBDE0
ZONES = ((PLAYERS, 0x240 * 23), (MATCH, 0x300), (CURSORS, 0x140), (SQUADS, 0x348 * 64), (BALL, 0xA0), (STATS, 0x2F4 * 2), (FLOW, 0x10))
MAP = ",".join("%x:%x" % z for z in ZONES)
KEY = Path.home() / ".config" / "pes6" / "jev.key"
UP, RIGHT, DOWN, LEFT = 0x10, 0x20, 0x40, 0x80
STICK = 0x200000  # con el ángulo en los 8 bits altos: 0 derecha, 64 abajo (ps2_pad.cpp)
START, L2, R2, L1, R1, TRI, CIR, CRO, SQU = 0x8, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000, 0x4000, 0x8000
GOAL, WIDE = 52.5, 34.0
METER = 13465 / GOAL
AHEAD = .2  # s entre mirar y apretar: la respuesta de Jev desde Chile más la espera del juego
HALF = 0x591DB8  # dónde está cuántos pasos dura un tiempo
FREE_KICK, THROW, CORNER, PENALTY, OFFSIDE, GOAL_KICK, KICK_OFF, SHOOTOUT = range(1, 9)


class Live:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)

    def read(self):
        """(vblank, memoria): una copia entera, nunca a medio escribir."""
        while True:
            n = struct.unpack_from("<I", self.m, 0)[0]
            data = self.m[:]
            if not n & 1 and n == struct.unpack_from("<I", self.m, 0)[0]:
                return struct.unpack_from("<I", data, 4)[0], data[8:]
            time.sleep(.0005)


def at(mem, address, n=1):
    base = 0
    for a, size in ZONES:
        if a <= address and address + n <= a + size:
            return mem[base + address - a:base + address - a + n]
        base += size
    raise KeyError(hex(address))


def num(mem, address, kind):
    return struct.unpack("<" + kind, at(mem, address, struct.calcsize(kind)))[0]


def playing(mem):
    return at(mem, FLOW, 2) == b"\x04\x01" and not paused(mem)


def paused(mem):
    return at(mem, 0x591DB5)[0] == 1 and at(mem, FLOW, 2) == b"\x04\x01"  # en las repeticiones y el entretiempo también vale 1


def whistle(mem):
    """El árbitro terminó el tiempo. Un gol en el descuento también detiene el juego con el reloj en cero, pero no llega a este paso."""
    flow = at(mem, FLOW, 4)
    return flow == b"\x04\x0c\x01\x08" or flow[0] != 4


def motion(mem, speed, way):
    """Metros por segundo desde una velocidad en 1/256 de unidad por paso y un ángulo de 16 bits."""
    v, a = num(mem, speed, "i") / 256 * 60 / METER, num(mem, way, "H") * math.tau / 65536
    return v * math.cos(a), -v * math.sin(a)


def scene(mem, pad=0):
    """El partido visto por un mando: metros, y siempre atacando hacia +x. None si no se juega o el mando no maneja a nadie."""
    if not playing(mem):
        return None
    me = team = None
    for i in range(8):
        c = at(mem, CURSORS + i * 0x28, 0x28)
        if c[0] == pad and c[1] <= 1:
            team, me = c[1], c[0x10]
    if me is None or not 1 <= me <= 22:
        return None
    keeper = 1 if me <= 11 else 12  # tras el descanso los bloques 1-11 y 12-22 cambian de equipo; el mando y el marcador no
    side = 1 if num(mem, PLAYERS + keeper * 0x240 + 0xE0, "f") < 0 else -1  # el arquero propio dice hacia dónde se ataca
    pos, vel = {}, {}
    for i in range(1, 23):
        p = PLAYERS + i * 0x240
        vx, vz = motion(mem, p + 0x1C, p + 0x28)
        vel[i] = (side * vx, side * vz)
        pos[i] = (side * num(mem, p + 0xE0, "f") / METER + vel[i][0] * AHEAD, side * num(mem, p + 0xE8, "f") / METER + vel[i][1] * AHEAD)
    ours = range(keeper, keeper + 11)
    mine = PLAYERS + me * 0x240
    squad = SQUADS + (at(mem, mine + 0x12)[0] & 1) * 32 * 0x348 + (at(mem, mine + 0x11)[0] & 31) * 0x348
    score = [num(mem, STATS + t * 0x2F4 + 8, "h") for t in (0, 1)]
    bvx, bvz = motion(mem, BALL + 0x50, BALL + 0x58)
    who = at(mem, 0x591E4C)[0]
    ball = side * num(mem, BALL + 0x10, "f") / METER, side * num(mem, BALL + 0x18, "f") / METER
    loose = not 1 <= who <= 22
    have = who == me or loose and at(mem, BALL + 0x96)[0] == me and dist(pos[me], ball) < 2.5  # al correr la suelta entre toque y toque
    return {"side": side, "me": me, "pos": pos[me], "vel": vel, "keeper": keeper, "their_keeper": 13 - keeper,
            "mates": {i: pos[i] for i in ours if i != me}, "rivals": {i: p for i, p in pos.items() if i not in ours},
            "ball": ball, "ball_vel": (side * bvx, side * bvz),
            "height": -num(mem, BALL + 0x14, "f") / METER, "high": num(mem, BALL + 0x14, "f") < -380, "dead": at(mem, 0x591F24)[0], "hands": at(mem, 0x591F14)[0] != 0,
            "ours": at(mem, 0x591E67 + team)[0] == 0, "carrier": who, "loose": loose and not have, "have": have,
            "score": (score[team], score[1 - team]), "half": at(mem, 0x591DCD)[0], "left": num(mem, 0x591E0C, "I") / (num(mem, HALF, "I") or 18000),
            "energy": num(mem, squad + 0xD8, "I") / 65536}


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def lane(a, b, rivals):
    """Metros entre la línea a-b y el rival más cercano a ella."""
    dx, dz = b[0] - a[0], b[1] - a[1]
    n = dx * dx + dz * dz or 1e-6
    best = 99.0
    for r in rivals:
        t = max(0.0, min(1.0, ((r[0] - a[0]) * dx + (r[1] - a[1]) * dz) / n))
        best = min(best, dist(r, (a[0] + t * dx, a[1] + t * dz)))
    return best


def words(value, *steps):
    return next((w for top, w in steps if value < top), steps[-1][1])


# en un tiro, más de .14 s de botón la manda por encima del travesaño (medido en Entrenamiento)
def tap(button, hold=.10, before=0):
    return [(0, .034), (button | before, hold)]


def options(s):
    """Jugadas de ahora: nombre -> (descripción para el cerebro, puntaje de las reglas, (tipo, hacia dónde, qué apretar))."""
    if s["dead"]:
        return set_piece(s)
    if s["hands"]:
        return in_hands(s)
    return with_ball(s) if s["have"] else without_ball(s)


def passes(s):
    """Hasta tres compañeros para pasarla al pie y dos para el pase al vacío, los mejores primero."""
    me, rivals = s["pos"], list(s["rivals"].values())
    line = max(sorted((r[0] for r in rivals), reverse=True)[1], s["ball"][0], 0.0)  # fuera de juego
    feet, runs = [], []
    for i, p in s["mates"].items():
        d, off = dist(me, p), p[0] > line + .3
        if off or (i == s["keeper"] and me[0] > -25) or not 4 < d < 42:
            continue
        v = s["vel"][i]
        to = (p[0] + v[0] * d / 25, p[1] + v[1] * d / 25)  # donde lo encontrará la pelota
        free, clear, gain = min(dist(to, r) for r in rivals), lane(me, to, rivals), p[0] - me[0]
        feet.append((min(free, 8) / 4 + min(clear, 3) / 2 + gain / 18 - d / 40, i, to, free, clear, gain, d))
        if i != s["keeper"] and gain > 0 and d < 32:
            space = (min(p[0] + 9, GOAL - 4), p[1] * .9)
            room = min(dist(space, r) for r in rivals)
            if room > 2.5:
                runs.append((min(room, 8) / 4 + min(lane(me, space, rivals), 3) / 2 + gain / 20 - .6, i, space, room, lane(me, space, rivals), space[0] > line))
    return sorted(feet, reverse=True)[:3], sorted(runs, reverse=True)[:2]


def way_out(s):
    """Hacia dónde conducir: de las direcciones que acercan al arco, la que deja a los rivales más lejos."""
    me, rivals = s["pos"], [r for i, r in s["rivals"].items() if i != s["their_keeper"]]
    straight = math.atan2(-me[1], GOAL - 2 - me[0])

    def worth(turn):
        a = straight + turn
        to = me[0] + 8 * math.cos(a), me[1] + 8 * math.sin(a)
        if abs(to[1]) > WIDE - 2 or to[0] > GOAL - 1:
            return -9
        return min(lane(me, to, rivals), 4) + 3.5 * math.cos(turn)
    a = straight + max((k * math.pi / 8 for k in range(-4, 5)), key=worth)
    return me[0] + 8 * math.cos(a), me[1] + 8 * math.sin(a)


def with_ball(s):
    goal, me, rivals, out = (GOAL, 0.0), s["pos"], list(s["rivals"].values()), {}
    to_goal, threat = dist(me, goal), min(rivals, key=lambda r: dist(me, r))
    close, ahead = dist(me, threat), lane(me, (min(me[0] + 10, GOAL), me[1]), rivals)
    keeper = s["rivals"][s["their_keeper"]]
    field = [r for i, r in s["rivals"].items() if i != s["their_keeper"]]
    alone = to_goal < 30 and lane(me, goal, field) > 2.5
    wide = abs(me[1]) > 1.1 * (GOAL + 2 - me[0])  # sin ángulo
    if not wide and (to_goal < 16 or to_goal < 23 and close < 2):  # de más lejos casi nunca es gol, y conduciendo se llega
        corner = -1 if keeper[1] > 0 else 1
        far = words(to_goal, (13, "very close"), (21, "close"), (99, "at long range"))
        way = "clear, only the keeper is left" if alone else words(lane(me, goal, field), (1.2, "blocked by a defender"), (99, "partly clear"))
        out["shoot"] = (f"Powerful shot. The goal is {far} and the way is {way}.", 5 - to_goal / 8, ("aim", corner, tap(SQU, .05 if to_goal < 14 else .07 if to_goal < 20 else .10)))
        if to_goal < 22:
            out["placed_shot"] = (f"Placed shot to the far corner, more accurate but slower. The way is {way}.", 4.4 - to_goal / 8, ("aim", corner, tap(SQU, .07) + [(0, .05), (R2, .06)]))
        if alone and dist(keeper, goal) > 6 and 10 < to_goal < 26:
            out["chip"] = ("Chip the ball over the keeper, who has come off the line.", 3.4, ("do", goal, tap(SQU, .08, L1)))
    if me[0] > 25 and abs(me[1]) > 14:
        box = sum(p[0] > 36 and abs(p[1]) < 14 for p in s["mates"].values())
        who = words(box, (1, "none of my teammates is in the box"), (2, "one teammate is in the box"), (99, "several teammates are in the box"))
        out["cross"] = (f"High cross into the box from the wing; {who}.", .6 + .6 * min(box, 2), ("do", (GOAL - 8, 0), tap(CIR, .20)))
        out["cut_inside"] = ("Carry the ball from the wing towards the edge of the box.", 1.2, ("run", (GOAL - 14, 0), 0))
    space = words(ahead, (1.5, "closed by a rival"), (4, "tight"), (99, "open"))
    out["dribble"] = (f"Keep the ball and run at the goal through the widest gap. The space ahead is {space}.", 2 + min(ahead, 5) / 2.5, ("run", way_out(s), R1 if close > 2 else 0))
    if ahead > 6 and me[0] < 35:
        out["knock_on"] = ("Kick the ball far ahead and sprint after it, there is a lot of open space.", 1.7, ("do", goal, [(R1, .12), (0, .05), (R1, .07), (0, .05), (R1, .12)]))
    if close < 4:
        out["step_over"] = ("Step-over feint to beat the rival in front of me.", .5, ("do", goal, [(L1, .05), (0, .05), (L1, .05), (0, .15)]))
        out["protect"] = ("Turn away from the nearest rival, who is on top of me.", .6, ("run", (2 * me[0] - threat[0], 2 * me[1] - threat[1]), 0))
        if me[0] < -30:
            out["clear"] = ("Kick the ball long out of danger, giving up possession.", 1.0, ("do", (me[0] + 40, me[1]), tap(CIR, .28)))
    if "shoot" in out and to_goal < 17 and lane(me, goal, field) > 1:  # de frente al arco: solo se elige cómo definir
        return {n: o for n, o in out.items() if n in ("shoot", "placed_shot", "chip", "dribble")}
    feet, runs = passes(s)
    if close > 2.5 or lane(me, way_out(s), field) > 1.5:  # hay por dónde seguir: pasar solo si deja a alguien mucho mejor
        feet, runs = [f for f in feet if f[5] > 10 and f[3] > 6 and f[4] > 2.5], [r for r in runs if r[3] > 7 and r[4] > 2.5]
    for name, (score, _, p, free, clear, gain, d) in zip(("pass_a", "pass_b", "pass_c"), feet):
        where = words(gain, (-4, "behind me"), (6, "level with me"), (99, "closer to the goal"))
        mark = words(free, (3, "tightly marked"), (6, "lightly marked"), (99, "unmarked"))
        length = words(d, (12, "Short pass"), (26, "Medium pass"), (99, "Long lofted pass"))
        way = "over the rivals" if d >= 26 else "with a " + words(clear, (1.5, "blocked"), (99, "clear")) + " passing lane"
        out[name] = (f"{length} to a teammate {where}, {mark}, {way}.", score, ("do", p, tap(CIR, .18) if d >= 26 else tap(CRO, .08 if d < 12 else .15)))
    for name, (score, _, p, room, clear, behind) in zip(("through_a", "through_b"), runs):
        where = "behind the last defender" if behind else "into space in front of a teammate"
        out[name] = (f"Through ball {where}, who can run onto it; the lane is {words(clear, (1.5, 'blocked'), (99, 'clear'))}.", score, ("do", p, tap(TRI, .14)))
    return out


def without_ball(s):
    me, ball, goal = s["pos"], s["ball"], (GOAL, 0.0)
    near = dist(me, ball)
    if s["ours"]:
        if s["loose"] and near < 2 and dist(me, goal) < 14:  # la pelota viene hacia mí cerca del arco
            return {"first_time_shot": ("The ball is coming to me near the goal: hit it first time.", 2, ("do", goal, tap(SQU, .05))),
                    "control": ("The ball is coming to me near the goal: control it first.", 1, ("run", ball, 0))}
        return {"receive": ("Move to the ball.", 1, ("run", (ball[0] + s["ball_vel"][0] * near / 20, ball[1] + s["ball_vel"][1] * near / 20) if s["loose"] else goal, R1 if near > 4 else 0))}
    if s["high"] and near < 8:
        return {"clearing_header": ("The ball is in the air near me: head it far away.", 2 if me[0] < -25 else 1, ("do", (me[0] + 30, me[1]), tap(SQU, .12))),
                "header_pass": ("The ball is in the air near me: head it to a teammate.", 1.5, ("do", (me[0] + 10, 0), tap(CRO, .08)))}
    between = (ball[0] - 4, ball[1] * .85)
    beaten = me[0] > ball[0] + 2
    reach = words(near, (2.5, "within reach"), (12, "close"), (99, "far"))
    out = {
        "press": (f"Chase the ball and try to win it standing. The ball is {reach}" + (", but the rival has already passed me." if beaten else "."), 2 if near < 12 else 1.2, ("run", ball, CRO | (R1 if near > 6 else 0))),
        "contain": ("Stay between the ball and our goal and wait for a mistake.", 1.5 if near < 6 else 1, ("run", between, R1 if near > 10 else 0)),
        "double_team": ("Call a teammate to press the rival while I cover the space.", 1.3, ("run", between, SQU)),
    }
    if near < 3:
        danger = " Very risky here, it could give away a penalty." if ball[0] < -36 and abs(ball[1]) < 20 else ""
        out["slide"] = ("Sliding tackle: wins the ball or leaves me on the ground, and may be a foul." + danger, .6, ("do", ball, tap(CIR, .08) + [(0, .5)]))
    if any(dist(p, ball) + 3 < near for i, p in s["mates"].items() if i != s["keeper"]):
        out["switch"] = ("Take control of a teammate who is nearer to the ball.", 1.8 if near > 8 else .9, ("do", ball, tap(L1, .06)))
    if ball[0] < -30 and not any(p[0] < ball[0] - 1 for i, p in s["mates"].items() if i != s["keeper"]) and not me[0] < ball[0]:
        out["keeper_out"] = ("The rival is alone against our keeper: bring the keeper out.", 2.2, ("run", ball, TRI))
    return out


def set_piece(s):
    kind, me, goal, z = s["dead"], s["pos"], (GOAL, 0.0), 1 if s["ball"][1] < 0 else -1  # z: hacia el centro
    if kind == KICK_OFF or not s["ours"] and kind not in (PENALTY, SHOOTOUT):
        return {"wait": ("Wait.", 1, ("do", goal, tap(CRO, .08)))}
    if kind in (PENALTY, SHOOTOUT):
        verb, button = ("Shoot the penalty", SQU) if s["ours"] else ("Dive", 0)
        return {n: (f"{verb} {n.replace('_', ' ')}.", random.random(), ("side", d, [(button, .12)])) for n, d in (("to_the_left", LEFT), ("to_the_right", RIGHT), ("in_the_middle", 0))}
    if kind == CORNER:
        return {"near_post": ("Corner kick to the near post.", 1, ("do", (GOAL - 4, -z * 4), tap(CIR, .16))),
                "far_post": ("Corner kick to the far post.", 1.2, ("do", (GOAL - 6, z * 6), tap(CIR, .24))),
                "short_corner": ("Short corner to a teammate close by.", .8, ("do", (GOAL - 10, s["ball"][1] * .8), tap(CRO, .08)))}
    if kind == THROW:
        feet, _ = passes(s)
        return {n: (f"Throw-in to a teammate who is {words(p[3], (3, 'tightly marked'), (99, 'free'))}.", p[0], ("do", p[2], tap(CRO if p[6] < 15 else CIR, .10)))
                for n, p in zip(("throw_a", "throw_b", "throw_c"), feet)} or {"throw": ("Throw-in.", 1, ("do", goal, tap(CRO, .10)))}
    if kind == GOAL_KICK:
        return {"long_kick": ("Long goal kick up the pitch.", 1, ("do", goal, tap(CIR, .25))), "short_kick": ("Short goal kick to a defender, keeps the ball but is risky under pressure.", .8, ("do", (me[0] + 10, 20 * z), tap(CRO, .08)))}
    out = {}
    if kind == FREE_KICK and dist(s["ball"], goal) < 30:
        out["direct_shot"] = ("Shoot the free kick directly at goal.", 2, ("do", goal, tap(SQU, .17)))
    if s["ball"][0] > 15:
        out["free_kick_cross"] = ("Send the free kick high into the box.", 1.5, ("do", (GOAL - 7, 0), tap(CIR, .22)))
    out["free_kick_pass"] = ("Play the free kick short and keep the ball.", 1.2, ("do", (me[0] + 10, me[1] * .8), tap(CRO, .09)))
    return out


def in_hands(s):
    if not s["ours"]:
        return {"drop_back": ("The rival keeper has the ball: go back to position.", 1, ("run", (s["pos"][0] - 15, s["pos"][1]), 0))}
    return {"throw_out": ("Throw the ball short to a free defender.", 1.2, ("do", (0, 20), tap(CRO, .10))), "drop_kick": ("Kick the ball long up the pitch.", 1, ("do", (GOAL, 0), tap(CIR, .25)))}


RIVAL = {"beginner": "weak: its defenders rarely take the ball from a player who runs at them, but they do cut out passes"}  # medido: 45 ataques conduciendo, 31 terminan en tiro; pasando, 5 de 44


def situation(s, past=(), level=None):
    """El contexto que lee Jev junto a las jugadas: todo en palabras, nada que calcular."""
    near = min(dist(s["pos"], r) for r in s["rivals"].values())
    ahead, late = s["score"][0] - s["score"][1], s["half"] >= 1 and s["left"] < .25
    game = words(ahead, (-1, "we are losing by several goals"), (0, "we are losing by one goal"), (1, "the game is tied"), (2, "we are winning by one goal"), (99, "we are winning comfortably"))
    fast = sum(1 for i, r in s["rivals"].items() if r[0] > s["ball"][0]) <= 4
    out = {"game": "football match, I control one player at a time", "score": game, "time": "the match is about to end" if late else "there is plenty of time left",
           "possession": "I have the ball" if s["have"] else "my team has the ball" if s["ours"] else "the rival team has the ball",
           "ball_zone": words(s["ball"][0], (-36, "inside or next to our own box"), (-15, "our defensive third"), (15, "midfield"), (36, "attacking third"), (99, "inside or next to their box")),
           "ball_side": "centre" if abs(s["ball"][1]) < 12 else "wing",
           "pressure_on_me": words(near, (2, "a rival is touching me"), (5, "a rival is close"), (99, "nobody near me"))}
    if s["ours"] and s["ball"][0] > -10 and fast:
        out["chance"] = "counter-attack: few defenders are behind the ball"
    if 0 < s["energy"] < 25:
        out["my_player"] = "exhausted"
    if level in RIVAL:
        out["rival"] = RIVAL[level]
    if past:
        out["my_last_plays"] = list(past)
    return out


def rules(s, opts, past=()):
    return max(opts, key=lambda k: opts[k][1])


def solo(s, opts, past=()):
    """Para medir: conducir hasta poder tirar, sin pasar nunca."""
    return next((n for n in ("shoot", "dribble", "press") if n in opts), None) or rules(s, opts)


def chance(s, opts, past=()):
    return random.choice(list(opts))


def sensible(s, play):
    """La pregunta sobre una jugada. Todas las palabras que lee Jev en el partido están aquí, en situation() y en las descripciones."""
    good, bad = (("It keeps the attack alive or creates a chance", "It wastes the attack or hands the ball to the rival") if s["ours"]
                 else ("It stops the attack or wins the ball", "It leaves the rival a free way to the goal"))
    return {"type": "noul", "instructions": {"play": play, "question": "Would a good footballer choose `play` in this situation?"}, "criteria": {"true": good, "false": bad}}


class JevPicks:
    """La forma anterior, para comparar: una sola pregunta que elige la jugada."""

    def __init__(self):
        self.jev = Jev()
        self.summary = self.jev.summary

    def __call__(self, s, opts, past=()):
        names = list(opts)
        random.shuffle(names)  # el orden de las opciones puede inclinarlo
        ask = "Which play gives my team the best chance to " + ("score while not losing the ball cheaply?" if s["ours"] else "win the ball back without conceding a goal?")
        got = self.jev.ask(situation(s, past), {"play": {"type": "choice", "instructions": ask, "criteria": {n: opts[n][0] for n in names}}})
        return got["play"]["choice"] if got else None


class Jev:
    def __init__(self, level=None, model="jev-1.16.0", host="api.typesafe.ai"):
        self.key = KEY.read_text().strip() if KEY.exists() else ""
        if not self.key:
            sys.exit(f"falta la clave de Jev en {KEY}")
        self.level, self.model, self.host, self.http = level, model, host, None
        self.tls = ssl.create_default_context(cafile="/etc/ssl/cert.pem" if os.path.exists("/etc/ssl/cert.pem") else None)  # el Python de python.org viene sin certificados
        self.tokens, self.times, self.errors, self.wait = 0, [], 0, 0.0

    def ask(self, state, questions):
        """Las respuestas por pregunta, o {} si no hubo: un fallo nunca se toma como un no."""
        body = json.dumps({"model": self.model, "state": state, "questions": questions})
        began = time.time()
        try:
            self.http = self.http or http.client.HTTPSConnection(self.host, timeout=2, context=self.tls)
            self.http.request("POST", "/v1/systemone", body, {"Authorization": "Bearer " + self.key, "Content-Type": "application/json"})
            r = self.http.getresponse()
            data = r.read()
            if r.status in (401, 403):
                print("jev: rechazado (%d)" % r.status, data[:120].decode(errors="replace").replace(self.key, "<clave>"), file=sys.stderr)
                self.errors += 1
                self.wait = 5.0
            elif r.status != 200:
                raise OSError("respuesta %d" % r.status)
            else:
                answer = json.loads(data)
                self.tokens += answer["usage"]["input_tokens"]
                self.times.append(time.time() - began)
                self.wait = 0.0
                return answer["answers"]
        except (OSError, http.client.HTTPException, ValueError, KeyError) as e:
            print("jev:", type(e).__name__, e, file=sys.stderr)
            self.errors += 1
            self.http = None
            self.wait = min(5.0, self.wait * 2 or .25)
        time.sleep(self.wait)
        return {}

    def __call__(self, s, opts, past=()):
        """Un juicio por jugada; el código los suma a lo que calculó. None: deciden las reglas."""
        got = self.ask(situation(s, past, self.level), {n: sensible(s, o[0]) for n, o in opts.items()})
        top = max(o[1] for o in opts.values()) or 1
        return max(got, key=lambda n: got[n]["noul"] + .5 * opts[n][1] / top) if got else None

    def summary(self):
        t = sorted(self.times)
        out = {"respuestas": len(t), "errores": self.errors, "tokens": self.tokens}
        return dict(out, mediana_ms=round(1000 * t[len(t) // 2]), peor_ms=round(1000 * t[-1])) if t else out


def steer(frm, to, side):
    """El stick izquierdo a ese ángulo (con la cruceta, de 45 en 45 grados, los tiros se van afuera). En pantalla +x es derecha y +z es hacia abajo; side deshace el giro de scene()."""
    dx, dz = side * (to[0] - frm[0]), side * (to[1] - frm[1])
    if math.hypot(dx, dz) < .5:
        return 0
    return STICK | round(math.atan2(dz, dx) / math.tau * 256) % 256 << 24


class Player:
    def __init__(self, live, pad, brain, slot=0, trace=None):
        self.live, self.pad, self.brain, self.slot = Live(live), str(pad), brain, slot
        self.pick, self.seen, self.stop, self.own = None, None, False, 0
        self.trace = open(trace, "w") if trace else None
        self.results, self.past, self.open = {}, [], None  # jugada -> [veces, siguió siendo nuestra]; las últimas en palabras; la que falta juzgar

    def press(self, mask, hold=0.0):
        with open(self.pad + ".tmp", "w") as f:
            f.write("%x\n" % mask)
        os.replace(self.pad + ".tmp", self.pad)
        time.sleep(hold)

    def think(self):
        while not self.stop:
            s, began = self.seen, time.time()
            if s is None or (s["dead"] and self.pick):
                time.sleep(.02)
                continue
            if s["ours"] and s["loose"] and dist(s["pos"], s["ball"]) < 15:
                s = dict(s, have=True, loose=False)  # la pelota me viene: se decide antes de que llegue
            opts = options(s)
            name = next(iter(opts)) if len(opts) == 1 else self.brain(s, opts, self.past)  # con una sola opción no se pregunta
            if name in opts and not self.stop:
                self.pick = (name, self.kind(s), time.time())
            time.sleep(max(0.0, .1 - (time.time() - began)))

    @staticmethod
    def kind(s):
        return s["dead"], s["hands"], s["have"], s["ours"]

    def judge(self, s):
        """Cómo terminó la última jugada: dos segundos después, ¿la pelota es nuestra?"""
        if self.open and time.time() - self.open[1] > 2.0:
            name, _, x, goals = self.open
            good = s["ours"] or s["score"][0] > goals
            n = self.results.setdefault(name, [0, 0])
            n[0], n[1] = n[0] + 1, n[1] + good
            what = "scored a goal" if s["score"][0] > goals else "lost the ball" if not s["ours"] else "moved us forward" if s["ball"][0] > x + 8 else "kept the ball"
            self.past = (self.past + [f"{name}: {what}"])[-4:]
            self.open = None

    def note(self, s, what):
        if self.trace:
            row = {"t": round(time.time() - self.began, 2), "que": what, "yo": s["me"], "pos": [round(v, 1) for v in s["pos"]], "balon": [round(v, 1) for v in s["ball"]],
                   "alto": round(s["height"], 1), "nuestra": s["ours"], "lleva": s["carrier"], "tengo": s["have"], "parado": s["dead"], "goles": s["score"], "tiempo": s["half"], "queda": round(s["left"], 3)}
            print(json.dumps(row), file=self.trace, flush=True)

    def between(self, mem):
        self.press(0 if playing(mem) else START if paused(mem) else random.choice((CRO, CRO, START)), .12)
        self.press(0, .3)

    def play(self, seconds):
        """Juega hasta que termina el partido (los dos tiempos) o se acaban los segundos."""
        self.began, last, away = time.time(), None, None
        threading.Thread(target=self.think, daemon=True).start()
        end, n, ours, forward, score, half = time.time() + seconds, 0, 0, 0, None, None
        try:
            while time.time() < end:
                mem = self.live.read()[1]
                s = self.seen = scene(mem, self.slot)
                if s is None and last and last["half"] >= 1 and last["left"] <= 0:
                    away = away or time.time()
                    if whistle(mem) or time.time() - away > 90:
                        break
                if s is None:  # entrada, repetición o entretiempo; START solo fuera del juego: dentro sería una pausa
                    self.pick = self.open = None
                    self.between(mem)
                    continue
                score, half, last, away = s["score"], s["half"], s, None
                self.judge(s)
                opts, pick = options(s), self.pick
                fresh = pick and pick[1] == self.kind(s) and time.time() - pick[2] < 1.0 and pick[0] in opts
                if not s["dead"]:
                    n, ours, forward, self.own = n + 1, ours + s["ours"], forward + (s["ball"][0] > 0), self.own + (not fresh)
                name = pick[0] if fresh else "dribble" if "dribble" in opts else rules(s, opts)  # mientras Jev responde se avanza, no se espera
                kind, target, what = opts[name][2]
                self.note(s, name if fresh else "~" + name)
                way = target if kind == "side" else steer(s["pos"], (GOAL + 1, target * 2.6) if kind == "aim" else target, s["side"])
                if kind == "run":
                    self.press(way | what, .033)
                elif fresh:
                    if s["ours"] and not self.open:
                        self.open = (pick[0], time.time(), s["ball"][0], s["score"][0])
                    for button, hold in what:
                        self.press(way | button, hold)
                    # el gesto tarda: otra orden antes de que la pelota salga lo cancela
                    self.press(0 if s["dead"] else way, .5 if s["dead"] else .8 if kind == "aim" else .3)
                    self.pick = None
                else:
                    self.press(way if not s["dead"] else 0, .033)
                    if s["dead"] and pick and time.time() - pick[2] > 1.0:
                        self.pick = None
        finally:
            self.stop = True
            self.press(0)
        n = max(1, n)
        return {"marcador": score, "tiempo": half, "posesion_%": round(100 * ours / n), "balon_en_campo_rival_%": round(100 * forward / n),
                "sin_decision_%": round(100 * self.own / n), "jugadas[veces,conservada]": dict(sorted(self.results.items(), key=lambda r: -r[1][0]))}


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--live", required=True)
    a.add_argument("--pad", required=True)
    a.add_argument("--cerebro", choices=("reglas", "solo", "azar", "jev", "jev_elige"), default="reglas")
    a.add_argument("--nivel", help="dificultad de la máquina, si se conoce: " + ", ".join(RIVAL))
    a.add_argument("--mando", type=int, default=0)
    a.add_argument("--segundos", type=float, default=60)
    a.add_argument("--traza", help="una línea JSON por decisión")
    args = a.parse_args()
    brain = {"jev": lambda: Jev(args.nivel), "jev_elige": JevPicks, "reglas": lambda: rules, "solo": lambda: solo, "azar": lambda: chance}[args.cerebro]()
    out = Player(args.live, args.pad, brain, args.mando, args.traza).play(args.segundos)
    if args.cerebro.startswith("jev"):
        out["jev"] = brain.summary()
    print(json.dumps(out, ensure_ascii=False))


if __name__ == "__main__":
    main()
