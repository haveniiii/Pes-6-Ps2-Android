"""Servidor online: salas, código, retos y reenvío, sin red ni reloj de verdad."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server"))
import salas as s  # noqa: E402


class Net:
    def __init__(self):
        self.now, self.out = 100.0, []
        self.server = s.Server(["Uno", "Dos"], lambda: self.now)
        self.server.connection_made(self)

    def sendto(self, data, addr):
        self.out.append((addr, data))


class Phone:
    def __init__(self, net, n, game="v1", ip=None):
        self.net, self.addr, self.game, self.name = net, (ip or "10.0.0.%d" % n, 5000 + n), game, "J%d" % n
        self.token = None
        w = self.hello()[-1][1]
        self.token, self.id = w["token"], w["id"]

    def hello(self, **kv):
        return self.ask(s.HELLO, name=self.name, game=self.game, ping=20, **kv)

    def raw(self, data):
        self.net.server.datagram_received(data, self.addr)

    def ask(self, kind, **kv):
        self.got()
        kv = {"token": self.token, **kv} if self.token else kv
        self.net.now += 0.1
        self.raw(s.MAGIC + bytes([kind]) + "\n".join("%s=%s" % i for i in kv.items()).encode())
        return self.got()

    def got(self):
        mine = [d for a, d in self.net.out if a == self.addr]
        self.net.out = [x for x in self.net.out if x[0] != self.addr]
        return [(d[4], s.parse(d[5:]) if d[:4] == s.MAGIC else d) for d in mine]


@pytest.fixture
def net():
    return Net()


def last(got, kind):
    return [kv for k, kv in got if k == kind][-1]


def start_by_code(net):
    a, b = Phone(net, 1), Phone(net, 2)
    code = last(a.ask(s.CODE_Q), s.CODE)["code"]
    return a, b, last(b.ask(s.USE, code=code.lower()), s.MATCH), last(a.got(), s.MATCH)


def test_code_joins_two_players(net):
    a, b, mb, ma = start_by_code(net)
    assert ma["session"] == mb["session"] != "0" and (ma["side"], mb["side"]) == ("0", "1")
    assert ma["peer"] == "10.0.0.2:5002" and mb["peer"] == "10.0.0.1:5001" and ma["delay"] == mb["delay"] == "5"
    assert last(a.hello(), s.MATCH) == ma  # el aviso perdido se repone con el saludo
    assert not net.server.codes


def test_wrong_codes_are_limited_and_codes_expire(net):
    a, b = Phone(net, 1), Phone(net, 2)
    code = last(a.ask(s.CODE_Q), s.CODE)["code"]
    assert last(a.ask(s.USE, code=code), s.ERROR)["why"] == "self"
    for _ in range(s.TRIES):
        assert last(b.ask(s.USE, code="NOPE22"), s.ERROR)["why"] == "gone"
    assert last(b.ask(s.USE, code=code), s.ERROR)["why"] == "tries"
    net.now += s.TRIES_S
    for p in (a, b):
        p.hello()
    assert last(b.ask(s.USE, code="NOPE22"), s.ERROR)["why"] == "gone"
    net.server.codes[code] = (net.server.codes[code][0], net.now - 1)
    net.server.sweep()
    assert last(a.got(), s.ERROR)["why"] == "expired" and code not in net.server.codes


def test_room_invite_accept_and_return(net):
    a, b, c = (Phone(net, n) for n in (1, 2, 3))
    for p in (a, b, c):
        p.ask(s.ENTER, id="1")
    assert len(net.server.members(1, "v1")) == 3
    a.ask(s.INVITE_Q, player=b.id)
    assert last(b.got(), s.INVITE)["from"] == a.id + "|J1"
    assert last(c.ask(s.INVITE_Q, player=b.id), s.ERROR)["why"] == "busy"
    for n in range(s.DECLINES):  # tres seguidos se permiten
        if n:
            a.ask(s.INVITE_Q, player=b.id)
            assert last(b.got(), s.INVITE)["from"] == a.id + "|J1"
        b.ask(s.ANSWER, player=a.id, ok=0)
        assert last(a.got(), s.ERROR)["why"] == "declined"
    assert last(a.ask(s.INVITE_Q, player=b.id), s.ERROR)["why"] == "wait" and not b.got()  # sin insistir
    c.ask(s.INVITE_Q, player=b.id)
    assert last(b.got(), s.INVITE)["from"] == c.id + "|J3"
    b.ask(s.ANSWER, player=c.id, ok=0), c.got()  # a los demás no les afecta
    net.now += s.DECLINED_S - 1
    assert last(a.ask(s.INVITE_Q, player=b.id), s.ERROR)["why"] == "wait"
    net.now += 1
    a.ask(s.INVITE_Q, player=b.id), b.got()
    b.ask(s.ANSWER, player=a.id, ok=0), a.got()  # la cuenta partió de nuevo: con uno no hay espera
    a.ask(s.INVITE_Q, player=b.id)
    assert last(b.ask(s.ANSWER, player=a.id, ok=1), s.MATCH)["side"] == "1"
    assert last(c.ask(s.INVITE_Q, player=a.id), s.ERROR)["why"] == "busy"
    assert last(b.ask(s.OVER), s.ROOM)["id"] == "1" and last(a.got(), s.ROOM)["id"] == "1"


def test_invite_expires_and_mutual_invite_starts(net):
    a, b = Phone(net, 1), Phone(net, 2)
    for p in (a, b):
        p.ask(s.ENTER, id="0")
    a.ask(s.INVITE_Q, player=b.id)
    net.now += s.INVITE_S + 1
    a.hello(), b.hello()
    net.server.sweep()
    assert last(a.got(), s.ERROR)["why"] == "expired" and not net.server.invites
    a.ask(s.INVITE_Q, player=b.id)
    assert last(b.ask(s.INVITE_Q, player=a.id), s.MATCH)["side"] == "1"


def test_other_game_version_is_apart(net):
    a, b = Phone(net, 1), Phone(net, 2, game="v2")
    for p in (a, b):
        p.ask(s.ENTER, id="0")
    assert last(a.ask(s.INVITE_Q, player=b.id), s.ERROR)["why"] == "gone"
    code = last(a.ask(s.CODE_Q), s.CODE)["code"]
    assert last(b.ask(s.USE, code=code), s.ERROR)["why"] == "gone"


def test_relay_only_inside_a_match(net):
    a, b, m, _ = start_by_code(net)
    c = Phone(net, 3)
    good = b"P2L3" + int(m["session"]).to_bytes(4, "little") + b"hola"
    b.got(), a.raw(good)
    assert [d for x, d in net.out if x == b.addr] == [good]
    net.out.clear()
    c.raw(good), a.raw(b"P2L3" + bytes(4) + b"hola"), a.raw(b"P2L3")
    assert not net.out


def test_token_and_address_change(net):
    a, b, m, _ = start_by_code(net)
    assert not a.ask(s.OVER, token="falso") and net.server.clients[a.addr].match
    old, a.addr = a.addr, ("10.9.9.9", 1234)
    assert last(a.hello(), s.MATCH)["session"] == m["session"] and old not in net.server.clients
    assert last(b.hello(), s.MATCH)["peer"] == "10.9.9.9:1234"


def test_silent_phone_leaves_and_garbage_is_ignored(net):
    a, b, _, _ = start_by_code(net)
    net.now += s.TIMEOUT - 1
    b.hello()
    net.now += 2
    net.server.sweep()
    assert a.addr not in net.server.clients and net.server.clients[b.addr].match is None
    for junk in (b"", b"P2S1", b"P2S1\xff", b"P2S1\x05id=\xff\xfe", b"P2S1\x01ping=\xc2\xb2", b"P2L"):
        b.raw(junk)
    assert last(b.ask(s.ENTER, id="99"), s.ERROR)["why"] == "gone"


def test_one_address_cannot_fill_the_server(net):
    for n in range(s.MAX_PER_IP):
        Phone(net, n, ip="1.1.1.1")
    net.server.datagram_received(s.MAGIC + bytes([s.HELLO]) + b"name=x", ("1.1.1.1", 9999))
    assert len(net.server.clients) == s.MAX_PER_IP
