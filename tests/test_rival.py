"""El rival del Mac contra el servidor de salas de verdad: entra a la sala, acepta el reto y entiende el partido."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import pes6_rival as r  # noqa: E402
import salas as s  # noqa: E402


def test_accepts_a_challenge_in_the_room():
    out = []
    server = s.Server(["Uno", "Dos"], lambda: 100.0)
    server.connection_made(type("T", (), {"sendto": staticmethod(lambda d, a: out.append((a, d)))}))
    me, you = ("10.0.0.1", 1), ("10.0.0.2", 2)
    mac = r.Lobby(("127.0.0.1", 9), "MAC", "v1", "Dos")
    mac.sock.close()
    mac.sock = type("S", (), {"sendto": staticmethod(lambda d, a: server.datagram_received(d, me))})
    match = []

    def deliver():  # hasta que nadie diga nada más
        while out:
            addr, data = out.pop(0)
            if addr == me and (m := mac.take(data)):
                match.append(m)
            elif addr == you:
                said.append((data[4], s.parse(data[5:])))

    said = []
    server.datagram_received(mac.hello(), me)
    deliver()
    assert [c.room for c in server.clients.values()] == [1]
    server.datagram_received(s.MAGIC + bytes([s.HELLO]) + b"name=ANA\ngame=v1", you)
    deliver()
    token = said[-1][1]["token"]
    for kind, line in ((s.ENTER, "id=1"), (s.INVITE_Q, "player=" + server.clients[me].id)):
        server.datagram_received(s.MAGIC + bytes([kind]) + f"token={token}\n{line}".encode(), you)
        deliver()
    assert (match[0]["name"], match[0]["side"]) == ("ANA", "1")  # el que reta es el local
    server.datagram_received(mac.hello(), me)  # al volver del partido, el servidor repite el mismo
    deliver()
    assert len(match) == 1 and server.clients[me].match is None
