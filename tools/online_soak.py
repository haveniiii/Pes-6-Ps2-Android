"""online_soak.py [-n partidos] [-p a la vez] [--sin-pausas] [--cada s] [--semilla N]: partidos online completos en este Mac, uno contra uno, sin mirar.

Cada partido son dos copias del juego conectadas directo, sin servidor. Juegan al azar, piden pausas y entran a sus menús, y pasan solas la
presentación, el entretiempo, el alargue y los penales. Cada 300 cuadros compara la memoria de los dos juegos: una diferencia cuenta como
falla aunque el partido siga. Termina con una línea por partido; sale con 1 si alguno no llegó al final.
Lo de cada partido queda en build-qa/tanda/<n>/{A,B}. La misma semilla repite los mismos equipos y casi las mismas jugadas."""
import argparse, os, random, re, shutil, signal, subprocess, sys, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import pes6_menu  # noqa: E402
import pes6_pilot as pilot  # noqa: E402

X, O, T, S, ST, U, R, D, L, L1, R1 = 0x4000, 0x2000, 0x1000, 0x8000, 0x8, 0x10, 0x20, 0x40, 0x80, 0x400, 0x800
OUT = ROOT / "build-qa" / "tanda"
LIMIT = 45 * 60  # s; un partido de 10 minutos con alargue y penales cabe de sobra
STUCK = 12 * 60   # s sin que se mueva el reloj; los penales van enteros con el reloj quieto


class Side:
    def __init__(self, folder, exe, side, port, session):
        self.dir = folder
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        self.pad(0)
        env = dict(os.environ, PS2X_MUTE="1", PS2X_UNTHROTTLED="1", PS2X_GS_RENDERER="vk", PS2X_GS_SCALE="1", PS2X_WINDOW="480x216", PS2X_PERF_LOG="1",
                   PS2X_SNAP_DIR=str(folder), PS2X_PAD_SCRIPT=str(folder / "pad"), PES6_ONLINE_DIR=str(folder), PES6_MOVIES="0", PES6_SKIP="0",
                   PS2X_CYCLE_TIMED="1", PS2X_STATE_HASH="300", PS2X_IOP_THREAD="0", PES6_ONLINE_MATCH="1", PES6_ONLINE_RIVAL="RIVAL", PS2X_NET_DELAY="5",
                   PS2X_NET=f"{side}:{port + side}:127.0.0.1:{port + 1 - side}", PS2X_NET_SESSION=str(session))
        self.log = folder / "log"
        self.proc = subprocess.Popen([str(exe), str(pilot.ELF), str(pilot.ISO)], cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                     stdout=open(self.log, "wb"), stderr=subprocess.STDOUT, start_new_session=True)

    def pad(self, mask):
        pilot.write_pad(str(self.dir / "pad"), mask)

    def tap(self, mask, hold=.08):
        self.pad(mask)
        time.sleep(hold)
        self.pad(0)

    def done(self):
        return self.log.read_bytes().count(b"pausa: listo")

    def text(self):  # lo escrito en la pantalla
        f = self.dir / "2d.txt"
        f.unlink(missing_ok=True)
        (self.dir / "2d.req").touch()
        for _ in range(20):
            time.sleep(.1)
            if f.exists():
                time.sleep(.2)
                return f.read_text(errors="replace")
        return ""

    def how(self):
        f = self.dir / "partido.txt"
        return f.read_text().strip() if f.exists() else ""

    def kill(self):
        if self.proc.poll() is None:
            os.killpg(self.proc.pid, signal.SIGKILL)  # solo el grupo que se abrió aquí


def hashes(log):  # vblank -> memoria del juego. En la pausa cada lado va a solas; al volver, el mismo vblank se repite y vale el último
    out = {}
    for line in log.splitlines():
        if m := re.match(rb"\[statehash\] vblank=(\d+) cycle=(\d+) ram=(\w+)", line):
            out[int(m[1])] = m[2], m[3]
        elif b"pausa guardada" in line:
            back = int(re.search(rb"vblank=(\d+)", line)[1])
        elif b"pausa: de vuelta" in line:
            out = {v: h for v, h in out.items() if v <= back}
    return out


def differ(a, b):  # cuántas se compararon y los vblank que no coinciden
    a, b = hashes(a), hashes(b)
    both = sorted(a.keys() & b.keys())
    return len(both), [v for v in both if a[v] != b[v]]


class Reader:  # lo nuevo del registro
    def __init__(self, path):
        self.path, self.at = path, 0
        self.clock, self.scene, self.opened, self.back, self.menu = None, "", 0, 0, False
        self.moved = time.time()

    def read(self):
        with open(self.path, "rb") as f:
            f.seek(self.at)
            data = f.read()
        data = data[:data.rfind(b"\n") + 1]
        self.at += len(data)
        text = data.decode(errors="replace")
        for m in re.finditer(r"reloj=(\d+)", text):
            if int(m[1]) != self.clock:
                self.clock, self.moved = int(m[1]), time.time()
        for m in re.finditer(r"escena (\S+)", text):
            self.scene = m[1]
        for m in re.finditer(r"activate (\d+) \(0x008f6000", text):
            self.menu = m[1] == "13"  # descanso o resultado: ahí un X a ciegas puede empezar otro partido
        self.opened += text.count("pausa: abierta")
        self.back += text.count("de vuelta")


