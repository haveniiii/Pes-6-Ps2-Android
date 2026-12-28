"""pes6_menu.py --dir <PS2X_SNAP_DIR> --pad <archivo> --meta "<qué lograr, en inglés>" [--pasos 40]: Jev recorre los menús de PES6 hasta cumplir la meta.

El juego dice qué textos dibuja y dónde (archivo 2d.req -> 2d.txt, pes6_wide.cpp); Jev juzga la pantalla; el código decide, lleva el cursor y aprieta.
Sin --meta solo muestra lo que se lee en la pantalla. Termina en 0 si Jev da la meta por cumplida."""
import argparse
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pes6_agent import CIR, CRO, DOWN, LEFT, RIGHT, SQU, START, TRI, UP, Jev  # noqa: E402
import pes6_pilot  # noqa: E402

LINE = re.compile(r'^(texto|lista|sprite|icono)\s.*?x\[(-?\d+),(-?\d+)\] y\[(-?\d+),(-?\d+)\](.*)$')

ICONS = re.compile(r"[^\x20-\x7e\u00a1-\u024f]|\ufffd")  # los botones van dentro del texto como letras propias


class Screen:
    """title, help, options {texto: (x, y)} en orden de lectura, marked (la que tiene el cursor) y notes (lo demás que se lee)."""

    def __init__(self, dump):
        texts, glows, box = [], [], None
        for line in dump.splitlines():
            m = LINE.match(line)
            if m:
                box = tuple(map(int, m.group(2, 3, 4, 5)))
                said = re.search(r'"(.*)"$', m[6])
                name = ICONS.sub("", said[1]).strip() if m[1] == "texto" and said else ""
                if re.search(r"\w", name):
                    texts.append((name, box))
                kind = m[1]
            elif box and kind == "lista" and re.search(r"rgba=(?!80|00)[0-9a-f]{2}808080 ", line):  # el resplandor late: solo cambia su transparencia
                glows.append(box)
                box = None
        around = [(t, b) for t, b in texts for g in glows if g[0] <= b[0] + 2 and b[1] <= g[1] + 2 and g[2] <= b[2] and b[3] <= g[3]]
        self.marked = around[-1][0] if around else ""
        self.at = ((around[-1][1][0] + around[-1][1][1]) / 2, (around[-1][1][2] + around[-1][1][3]) / 2) if around else None  # hay textos repetidos, como "Yes"
        self.title = next((t for t, b in texts if b[3] < 66), "")
        self.help = next((t for t, b in texts if b[2] > 410 and len(t) > 12), "")
        self.options, self.notes = {}, []
        for t, b in sorted(texts, key=lambda x: (x[1][2], x[1][0])):
            if t in (self.title, self.help):
                continue
            if len(t) > 34:
                self.notes.append(t)
                continue
            self.options.setdefault(t, ((b[0] + b[1]) / 2, (b[2] + b[3]) / 2))

    def __eq__(self, other):
        return isinstance(other, Screen) and (self.title, self.marked, list(self.options), self.notes, self.help[:20]) == (other.title, other.marked, list(other.options), other.notes, other.help[:20])

    def __str__(self):
        return f"{self.title} | {', '.join(('>' if o == self.marked else '') + o for o in self.options)} | {self.help[:60]}" + "".join(f"\n     mensaje: {n[:110]}" for n in self.notes)


class Menu:
    def __init__(self, folder, pad):
        self.dir, self.pad = Path(folder), str(pad)

    def look(self):
        """La pantalla cuando deja de cambiar, o la última vista tras 4 s (textos que se deslizan, animaciones)."""
        last, end = None, time.time() + 4
        while True:
            (self.dir / "2d.txt").unlink(missing_ok=True)
            (self.dir / "2d.req").touch()
            began = time.time()
            while not (self.dir / "2d.txt").exists():
                if time.time() - began > 5:
                    raise TimeoutError("el juego no responde")
                time.sleep(.02)
            now = Screen((self.dir / "2d.txt").read_text(errors="replace"))
            if now == last or time.time() > end:
                return now
            last = now
            time.sleep(.12)

    def tap(self, mask):
        pes6_pilot.write_pad(self.pad, mask)
        time.sleep(.07)
        pes6_pilot.write_pad(self.pad, 0)
        time.sleep(.25)

    def go(self, option):
        """Lleva el cursor a una opción. False si no se pudo."""
        seen = set()
        for _ in range(24):
            s = self.look()
            if s.marked == option:
                return True
            if option not in s.options or not s.marked:
                return False
            (x, y), (tx, ty) = s.options[s.marked], s.options[option]
            way = (DOWN if ty > y else UP) if abs(ty - y) > 6 else (RIGHT if tx > x else LEFT)
            if (s.marked, way) in seen:  # el cursor da vueltas: por el otro eje
                way = (RIGHT if tx > x else LEFT) if way in (UP, DOWN) else (DOWN if ty > y else UP)
            seen.add((s.marked, way))
            self.tap(way)
        return False


