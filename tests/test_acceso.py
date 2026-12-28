"""Interruptor de las APK de prueba: comando, salas y consulta de la app."""
import json
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server"))
import acceso as x  # noqa: E402
import registros as r  # noqa: E402
import salas as s  # noqa: E402
from tests.test_salas import Net, Phone, last  # noqa: E402

TEL, OTHER = "a" * 32, "b" * 32


@pytest.fixture
def cmd(tmp_path, capsys):
    path = tmp_path / "a" / "acceso.json"

    def go(*args):
        x.main(list(args), path, tmp_path / "registros")
        return capsys.readouterr().out.strip()
    go.path = path
    go.clave = go("nueva", "prueba")
    go.root = tmp_path / "registros"
    return go


def state(cmd, tel=TEL):
    return x.Acceso(cmd.path).estado(cmd.clave, tel)


def test_estados_y_vuelta_atras(cmd):
    assert state(cmd) == "activa"
    assert cmd.clave not in cmd.path.read_text()
    cmd("poner", "prueba", "inhabilitada", x.huella(TEL))
    assert (state(cmd), state(cmd, OTHER)) == ("inhabilitada", "activa")
    cmd("poner", "prueba", "sin-online")
    assert (state(cmd), state(cmd, OTHER)) == ("inhabilitada", "sin-online")
    cmd("poner", "prueba", "activa", x.huella(TEL))
    cmd("poner", "prueba", "activa")
    assert state(cmd) == "activa"


@pytest.mark.parametrize("args", [(), ("poner", "otra", "activa"), ("poner", "prueba", "apagada"), ("poner", "prueba", "activa", "x"), ("nueva", "prueba")])
def test_comando_malo_no_cambia_nada(cmd, args):
    before = cmd.path.read_text()
    with pytest.raises(SystemExit):
        cmd(*args)
    assert cmd.path.read_text() == before


def test_ver_muestra_el_modelo(cmd):
    r.Store(cmd.root).save({"telefono": TEL, "sesion": "0" * 16, "tipo": "juego", "marca": "Xiaomi", "modelo": "Redmi 12"})
    assert x.huella(TEL) + "  Xiaomi Redmi 12" in cmd("ver")


def test_archivo_ausente_o_roto_no_bloquea(cmd, tmp_path):
    assert x.Acceso(tmp_path / "no").estado(cmd.clave, TEL) is None
    now = [0.0]
    a = x.Acceso(cmd.path, lambda: now[0])
    assert a.estado(cmd.clave, TEL) == "activa"
    for bad in ("{", "[]", '{"a": 1}', json.dumps({x.huella(cmd.clave): {"estado": "raro", "telefonos": {}}})):
        cmd.path.write_text(bad)
        now[0] += 2
        assert a.estado(cmd.clave, TEL) == "activa"


def test_consulta_de_la_app(cmd, tmp_path):
    server = r.Server(("127.0.0.1", 0), r.Store(tmp_path / "d"), x.Acceso(cmd.path, iter(range(0, 100, 2)).__next__))
    ask = {"clave": cmd.clave, "telefono": TEL}
    assert server.access(ask) == (200, b"activa")
    cmd("poner", "prueba", "inhabilitada")
    assert server.access(ask) == (200, b"inhabilitada")
    assert server.access({**ask, "clave": "f" * 32}) == 404
    assert [server.access(b) for b in (None, {}, {"clave": 1, "telefono": TEL})] == [400] * 3
    server.server_close()


LINK = "https://github.com/haveniiii/Pes-6-Ps2-Android/releases/tag/a_b-1"
NEW = ("version", "4", "0.4", LINK, "Mejor audio.", "Better audio.")


