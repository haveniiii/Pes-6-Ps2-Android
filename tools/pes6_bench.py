"""pes6_bench.py <estado> [-n 3] [--cerebro jev] [--segundos 460]: juega n partidos a la vez desde un estado congelado (PS2X_SAVE) y cuenta los resultados.

Las trazas quedan en build-qa/banco/<cerebro>-<i>/. Más de cuatro a la vez satura un Mac de 8 núcleos y las respuestas de Jev llegan tarde."""
import argparse
import json
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pes6_agent import MAP  # noqa: E402
from pes6_pilot import ELF, ISO  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent


def match(i, args):
    out = ROOT / "build-qa" / "banco" / f"{args.cerebro}-{i}"
    out.mkdir(parents=True, exist_ok=True)
    pad, live = out / "pad", out / "live.bin"
    pad.write_text("0\n")
    env = dict(os.environ, PES6_MOVIES="0", PS2X_WINDOW="800x360", PS2X_GS_SCALE="1", PS2X_MUTE="1", PS2X_PAD_SCRIPT=str(pad), PS2X_GS_RENDERER="vk", PS2X_SNAP_DIR=str(out), PS2X_LOAD=str(args.estado.resolve()),
               PS2X_LIVE=str(live), PS2X_LIVE_MAP=MAP, PS2X_LIVE_EVERY="2")
    live.unlink(missing_ok=True)
    time.sleep(2 * i)
    with open(out / "game.log", "w") as log:
        game = subprocess.Popen([ROOT / "build/cmake-dev/pes6", ELF, ISO], cwd=ROOT, env=env, stdout=log, stderr=log)
        try:
            for _ in range(120):
                if live.exists() and "[savestate] loaded" in (out / "game.log").read_text(errors="replace"):
                    break
                time.sleep(.5)
            done = subprocess.run([sys.executable, ROOT / "tools/pes6_agent.py", "--live", live, "--pad", pad, "--cerebro", args.cerebro, "--segundos", str(args.segundos), *(["--nivel", args.nivel] if args.nivel else []),
                                   "--traza", out / "traza.jsonl"], capture_output=True, text=True)
        finally:
            game.terminate()
            game.wait()
    if done.returncode:
        return {"error": done.stderr[-400:]}
    return json.loads(done.stdout)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("estado", type=Path)
    a.add_argument("-n", type=int, default=3)
    a.add_argument("--cerebro", default="jev")
    a.add_argument("--nivel")
    a.add_argument("--segundos", type=float, default=460)
    args = a.parse_args()
    with ThreadPoolExecutor(args.n) as pool:
        results = list(pool.map(lambda i: match(i, args), range(args.n)))
    for r in results:
        print(json.dumps(r, ensure_ascii=False))
    scores = [r["marcador"] for r in results if r.get("marcador")]
    print(f"ganados {sum(a > b for a, b in scores)}, empatados {sum(a == b for a, b in scores)}, perdidos {sum(a < b for a, b in scores)} de {len(results)}; goles {sum(s[0] for s in scores)}-{sum(s[1] for s in scores)}")


if __name__ == "__main__":
    main()
