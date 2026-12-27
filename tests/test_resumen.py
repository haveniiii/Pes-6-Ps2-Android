"""Resumen de los registros: qué sale de un pes6.log, y que nada privado pase. Compila Resumen.java con el JDK."""
import json
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "server"))
import registros  # noqa: E402

pytestmark = pytest.mark.skipif(shutil.which("javac") is None, reason="sin JDK")

MAIN = """package org.ps2recomp.pes6;
import java.io.*;
public class Main {
    public static void main(String[] a) throws Exception {
        StringBuilder out = new StringBuilder("{\\"v\\":1");
        Resumen.campo(out, "modelo", Resumen.limpio(a[3], 40));
        try (BufferedReader r = new BufferedReader(new FileReader(a[0]))) { Resumen.juego(r, out); }
        try (BufferedReader r = new BufferedReader(new FileReader(a[1]))) { Resumen.equipo(r, out); }
        StringBuilder frames = new StringBuilder();
        try (InputStream in = new FileInputStream(a[2])) { Resumen.pila(in, frames); } catch (IOException e) { frames.setLength(0); }
        if (a.length > 4) { System.out.print(Resumen.json(new String(java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(a[4])), "UTF-8"))); return; }
        if (a[3].equals("pegada")) {
            StringBuilder o = new StringBuilder("{\\"motivo\\":6");
            Resumen.campo(o, "espera", Resumen.espera("user request after error: Input dispatching timed out (haveniiii. Waited 5001ms for KeyEvent)"));
            try (BufferedReader r = new BufferedReader(new FileReader(a[1]))) { Resumen.pegada(r, o); }
            System.out.print(o.append('}'));
            return;
        }
        if (a[3].equals("muestra")) {
            System.out.println(Resumen.muestra(4, 35.8f, 78, 78, true, 0, "wifi"));
            System.out.println(Resumen.muestra(34, 23.6f, 85, 71, false, 3, "wifi"));
            System.out.println(Resumen.muestra(64, 30f, 64, Integer.MIN_VALUE, false, 0, "sin"));
            return;
        }
        System.out.print(out.append(",\\"cierre\\":{\\"motivo\\":5").append(frames).append("}}"));
    }
}
"""

LOG = """[gpu] Mali-G52 MC2 vulkan=1.1.177 driver=134217728 mezcla=alterna
[vk] vkCreateGraphicsPipelines: -3
[vk] vkQueueSubmit: -4
[gs] Vulkan renderer, scale 2
[pes6] extrayendo "/storage/emulated/0/Android/data/x/files/haveniiii.iso" -> "/x"
[online] codigo K7M4Q2
[net] mando 1, espero al rival
[cuadros] dibujados/s=30.0 saltados/s=0.0 tris_descartados/cuadro=0 lentos(>25ms)=9 peor=400ms
[pes6] escena 8/1/2
[pes6] logica/s=59.9 saltos=0 reloj=4
[cuadros] dibujados/s=59.5 saltados/s=0.0 tris_descartados/cuadro=12 lentos(>25ms)=1 peor=33ms
[perf] vsync=600 guest_vps=59.9 host_fps=60.0 game_fps=59.5 black_frames=0 last_black(tick=0 dispfbp=0x0 srcfbp=0x0) audio_rate=48000 audio_underruns=+2 audio_dropped_frames=+0
[net] turno=599 ping=31.5ms esperas=4/600 espera_media=0.10ms peor=12.0ms directo
[net] turno=1199 ping=310.0ms esperas=40/600 espera_media=1.25ms peor=99.0ms por el servidor SEPARADOS
[pad] turno=1200 7fff Pepe 192.168.1.20
[net] app detenida 13886 ms
[net] los partidos se separaron en el turno 1201
[online] fin del partido: separado
[pes6] escena 5/0/0
[cuadros] dibujados/s=60.0 saltados/s=0.0 tris_descartados/cuadro=0 lentos(>25ms)=0 peor=17ms
nombre=haveniiii rival=Pepe 10.0.0.7:5001
"""
TEL = "sesion 0123456789abcdef 4242\n4 31.5 80 0 0 wifi\n34 39.0 79 1 2 movil\n40 fondo\n54 frente\n55 haveniiii\n64 40.0 78 0 0 haveniiii\n"


def varint(n):
    out = b""
    while n > 127:
        out, n = out + bytes([n & 127 | 128]), n >> 7
    return out + bytes([n])


def field(n, v):
    if isinstance(v, int):
        return varint(n << 3) + varint(v)
    return varint(n << 3 | 2) + varint(len(v)) + v


