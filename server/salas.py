#!/usr/bin/env python3
"""Servidor online de PES6 PS2: salas públicas, partidas por código y retos. Adaptado de server/p6lobby.py del port de PSP.

El partido va de teléfono a teléfono; aquí solo se juntan y, si no logran verse directo, se reenvían sus paquetes.
Todo es UDP en un puerto, el mismo socket del partido: así la dirección que ve el servidor es la que debe usar el rival.

    "P2S1" tipo(1) y luego líneas UTF-8 "clave=valor"

  teléfono -> servidor (todo menos HELLO lleva token=)
    1 HELLO   name game [ping] [local] [token] [acceso=clave.teléfono]   cada 2 s; `game` = versión y datos: solo se ven quienes coinciden
    3 ROOMS                      -> 4 ROOMS
    5 ENTER   id                 -> 6 ROOM a todos los de la sala
    7 LEAVE                      -> 6 ROOM vacío
    9 CODE                       -> 10 CODE code=K7M4Q2
   11 USE     code               -> 12 MATCH a los dos
   13 INVITE  player             -> 14 INVITE a los dos (from, to)
   15 ANSWER  player ok=0|1      -> 12 MATCH a los dos, o 8 ERROR "declined" a quien retó
   17 CANCEL                     retira el código y los retos propios
   19 OVER                       terminó el partido: vuelve a la sala
   21 BYE
  servidor -> teléfono
    2 WELCOME token id
    8 ERROR   why = gone busy full self tries declined expired wait off (APK de prueba sin online: acceso.py)
   12 MATCH   session side peer local delay name

UDP pierde paquetes: cada HELLO se contesta con WELCOME y con todo lo vigente (sala, código, reto o partido), así que un
mensaje perdido se repone solo a los 2 s. Repetir una petición no hace daño.
Un paquete "P2L" de quien está en un partido, con su número de sesión, se reenvía al rival.
El token es al azar y va en cada petición: quien falsifica una dirección nunca lo ve.

    python3 salas.py [--port 27710] [--room "Sala 1" --room "Sala 2"]
"""
import argparse
import asyncio
import logging
import math
import secrets
import time

from acceso import ARCHIVO, Acceso

MAGIC, GAME = b"P2S1", b"P2L"
HELLO, WELCOME, ROOMS_Q, ROOMS, ENTER, ROOM, LEAVE, ERROR, CODE_Q, CODE, USE, MATCH, INVITE_Q, INVITE, ANSWER = range(1, 16)
CANCEL, OVER, BYE = 17, 19, 21

LETTERS = "23456789ABCDEFGHJKMNPQRSTUVWXYZ"  # sin 0/O ni 1/I/L
TIMEOUT, INVITE_S, CODE_S = 15.0, 30.0, 600.0
ROOM_MAX = 16
MAX_CLIENTS, MAX_PER_IP = 2000, 16
REQUESTS_PER_S, RELAY_BYTES_PER_S = 20, 80_000
DECLINES, DECLINED_S = 3, 25.0  # rechazos seguidos de la misma persona que se permiten, y la espera después
DECLINES_S = 120.0  # sin rechazos en este tiempo, la cuenta parte de cero
TRIES, TRIES_S = 10, 60.0  # códigos errados por IP

log = logging.getLogger("salas")


def parse(body):
    pairs = (line.partition("=") for line in body.decode("utf-8", "replace").split("\n"))
    return {k.strip(): v.strip() for k, sep, v in pairs if sep}


def clean(s, n):
    return "".join(c for c in s if c.isprintable() and c not in "|=").strip()[:n]


def delay_for(ping):
    """Cuadros de retardo con que parte el partido, pasando por aquí; al verse directo cada teléfono lo ajusta solo (ps2_netplay.cpp)."""
    return max(5, min(12, math.ceil(ping / 2 / 16.7) + 2))


class Bucket:
    def __init__(self, rate, now):
        self.rate, self.left, self.at = rate, rate, now

    def take(self, n, now):
        self.left = min(self.rate, self.left + (now - self.at) * self.rate)
        self.at = now
        if self.left < n:
            return False
        self.left -= n
        return True


