#!/usr/bin/env python3
"""Recibe los registros de errores, rendimiento y red de la app de PES6 PS2. Servicio aparte del de salas y del de PSP.

  POST /v1/registro   el resumen en JSON (recomp/android/java/.../Resumen.java)  -> 204
  POST /v1/comentario {"telefono", "id", "texto", "apk", "marca", "modelo"}: texto libre, ver limpiar()  -> 204. Repetir un "id" no lo duplica
  POST /v1/respuestas {"telefono", "llave"}: lo que ese teléfono comentó y lo que se le respondió -> 200, vacío si no hay respuestas, o 403
  POST /v1/acceso     {"clave", "telefono", "version"}: estado de una APK de prueba (acceso.py) -> 200 y el estado, más el aviso si hay
                      una versión más nueva, o 404 si no se sabe
  POST /v1/borrar     {"telefono", "llave"}: borra todo lo que mandó ese teléfono     -> 204

Privacidad (docs/registros.md): solo se guardan los campos de CAMPOS, números o textos de una lista cerrada; el resto se
descarta aunque la app lo mande. No se guarda ni se anota la IP. La carpeta de cada teléfono es un resumen de su número al
azar, que es también lo que permite borrar. Se borra solo a los 30 días y hay un tope de espacio.

Lo único que se puede leer desde aquí es la conversación propia, y solo con la llave del teléfono: su número no basta, porque también
va sin cifrar en el saludo al servidor de salas. Cada carpeta queda atada a la primera llave que llega. El texto de un comentario nunca se interpreta: queda
en un JSON solo ASCII y se lee con comentarios.py.

    python3 registros.py --cert servidor.crt --key servidor.key [--dir DIR] [--port 27711]
"""
import argparse
import hashlib
import hmac
import json
import logging
import os
import re
import secrets
import shutil
import socket
import ssl
import threading
import time
import unicodedata
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from acceso import ARCHIVO, Acceso, leer

DAYS, SWEEP_S = 30, 3600
MAX_BODY, MAX_TOTAL, MAX_PER_PHONE, MIN_FREE = 384 << 10, 300 << 20, 300, 1 << 30
TIMEOUT_S, PER_MINUTE = 10, 30
# Un cliente lento a propósito: cada conexión tiene un plazo en total, no solo por lectura, y cada IP unas pocas a la vez.
MAX_THREADS, PER_IP, MIN_SPEED = 24, 4, 16 << 10  # hilos (tope del servicio), conexiones por IP, bytes/s del cuerpo
DAY_BYTES = 20 << 20  # por IP al día: nadie llena solo el espacio de todos
TEXT_MAX, COMMENTS_PER_PHONE, COMMENTS_PER_IP, COMMENTS_MAX = 500, 10, 10, 5000  # los dos del medio, al día
TALK, KEY = 20, "llave.json"  # mensajes que se le mandan a un teléfono; la huella de su llave, en su carpeta

log = logging.getLogger("registros")


def num(low, high):
    return lambda v: v if type(v) in (int, float) and low <= v <= high else None


def text(pattern):
    return lambda v: v if isinstance(v, str) and re.fullmatch(pattern, v, re.ASCII) else None


def flag(v):
    return v if isinstance(v, bool) else None


def many(kind, n):
    def check(v):
        return [x for x in map(kind, v[:n]) if x is not None] if isinstance(v, list) else None
    return check


def group(fields):
    def check(v):
        if not isinstance(v, dict):
            return None
        out = {k: f(v[k]) for k, f in fields.items() if k in v}
        return {k: x for k, x in out.items() if x is not None}
    return check


def limpiar(s):
    """Texto simple: sin caracteres de control, invisibles ni de dirección, que podrían engañar o mandar en una terminal."""
    s = unicodedata.normalize("NFC", s.replace("\r\n", "\n").replace("\t", " "))
    s = "".join(" " if unicodedata.category(c) == "Zs" else c for c in s)
    s = "".join(c for c in s if c == "\n" or c == " " or unicodedata.category(c)[0] not in "CZ")
    return re.sub(r"(?:\n[ ]*){3,}", "\n\n", re.sub(" {2,}", " ", s)).strip()[:TEXT_MAX].strip()


