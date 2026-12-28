"""pes6_rival.py [--sala "Sala 1"] [--nombre MAC] [--servidor host:puerto]: el Mac espera en una sala online de PES6 y juega solo contra quien lo rete.

Acepta cualquier reto, abre el partido como lo haría la app y lo juega con pes6_agent.py: sus reglas o Jev. El que reta es el local: elige
estadio, hora y clima, salta las repeticiones y decide qué hacer en el descanso y al final. Al terminar vuelve a la sala. Se cierra con Ctrl-C.
Cada partido queda en build-qa/rival/<fecha>/log, con un resumen de red y cuadros."""
import argparse, os, re, shutil, signal, socket, subprocess, sys, time, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "server")]
import pes6_agent as agent  # noqa: E402
import pes6_pilot as pilot  # noqa: E402
import salas as s  # noqa: E402
from online_soak import Reader  # noqa: E402

OUT = ROOT / "build-qa" / "rival"


def mod(folder):
    """Lo que suma el mod a la versión, como online::version(): el servidor solo junta a quienes tienen el mismo, o ninguno."""
    zips = sorted(p for p in folder.glob("*") if p.suffix.lower() == ".zip" and p.name[0] != ".") if folder.is_dir() else []
    return "-m%d-%d" % (zlib.crc32(zips[0].read_bytes()), zips[0].stat().st_size) if zips else ""


class Lobby:
    """Un cliente de server/salas.py que entra a una sala y acepta todos los retos."""

    def __init__(self, server, name, game, room):
        self.server = socket.gethostbyname(server[0]), server[1]
        self.name, self.game, self.room = name, game, room
        self.token, self.inside, self.players, self.played = "", False, None, None
        self.open(0)

    def open(self, port):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("", port))
        self.port = self.sock.getsockname()[1]
        self.sock.settimeout(.2)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.connect(self.server)  # no manda nada: solo dice qué dirección local se usa
            self.local = "%s:%d" % (probe.getsockname()[0], self.port)

    def packet(self, kind, **kv):
        kv = dict(token=self.token, **kv) if self.token else kv
        return s.MAGIC + bytes([kind]) + "".join("%s=%s\n" % i for i in kv.items()).encode()

    def hello(self):
        return self.packet(s.HELLO, name=self.name, game=self.game, ping=0, local=self.local)

    def send(self, kind, **kv):
        self.sock.sendto(self.packet(kind, **kv), self.server)

    def take(self, data):
        """Contesta un mensaje del servidor. Devuelve el partido si empezó uno."""
        kind, lines = data[4], data[5:].decode(errors="replace").split("\n")
        kv = s.parse(data[5:])
        if kind == s.WELCOME:
            if self.token != kv["token"]:
                self.token, self.inside = kv["token"], False
            if not self.inside:
                self.send(s.ROOMS_Q)
        elif kind == s.ROOMS:
            for line in lines:
                f = line.removeprefix("room=").split("|")
                if len(f) == 4 and f[1] == self.room:
                    self.send(s.ENTER, id=f[0])
        elif kind == s.ROOM:
            self.inside = bool(kv.get("id"))
            players = sorted(line.split("|")[1] for line in lines if line.startswith("player="))
            if players != self.players:
                self.players = players
                print("%s en %s: %s" % (time.strftime("%H:%M:%S"), self.room, ", ".join(players)), flush=True)
        elif kind == s.INVITE and kv["to"].split("|")[0] != kv["from"].split("|")[0]:
            self.send(s.ANSWER, player=kv["from"].split("|")[0], ok=1)
        elif kind == s.MATCH:
            if kv["session"] == self.played:  # el servidor lo repite hasta saber que terminó
                self.send(s.OVER)
                return None
            self.played = kv["session"]
            return kv

    def wait(self):
        """Hasta que alguien rete."""
        said = 0
        while True:
            if time.time() - said >= 2:
                said = time.time()
                self.sock.sendto(self.hello(), self.server)
            try:
                data, addr = self.sock.recvfrom(2048)
            except OSError:
                continue
            if addr == self.server and data[:4] == s.MAGIC and len(data) >= 5:
                if match := self.take(data):
                    return match

    def over(self):
        self.open(self.port)
        self.sock.sendto(self.hello(), self.server)
        self.send(s.OVER)
        self.inside = False


