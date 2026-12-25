"""pes6_agent.py --live <archivo> --pad <archivo> [--cerebro reglas|azar|jev] [--mando 0] [--segundos 60]: juega un partido de PES6 en curso.

El juego publica su memoria (PS2X_LIVE, PS2X_LIVE_MAP=MAP) y lee los botones de un archivo (PS2X_PAD_SCRIPT). El código calcula distancias, marcas y
líneas de pase y arma las opciones; el cerebro solo elige una; el código la ejecuta. Jev (typesafe.ai) no calcula: por eso recibe palabras.
La clave de Jev se lee de ~/.config/pes6/jev.key y nunca se imprime. Solo viajan datos del partido, sin nombres."""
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

ZONES = ((0x58E5B0, 0x240 * 23), (0x591E00, 0x200), (0x592800, 0x140), (0x5A0BA0, 0x10), (0xCBBDE0, 0x10))
MAP = ",".join("%x:%x" % z for z in ZONES)
KEY = Path.home() / ".config" / "pes6" / "jev.key"
UP, RIGHT, DOWN, LEFT = 0x10, 0x20, 0x40, 0x80
START, R1, CIR, CRO, SQU = 0x8, 0x800, 0x2000, 0x4000, 0x8000
METER = 250.0  # shortcut: escala estimada con la posición de los arqueros; medir con las líneas si hace falta precisión
GOAL = 52.5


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


def scene(mem, pad=0):
    """El partido visto por un mando: metros, y siempre atacando hacia +x. None si ahora no se juega."""
    if at(mem, 0xCBBDE0, 2) != b"\x04\x01":
        return None
    me = team = None
    for i in range(8):
        c = at(mem, 0x592800 + i * 0x28, 0x28)
        if c[0] == pad and c[1] <= 1:
            team, me = c[1], c[0x10]
    if me is None or not 1 <= me <= 22:
        return None
    raw = {}
    for i in range(1, 23):
        x, _, z = struct.unpack("<3f", at(mem, 0x58E5B0 + i * 0x240 + 0xE0, 12))
        raw[i] = (x / METER, z / METER)
    keeper = 1 + 11 * team
    side = 1 if raw[keeper][0] < 0 else -1  # el arquero propio dice hacia dónde se ataca
    ours = range(keeper, keeper + 11)
    pos = {i: (side * x, side * z) for i, (x, z) in raw.items()}
    x, y, z = struct.unpack("<3f", at(mem, 0x5A0BA0, 12))
    return {"side": side, "me": me, "pos": pos[me], "keeper": keeper,
            "mates": {i: pos[i] for i in ours if i != me}, "rivals": {i: p for i, p in pos.items() if i not in ours},
            "ball": (side * x / METER, side * z / METER), "high": y < -380, "dead": at(mem, 0x591F24)[0],
            "ours": at(mem, 0x591E67 + team)[0] == 0, "have": at(mem, 0x591E4C)[0] == me}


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