MAIN = ("MATCH", "MASTER LEAGUE", "LEAGUE", "CUP", "TRAINING", "EDIT", "OPTIONS", "INTERNATIONAL CHALLENGE", "RANDOM SELECTION MATCH", "NETWORK")
TOP = "Select this mode to start playing"  # la ayuda de MATCH: el menú principal son dibujos y su ayuda es el único texto


def questions(items, notes):
    """Todo lo que se le pregunta a Jev en un menú. Él juzga; decide() decide."""
    yes_no = lambda ask, yes, no: {"type": "noul", "instructions": ask, "criteria": {"true": yes, "false": no}}
    out = {"done": yes_no("Does `screen` show that `goal` has already been achieved?", "The screen is the place or the result that `goal` describes", "There are still menus to go through before `goal`"),
           "lost": yes_no("Does `screen` belong to a game mode different from the one in `goal`?", "The title or the items name another mode", "The screen is on the way to `goal`, or is a general settings screen")}
    if notes:
        out["notice"] = yes_no("Is there a notice in `screen.messages` waiting to be accepted?", "It explains or warns about something and offers no alternatives", "It is a description next to a menu that is still active")
    if items:
        out["item"] = {"type": "choice", "instructions": "Which item leads towards `goal`?", "criteria": dict(items) if isinstance(items, dict) else {i: None for i in items}}
        out["fits"] = yes_no("Does any item in `screen.items` lead towards `goal`?", "One of them opens or confirms something `goal` needs", "All of them are unrelated to `goal`")
    return out


def decide(got, tried, main=False):
    """La tabla: juicios -> ("done",), ("item", texto) o ("key", botón). tried: lo que ya no cambió esta pantalla."""
    p = lambda name: got[name]["noul"] if name in got else 0.0
    ranked = sorted(got["item"]["probabilities"].items(), key=lambda x: -x[1]) if "item" in got else []
    items = [("item", i) for i, _ in ranked if ("item", i) not in tried]
    order = []
    if p("done") > .7:
        return ("done",)
    if p("notice") > .5:
        order.append(("key", CRO))
    if p("lost") > .7 and not main:
        order.append(("key", TRI))
    if items and (main or p("fits") > .3):
        order += items[:3]
    elif items:  # nada de aquí sirve: por donde vine
        order.append(("key", TRI))
    order += [("key", CRO), ("key", START), ("key", TRI), ("key", DOWN), ("key", RIGHT)]
    return next((o for o in order if o not in tried), None)


DIRECT = {"Random": SQU, "All Clear": CIR}  # opciones con botón propio, sin cursor
NAMES = {CRO: "confirm", START: "START", TRI: "back", DOWN: "down", RIGHT: "right"}


def icons(menu, s):
    """Fila de dibujos: solo se lee el nombre del que tiene el cursor. La recorre y devuelve {nombre: ayuda}."""
    found = {}
    for _ in range(12):
        name = list(s.options)[-1] if s.options else s.help
        if name in found:
            break
        found[name] = s.help
        menu.tap(RIGHT)
        s = menu.look()
    return found


def pick_icon(menu, name):
    for _ in range(12):
        s = menu.look()
        if name in s.options:
            return menu.tap(CRO)
        menu.tap(RIGHT)


def pick_main(menu, item):
    for _ in range(len(MAIN)):
        if menu.look().help.startswith(TOP):
            break
        menu.tap(DOWN)
    for _ in range(MAIN.index(item)):
        menu.tap(DOWN)
    menu.tap(CRO)


