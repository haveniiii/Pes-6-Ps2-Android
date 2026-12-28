#!/usr/bin/env python3
"""pes6_heat.py <carpeta> [-n 2] [--env K=V ...] [--seguir]: n partidos COM contra COM seguidos en el teléfono, sin enfriar, y su resumen.

Abre PES6, llega solo al partido (Exhibition, 10 min), pasa repeticiones, entretiempo, alargue y penales, y al final elige jugar otra vez.
Deja en <carpeta> el registro con la hora de cada línea (pes6.log), las temperaturas (calor.txt) y las pantallas que pasó (pasos.txt).
Para solo a 80 °C en un sensor, con la batería bajo 60 % o si PES6 pierde la pantalla. Siempre cierra PES6 y devuelve env.txt.
--seguir usa el PES6 ya abierto. No arranca si el teléfono está ocupado, con la batería sobre 37,5 °C o bajo 60 %."""
import argparse
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import medir_partido  # noqa: E402
from pes6_agent import CRO, DOWN, LEFT, RIGHT, START, TRI, UP  # noqa: E402
from pes6_menu import Screen  # noqa: E402
from pes6_phone import ADB, FILES  # noqa: E402

APP = "org.ps2recomp.pes6"
BASE = f"PES6_MOVIES=0\nPS2X_SNAP_DIR={FILES}\n"
SENSORS = "for z in /sys/class/thermal/thermal_zone*; do echo $(cat $z/type) $(cat $z/temp); done 2>/dev/null"


def sh(command):
    return subprocess.run([ADB, "shell", command], capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL).stdout


def front():
    return APP in sh("dumpsys activity activities | grep topResumedActivity")


