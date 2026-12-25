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