def slot(s):
    """La casilla marcada en Save Data: (número, vacía). None si no es esa pantalla o aún está leyendo la tarjeta."""
    if "Save Data" not in s.options or "Saves remaining" not in s.options:
        return None
    number = next((o for o in s.options if re.fullmatch(r"No\.\d+", o)), None)
    return number and (number, "( - KB)" in s.options and not any(o.startswith("Data saved in") for o in s.options))


def save(menu):
    """Guarda en la primera casilla vacía y nunca sobre otra partida: esto no lo decide Jev."""
    for n in range(36):  # 9 filas de 4: el cursor empieza en cualquiera y a los lados da la vuelta en su fila
        for _ in range(20):
            s = menu.look()
            if slot(s):
                break
            if s.marked == "Change":  # debajo de la última fila
                menu.tap(DOWN)
            time.sleep(.5)
        else:
            return False
        if slot(s)[1]:
            menu.tap(CRO)
            for _ in range(20):
                time.sleep(.5)
                if "Save Data" not in menu.look().options:
                    print("   guardado en", slot(s)[0], flush=True)
                    return True
            return False
        menu.tap(RIGHT if (n + 1) % 4 else DOWN)
    return False


def reach(menu, jev, goal, steps, until=lambda s: False):
    """True al cumplir la meta: la da por cumplida Jev o, si se puede comprobar, until(pantalla)."""
    known = {}  # título -> dibujos de esa fila
    past, steps_at = [], {}  # pantalla -> pasos ya dados en ella: volver a la misma es señal de que no servían
    for n in range(steps):
        s = menu.look()
        if until(s):
            return True
        if "Save Data" in s.options:
            return save(menu)
        tried = steps_at.setdefault((s.title, tuple(s.options), tuple(s.notes)), set())
        main = bool(s.help) and not s.options and not s.title
        items = list(MAIN) if main else list(s.options)[:60] if s.marked else [o for o in s.options if o in DIRECT]
        row = bool(s.title and s.help and not s.marked and not s.notes and len(s.options) <= 3 and not set(s.options) & set(DIRECT))
        if row:
            if s.title not in known:
                known[s.title] = icons(menu, s)
                s = menu.look()
            row = len(known[s.title]) > 1
        if row:
            items = known[s.title]
            tried = steps_at.setdefault((s.title, "fila"), set())
        state = {"program": "menus of the football game Pro Evolution Soccer 6", "goal": goal,
                 "screen": {"title": "Main menu" if main else s.title, "highlighted": s.marked, "items": dict(items) if row else items or list(s.options)[:60], "help_line": s.help, "messages": s.notes}}
        state["screen"] = {k: v for k, v in state["screen"].items() if v}
        if past:
            state["previous_steps"] = past[-6:]
        got = jev.ask(state, questions(items, s.notes))
        if not got:
            continue
        step = decide(got, tried, main)
        judged = " ".join(f"{k}={v['noul']:.2f}" for k, v in got.items() if "noul" in v)
        print(f"{n:2d} {'MENU PRINCIPAL' if main else s}\n   [{judged}] -> {step and (NAMES.get(step[-1]) or step[-1])}", flush=True)
        if step is None:
            return False
        if step[0] == "done":
            return True
        if step[0] == "key":
            menu.tap(step[1])
            what = f"pressed {NAMES[step[1]]} on '{s.title or 'main menu'}'"
        elif row:
            pick_icon(menu, step[1])
            what = f"opened '{step[1]}' on '{s.title}'"
        elif main:
            pick_main(menu, step[1])
            what = f"opened {step[1]}"
        else:
            if step[1] in DIRECT:
                menu.tap(DIRECT[step[1]])
            elif menu.go(step[1]):
                menu.tap(CRO)
            what = f"chose '{step[1]}' on '{s.title}'"
        time.sleep(.6)
        tried.add(step)
        if menu.look() != s:
            past.append(what)
    return False


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--dir", required=True)
    a.add_argument("--pad", required=True)
    a.add_argument("--meta")
    a.add_argument("--pasos", type=int, default=40)
    args = a.parse_args()
    menu = Menu(args.dir, args.pad)
    if not args.meta:
        print(menu.look())
        return 0
    jev = Jev()
    done = reach(menu, jev, args.meta, args.pasos)
    print("META CUMPLIDA, según Jev" if done else "no llegó", jev.summary())
    return 0 if done else 1


if __name__ == "__main__":
    sys.exit(main())