def frame(pc, path):
    return field(4, field(1, pc) + field(4, b"secreto") + field(6, path))


TOMBSTONE = (field(6, 77) + field(14, b"abort haveniiii")
             + field(16, field(1, 76) + field(2, frame(1, b"/otra.so")))
             + field(16, field(1, 77) + field(2, field(2, b"hilo") + frame(0xABC123, b"/data/app/~~x==/lib/arm64/libmain.so") + frame(0x10, b"/data/user/haveniiii"))))


@pytest.fixture(scope="module")
def run(tmp_path_factory):
    d = tmp_path_factory.mktemp("resumen")
    (d / "Main.java").write_text(MAIN)
    subprocess.run(["javac", "-source", "11", "-target", "11", "-nowarn", "-d", d, d / "Main.java",
                    ROOT / "recomp/android/java/org/ps2recomp/pes6/Resumen.java"], check=True, capture_output=True)

    def go(log=LOG, tel=TEL, tomb=TOMBSTONE, model="Redmi 12", extra=()):
        for name, data in (("log", log.encode()), ("tel", tel.encode()), ("tomb", tomb)):
            (d / name).write_bytes(data)
        r = subprocess.run(["java", "-cp", d, "org.ps2recomp.pes6.Main", d / "log", d / "tel", d / "tomb", model, *extra], check=True, capture_output=True)
        return r.stdout.decode()
    return go


def test_resumen(run):
    got = json.loads(run())
    assert got == {
        "v": 1, "modelo": "Redmi 12", "vulkan": True, "gpu": "Mali-G52 MC2", "driver": 134217728, "mezcla": "alterna", "gpu_error": -3, "escala": 2, "escena": [5, 0, 0], "ultimos_fps": [30.0, 59.5, 60.0],
        "partidos": [{"perf": 1, "audio": 2, "fps": [59.5], "peor_ms": [33], "logica": [59.9]}],
        "red": [{"turno": 599, "ping": 31.5, "esperas": 4, "media": 0.1, "peor": 12.0, "directo": True, "separado": False},
                {"turno": 1199, "ping": 310.0, "esperas": 40, "media": 1.25, "peor": 99.0, "directo": False, "separado": True}],
        "turno_corte": 1201, "paradas_ms": [13886], "eventos": [{"s": 40, "que": "fondo"}, {"s": 54, "que": "frente"}], "fin": "separado", "dur_s": 34,
        "equipo": [{"s": 4, "temp": 31.5, "bateria": 80, "cargando": False, "termico": 0, "red": "wifi"},
                   {"s": 34, "temp": 39.0, "bateria": 79, "cargando": True, "termico": 2, "red": "movil"}],
        "cierre": {"motivo": 5, "pila": [{"pc": "abc123", "lib": "libmain.so"}, {"pc": "10"}]}}


def test_causa_del_corte(run):
    got = json.loads(run(log="[net] se perdio al rival en el turno 6769 causa=propia\n[online] fin del partido: perdido\n"))
    assert (got["turno_corte"], got["causa"], got["fin"]) == (6769, "propia", "perdido")
    assert registros.CAMPOS(got) == got


SEG = "[seg] vel=%d ee=%d vu=40 gif=30 cola=2 red=0 gpu=5 mhz=%d max=2400 prim=9000 draw=300 cuad=60 rep=%d\n"


def test_segundos_lentos(run):
    log = "[pes6] escena 8/1/2\n" + SEG % (100, 60, 2400, 0) + SEG % (31, 99, 1100, 0) + SEG % (100, 70, 2200, 1) + "[seg] vel=1 haveniiii\n"
    got = json.loads(run(log=log))
    p = got["partidos"][0]
    assert p["vel"] == [100, 31, 100] and (p["rep_s"], p["rep_vel"]) == (1, 100)
    assert (p["normal"]["ee"], p["normal"]["mhz"]) == (65, 2300)
    assert [(b["s"], b["vel"], b["mhz"], b["rep"]) for b in p["bajas"]] == [(1, 31, 1100, False)]
    assert registros.CAMPOS(got) == got
    # a tirones con el juego a su velocidad, y un teléfono que no deja leer el tope
    slow = (SEG % (100, 60, 2400, 0)).replace("cuad=60", "cuad=38").replace("max=2400", "max=-1")
    got = json.loads(run(log="[pes6] escena 8/1/2\n" + SEG % (100, 60, 2400, 0) + slow))
    b, = got["partidos"][0]["bajas"]
    assert (b["s"], b["vel"], b["cuad"]) == (1, 100, 38) and "max" not in b
    assert registros.CAMPOS(got) == got
    many = json.loads(run(log="[pes6] escena 8/1/2\n" + "".join(SEG % (i, 9, 9, 0) for i in range(89, 0, -1))))["partidos"][0]
    assert sorted(b["vel"] for b in many["bajas"]) == list(range(1, 41))


