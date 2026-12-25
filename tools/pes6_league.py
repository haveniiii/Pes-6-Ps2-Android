"""pes6_league.py --estado <pilot.json> --live <archivo> --partidos N [--nivel beginner] [--fotos dir]: Jev juega las próximas N fechas de una liga ya abierta en su menú.

Entre partidos guarda una foto cada pocos segundos: así se revisan la tabla, el campeón y los premios. Imprime el marcador de cada fecha."""
import argparse
import json
import re
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pes6_agent as agent  # noqa: E402
import pes6_menu as menus  # noqa: E402
import pes6_pilot as pilot  # noqa: E402


def fixture(screen):
    """"Season 1 Fixture 2", "Season 1 Final fixture" o "Season 1" (terminada) del menú de la liga, o None en otra pantalla."""
    return next((o for o in screen.options if re.fullmatch(r"Season \d+( Fixture \d+| Final fixture)?", o)), None) if screen.help else None


class Camera:
    def __init__(self, state, folder, every=3.0):
        self.state, self.folder, self.every, self.on, self.n = state, folder, every, False, 0
        folder.mkdir(parents=True, exist_ok=True)
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while True:
            time.sleep(self.every)
            if self.on:
                try:
                    shot = pilot.look(self.state, "liga")["shot"]
                    self.n += 1
                    Path(shot).rename(self.folder / f"{self.n:03d}.png")
                except Exception as e:  # una foto perdida no detiene la liga
                    print("foto:", e, file=sys.stderr, flush=True)


def finished(name):
    return bool(name) and re.fullmatch(r"Season \d+", name) is not None


def cool(limit):
    """En el teléfono, espera en el menú a que la batería baje de `limit` °C (el puente deja la lectura en temperatura.txt)."""
    path, limit_c = limit
    while path and float(path.read_text() or 0) > limit_c:
        time.sleep(20)


def leave(s, same):
    """El botón que saca de una pantalla entre partidos: X, o START en las repeticiones y donde X ya no cambió nada."""
    return agent.START if not (s.options or s.notes) or s.title == "Highlights" or same % 4 >= 2 else agent.CRO


def back_to_league(menu, before, seconds):
    """Pasa lo que haya hasta el menú de la liga en otra fecha; devuelve su nombre o None."""
    end, last, same = time.time() + seconds, None, 0
    while time.time() < end:
        s = menu.look()
        same, last = same + 1 if s == last else 0, s
        if fixture(s) not in (None, before):
            return fixture(s)
        if fixture(s) is None:
            menu.tap(leave(s, same))
        time.sleep(1.5)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--estado", type=Path, required=True)
    a.add_argument("--live", required=True)
    a.add_argument("--partidos", type=int, default=99, help="cuántos jugar; sin esto, hasta terminar la temporada con su ceremonia")
    a.add_argument("--nivel")
    a.add_argument("--fotos", type=Path, required=True)
    a.add_argument("--guardar", type=int, default=0, help="guarda cada N fechas en una casilla vacía")
    a.add_argument("--temperatura", type=Path, help="archivo con los °C de la batería: entre fechas espera a que baje de --hasta")
    a.add_argument("--hasta", type=float, default=37.5)
    args = a.parse_args()
    state = json.loads(args.estado.read_text())
    pilot.STATE = args.estado
    menu, jev, live = menus.Menu(Path(state["run"]), Path(state["pad"])), agent.Jev(args.nivel), agent.Live(args.live)
    camera = Camera(state, args.fotos)
    playing = lambda s: agent.scene(live.read()[1]) is not None or agent.at(live.read()[1], agent.FLOW, 2) == b"\x04\x0e"
    match = lambda: agent.Player(args.live, state["pad"], jev, trace=str(args.fotos / f"partido{len(results) + 1}.jsonl")).play(1500)["marcador"]
    results, now = [], fixture(menu.look())
    if not now:  # retoma también a mitad de un partido o desde una pantalla intermedia
        if agent.at(live.read()[1], agent.FLOW)[0] == 4:
            print("partido ya empezado:", match(), flush=True)
        now = back_to_league(menu, None, 240)

    def keep(why):
        menus.pick_icon(menu, "Save")
        time.sleep(2)
        print(f"   guardar {why}:", menus.save(menu), flush=True)
        time.sleep(2)

    while len(results) < args.partidos and not finished(now):
        cool((args.temperatura, args.hasta))
        for _ in range(2):  # un segundo intento si los menús se atascan
            if menus.reach(menu, jev, "Play the next league match: go through the screens before it until the match is being played", 40, playing):
                break
        else:
            sys.exit(f"no llegó al partido desde {now}")
        camera.on = False
        results.append(match())
        print(f"{now}: {results[-1]}", flush=True)
        camera.on = True
        before, now = now, back_to_league(menu, now, 240)
        if not now:
            sys.exit(f"no volvió a la liga después de {before}: {str(menu.look())[:200]}")
        print("   ahora:", now, flush=True)
        camera.on = False
        if args.guardar and len(results) % args.guardar == 0 and not finished(now):
            keep(f"tras {before}")
    if finished(now):
        keep("la temporada terminada")
        camera.on = True
        menus.pick_icon(menu, "To ceremony")
        time.sleep(75)  # la ceremonia entera, sin apurarla, para tenerla en fotos
        print("   después de la ceremonia:", back_to_league(menu, now, 120), flush=True)
    camera.on = False
    print("resultados", results, "ganados", sum(x > y for x, y in results), "de", len(results), jev.summary())


if __name__ == "__main__":
    main()