def heat():
    """(°C del sensor más caliente de CPU o GPU, °C de la batería, % de batería, topes de frecuencia en MHz)"""
    hot = max((int(t) for t in re.findall(r"^(?:cpu|gpu)\S* (\d+)$", sh(SENSORS), re.M)), default=0) / 1000
    text = sh("dumpsys battery; cat /sys/devices/system/cpu/cpu[04]/cpufreq/scaling_max_freq")
    value = lambda name: int(re.search(rf"^\s*{name}: (\d+)", text, re.M)[1])
    return hot, value("temperature") / 10, value("level"), [int(f) // 1000 for f in re.findall(r"^\d+$", text, re.M)]


def tap(mask, hold=.12):
    sh(f"echo {mask:x} > {FILES}/pad.txt; sleep {hold}; echo 0 > {FILES}/pad.txt")


def look():
    return Screen(sh(f"cd {FILES}; rm -f 2d.txt; echo 2d.txt > 2d.req; i=0; while [ ! -s 2d.txt ] && [ $i -lt 60 ]; do sleep .05; i=$((i+1)); done; sleep .1; cat 2d.txt"))


class Log(threading.Thread):
    """Copia el registro mientras crece, con la hora, y recuerda reloj, escena y módulo."""

    def __init__(self, path):
        super().__init__(daemon=True)
        self.clock, self.scene, self.menu, self.moved, self.out, self.short = 0, "", False, time.time(), open(path, "w"), False
        self.stream = subprocess.Popen([ADB, "shell", f"tail -n +1 -f {FILES}/pes6.log"], stdout=subprocess.PIPE, text=True, errors="replace", stdin=subprocess.DEVNULL)

    def run(self):
        for line in self.stream.stdout:
            self.out.write(time.strftime("%H:%M:%S ") + line)
            self.out.flush()
            if m := re.search(r"reloj=(\d+)", line):
                if int(m[1]) != self.clock:
                    self.clock, self.moved = int(m[1]), time.time()
            if m := re.search(r"escena (\S+)", line):
                self.scene = m[1]
            if m := re.search(r"activate (\d+) \(0x008f6000", line):
                self.menu = m[1] == "13"


def no_extra(look, tap):
    """En General Settings: sin alargue ni penales, para que el partido de prueba termine en los 90. Deja el cursor arriba, en lo que sigue."""
    def on_row(s):  # el valor marcado no sale entre las opciones: en su fila queda solo el nombre
        return s.marked in ("Yes", "No") and not any(abs(at[1] - s.options["Match Type : EX."][1]) < 3 for o, at in s.options.items() if o != "Match Type : EX.")
    for button, there in ((DOWN, on_row), (UP, lambda s: s.marked.startswith("To "))):
        for _ in range(14):
            s = look()
            if s.title != "General Settings":
                return
            if there(s):
                break
            tap(button)
            time.sleep(.4)
        if button == DOWN and there(s) and s.marked == "Yes":
            tap(RIGHT)
            time.sleep(.4)
            print("alargue y penales:", look().marked, flush=True)


def drive(log, matches, note):
    """Un paso del partido. Devuelve los partidos que quedan."""
    still = time.time() - log.moved
    if log.scene.startswith("8/") and log.clock and still < 20:
        time.sleep(2)
        return matches
    s = look()
    words = " ".join([s.title, *s.options, *s.notes])
    if os.environ.get("PES6_SIN_SALTAR") and log.scene.startswith("8/") and not log.menu and still < 40 and not words.strip():
        time.sleep(2)  # las escenas de cerca se ven enteras: son lo que más exige al chip gráfico
        return matches
    note(f"escena {log.scene} reloj {log.clock} menu {log.menu} | {words[:150]}")
    if "Play again" in words:
        if matches == 1:
            return 0
        matches -= 1
        tap(CRO)  # la primera opción: otra vez con los mismos equipos
        time.sleep(4)
    elif s.title == "General Settings" and not log.short and not os.environ.get("PES6_ALARGUE"):
        log.short = True
        no_extra(look, tap)
        return matches
    elif "Highlights" in words:
        time.sleep(12)  # que se midan: bajaban
        tap(START, .2)
    elif s.title == "Player Settings" and "AWAY" in words and "S-Auto" in words:  # el mando 1 parte en HOME: al centro, que juegue la COM
        for b in (DOWN, CRO, RIGHT, CRO, UP, CRO):
            tap(b)
            time.sleep(.4)
    elif log.scene.startswith("8/") and "Exit" in words and not log.menu:
        for b in (TRI, TRI, CRO):
            tap(b)
            time.sleep(.3)
    elif "Resume Match" in words:  # un START de más abrió la pausa: otro la cierra (el cursor puede no estar en Resume). Dar tiempo a que el reloj avance
        tap(START, .2)
        log.moved = time.time()
    elif log.scene.startswith("8/") and log.clock and not s.title:  # repetición o festejo
        tap(START, .2)
    elif log.scene.startswith("8/") and not log.menu and not words.strip():
        tap(CRO | (LEFT if int(time.time()) % 3 else RIGHT))  # presentación o penales
    else:
        tap(CRO if words.strip() or s.help else START)
    time.sleep(1)
    return matches


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("carpeta", type=Path)
    a.add_argument("-n", type=int, default=2)
    a.add_argument("--env", nargs="*", default=[])
    a.add_argument("--seguir", action="store_true")
    a.add_argument("--minutos", type=float, default=75)
    args = a.parse_args()
    out = args.carpeta
    out.mkdir(parents=True, exist_ok=True)
    before = sh(f"cat {FILES}/env.previo")
    if "PS2X_PRESENT_H" not in before:
        sys.exit("falta env.previo: no sabría cómo dejar el teléfono")
    if not args.seguir:
        _, battery, level, _ = heat()
        if sh(f"pidof {APP}").strip() or "miui.home" not in sh("dumpsys window | grep mCurrentFocus"):
            sys.exit("el teléfono está ocupado")
        if battery > 37.5 or level < 60:
            sys.exit(f"batería a {battery} °C y {level} %: hay que esperar")
    why, began, checked = "terminó", time.time(), 0
    log = None
    try:
        if not args.seguir:
            lines = "\\n".join([*before.split(), *BASE.split(), *args.env])
            sh(f"printf '{lines}\\n' > {FILES}/env.txt; echo 0 > {FILES}/pad.txt; am start -n {APP}/.Pes6Activity")
            time.sleep(15)
        log, left = Log(out / "pes6.log"), args.n
        log.start()
        time.sleep(3)
        with open(out / "calor.txt", "a") as warm, open(out / "pasos.txt", "a") as steps:
            def note(text):
                print(time.strftime("%H:%M:%S"), text, file=steps, flush=True)
            while left:
                if time.time() - checked > 15:
                    checked = time.time()
                    hot, battery, level, top = heat()
                    print(time.strftime("%H:%M:%S"), hot, battery, level, *top, log.clock, file=warm, flush=True)
                    if hot >= 80 or level < 60:
                        why = f"límite: {hot} °C, batería {level} %"
                        break
                    if not front():
                        why = "PES6 perdió la pantalla"
                        break
                if time.time() - began > args.minutos * 60:
                    why = "se acabó el tiempo"
                    break
                left = drive(log, left, note)
    finally:
        sh(f"echo 0 > {FILES}/pad.txt; am force-stop {APP}; cp {FILES}/env.previo {FILES}/env.txt; rm -f {FILES}/2d.txt {FILES}/2d.req")
        if log:
            log.stream.terminate()
    print(why)
    for i, p in enumerate(medir_partido.partidos((out / "pes6.log").read_text(errors="replace")), 1):
        print(f"partido {i}: {medir_partido.resumen(*p)}")


if __name__ == "__main__":
    main()
