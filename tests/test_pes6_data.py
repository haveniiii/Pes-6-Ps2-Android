import struct
import unittest
import zlib

from tests import helpers  # noqa: F401  (pone tools/ en el path)

import pes6_data as pd


def wrap(data, seed=(0, 0, 0, 0)):
    packed = zlib.compress(data)
    return struct.pack("<4B7I", 0, 6, 1, 0, len(packed), len(data), 0, *seed) + packed


class Pes6DataTest(unittest.TestCase):
    def test_unpack_and_items(self):
        a, b = wrap(b"uno" * 50), wrap(b"dos" * 50)
        box = struct.pack("<4I", 2, 8, 16, 16 + len(a)) + a + b
        self.assertEqual([pd.unpack(x) for x in pd.items(box)], [b"uno" * 50, b"dos" * 50])

    def test_kit_mask(self):
        plain, seed = bytes(range(256)) * 4, (0x2CB7E2C9, 0x49E75DB7, 0xDCF6379D, 0x44D058DB)
        raw = wrap(plain, seed)
        w = list(struct.unpack_from("<6I", raw, 32))
        # el enmascarado es un XOR: aplicarlo dos veces devuelve el original
        a, b, c, d = seed
        w[0] ^= (c + d) & 0x2DD795AC
        w[1] ^= (d - b) & 0x5D54FC78
        w[3] ^= ((b & 0xF7B5B641) + a) & 0xFFFFFFFF
        w[5] ^= (a - (c & 0x78D50165)) & 0xFFFFFFFF
        self.assertEqual(pd.unpack_kit(raw[:32] + struct.pack("<6I", *w) + raw[56:]), plain)

    def test_save_roundtrip_and_checksum(self):
        key = bytes(i % 100 for i in range(pd.KEY_LEN))
        raw = bytearray(pd.SAVE_SIZE)
        for start, size in pd.BLOCKS:
            words = [((7 * i) ^ pd.MAGIC) + key[i % pd.KEY_LEN] & 0xFFFFFFFF for i in range(size // 4)]
            struct.pack_into(f"<{len(words)}I", raw, start, *words)
            struct.pack_into("<I", raw, start - 8, sum(words) & 0xFFFFFFFF)
        self.assertEqual(struct.unpack_from("<3I", pd.decode_save(bytes(raw), key), 37116), (0, 7, 14))
        raw[37116] ^= 1
        with self.assertRaises(ValueError):
            pd.decode_save(bytes(raw), key)

    def test_player_and_squad(self):
        r = bytearray(pd.PLAYER * 2)
        r[124:134] = "Peñaí".encode("utf-16le")
        r[156:161] = b"PENAI"
        struct.pack_into("<H", r, 124 + 47 + 65, (26 - 15) << 9 | 45)
        struct.pack_into("<H", r, 124 + 47 + 41, 80 << 8 | 181 - 148)
        p = pd.player(bytes(r), 1)
        self.assertEqual((p["name"], p["shirt"], p["age"], p["height"], p["weight"], p["nation"]),
                         ("Peñaí", "PENAI", 26, 181, 80, 45))
        tables = [b"", bytes(3358), struct.pack("<32H", 9, *[0] * 31), bytes(1472), bytes([98]) + b"\xff" * 31]
        self.assertEqual(pd.squad(tables, 64), [(9, 99)])


if __name__ == "__main__":
    unittest.main()