COUNT, MS, FPS = num(0, 2**32), num(0, 1e7), num(0, 1000)
SEG = {k: COUNT for k in "vel ee vu gif cola red gpu mhz max prim draw cuad".split()}
CAMPOS = group({
    "v": num(1, 99), "sesion": text(r"[0-9a-f]{16}"), "tipo": text("juego|online"),
    "apk": text(r"[0-9A-Za-z._+-]{1,60}"), "marca": text(r"[\w .+()-]{1,40}"), "modelo": text(r"[\w .+()-]{1,40}"),
    "android": num(1, 999), "dur_s": COUNT, "vulkan": flag, "escala": num(1, 8),
    "gpu": text(r"[\w .+()-]{1,40}"), "driver": COUNT, "mezcla": text("doble|alterna"), "gpu_error": num(-2**32, -1), "escena": many(num(0, 2**32), 3),
    "cierre": group({"motivo": num(0, 99), "senal": num(-999, 999),
                     "pila": many(group({"lib": text(r"[\w.+-]{1,60}\.so"), "pc": text("[0-9a-f]{1,16}")}), 32),
                     "espera": text("sin-ventana|tecla|toque|otro"),  # la app no respondía: qué esperaba Android y dónde estaba cada hilo
                     "hilos": many(group({"hilo": text("main|SDLThread|otro"), "estado": text("[A-Za-z]{1,20}"),
                                          "pila": many(text(r"[A-Za-z0-9_.$+:-]{1,120}"), 24)}), 4)}),
    "partidos": many(group({"fps": many(FPS, 720), "peor_ms": many(MS, 720), "logica": many(FPS, 720), "perf": COUNT, "audio": COUNT,
                            "vel": many(COUNT, 1200), "rep_s": COUNT, "rep_vel": COUNT, "normal": group(SEG), "bajas": many(group({"s": COUNT, "rep": flag, **SEG}), 40)}), 20),
    "ultimos_fps": many(FPS, 24),
    "red": many(group({"turno": COUNT, "ping": MS, "esperas": COUNT, "media": MS, "peor": MS, "directo": flag, "separado": flag}), 400),
    "fin": text("fin|perdido|separado|mod|carga"), "turno_corte": COUNT, "causa": text("propia|sin-contacto|callado|quieto"), "paradas_ms": many(COUNT, 50),
    "eventos": many(group({"s": COUNT, "que": text("fondo|apagada|frente|sin-red|con-red|cambio-red|fin")}), 100),
    "equipo": many(group({"s": COUNT, "temp": num(-50, 150), "bateria": num(0, 100), "cargando": flag, "termico": num(0, 9),
                          "red": text("wifi|movil|otra|sin")}), 400),
})


