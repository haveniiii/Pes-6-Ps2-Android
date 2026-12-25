#!/usr/bin/env python3
"""pes6_pilot: lanzar, controlar, observar y diagnosticar el port de PES6 desde la terminal.

Pensado para agentes: cada comando imprime JSON en una línea (salvo `triage`/`hunt`, que
imprimen texto). No compila nada: usa un binario ya construido (por defecto build/cmake/pes6).

  pes6_pilot.py launch [--bin B] [--sound] [--env K=V]   arranca el juego en segundo plano
  pes6_pilot.py kill
  pes6_pilot.py status                         vivo/muerto, overlays cargados, firmas de error
  pes6_pilot.py look [nombre]                  cuadro del juego + análisis (negra/plana/ok)
  pes6_pilot.py press CROSS [--hold MS]        pulsa (R1+RIGHT para combinaciones)
  pes6_pilot.py wait overlay 7 [--timeout S]   o: wait log REGEX
  pes6_pilot.py do "TAP START; WAIT overlay 7 60; SLEEP 2; LOOK titulo"
  pes6_pilot.py triage                         por qué murió o en qué está atascado
  pes6_pilot.py hunt <escenario.txt>           ejecuta un escenario y documenta los fallos
"""
import argparse
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
QA = ROOT / "build-qa"
STATE = QA / "pilot.json"
CTL_SRC = ROOT / "tools" / "macos" / "pes6ctl.swift"
CTL = QA / "bin" / "pes6ctl"
BUGS = ROOT / "docs" / "bugs"
DEFAULT_BIN = ROOT / "build" / "cmake" / "pes6"
ELF = Path(os.environ["PES6_ELF"]) if "PES6_ELF" in os.environ else ROOT / "build" / "disc" / "SLES_542.03"  # la tarjeta de memoria va junto al ELF
MANIFEST = ROOT / "build" / "disc" / "manifest.json"
ISO = os.environ.get("PES6_ISO", str(ROOT / "disc" / "pes6.iso"))

# Teclado -> mando según ps2xRuntime/src/lib/ps2_pad.cpp (solo si no hay gamepad conectado).
# Valores: keycodes virtuales de macOS.
BUTTONS = {
    "UP": 126, "DOWN": 125, "LEFT": 123, "RIGHT": 124,
    "CROSS": 7, "CIRCLE": 8, "SQUARE": 6, "TRIANGLE": 9,   # X C Z V
    "L1": 12, "R1": 14, "L2": 56, "R2": 60,                 # Q E LShift RShift
    "START": 36, "SELECT": 48,                              # Return Tab
}
# Bits del mando PS2 para PS2X_PAD_SCRIPT (el runtime relee el archivo cada <=10 ms y lo combina con el teclado).
PAD_BITS = {
    "SELECT": 0x0001, "START": 0x0008, "UP": 0x0010, "RIGHT": 0x0020, "DOWN": 0x0040, "LEFT": 0x0080,
    "L2": 0x0100, "R2": 0x0200, "L1": 0x0400, "R1": 0x0800,
    "TRIANGLE": 0x1000, "CIRCLE": 0x2000, "CROSS": 0x4000, "SQUARE": 0x8000,
}
ALIASES = {"X": "CROSS", "O": "CIRCLE", "CUADRADO": "SQUARE", "TRIANGULO": "TRIANGLE"}

# Firmas de fallo en el log del runtime/overrides: (tipo, regex, grupos que forman la firma).
SIGNATURES = [
    ("fatal", r"Error during program execution: ([^\n]{0,120})", (1,)),
    ("stub", r"Unimplemented PS2 stub called\. name=(\S+)", (1,)),
    ("syscall", r"Unimplemented PS2 syscall called\. PC=0x(\w+).*?Chosen=0x(\w+)", (2,)),
    ("missing-target", r"\[guest-branch:missing-target\] kind=(\S+).*?target=0x(\w+)", (2,)),
    ("overlay-trap", r"overlay inactivo: pc=0x(\w+)", (1,)),
    ("vu-reserved", r"\[VU([01]) reserved (\w+)\] cycle=\d+ pc=0x(\w+)", (1, 3)),
    ("cd-unresolved", r"\[sceCdRead\] unresolved request pc=0x(\w+)", (1,)),
]
ACTIVATE = re.compile(r"\[pes6\] activate (\d+)")


