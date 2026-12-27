"""Servicio de registros: qué guarda, qué descarta y cuándo borra."""
import contextlib
import http.client
import json
import logging
import os
import socket
import ssl
import subprocess
import sys
import threading
import time
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server"))
import registros as r  # noqa: E402

PHONE, OTHER = "a" * 32, "b" * 32
GOOD = {"telefono": PHONE, "sesion": "0123456789abcdef", "tipo": "online", "modelo": "Redmi 12", "android": 34,
        "red": [{"turno": 599, "ping": 31.5, "directo": True}], "fin": "perdido"}


@pytest.fixture
def store(tmp_path):
    return r.Store(tmp_path / "datos")


def saved(store):
    return [json.loads(f.read_text()) for f, _ in store.files()]


def test_guarda_sin_el_numero_del_telefono(store):
    assert store.save(GOOD) == 204
    assert saved(store) == [{k: v for k, v in GOOD.items() if k != "telefono"}]
    assert PHONE not in "".join(str(p) for p in store.root.rglob("*"))


def test_descarta_lo_que_no_esta_en_la_lista(store):
    bad = {**GOOD, "nombre": "haveniiii", "ip": "1.2.3.4", "codigo": "K7M4Q2", "modelo": "x\ny", "android": "34", "fin": "haveniiii",
           "red": [{"ping": 5, "rival": "Pepe"}], "cierre": {"motivo": 5, "pila": [{"lib": "/data/user/0/x.so", "pc": "ff"}]}}
    assert store.save(bad) == 204
    assert saved(store) == [{"sesion": GOOD["sesion"], "tipo": "online", "red": [{"ping": 5}], "cierre": {"motivo": 5, "pila": [{"pc": "ff"}]}}]


@pytest.mark.parametrize("raw", [None, [], {}, {**GOOD, "telefono": "../../etc"}, {**GOOD, "sesion": "../x"}, {**GOOD, "tipo": "otro"}])
def test_rechaza(store, raw):
    assert store.save(raw) == 400
    assert saved(store) == []


def test_numeros_raros(store):
    raw = json.loads('{"dur_s": NaN, "android": Infinity, "escena": [1, 1e999, 8]}')
    assert store.save({**GOOD, **raw}) == 204
    assert saved(store)[0]["escena"] == [1, 8] and "dur_s" not in saved(store)[0] and "android" not in saved(store)[0]


def test_misma_sesion_reemplaza_y_borrar_es_por_telefono(store):
    store.save(GOOD)
    store.save({**GOOD, "fin": "fin"})
    store.save({**GOOD, "telefono": OTHER})
    assert sorted(x["fin"] for x in saved(store)) == ["fin", "perdido"]
    assert store.forget({"telefono": PHONE}) == 204
    assert [x["fin"] for x in saved(store)] == ["perdido"]


def test_borra_a_los_30_dias(store):
    store.save(GOOD)
    store.save({**GOOD, "sesion": "f" * 16})
    old = store.folder(PHONE) / "0123456789abcdef.json"
    os.utime(old, (store.clock() - 31 * 86400,) * 2)
    store.sweep()
    assert [x["sesion"] for x in saved(store)] == ["f" * 16]


def test_topes(tmp_path, monkeypatch):
    assert r.Store(tmp_path / "a", max_total=10).save(GOOD) == 507
    monkeypatch.setattr(r, "MAX_PER_PHONE", 1)
    s = r.Store(tmp_path / "b")
    assert [s.save(GOOD), s.save(GOOD), s.save({**GOOD, "sesion": "f" * 16})] == [204, 204, 429]


@pytest.fixture
def web(store, tmp_path):
    """El servicio andando en localhost: (servidor, abrir una conexión TLS desde una IP 127.0.0.x)."""
    cert, key = tmp_path / "c.crt", tmp_path / "c.key"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "2",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost", "-keyout", key, "-out", cert], check=True, capture_output=True)
    server = r.serve(("127.0.0.1", 0), store, cert, key)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    context = ssl.create_default_context(cafile=str(cert))
    yield server, lambda: context.wrap_socket(socket.create_connection(server.server_address, timeout=5), server_hostname="localhost")
    server.shutdown()
    server.server_close()


def ask(connect, path, raw):
    """El código, o None si el servidor corta."""
    try:
        with connect() as c:
            body = json.dumps(raw).encode()
            c.sendall(b"POST %s HTTP/1.1\r\nContent-Length: %d\r\n\r\n" % (path.encode(), len(body)) + body)
            return int(c.recv(100).split()[1])
    except (OSError, IndexError):
        return None


