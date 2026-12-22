import struct
import sys
import zlib
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import pes6_pilot as wp


def test_parse_buttons():
    assert wp.parse_buttons("R1+RIGHT") == [14, 124]
    assert wp.parse_buttons("x") == [7]
    with pytest.raises(ValueError):
        wp.parse_buttons("TURBO")


def test_parse_sequence():
    steps = wp.parse_sequence("tap START; WAIT overlay 7 60;; LOOK 'menu principal'")
    assert steps == [["TAP", "START"], ["WAIT", "overlay", "7", "60"], ["LOOK", "menu principal"]]
    with pytest.raises(ValueError):
        wp.parse_sequence("JUMP 3")


def test_scan_log_overlays_and_signatures():
    log = ("[pes6] activate 8 (0x0)[pes6] activate 7 (0x0)\n"
           "Warning: Unimplemented PS2 stub called. name=sub_0010F6C8 PC=0x10f6c8\n"
           "Warning: Unimplemented PS2 stub called. name=sub_0010F6C8 PC=0x10f6c8\n"
           "Warning: Unimplemented PS2 syscall called. PC=0x1059b4, RA=0x108600,\n"
           "         Encoded=0x0, v0=0x0, v1=0x7a, Chosen=0x7a\n"
           "[VU1 reserved upper] cycle=5 pc=0x1a8 instruction=0x0\n")
    overlays, found = wp.scan_log(log)
    assert overlays == [8, 7]  # líneas pegadas sin salto también cuentan
    assert found["stub:sub_0010F6C8"]["count"] == 2
    assert "syscall:7a" in found
    assert "vu-reserved:1:1a8" in found


def _png(w, h, pixel):
    raw = b"".join(b"\x00" + bytes(pixel) * w for _ in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def test_image_verdict():
    assert wp.image_verdict(_png(16, 16, (0, 0, 0, 255)))["verdict"] == "black"
    assert wp.image_verdict(_png(16, 16, (200, 30, 30, 255)))["verdict"] == "flat"


def test_sample_threads():
    text = ("    2250 Thread_1: Main Thread   DispatchQueue_<multiple>\n"
            "    + 10 fn_001751D0_0x1751d0(unsigned char*)  (in pes6)\n"
            "    2250 Thread_2: GameThread\n"
            "    + 9 ps2_syscalls::WaitSema(unsigned char*)\n")
    assert wp.sample_threads(text) == {"Thread_1 Main Thread": ["fn_001751D0_0x1751d0"],
                                       "Thread_2 GameThread": ["ps2_syscalls::WaitSema"]}


def test_file_bug_dedup(tmp_path, monkeypatch):
    monkeypatch.setattr(wp, "BUGS", tmp_path)
    s = {"run": "r1", "alive": False, "rc": 139, "secs": 5, "overlays": ["8:bootset.ovl"], "bin": "b"}
    failure = {"step": "WAIT overlay 7 60", "reason": "el proceso murió"}
    p1, new1 = wp.file_bug("stub:sub_1", "s.txt", failure, s, {}, {}, ["x"], [])
    p2, new2 = wp.file_bug("stub:sub_1", "s.txt", failure, s, {}, {}, ["x"], [])
    p3, new3 = wp.file_bug("stub:sub_2", "s.txt", failure, s, {}, {}, ["x"], [])
    assert (new1, new2, new3) == (True, False, True)
    assert p1 == p2 and p1.name.startswith("001-") and p3.name.startswith("002-")
    assert "se repite" in p1.read_text()


def test_bug_signature_prefers_log_fault():
    found = {"vu-reserved:1:1a8": {}, "stub:sub_9": {}}
    assert wp.bug_signature({"step": "LOOK x"}, found) == "stub:sub_9"
    assert wp.bug_signature({"step": "LOOK menu", "reason": "captura black"}, {}).startswith("step:LOOK_menu")


def test_read_scenario_include(tmp_path):
    (tmp_path / "_base.txt").write_text("WAIT overlay 8 60  # base\n")
    (tmp_path / "s.txt").write_text("@_base.txt\n\nTAP X\n")
    assert wp.parse_sequence(wp.read_scenario(tmp_path / "s.txt")) == [["WAIT", "overlay", "8", "60"], ["TAP", "X"]]


def test_parse_until():
    assert wp.parse_sequence("UNTIL overlay 18 START 4 8") == [["UNTIL", "overlay", "18", "START", "4", "8"]]


def test_bundled_scenarios_parse():
    for p in (Path(__file__).resolve().parent.parent / "tools" / "qa_scenarios").glob("*.txt"):
        assert wp.parse_sequence(wp.read_scenario(p)), p


def test_perf_summary():
    line = ("[perf] vsync={v} guest_vps={g} host_fps=60.0 game_fps={f} black_frames={b} last_black(tick=0 dispfbp=0x0 srcfbp=0x0)"
            " audio_rate=0 audio_underruns=+0 audio_dropped_frames=+0\n")
    log = line.format(v=1, g=59.9, f=30.0, b=0) + "ruido\n" + line.format(v=2, g=40.5, f=20.0, b=3)
    p = wp.perf_summary(log)
    assert p["samples"] == 2 and p["guest_vps_min"] == 40.5 and p["guest_vps_avg"] == 50.2
    assert p["game_fps_max"] == 30.0 and p["black_frames_total"] == 3
    assert p["game_frames_last"] == []
    p = wp.perf_summary(log + "[tmp] vu flagReads=1 clipReads=2 game_frames/s=59.9\n[tmp] vu flagReads=1 clipReads=2 game_frames/s=0.0\n")
    assert p["game_frames_last"] == [59.9, 0.0]
    assert wp.perf_summary("nada") is None


def test_profile_threads():
    text = ("    100 Thread_7: GameThread\n"
            "    + 100 thread_start  (in libsystem_pthread.dylib) + 8  [0x1]\n"
            "    +   60 fn_00100000_0x100000(unsigned char*)  (in pes6) + 4  [0x2]\n"
            "    +   ! 50 fn_00200000_0x200000(unsigned char*)  (in pes6) + 8  [0x3]\n"
            "    +   40 __psynch_cvwait  (in libsystem_kernel.dylib) + 8  [0x4]\n"
            "\n"
            "    100 Thread_9: idle\n"
            "    + 100 __semwait_signal  (in libsystem_kernel.dylib) + 8  [0x5]\n")
    p = wp.profile_threads(text)
    g = p["Thread_7 GameThread"]
    assert g["busy_pct"] == 60.0
    assert g["top"][0] == ["fn_00200000_0x200000", 50.0] and ["fn_00100000_0x100000", 10.0] in g["top"]
    assert p["Thread_9 idle"]["busy_pct"] == 0.0


def test_name_group():
    assert wp.name_group("ovl15_f_ad9160_0xad9160") == "EE juego"
    assert wp.name_group("fn_00265040_0x265040") == "EE juego"
    assert wp.name_group("GSCpuBackend::SubmitNow") == "GS/GPU"
    assert wp.name_group("PS2Memory::processVIF1DataNow") == "VIF/DMA/memoria"
    assert wp.name_group("algo_raro") == "otros"


def test_ppm_to_png_roundtrip():
    pix = bytes(range(18))
    w, h, bpp, rows = wp.png_pixels(wp.ppm_to_png(b"P6\n3 2\n255\n" + pix))
    assert (w, h, bpp) == (3, 2, 3) and b"".join(bytes(r) for r in rows) == pix