class Store:
    def __init__(self, root, clock=time.time, max_total=MAX_TOTAL):
        self.root, self.clock, self.max_total = Path(root), clock, max_total
        self.lock = threading.Lock()
        self.root.mkdir(parents=True, exist_ok=True)

    def folder(self, phone):
        return self.root / hashlib.sha256(phone.encode()).hexdigest()[:16]

    def files(self):
        return [(f, f.stat()) for f in self.root.glob("*/*.json")]

    def save(self, raw):
        """Un resumen más nuevo de la misma sesión reemplaza al anterior. Devuelve el código HTTP."""
        phone = raw.get("telefono") if isinstance(raw, dict) else None
        if not text("[0-9a-f]{32}")(phone):
            return 400
        report = CAMPOS(raw)
        if "sesion" not in report or "tipo" not in report:
            return 400
        data = json.dumps(report, separators=(",", ":")).encode()
        with self.lock:
            folder = self.folder(phone)
            path = folder / (report["sesion"] + ".json")
            if not path.exists() and folder.is_dir() and sum(1 for _ in folder.glob("[0-9a-f]*.json")) >= MAX_PER_PHONE:
                return 429
            if sum(s.st_size for _, s in self.files()) + len(data) > self.max_total or shutil.disk_usage(self.root).free < MIN_FREE:
                return 507
            self.write(path, data)
        return 204

    def write(self, path, data):
        path.parent.mkdir(exist_ok=True)
        tmp = path.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(path)

    def key(self, folder, raw):
        """Si puede entrar a esa carpeta. Las APK sin llave (0.3 y antes) entran mientras no haya llegado ninguna."""
        key = text("[0-9a-f]{32}")(raw.get("llave"))
        path = folder / KEY
        if not path.exists():
            if key and folder.is_dir():
                self.write(path, json.dumps({"llave": hashlib.sha256(key.encode()).hexdigest()}).encode())
            return True
        return bool(key) and hmac.compare_digest(str(leer(path).get("llave")).encode(), hashlib.sha256(key.encode()).hexdigest().encode())

    def talk(self, raw):
        phone = raw.get("telefono") if isinstance(raw, dict) else None
        if not text("[0-9a-f]{32}")(phone) or not text("[0-9a-f]{32}")(raw.get("llave")):
            return 400
        with self.lock:
            folder = self.folder(phone)
            if not self.key(folder, raw):
                return 403
            files = sorted((f.stat().st_mtime_ns, f) for f in folder.glob("[nr]-*.json"))
            if not any(f.name[0] == "r" for _, f in files):
                return 200, b""
            lines = []
            for _, f in files[-TALK:]:
                r, ours = leer(f), f.name[0] == "r"
                words = r.get("respuesta" if ours else "comentario")
                if isinstance(words, str):
                    lines.append("%s %s %s" % ("r" if ours else "c", f.stem[2:], words.replace("\n", "\u2028")))  # limpiar() no deja pasar U+2028
        return 200, "\n".join(lines).encode()

    def comment(self, raw):
        phone, words = (raw.get("telefono"), raw.get("texto")) if isinstance(raw, dict) else (None, None)
        if not text("[0-9a-f]{32}")(phone) or not isinstance(words, str) or len(words) > 4 * TEXT_MAX:
            return 400
        words = limpiar(words)
        if not words:
            return 400
        extra = CAMPOS({k: raw[k] for k in ("apk", "marca", "modelo") if k in raw})
        data = json.dumps({"comentario": words, **extra}, ensure_ascii=True, separators=(",", ":")).encode()
        with self.lock:
            folder, day = self.folder(phone), self.clock() - 86400
            name = raw.get("id") if text("[0-9a-f]{16}")(raw.get("id")) else secrets.token_hex(8)  # las APK de antes no lo mandan
            path = folder / ("n-%s.json" % name)
            if not self.key(folder, raw):
                return 403
            if path.exists():
                return 204  # un reintento: ya había llegado
            if sum(f.stat().st_mtime > day for f in folder.glob("n-*.json")) >= COMMENTS_PER_PHONE:
                return 429
            if sum(1 for _ in self.root.glob("*/n-*.json")) >= COMMENTS_MAX or shutil.disk_usage(self.root).free < MIN_FREE:
                return 507
            self.write(path, data)
            self.key(folder, raw)  # la carpeta puede ser nueva
        return 204

    def forget(self, raw):
        phone = raw.get("telefono") if isinstance(raw, dict) else None
        if not text("[0-9a-f]{32}")(phone):
            return 400
        with self.lock:
            if not self.key(self.folder(phone), raw):
                return 403
            shutil.rmtree(self.folder(phone), ignore_errors=True)
            return 500 if self.folder(phone).exists() else 204

    def sweep(self):
        with self.lock:
            for f, s in self.files():
                if f.name != KEY and self.clock() - s.st_mtime > DAYS * 86400:
                    f.unlink()
            for d in self.root.iterdir():
                if d.is_dir() and all(f.name == KEY for f in d.iterdir()):  # la llave dura lo que dure lo demás
                    shutil.rmtree(d)