# ---------- análisis puro (testeado sin juego) ----------

def parse_buttons(spec):
    """'R1+RIGHT' -> [14, 124]."""
    codes = []
    for name in spec.upper().split("+"):
        name = ALIASES.get(name, name)
        if name not in BUTTONS:
            raise ValueError(f"botón desconocido: {name} (válidos: {', '.join(BUTTONS)})")
        codes.append(BUTTONS[name])
    return codes


def parse_sequence(text):
    """'TAP X; WAIT overlay 7 60' -> [['TAP','X'], ['WAIT','overlay','7','60']]."""
    steps = []
    for part in text.split(";"):
        toks = shlex.split(part.strip())
        if not toks:
            continue
        toks[0] = toks[0].upper()
        if toks[0] not in ("TAP", "HOLD", "WAIT", "SLEEP", "LOOK", "EXPECT", "MOVING", "UNTIL"):
            raise ValueError(f"paso desconocido: {part.strip()!r}")
        steps.append(toks)
    return steps


def scan_log(text):
    """Overlays activados en orden y firmas de fallo con su número de apariciones y primer ejemplo."""
    overlays = [int(m.group(1)) for m in ACTIVATE.finditer(text)]
    found = {}
    for kind, rx, groups in SIGNATURES:
        for m in re.finditer(rx, text, re.S if kind == "syscall" else 0):
            sig = kind + ":" + ":".join(m.group(g) for g in groups)
            if sig not in found:
                found[sig] = {"kind": kind, "count": 0, "example": m.group(0)[:300]}
            found[sig]["count"] += 1
    return overlays, found


