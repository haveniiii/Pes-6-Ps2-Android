import os
import struct
import tempfile
import unittest

from tests.helpers import make_mwo3

import elfinfo
import ovl


def _boot():
    return make_mwo3(8, 0x841000, b"\0" * 0x10, b"\1" * 0x8, 0xF80, "bootset.ovl", pad=0x40)


class OvlTest(unittest.TestCase):
    def test_parse_fields(self):
        ov = ovl.parse_overlay(_boot())
        self.assertEqual(ov.id, 8)
        self.assertEqual(ov.load, 0x841000)
        self.assertEqual(ov.bss, 0xF80)
        self.assertEqual(ov.name, "bootset.ovl")
        self.assertEqual(len(ov.body), 0x18)

    def test_rejects_bad_magic(self):
        with self.assertRaises(ValueError):
            ovl.parse_overlay(b"AFS\0" + b"\0" * 0x40)

    def test_rejects_truncated(self):
        raw = make_mwo3(1, 0x62A000, b"\0" * 0x100, b"", 0, "t.ovl")[: 0x40 + 0x10]
        with self.assertRaises(ValueError):
            ovl.parse_overlay(raw)

    def test_elf_roundtrip(self):
        elf = ovl.overlay_to_elf(ovl.parse_overlay(_boot()))
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "b.elf")
            with open(p, "wb") as f:
                f.write(elf)
            e = elfinfo.parse(p)
        self.assertEqual(e["entry"], 0x841040)  # primer byte de código
        self.assertEqual(len(e["phs"]), 1)
        ph = e["phs"][0]
        # La cabecera se carga EN load y el código empieza en load+0x40 (verificado en SLES_542.03:
        # init_start = load+0x40+text+data y el BSS se limpia en hdr+0x40+text+data).
        self.assertEqual((ph[2], ph[4], ph[5]), (0x841000, 0x40 + 0x18, 0x40 + 0x18 + 0xF80))
        loaded = elf[ph[1]:ph[1] + ph[4]]
        self.assertEqual(loaded[:4], b"MWo3")
        self.assertEqual(loaded[0x40:], b"\0" * 0x10 + b"\1" * 0x8)

    def test_code_off_skips_zero_padding(self):  # PES6: ceros entre la cabecera y el código, que empieza en 0x80
        raw = make_mwo3(12, 0x8F6000, b"\0" * 0x40 + b"\x27" * 8, b"\1" * 8, 0, "bootset.ovl")
        self.assertEqual(ovl.code_off(ovl.parse_overlay(raw)), 0x80)

    def test_code_off_none_when_text_is_empty(self):  # realconditionE.ovl: solo datos
        raw = make_mwo3(29, 0xCCE000, b"\0" * 0xC0, b"\1" * 8, 0, "realconditionE.ovl")
        self.assertIsNone(ovl.code_off(ovl.parse_overlay(raw)))


if __name__ == "__main__":
    unittest.main()