class Over(Exception):
    pass


def penalty(player):
    """Un paso de la tanda. Antes sale la lista de pateadores: triángulo suelta al elegido, otro va a "Exit" y X sale y empieza.
    Un X de más vuelve a entrar, y con una dirección no sale; por eso las direcciones, al patear, empiezan después."""
    if time.time() - getattr(player, "kicked", 0) > 60:  # tanda nueva (revancha): se parte otra vez por la lista
        player.kick = 0
    player.kicked = time.time()
    player.kick += 1
    button = (agent.TRI, agent.TRI, agent.CRO, 0)[player.kick % 4]
    if player.kick > 20:
        button = agent.CRO | agent.random.choice((0, agent.LEFT, agent.RIGHT))
    player.press(button, agent.random.choice((.08, .08, .7)) if player.kick > 20 else .1)  # solo con toques cortos entran todos y no termina
    player.press(0, .4)


class Rival(agent.Player):
    """Fuera del juego solo elige su equipo, contesta la pausa y patea penales: lo demás lo maneja la persona."""

    def __init__(self, folder, side, proc, log, brain):
        super().__init__(folder / "live", folder / "pad", brain, side)
        self.proc, self.log, self.tapped, self.kick = proc, log, 0, 0

    def press(self, mask, hold=0.0):
        if self.proc.poll() is not None:  # la memoria publicada queda como estaba: sin esto jugaría para siempre
            raise Over
        super().press(mask, hold)

    def button(self):
        self.log.read()
        if self.log.opened > self.log.back:
            return agent.START  # listo; el propio juego ignora lo que sobra
        if self.log.scene[:2] in ("4/", "5/"):
            return agent.CRO
        finals = (self.log.path if hasattr(self.log, "path") else self.dir / "log").read_bytes().count(b"[online] final:")
        if finals > getattr(self, "accepted", 0) and time.time() - self.tapped > 8:  # una vez: apretar de nuevo se arrepiente
            self.accepted = finals
            return agent.CRO
        return 0

    def between(self, mem):
        flow = agent.at(mem, agent.FLOW, 2)
        if flow == b"\x04\x0e":  # saque de arco propio: no sigue hasta que alguien lo patea
            button, every = agent.CRO, 1
        elif flow == b"\x04\x05":  # penales
            return penalty(self)
        else:
            button, every = self.button(), 2
        if button and time.time() - self.tapped > every:
            self.tapped = time.time()
            self.press(button, .1)
        self.press(0, .1)