def png_pixels(data):
    """Decodifica un PNG de 8 bits RGB/RGBA no entrelazado (lo que produce screencapture)."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("no es PNG")
    pos, idat, w = 8, b"", 0
    while pos < len(data):
        n, typ = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if typ == b"IHDR":
            w, h, depth, ctype, _, _, inter = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ctype not in (2, 6) or inter:
                raise ValueError("formato PNG no soportado")
            bpp = 4 if ctype == 6 else 3
        elif typ == b"IDAT":
            idat += body
        pos += 12 + n
    raw, stride, prev, rows = zlib.decompress(idat), w * bpp, bytearray(w * bpp), []
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line)); prev = line
    return w, h, bpp, rows


def image_verdict(data, step=4):
    """Clasifica una captura: 'black' (casi todo negro), 'flat' (pocos colores) u 'ok'."""
    w, h, bpp, rows = png_pixels(data)
    colors, lit, total = set(), 0, 0
    for y in range(0, h, step):
        r = rows[y]
        for x in range(0, w, step):
            px = r[x * bpp:x * bpp + 3]
            colors.add(bytes(v >> 4 for v in px))
            lit += max(px) > 24
            total += 1
    lit_ratio = lit / total if total else 0
    verdict = "black" if lit_ratio < 0.01 else "flat" if len(colors) < 8 else "ok"
    return {"verdict": verdict, "lit": round(lit_ratio, 3), "colors": len(colors), "size": [w, h]}


# ---------- estado del proceso ----------

def load_state():
    return json.loads(STATE.read_text()) if STATE.exists() else None


def alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except (ProcessLookupError, PermissionError, TypeError):
        return False


def need_state():
    st = load_state()
    if not st:
        sys.exit("no hay ninguna ejecución: usa `launch` primero")
    return st


def log_text(st):
    p = Path(st["log"])
    return p.read_text(errors="replace") if p.exists() else ""


def overlay_names():
    try:
        return {o["id"]: o["name"] for o in json.loads(MANIFEST.read_text())}
    except (OSError, ValueError):
        return {}


def ctl(*args):
    if not CTL.exists() or CTL.stat().st_mtime < CTL_SRC.stat().st_mtime:
        CTL.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["swiftc", "-O", "-o", str(CTL), str(CTL_SRC)], check=True)
    return subprocess.run([str(CTL), *map(str, args)], capture_output=True, text=True)


def out(obj):
    print(json.dumps(obj, ensure_ascii=False))


# ---------- comandos ----------

def cmd_launch(a):
    st = load_state()
    if st and alive(st["pid"]):
        sys.exit(f"ya hay una ejecución viva (pid {st['pid']}): usa `kill` antes")
    src = Path(a.bin).resolve()
    if not src.exists():
        sys.exit(f"no existe el binario {src}")
    # copia propia: la otra sesión recompila build-up sin avisar; cp+rename deja intacto un binario en uso
    binary = QA / "bin" / "pes6"
    binary.parent.mkdir(parents=True, exist_ok=True)
    tmp = binary.with_suffix(f".{os.getpid()}.tmp")  # dos lanzamientos a la vez no se pisan
    shutil.copy2(src, tmp)
    os.replace(tmp, binary)
    run = QA / "runs" / time.strftime("%Y%m%d-%H%M%S")
    (run / "shots").mkdir(parents=True)
    log = run / "game.log"
    env = dict(os.environ)
    if not a.sound:
        env["PS2X_MUTE"] = "1"
    env["PS2X_SNAP_DIR"] = str(run)  # `look` pide ahí el cuadro
    env.setdefault("PS2X_GS_RENDERER", "vk")
    env.setdefault("PS2X_PERF_LOG", "1")  # una línea [perf] cada 5 s: fps para status
    extra = dict(kv.split("=", 1) for kv in (a.env or []))
    env.update(extra)
    # mando por archivo si el binario trae el hook: no necesita Accesibilidad ni ventana al frente
    pad = None
    if subprocess.run(["grep", "-qa", "PS2X_PAD_SCRIPT", str(src)]).returncode == 0:
        pad = run / "pad"
        pad.write_text("0\n")
        env["PS2X_PAD_SCRIPT"] = str(pad)
    # el envoltorio sh deja el código de salida en el log; nice para no ahogar al resto del Mac
    script = '"$@"; echo "[pilot] exit rc=$?" >&2'
    with open(log, "wb") as f:
        sh = subprocess.Popen(["sh", "-c", script, "sh", "nice", "-n", os.environ.get("PES6_NICE", "0"), str(binary), str(ELF), ISO],
                              cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
    pid = None
    for _ in range(100):  # el hijo de sh es el juego (nice hace exec)
        r = subprocess.run(["pgrep", "-P", str(sh.pid)], capture_output=True, text=True)
        if r.stdout.strip():
            pid = int(r.stdout.split()[0]); break
        time.sleep(0.05)
    st = {"pid": pid, "sh": sh.pid, "run": str(run), "log": str(log),
          "bin": f"{src} (mtime {time.strftime('%Y-%m-%d %H:%M', time.localtime(src.stat().st_mtime))})"
                 + "".join(f" {k}={v}" for k, v in extra.items()),
          "started": time.time(), "shots": 0, "pad": str(pad) if pad else None}
    STATE.write_text(json.dumps(st))
    win = None
    for _ in range(60):  # hasta 30 s a que aparezca la ventana
        if not alive(pid):
            break
        win = ctl("win", pid).stdout.strip() or None
        if win:
            break
        time.sleep(0.5)
    out({"pid": pid, "run": str(run), "window": win, "alive": alive(pid)})


def cmd_kill(a):
    st = need_state()
    for p in (st["pid"], st["sh"]):
        if alive(p):
            os.kill(p, 15)
    time.sleep(0.5)
    if alive(st["pid"]):
        os.kill(st["pid"], 9)
    out({"killed": st["pid"]})


GAME_FRAMES = re.compile(r"game_frames/s=([\d.]+)")
PERF = re.compile(r"\[perf\] vsync=\d+ guest_vps=([\d.]+) host_fps=[\d.]+ game_fps=([\d.]+) black_frames=(\d+)")


def perf_summary(text, last=12):
    """Resumen de las líneas [perf] (PS2X_PERF_LOG, una cada 5 s): fps del juego y vblanks/s del guest."""
    rows = [(float(v), float(g), int(b)) for v, g, b in PERF.findall(text)]
    if not rows:
        return None
    vps = [v for v, _, _ in rows]  # velocidad del juego: 60 = tiempo real (game_fps sale 0 en algunos builds)
    return {"samples": len(rows), "guest_vps_last": vps[-last:], "guest_vps_min": min(vps),
            "guest_vps_avg": round(sum(vps) / len(vps), 1), "game_fps_max": max(g for _, g, _ in rows),
            "black_frames_total": sum(b for _, _, b in rows),  # el contador del runtime es por intervalo de 5 s
            # cadencia real del juego ([tmp] vu ... game_frames/s): con el juego colgado guest_vps sigue en 60
            "game_frames_last": [float(x) for x in GAME_FRAMES.findall(text)][-last:]}


def status(st):
    overlays, found = scan_log(log_text(st))
    names = overlay_names()
    rc = re.search(r"\[pilot\] exit rc=(\d+)", log_text(st))
    return {"alive": alive(st["pid"]), "pid": st["pid"], "secs": round(time.time() - st["started"]),
            "rc": int(rc.group(1)) if rc else None,
            "overlays": [f"{i}:{names.get(i, '?')}" for i in overlays],
            "faults": {k: v["count"] for k, v in found.items()}, "perf": perf_summary(log_text(st)), "run": st["run"]}


def cmd_status(a):
    out(status(need_state()))


def ppm_to_png(data):
    """PPM P6 de 8 bits -> PNG RGB."""
    _, size, _, pix = data.split(b"\n", 3)
    w, h = map(int, size.split())
    rows = b"".join(b"\0" + pix[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def look(st, name):
    """Pide el cuadro al propio juego (PS2X_SNAP_DIR/shot.req): no toca la pantalla del usuario."""
    st["shots"] += 1
    STATE.write_text(json.dumps(st))
    run = Path(st["run"])
    path = run / "shots" / f"{st['shots']:03d}-{re.sub(r'[^\w-]', '_', name)}.png"
    ppm = run / "shot.ppm"
    ppm.unlink(missing_ok=True)
    (run / "shot.req").write_text("shot.ppm\n")
    for _ in range(100):
        if ppm.exists():
            break
        time.sleep(0.05)
    else:
        return {"error": "el juego no entregó el cuadro en 5 s", **status(st)}
    path.write_bytes(ppm_to_png(ppm.read_bytes()))
    info = {"shot": str(path), **image_verdict(path.read_bytes())}
    s = status(st)
    info.update(alive=s["alive"], overlay=s["overlays"][-1] if s["overlays"] else None)
    return info


def cmd_look(a):
    out(look(need_state(), a.name))


def write_pad(path, mask):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        f.write(f"{mask:x}\n")
    os.replace(tmp, path)  # atómico: el runtime nunca lee medio archivo


def press(st, spec, hold):
    codes = parse_buttons(spec)
    if st.get("pad"):  # solo por archivo: teclas y archivo a la vez dan pulsaciones dobles
        mask = 0
        for name in spec.upper().split("+"):
            mask |= PAD_BITS[ALIASES.get(name, name)]
        write_pad(st["pad"], mask)
        time.sleep(hold / 1000)
        write_pad(st["pad"], 0)
        return
    r = ctl("keys", st["pid"], hold, *codes)
    if r.returncode:
        raise RuntimeError(r.stderr.strip())


def cmd_press(a):
    st = need_state()
    press(st, a.buttons, a.hold)
    out({"pressed": a.buttons, "hold_ms": a.hold})


def wait(st, kind, arg, timeout):
    t0 = time.time()
    while time.time() - t0 < timeout:
        text = log_text(st)
        if kind == "overlay" and int(arg) in scan_log(text)[0]:
            return {"ok": True, "waited": round(time.time() - t0, 1)}
        if kind == "log" and re.search(arg, text):
            return {"ok": True, "waited": round(time.time() - t0, 1)}
        if not alive(st["pid"]):
            return {"ok": False, "reason": "el proceso murió", **status(st)}
        time.sleep(0.5)
    return {"ok": False, "reason": f"timeout {timeout}s esperando {kind} {arg}"}


def cmd_wait(a):
    out(wait(need_state(), a.kind, a.arg, a.timeout))


def run_steps(st, steps, echo=True):
    """Ejecuta pasos; devuelve la lista de resultados y se detiene en el primer fallo."""
    results = []
    for toks in steps:
        op, args = toks[0], toks[1:]
        if op == "TAP":
            press(st, args[0], 120); res = {"ok": True}
        elif op == "HOLD":
            press(st, args[0], int(args[1]) if len(args) > 1 else 500); res = {"ok": True}
        elif op == "SLEEP":
            time.sleep(float(args[0])); res = {"ok": True}
        elif op == "WAIT":
            res = wait(st, args[0], args[1], float(args[2]) if len(args) > 2 else 30)
        elif op == "UNTIL":  # UNTIL overlay N BOTÓN [intentos] [s]: pulsa hasta que cargue el overlay
            tries, every = (int(args[3]) if len(args) > 3 else 4), (float(args[4]) if len(args) > 4 else 8)
            for _ in range(tries):
                press(st, args[2], 300)
                res = wait(st, args[0], args[1], every)
                if res["ok"] or "murió" in res.get("reason", ""):
                    break
        elif op == "LOOK":
            res = look(st, args[0] if args else "look"); res["ok"] = res.get("verdict") == "ok"
            if not res["ok"]:
                res["reason"] = f"captura {res.get('verdict', 'fallida')}"
        elif op == "MOVING":  # MOVING [s]: dos capturas separadas; falla si la imagen no cambió
            a1 = look(st, "moving_a"); time.sleep(float(args[0]) if args else 3); a2 = look(st, "moving_b")
            same = "shot" in a1 and "shot" in a2 and png_pixels(Path(a1["shot"]).read_bytes())[3] == png_pixels(Path(a2["shot"]).read_bytes())[3]
            res = {"ok": not same and a2.get("alive", False), "shot": a2.get("shot")}
            if not res["ok"]:
                res["reason"] = "pantalla congelada" if same else "sin captura (¿proceso muerto?)"
        elif op == "EXPECT":  # EXPECT alive | EXPECT overlay N
            s = status(st)
            ok = s["alive"] if args[0] == "alive" else any(o.startswith(args[1] + ":") for o in s["overlays"])
            res = {"ok": ok, **({} if ok else {"reason": "EXPECT " + " ".join(args) + " no se cumple"})}
        res["step"] = " ".join(toks)
        results.append(res)
        if echo:
            out(res)
        if not res["ok"]:
            break
    return results


def cmd_do(a):
    run_steps(need_state(), parse_sequence(a.seq))


def sample_threads(text):
    """Salida de `sample` -> {hilo: [funciones del juego/HLE en orden de aparición]}."""
    threads, cur = {}, None
    for line in text.splitlines():
        t = re.match(r"\s*\d+\s+(Thread_\d+)(?::\s+(.+?))?(?:\s{2,}|$)", line)
        if t:
            cur = t.group(1) + (" " + t.group(2) if t.group(2) else ""); threads[cur] = []
            continue
        if cur:
            for f in re.findall(r"((?:sub|fn)_[0-9A-F]{8}_0x[0-9a-f]+|ps2_\w+::\w+)", line):
                if f not in threads[cur]:
                    threads[cur].append(f)
    return {k: v[:12] for k, v in threads.items() if v}


def hot_functions(st, secs=3):
    out_file = Path(st["run"]) / "sample.txt"
    subprocess.run(["sample", str(st["pid"]), str(secs), "-file", str(out_file)], capture_output=True)
    return sample_threads(out_file.read_text(errors="replace")) if out_file.exists() else {}


IDLE = re.compile(r"__psynch_cvwait|__semwait_signal|semaphore_wait|mach_msg|__workq_kernreturn|__ulock_wait|"
                  r"kevent|__psynch_mutexwait|nanosleep|__select|usleep|start_wqthread|thread_start$|^_dispatch_lane|^_dispatch_workloop")
FRAME = re.compile(r"^(\s*[+!:| ]*?)(\d+)\s+(.+?)(?:\s+\(in [^)]*\))?(?:\s+\+\s+\d+)?\s+\[0x[0-9a-f]+")


GROUPS = [("EE juego", r"^(fn|sub|ovl\d+_f)_"), ("VU1", r"VU1|Vu1|vu1|Aot|AOT|^L[0-9a-f]+$"),
          ("GS/GPU", r"^GS|Gs[A-Z]|Metal|MTL|spanMask|Raster|gs_|^GIF"),
          ("VIF/DMA/memoria", r"PS2Memory|VIF|Vif|Dma|DMA|Ipu"), ("IOP/audio", r"iop|Iop|spu|Spu|Audio|audio"),
          ("despacho/scheduler EE", r"dispatchGuestBranch|EeScheduler|Timers|checkpoint|Store\d+|Load\d+"),
          ("libc/memcpy", r"^_platform|memmove|memcpy|memset"), ("sin símbolo", r"^\?|^0x")]


def name_group(name):
    return next((g for g, rx in GROUPS if re.search(rx, name)), "otros")


def profile_threads(text, top=8):
    """Salida de `sample` -> {hilo: {samples, busy_pct, top: [[función, % del hilo]]}} por tiempo propio."""
    trees, cur = {}, None
    for line in text.splitlines():
        t = re.match(r"\s*(\d+)\s+(Thread_\d+)(?::\s+(.+?))?(?:\s{2,}|$)", line)
        if t:
            cur = t.group(2) + (" " + t.group(3) if t.group(3) else "")
            trees[cur] = (int(t.group(1)), [])
            continue
        m = FRAME.match(line) if cur else None
        if m:
            trees[cur][1].append((len(m.group(1)), int(m.group(2)), re.sub(r"\(.*", "", m.group(3).replace("(anonymous namespace)::", "")).strip() or "?sin símbolo"))
        elif cur and not line.strip():
            cur = None  # fin del árbol del hilo
    res = {}
    for th, (total, frames) in trees.items():
        selfc, st = {}, []  # pila de [profundidad, muestras, nombre, muestras de los hijos]
        for depth, n, name in frames + [(-1, 0, "")]:
            while st and st[-1][0] >= depth:
                _, cnt, nm, kids = st.pop()
                selfc[nm] = selfc.get(nm, 0) + max(cnt - kids, 0)
                if st:
                    st[-1][3] += cnt
            if depth >= 0:
                st.append([depth, n, name, 0])
        total = total or 1
        idle = sum(v for k, v in selfc.items() if IDLE.search(k))
        busy = sorted(((k, v) for k, v in selfc.items() if v and not IDLE.search(k)), key=lambda kv: -kv[1])
        groups = {}
        for k, v in busy:
            groups[name_group(k)] = groups.get(name_group(k), 0) + v
        res[th] = {"samples": total, "busy_pct": round(100 * (total - idle) / total, 1),
                   "groups": {g: round(100 * v / total, 1) for g, v in sorted(groups.items(), key=lambda kv: -kv[1])},
                   "top": [[k, round(100 * v / total, 1)] for k, v in busy[:top]]}
    return res


def cmd_profile(a):
    st = need_state()
    out_file = Path(st["run"]) / f"profile_{a.name}.txt"
    subprocess.run(["sample", str(st["pid"]), str(a.secs), "-file", str(out_file)], capture_output=True)
    prof = profile_threads(out_file.read_text(errors="replace"))
    busy = {k: v for k, v in prof.items() if v["busy_pct"] >= 5}
    out({"name": a.name, "file": str(out_file), "perf": perf_summary(log_text(st), last=3), "threads": busy})


def triage(st):
    s = status(st)
    lines = []
    _, found = scan_log(log_text(st))
    lines.append(f"estado: {'VIVO' if s['alive'] else 'MUERTO rc=' + str(s['rc'])} tras {s['secs']} s; overlays: {' → '.join(s['overlays']) or 'ninguno'}")
    if s["rc"] and s["rc"] > 128:
        lines.append(f"señal: {s['rc'] - 128} ({ {11: 'SIGSEGV', 10: 'SIGBUS', 6: 'SIGABRT', 4: 'SIGILL'}.get(s['rc'] - 128, '?') })")
    for sig, v in sorted(found.items(), key=lambda kv: -kv[1]["count"]):
        lines.append(f"fallo {sig} ×{v['count']}: {v['example'][:200]}")
    hot = {}
    if s["alive"]:
        hot = hot_functions(st)
        for th, fns in hot.items():
            lines.append(f"hilo {th}: {' > '.join(fns[:8])}")
    tail = [l for l in log_text(st).splitlines() if l.strip() and not l.startswith("INFO")][-25:]
    return s, found, hot, lines, tail


def cmd_triage(a):
    s, found, hot, lines, tail = triage(need_state())
    print("\n".join(lines))
    print("--- últimas líneas del log ---")
    print("\n".join(l[:200] for l in tail))


# ---------- caza: escenario + informe ----------

def bug_signature(failure, found):
    """Firma estable de un fallo: la primera firma de log grave o, si no hay, el paso que falló."""
    for kind in ("fatal", "stub", "syscall", "missing-target", "overlay-trap"):
        for sig in found:
            if sig.startswith(kind + ":"):
                return sig
    return "step:" + re.sub(r"\s+", "_", failure.get("step", "?")) + ":" + failure.get("reason", "")[:40]


def file_bug(sig, scenario, failure, s, found, hot, tail, shots):
    """Crea docs/bugs/NNN-*.md o, si la firma ya existe, añade una ocurrencia. Devuelve (ruta, nuevo)."""
    BUGS.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y-%m-%d %H:%M")
    for p in sorted(BUGS.glob("[0-9][0-9][0-9]-*.md")):
        if f"`{sig}`" in p.read_text():
            with open(p, "a") as f:
                f.write(f"\n- {stamp}: se repite con `{scenario}` (run `{s['run']}`)\n")
            return p, False
    n = 1 + max([int(p.name[:3]) for p in BUGS.glob("[0-9][0-9][0-9]-*.md")] or [0])
    slug = re.sub(r"[^a-z0-9]+", "-", sig.lower()).strip("-")[:40]
    path = BUGS / f"{n:03d}-{slug}.md"
    faults = "\n".join(f"- `{k}` ×{v['count']}: `{v['example'][:200]}`" for k, v in found.items()) or "- (ninguna en el log)"
    hotl = "\n".join(f"- {t}: {' > '.join(f)}" for t, f in hot.items()) or "- (proceso muerto o sin muestreo)"
    path.write_text(f"""# {n:03d} — {failure.get('reason', 'fallo')}

