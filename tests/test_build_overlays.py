import os
import struct
import sys
import unittest

import tests.helpers  # noqa: F401  (añade tools/ al path)

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "recomp"))
import build_overlays as bo  # noqa: E402

NOP, JR_RA = 0x00000000, 0x03E00008
PRO = 0x27BDFFF0                # addiu $sp,$sp,-0x10
BEQ_FWD = 0x10000003            # beq $zero,$zero,+3 (salto adelante dentro de la función)
ORI = 0x34420001                # ori $v0,$v0,1 (cuerpo cualquiera)


def jal(t):
    return (3 << 26) | ((t >> 2) & 0x3FFFFFF)


def words(ws):
    return b"".join(struct.pack("<I", w) for w in ws)


LO = 0x871040
# f0: prologue, jal f2, jr ra
# f1 (LO+0x18): prólogo tras jr ra+delay+nop de padding
# f2 (LO+0x24): hoja, solo alcanzada por jal
# f3 (LO+0x2C): prólogo, solo referenciada por un puntero en datos
# early (LO+0x3C..): retorno temprano seguido de código que NO es prólogo
# f4 (LO+0x50): solo por "extra" (llamada desde el ELF residente)
CODE = words([
    PRO, jal(LO + 0x24), NOP, JR_RA, NOP,       # 0x00-0x10  f0
    NOP,                                        # 0x14       padding
    PRO, JR_RA, NOP,                            # 0x18-0x20  f1
    JR_RA, NOP,                                 # 0x24-0x28  f2
    PRO, ORI, JR_RA, NOP,                       # 0x2C-0x38  f3 (+0x3C empieza "early")
    PRO, BEQ_FWD, NOP, JR_RA, NOP,              # 0x3C-0x4C  early-return...
    ORI, JR_RA, NOP,                            # 0x50-0x58  f4 (no es prólogo)
])
HI = LO + len(CODE)


class FunctionStartsTest(unittest.TestCase):
    def test_finds_each_kind_of_start(self):
        data = words([0xDEADBEEF, LO + 0x2C, LO + 0x30])  # puntero a f3 (prólogo) y a mitad de f3 (no)
        got = bo.find_function_starts(CODE, LO, data, extra={LO + 0x50, 0x105820})
        self.assertEqual(got, [LO, LO + 0x18, LO + 0x24, LO + 0x2C, LO + 0x3C, LO + 0x50])

    def test_early_return_does_not_split(self):
        got = bo.find_function_starts(CODE, LO, b"", extra=set())
        self.assertNotIn(LO + 0x50, got)  # tras el jr ra temprano viene ORI, no un prólogo

    def test_implausible_extra_ignored(self):
        # LO+0x30 es mitad de f3: un jal externo ahí apunta a OTRO overlay de la misma ranura
        got = bo.find_function_starts(CODE, LO, b"", extra={LO + 0x30})
        self.assertNotIn(LO + 0x30, got)

    def test_tail_call_and_pointer_leaf(self):
        lo = 0x100000
        j = lambda t: (2 << 26) | ((t >> 2) & 0x3FFFFFF)  # noqa: E731
        code = words([
            PRO, j(lo + 0x30), NOP,          # 0x00 g0: tail call
            PRO, ORI, JR_RA, NOP,            # 0x0C g1: prólogo tras 'j' + delay
            ORI, JR_RA, NOP,                 # 0x1C g2: hoja tras jr ra, puntero lui+addiu abajo
            0x3C040010, 0x2484001C,          # 0x28 lui a0,0x10; addiu a0,a0,0x1C -> 0x10001C
            ORI, JR_RA, NOP,                 # 0x30 g3: destino del tail call, sin prólogo ni tras retorno
            PRO, JR_RA, NOP,                 # 0x3C g4: solo destino de 'j' (abajo)
            j(lo + 0x3C), NOP,               # 0x48
        ])
        got = bo.find_function_starts(code, lo, b"", extra=set())
        self.assertIn(lo + 0x0C, got)
        self.assertIn(lo + 0x1C, got)
        self.assertNotIn(lo + 0x30, got)  # destino de 'j' no plausible (mitad de bloque): no se parte
        self.assertIn(lo + 0x3C, got)

    def test_jump_trampoline_after_return(self):
        # select.ovl 0x8814a4: jr ra; addiu sp; nop; j 0x88a170 (entered only through a pointer)
        lo = 0x881490
        j = lambda t: (2 << 26) | ((t >> 2) & 0x3FFFFFF)  # noqa: E731
        code = words([PRO, JR_RA, 0x27BD0010, NOP, j(0x88A170), NOP, NOP, NOP, PRO, JR_RA, NOP])
        self.assertIn(lo + 0x10, bo.find_function_starts(code, lo, b"", extra=set()))

    def test_misaligned_or_out_of_range_extra_ignored(self):
        got = bo.find_function_starts(CODE, LO, b"", extra={LO + 2, HI, LO - 4})
        self.assertEqual([a for a in got if a in (LO + 2, HI, LO - 4)], [])