def summary(folder):
    text = (folder / "log").read_text(errors="replace")
    pings = [float(v) for v in re.findall(r"ping=([\d.]+)ms", text)]
    fps = [float(v) for v in re.findall(r"dibujados/s=([\d.]+)", text)]
    end = folder / "partido.txt"
    return {"final": end.read_text().strip() if end.exists() else "se cerró", "separados": "se separaron" in text, "perdido": "se perdio al rival" in text,
            "ping_ms": [min(pings), sorted(pings)[len(pings) // 2], max(pings)] if pings else None,
            "esperas": [int(v) for v in re.findall(r"esperas=(\d+)/600", text)], "fps_mac": [min(fps), sorted(fps)[len(fps) // 2]] if fps else None}


def disc(path):
    """La huella que calculó el juego (pes6_disc_id.h); vale mientras la ISO no cambie."""
    total = os.path.getsize(path)
    cache, key = OUT / "disco.txt", "%d %d " % (total, os.stat(path).st_mtime_ns)
    if cache.exists() and cache.read_text().startswith(key):
        return cache.read_text().split()[2]
    sys.exit(f"falta la huella del disco en {cache}: copia el disco.txt que dejó el juego al entrar a las salas")


def play(exe, m, lobby, brain=agent.rules):
    folder = OUT / time.strftime("%m%d-%H%M%S")
    folder.mkdir(parents=True)
    (folder / "pad").write_text("0\n")
    side = int(m["side"])
    env = dict(os.environ, PS2X_MUTE="1", PS2X_GS_RENDERER="vk", PS2X_GS_SCALE="1", PS2X_WINDOW="960x432", PS2X_PERF_LOG="1", PS2X_SNAP_DIR=str(folder),
               PS2X_LIVE=str(folder / "live"), PS2X_LIVE_MAP=agent.MAP, PS2X_PAD_SCRIPT=str(folder / "pad"), PES6_ONLINE_DIR=str(folder), PS2X_STATE_HASH="600",
               # lo mismo que pasa la app (pes6_online_match.cpp, start)
               PS2X_NET=f"{side}:{lobby.port}:{m['peer']}", PS2X_NET_ALT=m["local"], PS2X_NET_RELAY="%s:%d" % lobby.server, PS2X_NET_KEEP=lobby.hello().decode("latin-1"),
               PS2X_NET_SESSION=m["session"], PS2X_NET_DELAY=m["delay"], PS2X_CYCLE_TIMED="1", PS2X_IOP_THREAD="0", PES6_SKIP="0", PES6_MOVIES="0",
               PES6_ONLINE_MATCH="1", PES6_ONLINE_RIVAL=m["name"])
    print("%s partido contra %s, mando %d, en %s" % (time.strftime("%H:%M:%S"), m["name"], side + 1, folder), flush=True)
    lobby.sock.close()  # el partido usa el mismo puerto
    proc = subprocess.Popen([str(exe), str(pilot.ELF), str(pilot.ISO)], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=open(folder / "log", "wb"),
                            stderr=subprocess.STDOUT, start_new_session=True)
    log = Reader(folder / "log")
    try:
        while not (folder / "live").exists() and proc.poll() is None:
            time.sleep(.2)
        while True:  # una vuelta por partido: puede haber revancha
            Rival(folder, side, proc, log, brain).play(float("inf"))
    except Over:
        pass
    finally:
        if proc.poll() is None:
            os.killpg(proc.pid, signal.SIGKILL)  # solo el grupo que se abrió aquí
    print("%s terminó: %s" % (time.strftime("%H:%M:%S"), summary(folder)), flush=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--sala", default="Sala 1"), a.add_argument("--nombre", default="MAC")
    a.add_argument("--servidor", default="servidor.example:27710")
    a.add_argument("--exe", default=str(ROOT / "build" / "cmake-dev" / "pes6"))
    a.add_argument("--cerebro", choices=("reglas", "jev"), default="reglas", help="jev gasta tokens, solo durante el partido")
    args = a.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / "pes6"  # copia: se puede compilar mientras corre
    shutil.copy2(args.exe, exe)
    version = re.search(rb"\0(pes6-ps2-\d+)\0", exe.read_bytes())[1].decode()
    host, port = args.servidor.rsplit(":", 1)
    lobby = Lobby((host, int(port)), args.nombre, version + "-" + disc(pilot.ISO) + mod(Path(os.environ.get("PES6_MODS", ROOT / "mods"))), args.sala)
    try:
        while True:
            match = lobby.wait()
            brain = agent.Jev() if args.cerebro == "jev" else agent.rules
            play(exe, match, lobby, brain)
            if args.cerebro == "jev":
                print("jev", brain.summary(), flush=True)
            lobby.over()
    except KeyboardInterrupt:
        lobby.send(s.BYE)


if __name__ == "__main__":
    main()
