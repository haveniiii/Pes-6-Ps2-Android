#!/usr/bin/env python3
"""probe.py <servidor>:<puerto> : comprueba que el servidor de salas conteste y muestra sus salas."""
import socket
import sys

host, port = sys.argv[1].rsplit(":", 1)
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.settimeout(2)
s.connect((host, int(port)))


def ask(kind, want, **kv):
    for _ in range(3):  # UDP: se puede perder
        s.send(b"P2S1" + bytes([kind]) + "\n".join("%s=%s" % p for p in kv.items()).encode())
        try:
            while True:
                r = s.recv(2048)
                if r[:5] == b"P2S1" + bytes([want]):
                    return [line.split("=", 1) for line in r[5:].decode().split("\n") if "=" in line]
        except OSError:
            pass
    sys.exit("sin respuesta de %s:%s" % (host, port))


token = dict(ask(1, 2, name="prueba", game="probe"))["token"]
for _, room in ask(3, 4, token=token):
    print("sala", room)
s.send(b"P2S1" + bytes([21]) + b"token=" + token.encode())
