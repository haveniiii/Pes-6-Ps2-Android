import pytest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from pes6_menu import CRO, START, TRI, Screen, decide, slot  # noqa: E402

DUMP = '''lista  capa=99 clave=-1 arg=1da4240 x[24,148] y[84,108] v=36
    tex=2007d685:dd30b320 rgba=7d696e6b x[24.5,30.5] y[83.5,89.5] v=4
-- envio
lista  capa=99 clave=-1 arg=1da7560 x[11,153] y[107,147] v=36
    tex=2007d685:dd30b320 rgba=41808080 x[11.1,23.1] y[106.6,118.6] v=4
    tex=2007d685:dd30b320 rgba=41808080 x[140.9,152.9] y[106.6,118.6] v=4
texto  capa=99 clave=-1 arg=1da4e30 x[34,116] y[88,104] v=28 "New Game"
texto  capa=99 clave=-1 arg=1da6d20 x[28,108] y[118,134] v=32 "Load Data"
@ texto arg=1da4e30 x[34,116] y[88,104] dx=-159 al=0
-- envio
texto  capa=0 clave=525 arg=1da8280 x[18,220] y[420,436] v=88 "Continue with saved data."
texto  capa=0 clave=475 arg=1daeba0 x[22,146] y[42,62] v=40 "MODE SELECT"
-- envio
'''


def test_reads_title_options_help_and_cursor():
    s = Screen(DUMP)
    assert (s.title, list(s.options), s.marked, s.help) == ("MODE SELECT", ["New Game", "Load Data"], "Load Data", "Continue with saved data.")


def test_button_icons_are_not_part_of_the_name():
    s = Screen('texto  capa=0 clave=1 arg=1 x[200,260] y[60,76] v=8 "\ufffd\x7f Random"\ntexto  capa=0 clave=1 arg=1 x[9,12] y[90,99] v=8 "\ufffd"\n' + DUMP)
    assert "Random" in s.options and "" not in s.options


def test_empty_screen():
    s = Screen("-- envio\n")
    assert (s.title, s.options, s.marked) == ("", {}, "") and s == Screen("")


def judged(item=None, **p):
    got = {k: {"noul": v} for k, v in p.items()}
    return dict(got, item={"probabilities": item}) if item else got


def test_decisions():
    menu = {"New Game": .9, "Load Data": .1}
    assert decide(judged(menu, done=.9, lost=.9, fits=.9), set()) == ("done",)
    assert decide(judged(menu, done=.1, lost=.1, fits=.9), set()) == ("item", "New Game")
    assert decide(judged(menu, done=.1, lost=.1, fits=.9), {("item", "New Game")}) == ("item", "Load Data")
    assert decide(judged(menu, done=.1, lost=.9, fits=.9), set()) == ("key", TRI)
    assert decide(judged(menu, done=.1, lost=.1, fits=.9, notice=.8), set()) == ("key", CRO)
    assert decide(judged(done=.1, lost=.1), {("key", CRO)}) == ("key", START)


def test_only_an_empty_slot_is_free_to_save():
    s = Screen("")
    s.options = dict.fromkeys(["Save Data", "Saves remaining", "No.1", "Data saved in No. 1", "( 414KB)"])
    assert slot(s) == ("No.1", False)
    s.options = dict.fromkeys(["Save Data", "Saves remaining", "No.5", "( - KB)"])
    assert slot(s) == ("No.5", True)
    s.options = dict.fromkeys(["Save Data", "Loading", "( - KB)"])
    assert slot(s) is None


def test_fixture_reconoce_fecha_final_y_temporada_terminada():
    from types import SimpleNamespace as S
    import pes6_league as league
    for name in ("Season 1 Fixture 2", "Season 1 Final fixture", "Season 1"):
        assert league.fixture(S(options=[name, "Set Formation"], help="Select")) == name
    assert league.fixture(S(options=["Season 1"], help="")) is None
    assert league.fixture(S(options=["Exit"], help="Select")) is None


def test_leave_sale_del_editor_de_repeticiones():
    from types import SimpleNamespace as S
    import pes6_agent as agent
    import pes6_league as league
    editor = S(title="", options=["View", "Save", "Ctrl", "End"], notes=[])
    assert [league.leave(editor, n) for n in range(4)] == [agent.CRO, agent.CRO, agent.START, agent.START]
    assert league.leave(S(title="Highlights", options=["72'"], notes=[]), 0) == agent.START
    assert league.leave(S(title="", options=[], notes=[]), 0) == agent.START


@pytest.mark.parametrize("start,free", [(33, 34), (36, 1), (6, 5), (1, 36)])
def test_save_encuentra_la_casilla_vacia_desde_cualquiera(start, free, monkeypatch):
    import pes6_menu as menus
    monkeypatch.setattr(menus.time, "sleep", lambda _: None)

    class Card:  # 9 filas de 4; debajo de la última está "Change"
        row, col, saved = (start - 1) // 4, (start - 1) % 4, None

        def look(self):
            s = Screen("")
            if self.saved:
                return s
            number = self.row * 4 + self.col + 1
            s.marked = "Change" if self.row == 9 else ""
            s.options = dict.fromkeys(["Save Data", "Saves remaining"] + ([] if self.row == 9 else [f"No.{number}"])
                                      + (["( - KB)"] if number == free or self.row == 9 else [f"Data saved in No. {number}"]))
            return s

        def tap(self, key):
            if key == menus.CRO:
                self.saved = self.row * 4 + self.col + 1
            elif key == menus.DOWN:
                self.row = (self.row + 1) % 10
            elif key == menus.RIGHT:
                self.col = (self.col + 1) % 4

    card = Card()
    assert menus.save(card) and card.saved == free
