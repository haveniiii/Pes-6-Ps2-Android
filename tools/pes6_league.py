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


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--estado", type=Path, required=True)
    a.add_argument("--live", required=True)
    a.add_argument("--partidos", type=int, required=True)
    a.add_argument("--nivel")
    a.add_argument("--fotos", type=Path, required=True)
    args = a.parse_args()
    state = json.loads(args.estado.read_text())
    pilot.STATE = args.estado
    menu, jev, live = menus.Menu(Path(state["run"]), Path(state["pad"])), agent.Jev(args.nivel), agent.Live(args.live)
    camera = Camera(state, args.fotos)
    playing = lambda s: agent.scene(live.read()[1]) is not None or agent.at(live.read()[1], agent.FLOW, 2) == b"\x04\x0e"
    results = []
    for n in range(args.partidos):
        before = fixture(menu.look())
        if not menus.reach(menu, jev, "Play the next league match: go through the screens before it until the match is being played", 40, playing):
            sys.exit(f"no llegó al partido desde {before}")
        camera.on = False
        out = agent.Player(args.live, state["pad"], jev, trace=str(args.fotos / f"partido{n + 1}.jsonl")).play(1500)
        results.append(out["marcador"])
        print(f"{before}: {out['marcador']}", flush=True)
        camera.on = True
        # sin pantalla de texto no hay a quién preguntar: X pasa resultados y premios
        end = time.time() + 180
        while time.time() < end and fixture(menu.look()) in (None, before):
            s = menu.look()
            menu.tap(agent.CRO if (s.options or s.notes) and s.title != "Highlights" else agent.START)  # de las repeticiones solo se sale con START
            time.sleep(1.5)
        print("   ahora:", fixture(menu.look()) or str(menu.look())[:200], flush=True)
    camera.on = False
    print("resultados", results, "ganados", sum(x > y for x, y in results), "de", len(results), jev.summary())


if __name__ == "__main__":
    main()
