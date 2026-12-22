import struct
import unittest

from tests.helpers import make_afs, make_mwo3


class HelpersTest(unittest.TestCase):
    def test_mwo3_layout(self):
        raw = make_mwo3(8, 0x841000, b"T" * 4, b"D" * 4, 0x80, "x.ovl", pad=8)
        self.assertEqual(raw[:4], b"MWo3")
        self.assertEqual(struct.unpack_from("<I", raw, 8)[0], 0x841000)
        self.assertEqual(raw[0x40:0x48], b"TTTTDDDD")
        self.assertEqual(len(raw), 0x40 + 8 + 8)

    def test_afs_toc_points_at_payloads(self):
        raw = make_afs([b"abc", b"defg"])
        self.assertEqual(struct.unpack_from("<I", raw, 4)[0], 2)
        off, size = struct.unpack_from("<II", raw, 16)
        self.assertEqual(raw[off:off + size], b"defg")


if __name__ == "__main__":
    unittest.main()