class Handler(BaseHTTPRequestHandler):
    timeout = TIMEOUT_S
    server_version, sys_version = "registros", ""

    def setup(self):
        self.request.settimeout(TIMEOUT_S)
        if isinstance(self.request, ssl.SSLSocket):
            self.request.do_handshake()  # aquí y no al aceptar: un cliente mudo no frena a los demás
        super().setup()

    def answer(self, code, body=b""):
        self.close_connection = True
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        action = {"/v1/registro": self.server.store.save, "/v1/borrar": self.server.store.forget,
                  "/v1/acceso": self.server.access, "/v1/comentario": self.server.store.comment,
                  "/v1/respuestas": self.server.store.talk}.get(self.path)
        length = self.headers.get("Content-Length", "")
        if action is None:
            return self.answer(404)
        if not length.isdecimal() or len(length) > 9 or int(length) > MAX_BODY:
            return self.answer(413)
        if not self.server.allow(self.client_address[0], int(length), self.path == "/v1/comentario"):
            return self.answer(429)
        self.server.extend(self.request, TIMEOUT_S + int(length) / MIN_SPEED)
        body = self.rfile.read(int(length))
        if len(body) < int(length):
            return self.answer(400)
        with self.server.work:  # de a uno: lo leído ocupa mucha más memoria que el cuerpo
            try:
                result = action(json.loads(body))
            except (ValueError, RecursionError):
                result = 400
        self.answer(*result if isinstance(result, tuple) else (result,))

    def log_message(self, *_):  # la de fábrica anota la IP
        pass


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, addr, store, acceso=None):
        super().__init__(addr, Handler)
        self.acceso = acceso or Acceso()
        self.store = store
        self.minute, self.seen = 0, {}  # pedidos por IP en este minuto; solo en memoria
        self.day, self.used = 0, {}     # IP -> [bytes, comentarios] de hoy; solo en memoria
        self.seen_lock = threading.Lock()
        self.work = threading.Lock()
        self.open, self.open_lock = {}, threading.Lock()  # conexión -> [IP, plazo]; solo en memoria

    def access(self, raw):
        clave, phone = (raw.get("clave"), raw.get("telefono")) if isinstance(raw, dict) else (None, None)
        if not all(map(text("[0-9a-f]{32}"), (clave, phone))):
            return 400
        with self.seen_lock:
            estado = self.acceso.estado(clave, phone)
        numero = num(1, 10**6)(raw.get("version"))  # desde la 0.3; las anteriores no lo mandan y solo entienden el estado
        return (200, (estado + (self.acceso.novedad(numero) if numero else "")).encode()) if estado else 404

    def allow(self, ip, size=0, comment=False):
        with self.seen_lock:
            now = int(time.monotonic() // 60)
            if now // 1440 != self.day:
                self.day, self.used = now // 1440, {}
            if now != self.minute:
                self.minute, self.seen = now, {}
            self.seen[ip] = self.seen.get(ip, 0) + 1
            if self.seen[ip] > PER_MINUTE:
                return False
            used = self.used.setdefault(ip, [0, 0])
            used[0] += size
            used[1] += comment
            return used[0] <= DAY_BYTES and used[1] <= COMMENTS_PER_IP

    def extend(self, request, seconds):
        with self.open_lock:
            if request in self.open:
                self.open[request][1] = time.monotonic() + seconds

    def service_actions(self):
        """La llama serve_forever, al menos dos veces por segundo: corta las conexiones pasadas de plazo."""
        now = time.monotonic()
        with self.open_lock:
            for request, (_, limit) in self.open.items():
                if now > limit:
                    try:
                        socket.socket.shutdown(request, socket.SHUT_RDWR)  # sin pasar por TLS, que está en uso en su hilo
                    except OSError:
                        pass

    def process_request(self, request, client_address):
        with self.open_lock:
            if len(self.open) >= MAX_THREADS or sum(ip == client_address[0] for ip, _ in self.open.values()) >= PER_IP:
                return self.shutdown_request(request)
            self.open[request] = [client_address[0], time.monotonic() + TIMEOUT_S]
        try:
            super().process_request(request, client_address)
        except BaseException:
            self.release(request)
            raise

    def release(self, request):
        with self.open_lock:
            self.open.pop(request, None)

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.release(request)

    def handle_error(self, request, client_address):  # sin la IP
        import sys
        e = sys.exc_info()[1]
        if not isinstance(e, OSError):  # cortes y saludos TLS fallidos son normales en internet
            log.error("error interno: %s", type(e).__name__)


def serve(addr, store, cert, key, acceso=None):
    server = Server(addr, store, acceso)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(cert, key)
    server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
    return server


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=27711)
    ap.add_argument("--dir", default=os.environ.get("STATE_DIRECTORY", "registros"))
    ap.add_argument("--cert", required=True)
    ap.add_argument("--key", required=True)
    ap.add_argument("--acceso", default=ARCHIVO)
    a = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(message)s")
    store = Store(a.dir)

    def sweeper():
        while True:
            try:
                store.sweep()
            except OSError as e:
                log.error("no se pudo limpiar: %s", type(e).__name__)
            time.sleep(SWEEP_S)

    threading.Thread(target=sweeper, daemon=True).start()
    server = serve((a.host, a.port), store, a.cert, a.key, Acceso(a.acceso))
    log.info("escucho en %s:%d", a.host, a.port)
    server.serve_forever()


if __name__ == "__main__":
    main()
