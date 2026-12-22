import os
import struct
import tempfile
import unittest

from tests.helpers import make_afs, make_mwo3

import extract_disc


def _afs(d, entries, name="OVER.AFS"):
    p = os.path.join(d, name)
    with open(p, "wb") as f:
        f.write(make_afs(entries))
    return p


A = make_mwo3(15, 0x871000, b"\x11" * 8, b"", 0x10, "game.ovl")
B = make_mwo3(18, 0x871000, b"\x22" * 8, b"", 0, "select.ovl")


class ExtractTest(unittest.TestCase):
    def test_extracts_all(self):
        with tempfile.TemporaryDirectory() as d:
            m = extract_disc.extract_overlays(_afs(d, [A, B]), os.path.join(d, "out"))
            self.assertEqual([e["name"] for e in m], ["game.ovl", "select.ovl"])
            self.assertEqual(m[0]["index"], 0)
            self.assertEqual(m[0]["load"], 0x871000)
            self.assertTrue(m[0]["recompile"])
            self.assertEqual(len(m[0]["sha256"]), 64)
            for e in m:
                self.assertTrue(os.path.isfile(os.path.join(d, "out", e["name"] + ".elf")))

    def test_spaces_in_path(self):
        with tempfile.TemporaryDirectory() as d:
            sub = os.path.join(d, "PES6 [NTSC] x")
            os.makedirs(sub)
            m = extract_disc.extract_overlays(_afs(sub, [A]), os.path.join(sub, "out dir"))
            self.assertTrue(os.path.isfile(os.path.join(sub, "out dir", "game.ovl.elf")))
            self.assertEqual(len(m), 1)

    def test_high_load_not_recompiled(self):
        hi = make_mwo3(30, 0x03000000, b"\0" * 4, b"", 0, "filelist.ovl")
        with tempfile.TemporaryDirectory() as d:
            m = extract_disc.extract_overlays(_afs(d, [hi]), os.path.join(d, "out"))
            self.assertIs(m[0]["recompile"], False)

    def test_data_only_and_network_not_recompiled(self):
        data = make_mwo3(29, 0xCCE000, b"\0" * 0xC0, b"\1" * 8, 0, "realconditionE.ovl")
        net = make_mwo3(4, 0x802800, b"\x11" * 8, b"", 0, "netlib.ovl")
        with tempfile.TemporaryDirectory() as d:
            m = extract_disc.extract_overlays(_afs(d, [data, net, A]), os.path.join(d, "out"))
            self.assertEqual([e["recompile"] for e in m], [False, False, True])
            self.assertEqual([e["code_off"] for e in m], [None, 0x40, 0x40])

    def test_wrong_file_names_it(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "OVER.AFS")
            with open(p, "wb") as f:
                f.write(b"otra cosa")
            with self.assertRaises(SystemExit) as cm:
                extract_disc.check_sha1(p, extract_disc.OVER_SHA1)
            self.assertIn("OVER.AFS", str(cm.exception))

    def test_non_afs_clear_error(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "BOOT.AFS")
            with open(p, "wb") as f:
                f.write(b"\x00\x06\x00\x00" + b"\0" * 60)
            with self.assertRaises(ValueError) as cm:
                extract_disc.extract_overlays(p, os.path.join(d, "out"))
            self.assertIn("BOOT.AFS", str(cm.exception))


def _elf_with_load(vaddr, filesz):
    import ovl
    raw = make_mwo3(1, vaddr, b"\0" * 4, b"", 0x800, "x.ovl")
    elf = bytearray(ovl.overlay_to_elf(ovl.parse_overlay(raw)))
    struct.pack_into("<I", elf, 52 + 16, filesz)  # p_filesz del único PH
    return bytes(elf)


class RamSafeElfTest(unittest.TestCase):
    def test_empty_segment_beyond_ram_becomes_null(self):
        out = extract_disc.ram_safe_elf(_elf_with_load(0x03000000, 0))
        self.assertEqual(struct.unpack_from("<I", out, 52)[0], 0)  # PT_NULL

    def test_segment_inside_ram_untouched(self):
        elf = _elf_with_load(0x0062A000, 0)
        self.assertEqual(extract_disc.ram_safe_elf(elf), elf)

    def test_segment_with_data_beyond_ram_is_error(self):
        with self.assertRaises(ValueError):
            extract_disc.ram_safe_elf(_elf_with_load(0x03000000, 0x44))


if __name__ == "__main__":
    unittest.main()
