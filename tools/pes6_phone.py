"""pes6_phone.py <carpeta>: el PES6 abierto en el teléfono visto como una ejecución local, para usar con él pes6_menu y pes6_league.

El juego necesita en env.txt lo que imprime `pes6_phone.py --env`. Antes de abrirlo hay que crear live.bin desde
adb con permiso 666: si lo crea el juego, adb no puede leerlo. Copia live.bin sin parar, manda los cambios de <carpeta>/pad, atiende
2d.req y shot.req y deja los °C de la batería en temperatura.txt. Suelta el mando y termina si se corta el cable."""
import json
import os
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pes6_agent as agent  # noqa: E402

ADB = os.environ.get("ADB", "/opt/homebrew/share/android-commandlinetools/platform-tools/adb")
FILES = "/sdcard/Android/data/org.ps2recomp.pes6/files"
SIZE = 8 + sum(n for _, n in agent.ZONES)
ENV = f"PS2X_SNAP_DIR={FILES}\nPS2X_LIVE={FILES}/live.bin\nPS2X_LIVE_MAP={agent.MAP}\nPS2X_LIVE_EVERY=2\n"


def fetch(name):
    return subprocess.run([ADB, "exec-out", "cat", f"{FILES}/{name}"], capture_output=True).stdout


def main():
    if sys.argv[1] == "--env":
        print(ENV, end="")
        return
    here = Path(sys.argv[1])
    (here / "shots").mkdir(parents=True, exist_ok=True)
    pad, live, log = here / "pad", here / "live.bin", here / "game.log"
    pad.write_text("0\n")
    log.touch()
    live.write_bytes(bytes(SIZE))
    (here / "pilot.json").write_text(json.dumps({"pid": os.getpid(), "sh": os.getpid(), "run": str(here), "log": str(log), "started": time.time(), "shots": 0, "pad": str(pad)}))
    shell = subprocess.Popen([ADB, "shell"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, text=True, bufsize=1)
    send = lambda line: print(line, file=shell.stdin, flush=True)
    lost = threading.Event()

    def memory():
        stream = subprocess.Popen([ADB, "exec-out", f"while cat {FILES}/live.bin; do :; done"], stdout=subprocess.PIPE, bufsize=0)
        with open(live, "r+b") as f:
            while True:
                data = b""
                while len(data) < SIZE:
                    part = stream.stdout.read(SIZE - len(data))
                    if not part:
                        lost.set()
                        return
                    data += part
                if data[0] & 1:  # a medio escribir en el teléfono
                    continue
                os.pwrite(f.fileno(), b"\1\0\0\0", 0)  # impar: quien lea en este instante, que espere
                os.pwrite(f.fileno(), data[4:], 4)
                os.pwrite(f.fileno(), data[:4], 0)

    def requests():
        while not lost.is_set():
            for ask, answer in (("2d.req", "2d.txt"), ("shot.req", "shot.ppm")):
                if not (here / ask).exists():
                    continue
                subprocess.run([ADB, "shell", f"cd {FILES}; rm -f {answer}; echo {answer} > {ask}; i=0; while [ ! -s {answer} ] && [ $i -lt 100 ]; do sleep .03; i=$((i+1)); done; sleep .05"])
                data = fetch(answer)
                (here / ask).unlink(missing_ok=True)
                (here / (answer + ".tmp")).write_bytes(data)
                if data:
                    os.replace(here / (answer + ".tmp"), here / answer)
            time.sleep(.01)

    def battery():
        while not lost.is_set():
            text = subprocess.run([ADB, "shell", "dumpsys battery"], capture_output=True, text=True).stdout
            values = dict(line.strip().split(": ", 1) for line in text.splitlines() if ": " in line)
            if "temperature" in values:
                (here / "temperatura.txt").write_text(str(int(values["temperature"]) / 10))
                with open(here / "bateria.log", "a") as f:
                    print(time.strftime("%T"), values["temperature"], values["level"], file=f)
            time.sleep(15)

    for work in (memory, requests, battery):
        threading.Thread(target=work, daemon=True).start()
    last = None
    try:
        while not lost.is_set() and shell.poll() is None:
            mask = pad.read_text().strip()
            if mask and mask != last:
                send(f"echo {mask} > {FILES}/pad.txt")
                last = mask
            time.sleep(.004)
        print("se cortó la conexión con el teléfono", flush=True)
    finally:
        subprocess.run([ADB, "shell", f"echo 0 > {FILES}/pad.txt"])


if __name__ == "__main__":
    main()
