"""pes6_serie.py <carpeta> [-n 5]: el teléfono juega solo partidos online seguidos contra pes6_rival.py, sin descanso entre ellos.

Antes: pes6_rival.py esperando en Sala 1 y el teléfono dentro de esa sala. Los dos juegos tienen la misma memoria (lockstep), así que las
jugadas del teléfono se deciden leyendo la copia del Mac y se mandan por adb. Para a 80 °C de procesador, 43 °C o menos de 60 % de batería.
Deja por partido telefono.log, mac.log red-*.txt y calor.txt (segundo, °C del procesador, °C de la batería, % de batería)."""
import argparse, shutil, subprocess, sys, threading, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pes6_agent as agent  # noqa: E402
import pes6_heat as h  # noqa: E402
import pes6_rival as rival  # noqa: E402
from online_soak import Reader, differ  # noqa: E402
from pes6_menu import Menu  # noqa: E402


class Hands:
    """El mando del teléfono: una sola conexión adb abierta, para no pagar una por botón."""

    def __init__(self):
        self.shell = subprocess.Popen([h.ADB, "shell"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True)

    def press(self, mask):
        self.shell.stdin.write(f"echo {mask:x} > {h.FILES}/pad.txt\n")
        self.shell.stdin.flush()


class Local(agent.Player):
    """Mando 1. Los textos se leen en el Mac: las dos pantallas dicen lo mismo."""

    def __init__(self, folder, hands, log, over):
        self.hands, self.log, self.over, self.last, self.timed, self.kick = hands, log, over, None, False, 0
        super().__init__(folder / "live", folder / "no-se-usa", agent.rules, 0)
        self.menu = Menu(folder, "")
        self.menu.tap = lambda mask: (self.press(mask, .1), self.press(0, .35))

    def press(self, mask, hold=0.0):
        if self.over():
            raise rival.Over
        if mask != self.last:
            self.hands.press(mask)
            self.last = mask
        time.sleep(hold)

    def match_time(self):
        """El partido de siempre: 5 minutos, sin alargue ni penales."""
        s = self.menu.look()
        if s.title != "General Settings":
            return
        h.no_extra(self.menu.look, self.menu.tap)
        s = self.menu.look()
        value = lambda s: next((o for o, at in s.options.items() if abs(at[1] - s.options["Match Time"][1]) < 3 and o != "Match Time"), "")
        for _ in range(12):  # la lista da la vuelta: por arriba se llega antes
            if s.marked in ("Match Time", value(s)):
                break
            self.menu.tap(agent.UP)
            s = self.menu.look()
        for _ in range(8):
            if value(s) == "5 min.":
                break
            self.menu.tap(agent.LEFT)
            s = self.menu.look()
        print("duración:", value(s), "cursor en", s.marked, flush=True)
        for _ in range(12):
            if s.marked == "To team selection":
                break
            self.menu.tap(agent.DOWN)
            s = self.menu.look()
        self.timed = True

    def between(self, mem):
        if self.over():
            raise rival.Over
        self.log.read()
        if self.log.scene[:2] in ("4/", "5/") and not self.timed:
            try:
                self.match_time()
            except TimeoutError:  # cargando
                return
        flow, button = agent.at(mem, agent.FLOW, 2), agent.CRO
        if flow == b"\x04\x05":
            return rival.penalty(self)
        elif self.log.scene.startswith("8/") and flow != b"\x04\x0e":
            try:
                s = self.menu.look()
            except TimeoutError:
                s = None
            words = " ".join([s.title, *s.options, *s.notes]) if s else ""
            if "Play again" in words:
                if not self.menu.go("To Mode Select menu"):
                    return
            elif "Highlights" in words or "View" in words:  # repetición; START en cualquier otro momento sería una pausa
                button = agent.START
        self.press(button, .1)
        self.press(0, .6)


def heat_watch(path, state):
    began = time.time()
    with open(path, "w") as f:
        while not state["end"]:
            cpu, battery, level, _ = h.heat()
            print(round(time.time() - began), cpu, battery, level, file=f, flush=True)
            if cpu >= 80 or battery >= 43 or level < 60:
                state["stop"] = f"procesador {cpu} °C, batería {battery} °C, {level} %"
            time.sleep(5)


def net_watch(out):
    """Tres pings sueltos por segundo por cada camino: dicen de qué lado fue una pausa, o que no fue de la red."""
    server = "203.0.113.10"
    door = h.sh("ip route show table all | grep -m1 'default via' | awk '{print $3}'").strip()
    each = {"red-telefono": [h.ADB, "shell", f"ping -D -i 0.33 {server}"], "red-wifi": [h.ADB, "shell", f"ping -D -i 0.33 {door}"],
            "red-mac": ["ping", "--apple-time", "-i", "0.33", server]}
    return [subprocess.Popen(c, stdout=open(out / f"{n}.txt", "w"), stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL) for n, c in each.items()]


def one(out, hands, running=False):
    """Reta al MAC, juega y vuelve a la sala. Devuelve por qué paró, o None. running: el partido ya está abierto."""
    known = set(sorted(rival.OUT.glob("[0-9]*-*"))[:-1 if running else None])
    for _ in range(40):  # de vuelta del partido la sala tarda en aparecer
        s = None if running else h.look()
        if s and ("MAC" in s.marked or "Sala 1" in s.marked or "Room 1" in s.marked):
            h.tap(agent.CRO)
        time.sleep(0 if running else 3)
        if new := set(rival.OUT.glob("[0-9]*-*")) - known:
            break
    else:
        return f"no empezó el partido: {s}"
    folder, state = new.pop(), {"end": False, "stop": None}
    while not (folder / "live").exists():
        time.sleep(.2)
    threading.Thread(target=heat_watch, args=(out / "calor.txt", state), daemon=True).start()
    watchers = net_watch(out)
    began, over = time.time(), lambda: state["stop"] or (folder / "partido.txt").exists() or time.time() - began > 2700
    try:
        while True:
            Local(folder, hands, Reader(folder / "log"), over).play(float("inf"))
    except rival.Over:
        pass
    finally:
        state["end"] = True
        hands.press(0)
        [w.terminate() for w in watchers]
    time.sleep(4)
    subprocess.run([h.ADB, "pull", f"{h.FILES}/partido.log", str(out / "telefono.log")], capture_output=True, stdin=subprocess.DEVNULL)
    shutil.copy2(folder / "log", out / "mac.log")
    same, bad = differ((out / "telefono.log").read_bytes(), (out / "mac.log").read_bytes())
    print(time.strftime("%H:%M:%S"), out.name, "%.1f min" % ((time.time() - began) / 60), rival.summary(folder), "memoria:", same, "iguales" if not bad else f"distinta en {bad[0]}", flush=True)
    return state["stop"] or (None if (folder / "partido.txt").exists() else "no terminó en 25 min")


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("carpeta", type=Path), a.add_argument("-n", type=int, default=5), a.add_argument("--en-curso", action="store_true")
    args = a.parse_args()
    hands = Hands()
    for n in range(1, args.n + 1):
        out = args.carpeta / str(n)
        out.mkdir(parents=True)
        if why := one(out, hands, args.en_curso and n == 1):
            sys.exit(f"paró en el partido {n}: {why}")


if __name__ == "__main__":
    main()