def options(s):
    """Opciones de ahora: nombre -> (descripción para el cerebro, puntaje de las reglas, orden)."""
    goal, me, rivals = (GOAL, 0.0), s["pos"], list(s["rivals"].values())
    if not s["have"]:
        if s["ours"]:
            return {"support": ("Our team has the ball. Move forward into space.", 1, ("run", goal, 0))}
        near = dist(me, s["ball"])
        between = (s["ball"][0] - 4, s["ball"][1] * .85)
        reach = words(near, (3, "within reach"), (12, "close"), (99, "far"))
        return {
            "tackle": (f"Run at the ball and try to win it. The ball is {reach}.", 2 if near < 12 else 1.2, ("run", s["ball"], CRO)),
            "contain": ("Stay between the ball and our goal without diving in.", 1.5, ("run", between, 0)),
            "double_team": ("Send a teammate to press while holding position.", 1.0, ("run", between, SQU)),
        }
    out = {}
    to_goal, threat = dist(me, goal), min(rivals, key=lambda r: dist(me, r))
    ahead = lane(me, (min(me[0] + 10, GOAL), me[1]), rivals)
    if to_goal < 30:
        far = words(to_goal, (13, "very close"), (21, "close"), (99, "at long range"))
        way = words(lane(me, goal, rivals), (1.2, "blocked"), (99, "clear"))
        out["shoot"] = (f"Shoot. The goal is {far} and the way is {way}.", 5 - to_goal / 8, ("tap", goal, SQU, .10 if to_goal < 15 else .16))
    if me[0] > 25 and abs(me[1]) > 14:
        out["cross"] = ("Cross the ball into the box from the wing.", 1.6, ("tap", (GOAL - 8, 0), CIR, .22))
    space = words(ahead, (1.5, "closed by a rival"), (4, "tight"), (99, "open"))
    out["dribble"] = (f"Keep the ball and run at the goal. The space ahead is {space}.", min(ahead, 5) / 2.5, ("run", goal, R1 if ahead > 4 else 0))
    if dist(me, threat) < 4:
        out["protect"] = ("Turn away from the nearest rival, who is on top of me.", .6, ("run", (2 * me[0] - threat[0], 2 * me[1] - threat[1]), 0))
    passes = []
    for i, p in s["mates"].items():
        d = dist(me, p)
        if (i == s["keeper"] and me[0] > -30) or not 5 < d < 38:
            continue
        free, clear, gain = min(dist(p, r) for r in rivals), lane(me, p, rivals), p[0] - me[0]
        passes.append((min(free, 8) / 4 + min(clear, 3) / 2 + gain / 18 - d / 40, i, p, free, clear, gain, d))
    for name, (score, _, p, free, clear, gain, d) in zip(("pass_a", "pass_b", "pass_c"), sorted(passes, reverse=True)):
        where = words(gain, (-4, "behind me"), (6, "level with me"), (99, "closer to the goal"))
        mark = words(free, (3, "tightly marked"), (6, "lightly marked"), (99, "unmarked"))
        out[name] = (f"Pass to a teammate {where}, {mark}, with the passing lane {words(clear, (1.5, 'blocked'), (99, 'clear'))}.", score,
                     ("tap", p, CIR if d > 25 else CRO, .10 if d < 15 else .18))
    return out


def situation(s):
    """Lo que lee Jev junto a las opciones."""
    near = min(dist(s["pos"], r) for r in s["rivals"].values())
    return {"game": "football match, I control one player at a time",
            "possession": "I have the ball" if s["have"] else "my team has the ball" if s["ours"] else "the rival team has the ball",
            "zone": words(s["ball"][0], (-25, "near our own goal"), (0, "our half"), (25, "their half"), (99, "near their goal")),
            "pressure": words(near, (2, "a rival is touching me"), (5, "a rival is close"), (99, "nobody near me"))}


def rules(s, opts):
    return max(opts, key=lambda k: opts[k][1])


def chance(s, opts):
    return random.choice(list(opts))


class Jev:
    ASK = "Which play gives my team the best chance to score, or to win the ball back if we do not have it?"

    def __init__(self, model="jev-1.16.0", host="api.typesafe.ai"):
        self.key = KEY.read_text().strip() if KEY.exists() else ""
        if not self.key:
            sys.exit(f"falta la clave de Jev en {KEY}")
        self.model, self.host, self.http = model, host, None
        self.tls = ssl.create_default_context(cafile="/etc/ssl/cert.pem" if os.path.exists("/etc/ssl/cert.pem") else None)  # el Python de python.org viene sin certificados
        self.tokens, self.times, self.errors, self.wait = 0, [], 0, 0.0

    def __call__(self, s, opts):
        names = list(opts)
        random.shuffle(names)  # el orden de las opciones puede inclinarlo
        body = json.dumps({"model": self.model, "state": situation(s), "questions": {
            "play": {"type": "choice", "instructions": self.ASK, "criteria": {n: opts[n][0] for n in names}}}})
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
                return answer["answers"]["play"]["choice"]
        except (OSError, http.client.HTTPException, ValueError, KeyError) as e:
            print("jev:", type(e).__name__, e, file=sys.stderr)
            self.errors += 1
            self.http = None
            self.wait = min(5.0, self.wait * 2 or .25)
        time.sleep(self.wait)
        return None  # mientras tanto deciden las reglas


