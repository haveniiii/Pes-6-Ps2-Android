#!/usr/bin/env python3
"""pes6_master.py [--semanas N] [--cada K]: una Liga Máster en el Mac, sola y sin Jev: juega con las reglas de pes6_agent, guarda, cierra, carga y compara.

Usa su propia tarjeta (build/disc-lm, copia de build/disc): no toca las partidas de nadie. Parte cargando la partida más nueva de esa tarjeta.
Cada K partidos guarda en una casilla vacía, cierra el juego, lo abre, carga y exige lo mismo en pantalla (fecha, rival, fondos, sueldos); después vuelve a
guardar y compara los dos archivos byte a byte. Queda en build-qa/lm: registro (log), pasos.txt y resumen.txt."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pes6_agent as agent  # noqa: E402
import pes6_menu as menus  # noqa: E402
import pes6_pilot as pilot  # noqa: E402
from pes6_agent import CRO, DOWN, START, TRI  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
DISC, OUT = ROOT / "build" / "disc-lm", ROOT / "build-qa" / "lm"
CARD = DISC / "mc0"


class Game:
    """El juego abierto en el Mac. scene sale del registro."""

    def __init__(self):
        self.menu_, self.at = menus.Menu(OUT, OUT / "pad"), 0
        self.scene = ""
        (OUT / "pad").write_text("0\n")
        (OUT / "live.bin").unlink(missing_ok=True)
        exe = OUT / "pes6"  # copia: se puede compilar mientras corre
        shutil.copy2(ROOT / "build" / "cmake-dev" / "pes6", exe)
        env = dict(os.environ, PS2X_MUTE="1", PS2X_GS_RENDERER="vk", PS2X_GS_SCALE="1", PS2X_WINDOW="480x216", PS2X_PERF_LOG="1", PES6_MOVIES="0",
                   PS2X_SNAP_DIR=str(OUT), PS2X_PAD_SCRIPT=str(OUT / "pad"),
                   PS2X_LIVE=str(OUT / "live.bin"), PS2X_LIVE_MAP=agent.MAP, PS2X_LIVE_EVERY="2")  # sin PS2X_UNTHROTTLED: acelerado, el juego no encuentra la tarjeta de memoria
        self.proc = subprocess.Popen(["nice", "-n", "5", str(exe), str(DISC / "SLES_542.03"), str(pilot.ISO)], cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                     stdout=open(OUT / "log", "wb"), stderr=subprocess.STDOUT)

        for _ in range(120):  # mientras carga no atiende pedidos
            self.read()
            if self.scene.startswith(("2/", "3/")):
                break
            time.sleep(1)

    def read(self):
        with open(OUT / "log", "rb") as f:
            f.seek(self.at)
            data = f.read()
        self.at += data.rfind(b"\n") + 1
        for line in data[:data.rfind(b"\n") + 1].decode(errors="replace").splitlines():
            if m := re.search(r"escena (\S+)", line):
                self.scene = m[1]

    def look(self):
        if self.proc.poll() is not None:
            sys.exit(f"el juego se cerró ({self.proc.returncode})")
        return self.menu_.look()

    def tap(self, mask, hold=.1):
        pilot.write_pad(str(OUT / "pad"), mask)
        time.sleep(hold)
        pilot.write_pad(str(OUT / "pad"), 0)
        time.sleep(.2)

    def close(self):
        self.proc.terminate()
        self.proc.wait()


def hub(s):
    """El menú de la Liga Máster en palabras: lo que debe volver igual después de cargar. None en otra pantalla."""
    if "Team salary" not in s.options or "Funds" not in s.options:
        return None
    icons = ("Locker Room", "Data", "Negotiations", "Regulate condition", "Development sheet", "Edit team", "General Settings", "Save", "To Mode Select menu", "Help", "Topics", "OK")
    return tuple(sorted(o for o in s.options if o not in icons and not o.startswith("To next")))


def load(game):
    """Del arranque al menú de la liga, con la partida más nueva: el cursor parte en ella."""
    for _ in range(120):
        s = game.look()
        if hub(s) and "Topics" not in s.options:
            return hub(s)
        if s.help.startswith(menus.TOP):
            game.tap(DOWN)
            game.tap(CRO)
        elif s.title == "MODE SELECT":
            if "Load Data" in s.options and s.marked != "Load Data":
                game.tap(DOWN)
            else:
                game.tap(CRO)
        elif "Load Data" in s.options:
            if any(o.startswith("Data saved in") for o in s.options) and "Master League" in s.options:
                game.tap(CRO)
        elif s.options or s.notes:
            game.tap(CRO)
        else:
            game.tap(START)
        time.sleep(1.5)
    sys.exit("no llegó a la liga: " + str(game.look())[:200])


def newest():
    return max((d for d in CARD.iterdir() if re.search(r"PES6\d+$", d.name)), key=lambda d: max(f.stat().st_mtime for f in d.iterdir()))


def save(game):
    menus.pick_icon(game.menu_, "Save")
    time.sleep(2)
    s = game.look()
    if "Save Data" not in s.options:  # game data, la primera
        game.tap(CRO)
        time.sleep(1.5)
    if not menus.save(game.menu_):
        sys.exit("no guardó")
    time.sleep(2)
    for _ in range(6):
        if hub(game.look()):
            return newest()
        game.tap(TRI)
        time.sleep(1.5)
    sys.exit("no volvió del guardado")


def differ(a, b):
    """{archivo: bytes distintos} entre dos partidas guardadas."""
    out = {}
    for f in sorted(a.iterdir()):
        x, y = f.read_bytes(), next(g for g in b.iterdir() if g.name.replace(b.name, "") == f.name.replace(a.name, "")).read_bytes()
        out[f.name.replace(a.name, "*")] = abs(len(x) - len(y)) + sum(p != q for p, q in zip(x, y))
    return out


def play(game, note):
    """Del menú de la liga a la fecha siguiente. Juegan las reglas de pes6_agent, sin red: aquí el mando no se puede dejar en la COM."""
    was, score, began, last, same = hub(game.look()), None, time.time(), None, 0
    menus.pick_icon(game.menu_, "To next match")
    while time.time() - began < 45 * 60:
        game.read()
        if score is None and game.scene.startswith(("8/", "9/")):
            score = agent.Player(OUT / "live.bin", OUT / "pad", agent.rules).play(1800)["marcador"]
            note(f"marcador {score}")
            continue
        s = game.look()
        now = hub(s)
        same, last = same + 1 if s == last else 0, s
        if now and "Topics" in s.options:
            game.menu_.go("OK")
            game.tap(CRO)
        elif now and now != was:
            return score, now
        else:
            note(f"{game.scene} {str(s)[:200]}")
            game.tap(START if not (s.options or s.notes) or s.title == "Highlights" or same % 4 >= 2 else CRO)
        time.sleep(1.2)
    sys.exit("no volvió a la liga en 45 min")


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--semanas", type=int, default=1, help="partidos por jugar")
    a.add_argument("--cada", type=int, default=1, help="guardar, cerrar y cargar cada tantos partidos")
    args = a.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    good = True
    with open(OUT / "pasos.txt", "w") as steps, open(OUT / "resumen.txt", "a") as result:
        note = lambda t: print(time.strftime("%H:%M:%S"), t, file=steps, flush=True)

        def say(t):
            print(t, flush=True)
            print(time.strftime("%F %T"), t, file=result, flush=True)
        game = Game()
        try:
            say(f"cargada: {load(game)}")
            for n in range(1, args.semanas + 1):
                score, now = play(game, note)
                say(f"partido {n}: {score} {now}")
                if n % args.cada:
                    continue
                first = save(game)
                now = hub(game.look())
                game.close()
                game = Game()
                back = load(game)
                second = save(game)
                bytes_ = differ(first, second)
                good &= back == now
                say(f"{'BIEN' if back == now else 'MAL '} guardar, cerrar y cargar en {first.name[-3:]}; guardar otra vez cambia {bytes_}" + ("" if back == now else f"\n  antes {now}\n  después {back}"))
                shutil.rmtree(second)  # la copia de comparación, creada recién aquí
        finally:
            game.close()
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