class OutsideReferencesTest(unittest.TestCase):
    def test_jal_tail_call_and_code_pointer(self):
        code = words([jal(0x99D000), NOP, (2 << 26) | (0x99D3C0 >> 2), NOP,
                      0x3C02009A, 0x24428000])          # lui v0,0x9a; addiu v0,v0,-0x8000
        self.assertEqual(bo.outside_references(code, LO), {0x99D000, 0x99D3C0, 0x998000})


class CsvTest(unittest.TestCase):
    def test_rows_cover_until_next_start(self):
        csv = bo.functions_csv([LO, LO + 0x18], HI, "ovl15_")
        lines = csv.strip().splitlines()
        self.assertEqual(lines[0], "Name,Start,End,Size")
        self.assertEqual(lines[1], f"ovl15_f_{LO:06x},{LO:#x},{LO + 0x18:#x},24")
        self.assertEqual(lines[2], f"ovl15_f_{LO + 0x18:06x},{LO + 0x18:#x},{HI:#x},{HI - LO - 0x18}")

    def test_names_are_not_auto_prefixes(self):
        name = bo.functions_csv([LO], HI, "ovl15_").splitlines()[1].split(",")[0]
        for auto in ("sub_", "FUN_", "LAB_", "DAT_"):
            self.assertFalse(name.startswith(auto))


class PatchConfigTest(unittest.TestCase):
    TOML = '[general]\ninput = "a.elf"\nghidra_output = ""\noutput = "out/"\nsingle_file_output = false\n'

    def test_rewrites_paths(self):
        out = bo.patch_config(self.TOML, "/x/game.ovl.elf", "/y/ovl_15/", "/y/ovl_15.csv")
        self.assertIn('input = "/x/game.ovl.elf"', out)
        self.assertIn('output = "/y/ovl_15/"', out)
        self.assertIn('ghidra_output = "/y/ovl_15.csv"', out)
        self.assertIn("single_file_output = false", out)
        self.assertNotIn('"out/"', out)

    def test_video_stubs_dropped(self):  # libmpeg del juego sobre el IPU emulado, no el sustituto del runtime
        toml = self.TOML + 'stubs = [\n  "sceMpegInit@0x008FBAC0",\n  "_sceMpegFlush@0x008FCB88",\n  "sceCdRead@0x00123456",\n]\n'
        self.assertIn('stubs = [\n  "sceCdRead@0x00123456",\n]', bo.patch_config(toml, "/a", "/b/", "/c"))

    def test_missing_key_is_error(self):
        with self.assertRaises(ValueError):
            bo.patch_config("[general]\n", "/a", "/b", "/c")


class TableCppTest(unittest.TestCase):
    REG = ("void registerAllFunctions(PS2Runtime& runtime) {\n"
           f"    runtime.registerFunction({LO:#x}, ovl15_f_{LO:06x}_{LO:#x});\n"
           f"    runtime.registerFunction({LO + 0x18:#x}, ovl15_f_{LO + 0x18:06x}_{LO + 0x18:#x});\n}}\n")

    def test_table_lists_every_registration(self):
        cpp = bo.table_cpp(self.REG, 15, 0x871000, HI)
        self.assertIn(f"{{{LO:#x}u, ovl15_f_{LO:06x}_{LO:#x}}}", cpp)
        self.assertIn("pes6_ovl_image_15", cpp)
        self.assertIn("15u, 0x871000u", cpp)
        self.assertIn(", 2u}", cpp)
        self.assertNotIn("registerAllFunctions", cpp)

    def test_dense_table_format(self):  # PS2Recomp upstream: tabla densa con la dirección en el comentario
        reg = ("        g_ps2RecompiledFunctionTable[0] = ovl15_f_a; // 0x871000\n"
               "        g_ps2RecompiledFunctionTable[6] = ovl15_f_a; // 0x871018\n")
        cpp = bo.table_cpp(reg, 15, 0x871000, HI)
        self.assertIn("{0x871018u, ovl15_f_a}", cpp)  # punto de reanudación dentro de la función
        self.assertIn(", 2u}", cpp)

    def test_empty_is_error(self):
        with self.assertRaises(ValueError):
            bo.table_cpp("void registerAllFunctions(PS2Runtime& runtime) {}\n", 15, 0x871000, HI)

    def test_out_of_range_is_error(self):
        bad = "runtime.registerFunction(0x105820, sub_00105820_0x105820);\n"
        with self.assertRaises(ValueError):
            bo.table_cpp(bad, 15, 0x871000, HI)