def steer(frm, to, side):
    """Botones de dirección. En pantalla +x es derecha y +z es hacia abajo; side deshace el giro de scene()."""
    dx, dz = side * (to[0] - frm[0]), side * (to[1] - frm[1])
    if math.hypot(dx, dz) < .5:
        return 0
    return (RIGHT, RIGHT | DOWN, DOWN, DOWN | LEFT, LEFT, LEFT | UP, UP, UP | RIGHT)[round(math.atan2(dz, dx) / (math.pi / 4)) % 8]


class Player:
    def __init__(self, live, pad, brain, slot=0):
        self.live, self.pad, self.brain, self.slot = Live(live), str(pad), brain, slot
        self.pick, self.seen, self.stop, self.count, self.own = None, None, False, {}, 0

    def press(self, mask, hold=0.0):
        with open(self.pad + ".tmp", "w") as f:
            f.write("%x\n" % mask)
        os.replace(self.pad + ".tmp", self.pad)
        time.sleep(hold)

    def think(self):
        while not self.stop:
            s, began = self.seen, time.time()
            if s is None or s["dead"]:
                time.sleep(.02)
                continue
            opts = options(s)
            name = next(iter(opts)) if len(opts) == 1 else self.brain(s, opts)  # con una sola opción no se pregunta
            if name in opts:
                self.count[name] = self.count.get(name, 0) + 1
                self.pick = (name, s["have"], time.time())
            time.sleep(max(0.0, .1 - (time.time() - began)))

    def play(self, seconds):
        threading.Thread(target=self.think, daemon=True).start()
        end, n, ours, forward = time.time() + seconds, 0, 0, 0
        try:
            while time.time() < end:
                s = self.seen = scene(self.live.read()[1], self.slot)
                if s is None or s["dead"]:  # saque, repetición o entretiempo
                    self.pick = None
                    self.press(random.choice((CRO, CRO, START)) if s is None else CRO | steer(s["pos"], (GOAL, 0), s["side"]), .12)
                    self.press(0, .3)
                    continue
                n, ours, forward = n + 1, ours + s["ours"], forward + (s["ball"][0] > 0)
                opts, pick = options(s), self.pick
                fresh = pick and pick[1] == s["have"] and time.time() - pick[2] < 1.0 and pick[0] in opts
                self.own += not fresh
                kind, target, button, *hold = opts[pick[0] if fresh else rules(s, opts)][2]
                way = steer(s["pos"], target, s["side"])
                if kind == "run":
                    self.press(way | button, .033)
                elif fresh:
                    self.press(way, .034)
                    self.press(way | button, hold[0])
                    self.pick = None
                    self.press(way, .25)
                else:
                    self.press(way, .033)
        finally:
            self.stop = True
            self.press(0)
        n = max(1, n)
        return {"posesion_%": round(100 * ours / n), "balon_en_campo_rival_%": round(100 * forward / n), "sin_decision_%": round(100 * self.own / n),
                "decisiones": self.count}


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--live", required=True)
    a.add_argument("--pad", required=True)
    a.add_argument("--cerebro", choices=("reglas", "azar", "jev"), default="reglas")
    a.add_argument("--mando", type=int, default=0)
    a.add_argument("--segundos", type=float, default=60)
    args = a.parse_args()
    brain = Jev() if args.cerebro == "jev" else rules if args.cerebro == "reglas" else chance
    out = Player(args.live, args.pad, brain, args.mando).play(args.segundos)
    if args.cerebro == "jev":
        t = sorted(brain.times)
        out["jev"] = {"respuestas": len(t), "errores": brain.errors, "tokens": brain.tokens}
        if t:
            out["jev"].update(mediana_ms=round(1000 * t[len(t) // 2]), peor_ms=round(1000 * t[-1]))
    print(json.dumps(out, ensure_ascii=False))


if __name__ == "__main__":
    main()