def test_conexiones_lentas(web, monkeypatch):
    """Quien manda un byte de vez en cuando, o nada, no ocupa el servicio: pocas a la vez por IP, y con plazo en total."""
    monkeypatch.setattr(r, "TIMEOUT_S", 1.5)
    server, connect = web
    stop = threading.Event()

    def slow(head):
        with contextlib.suppress(OSError), connect() as c:
            c.sendall(head)
            while not stop.wait(.2):
                c.sendall(b" ")

    heads = [b"POST /v1/comentario HTTP/1.1\r\nContent-Length: 300\r\n\r\n", b"POST /v1/registro HTTP/1.1\r\nX:"]
    threads = [threading.Thread(target=slow, args=(heads[i % 2],), daemon=True) for i in range(12)]
    for t in threads:
        t.start()
    time.sleep(.5)
    assert len(server.open) == r.PER_IP  # las otras 8, cortadas al llegar: queda lugar para el resto
    assert ask(connect, "/v1/registro", GOOD) is None
    monkeypatch.setattr(r, "PER_IP", r.PER_IP + 1)  # como si preguntara otra IP
    assert ask(connect, "/v1/registro", GOOD) == 204
    for t in threads:
        t.join(6)
    assert not any(t.is_alive() for t in threads) and not stop.is_set()  # las cortó el plazo, aunque nunca dejaron de mandar
    assert ask(connect, "/v1/comentario", {"telefono": PHONE, "texto": "hola"}) == 204
    stop.set()


def test_sin_saludo_tls_tambien_vence(web, monkeypatch):
    monkeypatch.setattr(r, "TIMEOUT_S", 1)
    server, connect = web
    mute = [socket.create_connection(server.server_address, timeout=5) for _ in range(r.PER_IP)]
    time.sleep(.3)
    assert ask(connect, "/v1/registro", GOOD) is None
    for m in mute:
        assert m.recv(10) == b""
        m.close()
    time.sleep(.3)
    assert ask(connect, "/v1/registro", GOOD) == 204 and server.open == {}


def test_un_envio_grande_y_lento_alcanza(web, store, monkeypatch):
    """Con mala señal, un registro grande puede tardar más que el plazo base."""
    monkeypatch.setattr(r, "TIMEOUT_S", 1)
    _, connect = web
    body = json.dumps(GOOD).encode().ljust(64 << 10)
    with connect() as c:
        c.sendall(b"POST /v1/registro HTTP/1.1\r\nContent-Length: %d\r\n\r\n" % len(body))
        for i in range(0, len(body), 4 << 10):
            c.sendall(body[i:i + (4 << 10)])
            time.sleep(.15)
        assert b" 204 " in c.recv(100)
    assert len(saved(store)) == 1


def test_https_y_sin_ip_en_el_registro(store, tmp_path, caplog, capfd):
    cert, key = tmp_path / "c.crt", tmp_path / "c.key"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "2",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost", "-keyout", key, "-out", cert], check=True, capture_output=True)
    server = r.serve(("127.0.0.1", 0), store, cert, key)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    port = server.server_address[1]

    def post(path, body, **headers):
        c = http.client.HTTPSConnection("localhost", port, context=ssl.create_default_context(cafile=str(cert)), timeout=5)
        c.request("POST", path, body, headers)
        return c.getresponse().status

    with caplog.at_level(logging.DEBUG):
        assert post("/v1/registro", json.dumps(GOOD)) == 204
        assert post("/v1/registro", "{") == 400
        assert post("/v1/registro", "[" * 100000) == 400
        assert post("/v1/registro", None, **{"Content-Length": str(r.MAX_BODY + 1)}) == 413  # contesta sin leerlo
        assert post("/otra", "{}") == 404
        assert post("/v1/borrar", json.dumps({"telefono": PHONE})) == 204
        plain = http.client.HTTPConnection("127.0.0.1", port, timeout=5)  # sin TLS: se corta
        with pytest.raises((http.client.HTTPException, OSError)):
            plain.request("GET", "/")
            plain.getresponse()
    server.shutdown()
    server.server_close()
    assert saved(store) == []
    assert "127.0.0.1" not in caplog.text + "".join(capfd.readouterr())


def test_respuestas_por_tls(web, store):
    server, connect = web
    key = "1" * 32
    assert ask(connect, "/v1/comentario", {"telefono": PHONE, "texto": "hola", "llave": key}) == 204
    assert ask(connect, "/v1/respuestas", {"telefono": PHONE, "llave": key}) == 200
    assert ask(connect, "/v1/respuestas", {"telefono": PHONE, "llave": "2" * 32}) == 403
    assert ask(connect, "/v1/borrar", {"telefono": PHONE}) == 403 and ask(connect, "/v1/borrar", {"telefono": PHONE, "llave": key}) == 204