def wander(side, rng):  # en la pausa: entra a una opción (nunca a Quit Match, la última), sale y sigue
    was = side.done()
    time.sleep(1.5)
    for _ in range(rng.randrange(8)):
        side.tap(D)
        time.sleep(.25)
    for b in (X, rng.choice((D, R, L)), T, T, T, ST):
        if side.done() > was:
            return  # ya salió: otro START pediría una pausa nueva
        side.tap(b)
        time.sleep(rng.uniform(.4, 1.5))


def play(n, exe, args):
    rng = random.Random(args.semilla + n)
    folder = OUT / str(n)
    sides = [Side(folder / "AB"[i], exe, i, 28100 + 2 * n, args.semilla + n + 1) for i in (0, 1)]
    log, began, asked, seen = Reader(sides[0].log), time.time(), time.time(), 0
    try:
        while time.time() - began < LIMIT and time.time() - log.moved < STUCK and all(s.proc.poll() is None for s in sides) and not any(s.how() for s in sides):
            log.read()
            if log.opened > seen:
                seen = log.opened
                each = [threading.Thread(target=wander, args=(s, random.Random(rng.random()))) for s in sides]
                [t.start() for t in each], [t.join() for t in each]
            elif log.opened > log.back:
                time.sleep(.5)
            elif log.clock and log.clock < 18000 and time.time() - log.moved < 6:
                for s in sides:
                    s.pad(rng.choice((U, D, L, R, U | R, D | L, 0)) | rng.choice((X, X, O, S, T, R1, L1, 0)))
                time.sleep(rng.uniform(.1, .5))
                if not args.sin_pausas and time.time() - asked > args.cada:
                    asked = time.time()
                    [s.pad(0) for s in sides]
                    time.sleep(.2)
                    rng.choice(sides).tap(ST)
            elif log.clock == 0 and log.scene.startswith("8/"):  # mira antes de tocar: un X de más en el menú del final empieza otro partido
                words, s = sides[0].text(), rng.choice(sides)
                log.read()
                if "Play again" in words:
                    try:
                        if pes6_menu.Menu(s.dir, s.dir / "pad").go("To Mode Select menu"):
                            s.tap(X)
                            time.sleep(3)
                    except TimeoutError:
                        pass  # se está cerrando
                elif log.menu:
                    if "To Mode Select" in words:  # un descanso: la primera opción sigue el partido
                        s.tap(X)
                    time.sleep(.5)
                elif "Highlights" in words:
                    s.tap(ST)
                    time.sleep(.5)
                elif "Exit" in words:  # la lista de pateadores: triángulo suelta al elegido, otro va a "Exit" y X sale
                    for s in sides:
                        for b in (T, T, X):
                            s.tap(b)
                            time.sleep(.3)
                elif words:
                    for s in sides:  # con un toque corto los penales entran todos y la muerte súbita no termina: algunos van con toda la fuerza
                        s.tap(X | rng.choice((0, L, R)), rng.choice((.08, .08, .7)))
                        time.sleep(.2)
                        log.read()
                        if log.menu:
                            break
                    if rng.random() < .3:
                        rng.choice(sides).tap(ST)
            else:  # menús, presentación, saques, entretiempo y final
                for s in sides:
                    if log.clock is None or log.clock == 0 and "4/" in log.scene and rng.random() < .3:
                        s.tap(rng.choice((D, R)))  # equipos distintos
                    s.tap(X)
                    time.sleep(.3)
                if (log.clock == 0 or log.clock and time.time() - log.moved > 15) and rng.random() < .3:  # las repeticiones, también la de un gol, solo salen con START
                    rng.choice(sides).tap(ST)
        time.sleep(1.5)
        end = [s.how() or ("se cayó (%s)" % s.proc.returncode if s.proc.poll() not in (None, 0) else "sin terminar") for s in sides]
    finally:
        [s.kill() for s in sides]
    log.read()
    count, bad = differ(*(s.log.read_bytes() for s in sides))
    good = count > 0 and not bad and "fin" in end and not {"separado"} & set(end) and not any("cayó" in e for e in end)
    print("%s partido %d: %s / %s, %d pausas, reloj %s, %.0f min, memoria: %d comparadas, %s" % ("BIEN" if good else "MAL ", n, *end, log.back, log.clock, (time.time() - began) / 60, count, "distinta desde el cuadro %d" % bad[0] if bad else "iguales"), flush=True)
    return good


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("-n", type=int, default=1), a.add_argument("-p", type=int, default=1)
    a.add_argument("--sin-pausas", action="store_true"), a.add_argument("--cada", type=float, default=60, help="segundos entre pausas"), a.add_argument("--semilla", type=int, default=1)
    a.add_argument("--exe", default=str(ROOT / "build" / "cmake-dev" / "pes6"))
    args = a.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / f"pes6-{os.getpid()}"  # copia: se puede compilar mientras corre
    shutil.copy2(args.exe, exe)
    good, gate, all_ = [], threading.Semaphore(args.p), []

    def one(n):
        with gate:
            good.append(play(n, exe, args))
    try:
        for n in range(args.n):
            all_.append(threading.Thread(target=one, args=(n,), daemon=True))
            all_[-1].start()
        [t.join() for t in all_]
    finally:
        exe.unlink(missing_ok=True)
    print("%d de %d bien" % (sum(good), args.n))
    return 0 if sum(good) == args.n else 1


if __name__ == "__main__":
    sys.exit(main())
