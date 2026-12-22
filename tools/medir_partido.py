#!/usr/bin/env python3
"""Resume la velocidad y los cuadros dibujados de los partidos de una corrida.

  medir_partido.py <pes6.log | game.log>

La velocidad del juego son los pasos de lógica (`[pes6] logica/s`): 60 es lo correcto. Dibujar 30 o 60 cuadros no dice
nada de ella (el 22-12-2026 se dio por bueno un partido a 30 dibujos/s que iba a media velocidad).

Usa `[cuadros] dibujados/s`, que se imprime siempre. `[perf]` sale del hilo de pantalla y se calla si Android manda la
app a segundo plano: si faltan líneas [perf], la corrida no es válida desde ahí y se avisa.
"""
import re
import sys


def partidos(texto):
    """[(ventanas [(dibujados/s, peor ms)], líneas [perf], pasos de lógica/s)] por cada tramo en la escena 8."""
    out, dentro = [], False
    for linea in texto.splitlines():
        if m := re.search(r"\[pes6\] escena (\d+)/", linea):
            if m[1] == "8" and not dentro:
                out.append(([], [], []))
            dentro = m[1] == "8"
        if not dentro:
            continue
        if m := re.search(r"dibujados/s=([\d.]+).*peor=(\d+)ms", linea):
            out[-1][0].append((float(m[1]), int(m[2])))
        if m := re.search(r"guest_vps=([\d.]+).*?audio_underruns=\+(\d+)", linea):
            out[-1][1].append((float(m[1]), int(m[2])))
        if m := re.search(r"\[pes6\] logica/s=([\d.]+)", linea):
            out[-1][2].append(float(m[1]))
    return out


def resumen(cuadros, perf, logica):
    c = cuadros[1:]  # la primera ventana incluye la carga
    if not c:
        return "sin ventanas"
    fps = sorted(x[0] for x in c)
    bajas = [(i * 5, x[0], x[1]) for i, x in enumerate(c) if x[0] < 58]
    lg = sorted(logica[1:])
    s = (f"{len(c) * 5} s: fps min {fps[0]} p1 {fps[len(fps) // 100]} media {sum(fps) / len(fps):.2f}; "
         f"ventanas < 58: {len(bajas)} de {len(c)}; con un cuadro > 67 ms: {sum(x[1] > 67 for x in c)}; "
         f"vps min {min((p[0] for p in perf[1:]), default=0)}; cortes de audio {sum(p[1] for p in perf[1:])}\n  bajas {bajas[:12]}")
    if not lg:
        return s + "\n  NO VALIDA: sin líneas [pes6] logica/s, no se sabe a qué velocidad iba el juego"
    s += (f"\n  VELOCIDAD: lógica min {lg[0]} media {sum(lg) / len(lg):.2f} de 60; ventanas < 58: "
          f"{sum(x < 58 for x in lg)} de {len(lg)}")
    if len(cuadros) - len(perf) > 3:
        s += f"\n  NO VALIDA: faltan {len(cuadros) - len(perf)} líneas [perf]; la app perdió la pantalla"
    return s


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], errors="replace") as f:
        for i, p in enumerate(partidos(f.read()), 1):
            print(f"partido {i}: {resumen(*p)}")