def test_version_nueva(cmd, tmp_path):
    server = r.Server(("127.0.0.1", 0), r.Store(tmp_path / "d"), x.Acceso(cmd.path, iter(range(0, 100, 2)).__next__))
    ask = {"clave": cmd.clave, "telefono": TEL}
    assert server.access({**ask, "version": 3}) == (200, b"activa")
    cmd(*NEW)
    assert "0.4" in cmd("ver")
    assert server.access(ask) == (200, b"activa")  # la 0.1 y la 0.2
    assert [server.access({**ask, "version": n}) for n in (4, 5, "3", True)] == [(200, b"activa")] * 4
    code, body = server.access({**ask, "version": 3})
    assert body.decode().split("\n") == ["activa", "0.4", LINK, "Mejor audio.", "Better audio."]
    cmd(*NEW[:3], "-", *NEW[4:])
    assert server.access({**ask, "version": 3})[1].decode().split("\n")[2] == "-"
    for bad in ("{", "[]", '{"numero": 9}', '{"numero": "9"}'):
        cmd.path.with_name(x.VERSION).write_text(bad)
        assert server.access({**ask, "version": 3}) == (200, b"activa")
    server.server_close()


@pytest.mark.parametrize("i,value", [(1, "0"), (2, "0.4\n"), (3, "http://ejemplo.test/"), (3, "https://a@b/"), (4, "a\nb"), (5, "")])
def test_version_mala_no_se_guarda(cmd, i, value):
    with pytest.raises(SystemExit):
        cmd(*[value if j == i else a for j, a in enumerate(NEW)])
    assert not cmd.path.with_name(x.VERSION).exists()


def test_la_app_lee_el_aviso(tmp_path):
    (tmp_path / "Main.java").write_text("""package org.ps2recomp.pes6;
public class Main { public static void main(String[] a) { for (int i = 1; i < a.length; i++) {
    Novedad n = Novedad.leer(a[i], a[0].equals("en"));
    System.out.println(n == null ? "nada" : n.nombre + "|" + n.enlace + "|" + n.texto); } } }""")
    src = Path(__file__).resolve().parents[1] / "recomp/android/java/org/ps2recomp/pes6/Novedad.java"
    subprocess.run(["javac", "-d", tmp_path, tmp_path / "Main.java", src], check=True, capture_output=True)
    good = "activa\n0.4\n" + LINK + "\nMejor audio.\nBetter audio."
    bad = ["activa", good.replace("https", "http"), good.replace("https", "intent"), good.replace("haveniiii", "otro"), good.replace("github.com", "github.com.otro.test"),
           good.replace("github.com", "githubxcom"), good.replace("Android/", "Android/../otro/"), good.replace("Android/", "Android/%2e%2e/otro/"), good.replace("Pes-6-Ps2-Android", "otro"), good + "\nmás", good.replace("0.4", "<b>"), "", "activa\n\n\n\n"]
    def go(lang):
        return subprocess.run(["java", "-cp", tmp_path, "org.ps2recomp.pes6.Main", lang, good, *bad], check=True, capture_output=True, text=True).stdout.splitlines()
    assert go("es") == ["0.4|" + LINK + "|Mejor audio."] + ["nada"] * len(bad)
    assert go("en")[0] == "0.4|" + LINK + "|Better audio."
    good = good.replace(LINK, "https://github.com/haveniiii/Pes-6-Ps2-Android/releases/latest")  # la que lleva la app de respaldo
    assert go("es")[0].split("|")[1].endswith("/releases/latest")
    good = "activa\n0.5\n-\nPídela.\nAsk for it."
    assert go("es")[0] == "0.5|-|Pídela."  # sin enlace


def test_salas(cmd):
    net = Net()
    net.server.acceso = x.Acceso(cmd.path, lambda: net.now)
    key = {"acceso": cmd.clave + "." + TEL}
    a, b = Phone(net, 1), Phone(net, 2)  # b es la APK normal
    a.hello(**key)
    a.ask(s.ENTER, id=0)
    b.ask(s.ENTER, id=0)
    a.ask(s.INVITE_Q, player=b.id)
    b.ask(s.ANSWER, player=a.id, ok=1)
    assert last(a.got(), s.MATCH)
    cmd("poner", "prueba", "sin-online")
    net.now += 2
    assert last(a.hello(**key), s.MATCH)  # el partido en curso se termina
    a.ask(s.OVER)
    b.got()
    assert a.hello(**key) == [(s.ERROR, {"why": "off"})]
    assert last(b.got(), s.ROOM)["player"].startswith(b.id)  # salió de la sala
    assert a.ask(s.ROOMS_Q) == []
    assert last(b.hello(), s.WELCOME)
    cmd("poner", "prueba", "activa")
    net.now += 2
    a.token = None
    assert last(a.hello(**key), s.WELCOME)