- **Firma:** `{sig}`
- **Estado:** abierto
- **Detectado:** {stamp}, escenario `{scenario}`, paso `{failure.get('step')}`
- **Binario:** `{s.get('bin', '')}`

## Síntoma
{failure.get('reason')} — proceso {'vivo' if s['alive'] else f"muerto (rc={s['rc']})"} tras {s['secs']} s.
Overlays cargados: {' → '.join(s['overlays']) or 'ninguno'}.

## Reproducir
```sh
python3 tools/pes6_pilot.py hunt {scenario}
```

## Evidencia
Run: `{s['run']}`
Capturas: {', '.join(f'`{x}`' for x in shots) or '(ninguna)'}

Firmas en el log:
{faults}

Hilos (muestreo):
{hotl}

Últimas líneas del log:
```
{chr(10).join(l[:200] for l in tail)}
```

## Análisis
[H] Pendiente: qué hace la función implicada y qué espera el juego.

## Ocurrencias
- {stamp}: primera detección
""")
    return path, True


def read_scenario(path):
    """Escenario: un paso por línea, '#' comenta, '@otro.txt' incluye otro escenario del mismo directorio."""
    lines = []
    for l in Path(path).read_text().splitlines():
        l = l.split("#")[0].strip()
        lines.append(read_scenario(Path(path).parent / l[1:]) if l.startswith("@") else l)
    return ";".join(lines)


def cmd_hunt(a):
    scen = Path(a.scenario)
    steps = parse_sequence(read_scenario(scen))
    cmd_launch(argparse.Namespace(bin=a.bin, sound=False, env=a.env))
    st = need_state()
    results = run_steps(st, steps)
    failure = next((r for r in results if not r["ok"]), None)
    shots = [r["shot"] for r in results if "shot" in r]
    if failure is None:
        _, found = scan_log(log_text(st))
        grave = [k for k in found if k.split(":")[0] in ("fatal", "stub", "syscall", "missing-target", "overlay-trap")]
        if not grave:
            print(f"OK: escenario {scen.name} completo; overlays {status(st)['overlays']}")
            if not a.keep:
                cmd_kill(a)
            return
        failure = {"step": "(fin del escenario)", "reason": f"fallos en el log: {', '.join(grave)}"}
    if alive(st["pid"]):
        try:
            shots.append(look(st, "fallo")["shot"])
        except Exception:
            pass
    s, found, hot, lines, tail = triage(st)
    s["bin"] = st["bin"]
    sig = bug_signature(failure, found)
    path, new = file_bug(sig, str(scen), failure, s, found, hot, tail, shots)
    print("\n".join(lines))
    print(f"{'NUEVO' if new else 'REPETIDO'} {sig} -> {path}")
    if not a.keep:
        cmd_kill(a)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("launch"); s.add_argument("--bin", default=str(DEFAULT_BIN)); s.add_argument("--sound", action="store_true")
    s.add_argument("--env", action="append", metavar="K=V", help="variable extra para el juego (repetible), p. ej. PS2X_GS_GPU=1")
    sub.add_parser("kill"); sub.add_parser("status"); sub.add_parser("triage")
    s = sub.add_parser("look"); s.add_argument("name", nargs="?", default="look")
    s = sub.add_parser("press"); s.add_argument("buttons"); s.add_argument("--hold", type=int, default=120)
    s = sub.add_parser("wait"); s.add_argument("kind", choices=["overlay", "log"]); s.add_argument("arg"); s.add_argument("--timeout", type=float, default=30)
    s = sub.add_parser("do"); s.add_argument("seq")
    s = sub.add_parser("profile"); s.add_argument("name", nargs="?", default="perfil"); s.add_argument("--secs", type=int, default=10)
    s = sub.add_parser("hunt"); s.add_argument("scenario"); s.add_argument("--bin", default=str(DEFAULT_BIN)); s.add_argument("--keep", action="store_true")
    s.add_argument("--env", action="append", metavar="K=V")
    a = p.parse_args(argv)
    {"launch": cmd_launch, "kill": cmd_kill, "status": cmd_status, "look": cmd_look, "press": cmd_press,
     "wait": cmd_wait, "do": cmd_do, "triage": cmd_triage, "hunt": cmd_hunt, "profile": cmd_profile}[a.cmd](a)


if __name__ == "__main__":
    main()
