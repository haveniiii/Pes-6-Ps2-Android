#!/usr/bin/env python3
"""Interruptor de las APK de prueba. Lo leen salas.py y registros.py; lo cambia root con este comando:

  acceso.py ver
  acceso.py nueva NOMBRE                          crea la clave que lleva la APK; se muestra una sola vez
  acceso.py poner NOMBRE ESTADO [TELÉFONO]        ESTADO: activa, sin-online o inhabilitada; TELÉFONO: como sale en `ver`
  acceso.py version NÚMERO NOMBRE ENLACE ESPAÑOL INGLÉS    la más nueva: a las APK con un número menor les sale el aviso con ese enlace https y qué cambió;
                                                  ENLACE "-": sin botón de descarga, y la 0.3 no muestra nada

Una APK sin clave no pasa por aquí. Si el archivo falta o está roto no se bloquea a nadie.
"""
import hashlib
import json
import os
import re
import secrets
import sys
import time
from pathlib import Path

ESTADOS = ("activa", "sin-online", "inhabilitada")  # de menos a más
ARCHIVO = Path("/etc/pes6acceso/acceso.json")
VERSION = "version.json"  # al lado de ARCHIVO
REGISTROS = Path("registros")


def huella(s):
    """La misma con que registros.py nombra la carpeta de cada teléfono."""
    return hashlib.sha256(s.encode()).hexdigest()[:16]


def cargar(path):
    data = json.loads(path.read_text())
    for k in data.values():
        if k["estado"] not in ESTADOS or any(e not in ESTADOS for e in k["telefonos"].values()):
            raise ValueError("estado desconocido")
    return data


class Acceso:
    def __init__(self, path=ARCHIVO, clock=time.monotonic):
        self.path, self.clock = Path(path), clock
        self.data, self.stamp, self.at = {}, None, None

    def estado(self, clave, telefono):
        """El más estricto entre el de la APK y el del teléfono; None si no se sabe."""
        now = self.clock()
        if self.at is None or now - self.at >= 1:
            self.at = now
            try:
                s = self.path.stat()
                if (s.st_mtime_ns, s.st_ino) != self.stamp:
                    self.data = cargar(self.path)
                    self.stamp = (s.st_mtime_ns, s.st_ino)
            except (OSError, ValueError, KeyError, TypeError, AttributeError):
                pass  # vale lo último que se leyó bien
        k = self.data.get(huella(clave))
        return k and max(k["estado"], k["telefonos"].get(huella(telefono), "activa"), key=ESTADOS.index)


    def novedad(self, numero):
        """Lo que se agrega a la respuesta si hay una versión más nueva que `numero`; "" si no, o si el archivo falta o está roto."""
        try:
            v = json.loads(self.path.with_name(VERSION).read_text())
            return "\n" + "\n".join(v[k] for k in ("nombre", "enlace", "es", "en")) if v["numero"] > numero else ""
        except (OSError, ValueError, KeyError, TypeError):
            return ""


def guardar(path, data):
    path.parent.mkdir(mode=0o755, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(data, indent=1, ensure_ascii=False))
    tmp.chmod(0o644)  # solo huellas: la leen los dos servicios
    os.replace(tmp, path)


def leer(f):
    """Un archivo de los servicios, leído como root: ni enlaces ni tamaños raros, y solo texto que no mande en la terminal."""
    try:
        fd = os.open(f, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with open(fd, "rb") as h:
            data = json.loads(h.read(1 << 20))
    except (OSError, ValueError, RecursionError):
        return {}
    return data if isinstance(data, dict) else {}


def visible(s):
    return "".join(c if c == "\n" or c.isprintable() else "?" for c in s) if isinstance(s, str) else ""


def telefonos(root):
    """{huella: (modelo, último registro)} de los que aceptaron enviar registros."""
    out = {}
    for d in sorted(root.glob("*")):
        files = sorted(d.glob("[0-9a-f]*.json"), key=lambda f: f.lstat().st_mtime)
        if files:
            r = leer(files[-1])
            out[d.name] = (visible("%s %s" % (r.get("marca", ""), r.get("modelo", ""))).replace("\n", "?"), files[-1].lstat().st_mtime)
    return out


def main(args, path=ARCHIVO, root=REGISTROS):
    data = cargar(path) if path.exists() else {}
    by_name = {k["nombre"]: k for k in data.values()}
    if args == ["ver"]:
        if path.with_name(VERSION).exists():
            v = json.loads(path.with_name(VERSION).read_text())
            print("más nueva: %s (%d) %s" % (v["nombre"], v["numero"], v["enlace"]))
        for n, k in by_name.items():
            print("%s: %s" % (n, k["estado"]))
            for t, e in k["telefonos"].items():
                print("  %s: %s" % (t, e))
        for t, (model, at) in telefonos(root).items():
            print("%s  %s  último registro %s" % (t, model, time.strftime("%d-%m %H:%M", time.localtime(at))))
    elif len(args) == 6 and args[0] == "version" and re.fullmatch("[1-9][0-9]{0,5}", args[1]) and re.fullmatch("[0-9A-Za-z. -]{1,20}", args[2]) and \
            re.fullmatch(r"-|https://[0-9A-Za-z.-]{1,100}/[0-9A-Za-z._~/?=&%+-]{0,200}", args[3]) and all(0 < len(t) <= 400 and t.isprintable() for t in args[4:]):
        guardar(path.with_name(VERSION), dict(zip(("numero", "nombre", "enlace", "es", "en"), [int(args[1])] + args[2:])))
        print("más nueva: %s (%s)" % (args[2], args[1]))
    elif len(args) == 2 and args[0] == "nueva" and re.fullmatch(r"[\w-]{1,30}", args[1]) and args[1] not in by_name:
        clave = secrets.token_hex(16)
        data[huella(clave)] = {"nombre": args[1], "estado": "activa", "telefonos": {}}
        guardar(path, data)
        print(clave)
    elif len(args) in (3, 4) and args[0] == "poner" and args[1] in by_name and args[2] in ESTADOS and \
            (len(args) == 3 or re.fullmatch("[0-9a-f]{16}", args[3])):
        k = by_name[args[1]]
        if len(args) == 3:
            k["estado"] = args[2]
        elif args[2] == "activa":
            k["telefonos"].pop(args[3], None)
        else:
            k["telefonos"][args[3]] = args[2]
        guardar(path, data)
        print("%s: %s" % (" ".join([args[1]] + args[3:]), args[2]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