def test_bateria_que_no_calza(run):
    """Un aviso de batería que contradice al medidor: vale el nivel del medidor y la temperatura no se anota."""
    lines = run(model="muestra")
    assert lines.split("\n")[:3] == ["4 35.8 78 1 0 wifi", "34 - 71 0 3 wifi", "64 30.0 64 0 0 sin"]
    got = json.loads(run(tel=lines))
    assert got["equipo"][1] == {"s": 34, "bateria": 71, "cargando": False, "termico": 3, "red": "wifi"} and got["equipo"][0]["temp"] == 35.8
    assert registros.CAMPOS(got) == got


ANR = """----- pid 4242 at 2026-12-27 12:14:01 -----
Cmd line: org.ps2recomp.pes6 haveniiii

"Signal Catcher" daemon prio=10 tid=6 Runnable
  native: #00 pc 0000000000001111  /apex/lib64/libart.so (x+1)

"main" prio=5 tid=1 Blocked
  | group="main" sCount=1 obj=0x72 self=0x7b
  at org.libsdl.app.SDLJoystickHandler.getJoystick(SDLControllerManager.java:345)
  - waiting to lock <0x0a> (a org.libsdl.app.SDLJoystickHandler) held by thread 23
  at android.view.View.dispatch(View.java:9)

"SDLThread" prio=5 tid=22 Native
  native: #00 pc 000000000004dfbc  /data/app/~~haveniiii==/lib/arm64/libmain.so (???)
  at org.libsdl.app.SDLActivity.nativeRunMain(Native method)

"hilo de haveniiii" prio=5 tid=23 Waiting
  at java.lang.Object.wait(Native method)
"""


def test_app_que_no_responde(run):
    got = json.loads(run(tel=ANR, model="pegada"))
    assert got == {"motivo": 6, "espera": "tecla", "hilos": [
        {"hilo": "main", "estado": "Blocked", "pila": ["org.libsdl.app.SDLJoystickHandler.getJoystick:345", "android.view.View.dispatch:9"]},
        {"hilo": "SDLThread", "estado": "Native", "pila": ["libmain.so+000000000004dfbc", "org.libsdl.app.SDLActivity.nativeRunMain"]},
        {"hilo": "otro", "estado": "Waiting", "pila": ["java.lang.Object.wait"]}]}
    assert registros.CAMPOS({"cierre": got}) == {"cierre": got}


def test_nada_privado(run):
    out = run(model='Red"mi\n12\\')
    json.loads(out)
    for secret in ("haveniiii", "Pepe", "K7M4Q2", "192.168", "10.0.0", "7fff", "storage", "data", "secreto", "abort"):
        assert secret not in out


def test_el_servidor_acepta_todo_lo_que_sale(run):
    got = json.loads(run())
    assert registros.CAMPOS(got) == got


def test_cortado_vacio_y_largo(run):
    for n in range(0, len(TOMBSTONE), 7):
        json.loads(run(tomb=TOMBSTONE[:n])) if n < 40 else None
    assert "partidos" not in json.loads(run(log="", tel=""))
    match = LOG[LOG.index("[cuadros]"):LOG.index("[pad]")]
    big = json.loads(run(log=(match * 50 + "[pes6] escena 5/0/0\n") * 25, tel="".join("%d 39.0 79 1 2 movil\n" % i for i in range(3000))))
    assert len(big["partidos"]) == 20 and len(big["red"]) == 400 and len(big["equipo"]) <= 400 and big["dur_s"] == 2999


def test_lo_mas_largo_cabe_en_el_servidor(run):
    window = "".join(x + "\n" for x in LOG.splitlines() if x.startswith(("[cuadros]", "[pes6] logica", "[net] turno")))
    slow = SEG % (30, 99, 1100, 1)
    out = run(log=("[pes6] escena 8/1/2\n" + SEG % (100, 60, 2400, 0) + slow * 1050 + window * 210 + "[pes6] escena 5/0/0\n") * 20)
    assert len(out) < registros.MAX_BODY


def test_texto_libre_como_json(run, tmp_path):
    words = 'a"}, "telefono": "x" \\ \n\x00\x1b[2J </script> ñ 🎮 \u202e'
    (tmp_path / "t").write_text(words, "utf-8")
    out = run(extra=[tmp_path / "t"])
    assert json.loads(out) == words and out.isascii() and "\x1b" not in out
