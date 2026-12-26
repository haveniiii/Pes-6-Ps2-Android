"""Lo que se puede probar sin juego de pes6_heat (calor) y pes6_master (Liga Máster)."""
import sys
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import pes6_heat  # noqa: E402
import pes6_master  # noqa: E402


def test_hub_ignores_icons_and_other_screens():
    menu = ["Team salary", "8934", "Funds", "5000", "Week 7", "Save", "Data", "To next match"]
    assert pes6_master.hub(SimpleNamespace(options=menu)) == ("5000", "8934", "Funds", "Team salary", "Week 7")
    assert pes6_master.hub(SimpleNamespace(options=["Funds", "Save"])) is None


def test_differ_counts_bytes_and_length(tmp_path):
    a, b = tmp_path / "PES6140", tmp_path / "PES6150"
    a.mkdir(), b.mkdir()
    (a / "PES6140").write_bytes(b"abcd"), (b / "PES6150").write_bytes(b"abXde")
    (a / "icon.sys").write_bytes(b"i"), (b / "icon.sys").write_bytes(b"i")
    assert pes6_master.differ(a, b) == {"*": 2, "icon.sys": 0}


def test_heat_reads_hottest_cpu_or_gpu(monkeypatch):
    monkeypatch.setattr(pes6_heat, "sh", lambda c: "cpu-0-0 61000\ngpu-usr 63700\nxo-therm 90000\n" if "thermal" in c
                        else "  level: 95\n  temperature: 358\n1900800\n2400000\n")
    assert pes6_heat.heat() == (63.7, 35.8, 95, [1900, 2400])


def test_buttons_go_in_hex(monkeypatch):
    sent = []
    monkeypatch.setattr(pes6_heat, "sh", sent.append)
    pes6_heat.tap(0x4000)
    assert "echo 4000 >" in sent[0]