class ImagesCppTest(unittest.TestCase):
    def test_lists_all_images_sorted(self):
        cpp = bo.images_cpp([15, 7])
        self.assertIn("extern const pes6::OvlImage pes6_ovl_image_15;", cpp)
        self.assertIn("extern const pes6::OvlImage pes6_ovl_image_7;", cpp)
        self.assertIn("{&pes6_ovl_image_7, &pes6_ovl_image_15}", cpp)
        self.assertIn("pes6_all_overlay_images_count = 2", cpp)

    def test_empty_is_error(self):
        with self.assertRaises(ValueError):
            bo.images_cpp([])

    def test_overlays_without_code_get_an_empty_image(self):  # ocupan RAM: tienen que desalojar a los que pisan
        cpp = bo.images_cpp([15], [(29, 0xCCE000, 0xD06600)])
        self.assertIn("extern const pes6::OvlImage pes6_ovl_image_29 = {29u, 0xcce000u, 0xd06600u, nullptr, 0u};", cpp)
        self.assertIn("{&pes6_ovl_image_15, &pes6_ovl_image_29}", cpp)
        self.assertIn("pes6_all_overlay_images_count = 2", cpp)

    def test_empty_ranges_skips_outside_ram(self):
        man = [{"id": 29, "load": 0xCCE000, "text": 0xC0, "data": 0x100, "bss": 0, "recompile": False},
               {"id": 39, "load": 0x3000000, "text": 0xC0, "data": 0, "bss": 0, "recompile": False},
               {"id": 17, "load": 0x930000, "text": 0x10, "data": 0, "bss": 0, "recompile": True}]
        self.assertEqual(bo.empty_ranges(man), [(29, 0xCCE000, 0xCCE000 + 0x40 + 0x1C0)])


class ResidentTargetsTest(unittest.TestCase):
    """Bug 003: el stub del residente 0x264B20 (`j 0xB5A6A0`) entra a media imagen del overlay 15."""

    def test_includes_j_of_stub_tables_up_to_code_end(self):
        base = 0x100000
        j = lambda t: (2 << 26) | ((t >> 2) & 0x3FFFFFF)  # noqa: E731
        img = words([
            PRO, jal(0x871100), NOP, JR_RA, NOP,          # código con un jal
            j(0xB5A6A0), NOP, NOP, NOP,                   # tabla de stubs (más allá del corte viejo)
            j(0xB5A740), NOP, NOP, NOP,
            JR_RA, NOP,                                   # último retorno: fin del código
            j(0xDEAD00),                                  # datos que parecen un j: fuera del código
        ])
        targets = bo.resident_targets(img, base)
        self.assertIn(0x871100, targets)
        self.assertIn(0xB5A6A0, targets)
        self.assertIn(0xB5A740, targets)
        self.assertNotIn(0xDEAD00, targets)


class PlanTest(unittest.TestCase):
    def test_plan_skips_non_recompilable_and_sets_ranges(self):
        manifest = [
            {"id": 15, "name": "game.ovl", "load": 0x871000, "text": 0x10, "data": 0x10, "bss": 0x20, "code_off": 0x48, "recompile": True},
            {"id": 30, "name": "filelist.ovl", "load": 0x3000000, "text": 4, "data": 0, "bss": 0, "code_off": None, "recompile": False},
        ]
        jobs = bo.plan_jobs(manifest, "/elf", "/out")
        self.assertEqual(len(jobs), 1)
        j = jobs[0]
        self.assertEqual(j["prefix"], "ovl15_")
        self.assertEqual(j["code"], (0x871048, 0x871050))        # [load+code_off, load+0x40+text)
        self.assertEqual(j["image"], (0x871000, 0x871080))       # cabecera 0x40 + text + data + bss
        self.assertEqual(j["elf"], os.path.join("/elf", "game.ovl.elf"))
        self.assertEqual(j["out"], os.path.join("/out", "ovl_15") + os.sep)


if __name__ == "__main__":
    unittest.main()