class Client:
    def __init__(self, addr, now):
        self.addr, self.seen = addr, now
        self.id, self.token = secrets.token_hex(4), secrets.token_hex(8)
        self.name, self.game, self.local, self.ping = "", "", "", 0
        self.room = self.code = self.match = None
        self.requests, self.relay = Bucket(REQUESTS_PER_S, now), Bucket(RELAY_BYTES_PER_S, now)


class Match:
    def __init__(self, host, guest):
        self.players, self.session = [host, guest], secrets.randbelow(2**32 - 1) + 1
        self.delay = delay_for(host.ping + guest.ping)


class Server(asyncio.DatagramProtocol):
    def __init__(self, rooms, clock=time.monotonic, acceso=None):
        self.rooms, self.clock = rooms, clock
        self.acceso = acceso or Acceso(clock=clock)
        self.clients = {}  # dirección -> Client
        self.codes = {}    # código -> (Client, vence)
        self.invites = {}  # (quien reta, retado) -> vence
        self.declined = {}  # (ip de quien retó, id de quien rechazó) -> (cuántos seguidos, hasta cuándo valen)
        self.tries = {}    # ip -> [errores, desde]
        self.transport = None

    def connection_made(self, transport):
        self.transport = transport

    def send(self, c, kind, **kv):
        self.lines(c, kind, ["%s=%s" % i for i in kv.items()])

    def lines(self, c, kind, lines):
        self.transport.sendto(MAGIC + bytes([kind]) + "\n".join(lines).encode()[:1400], c.addr)

    def datagram_received(self, data, addr):
        try:
            if data[:3] == GAME:
                self.forward(data, addr)
            elif data[:4] == MAGIC and len(data) >= 5:
                self.request(data[4], parse(data[5:]), addr)
        except Exception:  # un paquete malo nunca detiene el servidor
            log.exception("paquete con error")

    def request(self, kind, kv, addr):
        now, c = self.clock(), self.clients.get(addr)
        if kind == HELLO:
            return self.hello(c, kv, addr, now)
        if c is None or kv.get("token") != c.token or not c.requests.take(1, now):
            return
        c.seen = now
        if kind == ROOMS_Q:
            self.lines(c, ROOMS, ["room=%d|%s|%d|%d" % (i, n, len(self.members(i, c.game)), ROOM_MAX) for i, n in enumerate(self.rooms)])
        elif kind == ENTER:
            self.enter(c, kv.get("id", ""))
        elif kind == LEAVE:
            self.leave(c)
            self.show_room(c)
        elif kind == CODE_Q and not c.match:
            if c.code is None:
                self.drop_invites(c)
                c.code = next(k for k in iter(lambda: "".join(secrets.choice(LETTERS) for _ in range(6)), None) if k not in self.codes)
                self.codes[c.code] = (c, now + CODE_S)
            self.send(c, CODE, code=c.code)
        elif kind == USE:
            self.use(c, kv.get("code", "").upper(), now)
        elif kind == INVITE_Q:
            self.invite(c, kv.get("player"), now)
        elif kind == ANSWER:
            self.answer(c, kv.get("player"), kv.get("ok") == "1")
        elif kind == CANCEL:
            self.drop_code(c)
            self.drop_invites(c, only_mine=True)
        elif kind == OVER:
            self.end(c)
        elif kind == BYE:
            self.drop(c)

    def off(self, kv):
        clave, dot, phone = kv.get("acceso", "").partition(".")
        return bool(dot) and self.acceso.estado(clave, phone) not in (None, "activa")

    def hello(self, c, kv, addr, now):
        token = kv.get("token")
        if c is None and token:  # el mismo teléfono desde otra dirección (cambió de WiFi a 4G)
            c = next((o for o in self.clients.values() if o.token == token), None)
            if c:
                del self.clients[c.addr]
                c.addr = addr
                self.clients[addr] = c
        if not (c and c.match) and self.off(kv):  # un partido en curso se termina
            if c and token == c.token:
                self.drop(c)
            return self.transport.sendto(MAGIC + bytes([ERROR]) + b"why=off", addr)
        if c is None:
            if len(self.clients) >= MAX_CLIENTS or sum(a[0] == addr[0] for a in self.clients) >= MAX_PER_IP:
                return
            c = self.clients[addr] = Client(addr, now)
        elif token and token != c.token:
            return
        if not c.requests.take(1, now):
            return
        before = (c.name, c.game, c.ping)
        c.seen, c.name = now, clean(kv.get("name", ""), 16) or "Jugador"
        c.local, ping = clean(kv.get("local", ""), 21), kv.get("ping", "")
        c.ping = min(int(ping), 999) if ping.isdecimal() and len(ping) < 6 else 0
        if not c.game:  # fijo mientras dure la conexión: los de una sala siempre pueden enfrentarse
            c.game = clean(kv.get("game", ""), 64)
        # Solo quien ya mostró el token recibe más que el saludo: una dirección falsa no recibe más de lo que manda.
        self.send(c, WELCOME, token=c.token, id=c.id)
        if token:
            self.show(c)
        if c.room is not None and before != (c.name, c.game, c.ping):
            self.tell_room(c.room, c.game, but=c)

    def show(self, c):
        if c.match:
            return self.show_match(c)
        if c.room is not None:
            self.show_room(c)
        if c.code:
            self.send(c, CODE, code=c.code)
        for a, b in self.invites:
            if c in (a, b):
                self.show_invite(c, a, b)

    # ---- salas

    def members(self, room, game):
        return [c for c in self.clients.values() if c.room == room and c.game == game]

    def show_room(self, c):
        if c.room is None:
            return self.send(c, ROOM, id="")
        self.lines(c, ROOM, ["id=%d" % c.room, "name=" + self.rooms[c.room]] +
                   ["player=%s|%s|%d|%d" % (o.id, o.name, 1 if o.match else 0, o.ping) for o in self.members(c.room, c.game)])

    def tell_room(self, room, game, but=None):
        for c in self.members(room, game) if room is not None else ():
            if c is not but and not c.match:
                self.show_room(c)

    def enter(self, c, rid):
        if not rid.isdecimal() or len(rid) > 4 or int(rid) >= len(self.rooms):
            return self.send(c, ERROR, why="gone")
        room = int(rid)
        if c.room != room:
            if len(self.members(room, c.game)) >= ROOM_MAX:
                return self.send(c, ERROR, why="full")
            self.leave(c)
            c.room = room
        self.tell_room(room, c.game)

    def leave(self, c):
        room, c.room = c.room, None
        self.drop_invites(c)
        self.tell_room(room, c.game)

    # ---- código y retos

    def use(self, c, code, now):
        if c.match:
            return self.show_match(c)
        ip, t = c.addr[0], self.tries.get(c.addr[0])
        if t and now - t[1] < TRIES_S and t[0] >= TRIES:
            return self.send(c, ERROR, why="tries")
        host = self.codes.get(code, (None,))[0]
        if host is None or host.game != c.game:
            if not t or now - t[1] >= TRIES_S:
                t = self.tries[ip] = [0, now]
            t[0] += 1
            return self.send(c, ERROR, why="gone")
        if host is c:
            return self.send(c, ERROR, why="self")
        self.start(host, c)

    def invite(self, c, pid, now):
        o = next((o for o in self.clients.values() if o.id == pid), None)
        if o is None or c.room is None or o.room != c.room or o.game != c.game:
            return self.send(c, ERROR, why="gone")
        if o is c:
            return self.send(c, ERROR, why="self")
        if (o, c) in self.invites:  # se retaron a la vez
            return self.start(o, c)
        busy = c.match or o.match or any(k != (c, o) and (c is k[0] or o in k) for k in self.invites)
        if busy:
            return self.send(c, ERROR, why="busy")
        count, end = self.declined.get((c.addr[0], o.id), (0, 0))
        if (c, o) not in self.invites and count >= DECLINES and end > now:
            return self.send(c, ERROR, why="wait")
        self.invites.setdefault((c, o), now + INVITE_S)
        self.show_invite(c, c, o)
        self.show_invite(o, c, o)

    def show_invite(self, to, a, b):
        self.lines(to, INVITE, ["from=%s|%s" % (a.id, a.name), "to=%s|%s" % (b.id, b.name), "ping=%d" % (a.ping + b.ping)])

    def answer(self, c, pid, ok):
        a = next((a for a, b in self.invites if b is c and a.id == pid), None)
        if a is None:
            return None if c.match else self.send(c, ERROR, why="gone")
        key, now = (a.addr[0], c.id), self.clock()
        count, end = self.declined.pop(key, (0, 0))
        if ok:
            return self.start(a, c)
        del self.invites[a, c]
        count = count + 1 if end > now else 1
        self.declined[key] = count, now + (DECLINED_S if count >= DECLINES else DECLINES_S)
        self.send(a, ERROR, why="declined")

    def drop_code(self, c):
        self.codes.pop(c.code, None)
        c.code = None

    def drop_invites(self, c, only_mine=False):
        for a, b in [k for k in self.invites if c is k[0] or (c is k[1] and not only_mine)]:
            del self.invites[a, b]
            self.send(b if c is a else a, ERROR, why="gone")

    # ---- partido

    def start(self, host, guest):
        self.invites.pop((host, guest), None)
        for c in (host, guest):
            self.drop_code(c)
            self.drop_invites(c)
        m = host.match = guest.match = Match(host, guest)
        log.info("partido %08x, retardo %d", m.session, m.delay)  # sin nombres ni IP: docs/registros.md
        for c in m.players:
            self.show_match(c)
        for room in {host.room, guest.room}:
            self.tell_room(room, host.game)

    def show_match(self, c):
        m = c.match
        side = m.players.index(c)
        o = m.players[1 - side]
        self.send(c, MATCH, session=m.session, side=side, peer="%s:%d" % o.addr, local=o.local, delay=m.delay, name=o.name)

    def end(self, c):
        m = c.match
        if m is None:
            return self.show(c)
        for p in m.players:
            p.match = None
        for room in {p.room for p in m.players}:
            self.tell_room(room, c.game)

    def forward(self, data, addr):
        c = self.clients.get(addr)
        if c is None or c.match is None or len(data) < 8 or int.from_bytes(data[4:8], "little") != c.match.session:
            return
        if c.relay.take(len(data) + 28, self.clock()):
            c.seen = self.clock()
            self.transport.sendto(data, next(p for p in c.match.players if p is not c).addr)

    # ---- limpieza

    def drop(self, c):
        self.end(c) if c.match else None
        self.drop_code(c)
        self.leave(c)
        self.clients.pop(c.addr, None)

    def sweep(self):
        now = self.clock()
        for c in [c for c in self.clients.values() if now - c.seen > TIMEOUT]:
            self.drop(c)
        for c in [c for c, end in self.codes.values() if now > end]:
            self.drop_code(c)
            self.send(c, ERROR, why="expired")
        for a, b in [k for k, end in self.invites.items() if now > end]:
            del self.invites[a, b]
            self.send(a, ERROR, why="expired")
            self.send(b, ERROR, why="expired")
        self.declined = {k: d for k, d in self.declined.items() if d[1] > now}
        self.tries = {ip: t for ip, t in self.tries.items() if now - t[1] < TRIES_S}


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=27710)
    ap.add_argument("--room", action="append")
    ap.add_argument("--acceso", default=ARCHIVO)
    a = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s")
    server = Server([clean(r, 24) for r in a.room or ("Sala 1", "Sala 2", "Sala 3")], acceso=Acceso(a.acceso))
    await asyncio.get_running_loop().create_datagram_endpoint(lambda: server, local_addr=(a.host, a.port))
    log.info("escucho en %s:%d", a.host, a.port)
    while True:
        await asyncio.sleep(1)
        server.sweep()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
