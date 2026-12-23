import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "recomp"))
import elf_config  # noqa: E402

TOML = '''[general]
input = "build/disc/SLES_542.03"
ghidra_output = ""
output = "build/recomp/output/"
stubs = [
]
skip = [
  "sub_0010F6C8",
  "sub_001002D8",
]

[mmio]
'''


class SlusConfigTest(unittest.TestCase):
    def test_paths_absolute_and_skips_dropped(self):
        out = elf_config.make_config(TOML, "/r/build/disc/SLES_542.03", "/r/build/recomp/output/")
        self.assertIn('input = "/r/build/disc/SLES_542.03"', out)
        self.assertIn('output = "/r/build/recomp/output/"', out)
        self.assertNotIn("sub_0010F6C8", out)
        self.assertIn("skip = [\n]", out)
        self.assertIn("[mmio]", out)

    def test_selfmod_patches_dropped(self):
        toml = TOML + ('[patches]\ninstructions = [\n'
                       '  { address = "0x158284", value = "0x0" },  # Potential self-modifying code\n'
                       '  { address = "0x100000", value = "0x1" },  # otro\n]\n')
        out = elf_config.make_config(toml, "/a", "/b/")
        self.assertNotIn("0x158284", out)
        self.assertIn('{ address = "0x100000", value = "0x1" },  # otro', out)

    def test_extra_stubs_written(self):
        out = elf_config.make_config(TOML, "/a", "/b/", stubs=["ret0@0x10f6c8"])
        self.assertIn('stubs = [\n  "ret0@0x10f6c8",\n]', out)

    def test_analyzer_stubs_kept(self):
        toml = TOML.replace('stubs = [\n]', 'stubs = [\n  "sceCdRead@0x00123456",\n]')
        out = elf_config.make_config(toml, "/a", "/b/", stubs=["ret0@0x10f6c8"])
        self.assertIn('stubs = [\n  "sceCdRead@0x00123456",\n  "ret0@0x10f6c8",\n]', out)

    def test_libsd_remote_stubs_dropped(self):
        toml = TOML.replace('stubs = [\n]', 'stubs = [\n  "sceSdRemote@0x00112ED8",\n  "sceCdRead@0x00123456",\n]')
        out = elf_config.make_config(toml, "/a", "/b/")
        self.assertIn('stubs = [\n  "sceCdRead@0x00123456",\n]', out)

    def test_video_stubs_dropped(self):
        toml = TOML.replace('stubs = [\n]', 'stubs = [\n  "sceIpuInit@0x00137000",\n  "sceCdRead@0x00123456",\n]')
        out = elf_config.make_config(toml, "/a", "/b/")
        self.assertIn('stubs = [\n  "sceCdRead@0x00123456",\n]', out)

    def test_packet_builder_stubs_dropped(self):
        toml = TOML.replace('stubs = [\n]', 'stubs = [\n  "sceVif1PkAddGsAD@0x00103B38",\n  "sceGifPkCloseGifTag@0x00103270",\n  "sceGsResetPath@0x00100478",\n]')
        out = elf_config.make_config(toml, "/a", "/b/")
        self.assertIn('stubs = [\n  "sceGsResetPath@0x00100478",\n]', out)

    def test_inline_empty_list(self):
        out = elf_config.make_config(TOML.replace('skip = [\n  "sub_0010F6C8",\n  "sub_001002D8",\n]', 'skip = []'), "/a", "/b/")
        self.assertIn("skip = [\n]", out)

    def test_widen_table(self):
        gen = ("extern const uint32_t g_ps2RecompiledFunctionTableBase = 0x100008u;\n"
               "extern const uint32_t g_ps2RecompiledFunctionTableEnd = 0x2b119cu;\n"
               "extern const uint32_t g_ps2RecompiledFunctionTableSlotCount = 443493u;\n"
               "PS2Runtime::RecompiledFunction g_ps2RecompiledFunctionTable[443493u] = {};\n")
        out = elf_config.widen_table(gen, 0x1000000)
        self.assertIn("TableBase = 0x100008u;", out)  # la base no cambia: los índices siguen valiendo
        self.assertIn("TableEnd = 0x1000008u;", out)
        self.assertIn("SlotCount = 3932160u;", out)
        self.assertIn("g_ps2RecompiledFunctionTable[3932160u]", out)
        with self.assertRaises(ValueError):
            elf_config.widen_table("", 0x1000000)

    def test_map_written(self):
        out = elf_config.make_config(TOML, "/a", "/b/", ghidra_map="/b/elf_functions.csv")
        self.assertIn('ghidra_output = "/b/elf_functions.csv"', out)

    def test_functions_csv(self):
        import struct
        w = lambda *xs: b"".join(struct.pack("<I", x) for x in xs)  # noqa: E731
        JR, NOP, PRO = 0x03E00008, 0, 0x27BDFFF0  # jr ra; nop; addiu sp,sp,-16
        base = 0x100000
        code = w(NOP, NOP,                    # 0x100000: cabecera; entry = 0x100008
                 PRO, JR, NOP,                # 0x100008: f0
                 PRO, JR, NOP,                # 0x100014: f1, solo por puntero (tras jr ra)
                 0x24020001, JR, NOP)         # 0x100020: f2, sin prólogo: solo la conoce el analizador
        data = w(0x100014, 0x12345678)        # puntero a f1 + basura
        csv = elf_config.functions_csv(code + data, base, 0x100008, {0x100008, 0x100020, 0x200000})
        self.assertEqual(csv.splitlines(), [
            "Name,Start,End,Size",
            "fn_00100008,0x100008,0x100014,12",
            "fn_00100014,0x100014,0x100020,12",
            "fn_00100020,0x100020,0x10002c,12",  # termina en el último jr ra + delay, no en los datos
        ])
        # f2 sin prólogo ni analizador: solo un salto desde un overlay (`extra`) la descubre; un salto
        # entre imágenes cae en una entrada real aunque sea a media función (0x100024), y fuera del código no cuenta
        csv = elf_config.functions_csv(code + data, base, 0x100008, {0x100008}, {0x100020, 0x100024, 0x100030})
        self.assertIn("fn_00100020,0x100020,0x100024,4", csv.splitlines())
        self.assertIn("fn_00100024,0x100024,0x10002c,8", csv.splitlines())
        self.assertNotIn("0x100030", csv)

    def test_missing_skip_is_error(self):
        with self.assertRaises(ValueError):
            elf_config.make_config('[general]\ninput = "x"\noutput = "y"\nstubs = [\n]\n', "/a", "/b/")


if __name__ == "__main__":
    unittest.main()
