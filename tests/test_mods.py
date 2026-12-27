"""La carpeta mods con un disco y una partida inventados: no hace falta el juego."""
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import pes6_data as data  # noqa: E402
import pes6_mod as mod  # noqa: E402
import pes6_ram_map as ram_map  # noqa: E402
import pes6_rival as rival  # noqa: E402

CXX = shutil.which("clang++") or shutil.which("g++")
SAVE = Path("BESLES-54203PES6OPT/BESLES-54203PES6OPT")
KEY = bytes((i * 7 + 3) % 251 for i in range(data.KEY_LEN))


@unittest.skipIf(CXX is None, "sin compilador C++")
class ModsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bin = tempfile.TemporaryDirectory()
        cls.exe = os.path.join(cls.bin.name, "t")
        c = subprocess.run([CXX, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=undefined", "-fno-sanitize-recover=all", "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE", "-I", str(ROOT / "recomp"),
                            str(ROOT / "tests/cpp/mods_main.cpp"), "-lz", "-o", cls.exe], capture_output=True, text=True)
        assert c.returncode == 0, c.stderr[-3000:]

    @classmethod
    def tearDownClass(cls):
        cls.bin.cleanup()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.disc, self.mods = Path(self.tmp.name, "disc"), Path(self.tmp.name, "mods")
        self.disc.mkdir(), self.mods.mkdir()
        (self.disc / "OVER.AFS").write_bytes(b"AFS\0" + bytes(4 + 8 * 19) + struct.pack("<II", 4096, 0x40000) + bytes(4096 - 168 + 0x38A90) + KEY)
        plain = bytearray((i * 31) & 255 for i in range(data.SAVE_SIZE))
        for team in range(204):
            struct.pack_into("<H", plain, 677202 + 364 * team, team)
        self.normal = self.disc / "mc0" / SAVE
        self.put(self.normal, plain)
        self.old = data.decode_save(self.normal.read_bytes(), KEY)
        new = bytearray(self.old)
        new[37116 + 124 * 9:37116 + 124 * 9 + 8] = b"M\0b\0a\0p\0"
        new[751472] ^= 1
        self.new = bytes(new)

    def put(self, path, plain):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data.encode_save(plain, KEY))
        (path.parent / "icon.sys").write_bytes(b"icono")

    def zip(self, name="liga", new=None):
        mod.write(self.mods / f"{name}.zip", name, mod.changes(self.old, new or self.new))

    def run_mod(self):
        r = subprocess.run([self.exe, self.disc, self.mods], capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.extra = r.stdout.split("|")[3:]
        return r.stdout.split("|")[:3]

    def card(self, name="liga"):
        return self.disc / "mods" / name / "mc0"

    def read(self, path):
        return self.plain(data.decode_save(path.read_bytes(), KEY))

    @staticmethod
    def plain(save):  # sin las sumas: decode_save ya las comprobó
        out = bytearray(save)
        for start, _ in data.BLOCKS:
            out[start - 8:start - 4] = bytes(4)
        return bytes(out)

    def test_applies_to_a_copy_and_leaves_the_normal_card(self):
        before = self.normal.read_bytes()
        self.zip()
        self.assertEqual(self.run_mod(), [str(self.card()), "liga", ""])
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(self.new))
        self.assertEqual((self.card() / SAVE).parent.joinpath("icon.sys").read_bytes(), b"icono")
        self.assertEqual(self.normal.read_bytes(), before)
        (self.mods / "liga.zip").unlink()
        self.assertEqual(self.run_mod(), ["", "", ""])
        self.assertEqual(self.normal.read_bytes(), before)

    def test_keeps_what_the_player_saves_with_the_mod(self):
        self.zip()
        self.run_mod()
        played = bytearray(self.new)
        played[14288] ^= 0xFF
        self.put(self.card() / SAVE, played)
        self.run_mod()
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(bytes(played)))

    def test_a_new_version_is_applied_again(self):
        self.zip()
        self.run_mod()
        newer = bytearray(self.old)
        newer[37116 + 124 * 20] ^= 1
        self.zip(new=bytes(newer))
        self.run_mod()
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(bytes(newer)))

    def test_two_at_once(self):
        self.zip()
        for _ in range(5):
            shutil.rmtree(self.disc / "mods", ignore_errors=True)
            both = [subprocess.Popen([self.exe, self.disc, self.mods], stdout=subprocess.PIPE, text=True) for _ in range(4)]
            for p in both:
                out = p.communicate(timeout=30)[0].split("|")
                self.assertEqual((p.returncode, out[:3]), (0, [str(self.card()), "liga", ""]))
            self.assertTrue(self.read(self.card() / SAVE) == self.plain(self.new))

    def test_without_a_save_waits_for_the_game_to_create_it(self):
        shutil.rmtree(self.disc / "mc0")
        self.zip()
        self.assertEqual(self.run_mod(), [str(self.card()), "liga", ""])
        self.assertFalse((self.card() / SAVE).exists())
        self.put(self.card() / SAVE, self.old)
        self.run_mod()
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(self.new))

    def test_without_a_save_uses_the_blank_one_from_the_zip(self):
        blank = self.disc / "base"
        shutil.move(self.normal.parent, blank)
        (blank / "icon_view").write_bytes(b"dibujo")
        mod.write(self.mods / "liga.zip", "liga", mod.changes(self.old, self.new), blank)
        self.assertEqual(self.run_mod(), [str(self.card()), "liga", ""])
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(self.new))
        self.assertEqual((self.card() / SAVE).parent.joinpath("icon_view").read_bytes(), b"dibujo")
        self.assertFalse(self.normal.exists())
        newer = bytearray(self.old)  # la versión siguiente no arrastra cambios de la anterior
        newer[37116 + 124 * 20] ^= 1
        mod.write(self.mods / "liga.zip", "liga", mod.changes(self.old, bytes(newer)), blank)
        self.run_mod()
        self.assertTrue(self.read(self.card() / SAVE) == self.plain(bytes(newer)))
        own = bytearray(self.old)  # si después guarda sus opciones, manda la suya
        own[14288] ^= 0xFF
        self.put(self.normal, own)
        (self.card() / SAVE).unlink()
        self.run_mod()
        self.assertEqual(self.read(self.card() / SAVE)[14288], own[14288])

    def test_bad_files_do_not_stop_the_game(self):
        before = self.normal.read_bytes()
        self.zip()
        good = (self.mods / "liga.zip").read_bytes()
        cases = {"vacío": b"", "cortado": good[:len(good) // 2], "dañado": good[:120] + b"\xff\xff\xff" + good[123:]}
        for name, raw in cases.items():
            with self.subTest(name):
                (self.mods / "liga.zip").write_bytes(raw)
                card, _, error = self.run_mod()
                self.assertEqual(card, "")
                self.assertTrue(error)
        for at, size in ((0, 4), (37116 - 8, 4), (data.SAVE_SIZE - 4, 8), (0xFFFFFFF0, 32), (657956 - 4, 8)):
            with self.subTest(at):
                mod.write(self.mods / "liga.zip", "liga", [(at, bytes(size))])
                self.assertIn("fuera de los datos", self.run_mod()[2])
        with zipfile.ZipFile(self.mods / "liga.zip", "w") as z:
            z.writestr("../../mc0/x", b"hola")
        self.assertIn("le falta", self.run_mod()[2])
        self.assertEqual(self.normal.read_bytes(), before)
        self.assertFalse((self.card() / SAVE).exists())

    def test_keeps_the_changes_for_the_online_match(self):
        self.zip()
        self.run_mod()
        kept = self.disc / "mods/liga/partida.bin"
        first = kept.read_bytes()
        self.assertEqual(first, zipfile.ZipFile(self.mods / "liga.zip").read("partida.bin"))
        kept.unlink()  # aplicado por una versión que no lo guardaba: aparece sin tocar la partida del mod
        saved = (self.card() / SAVE).read_bytes()
        self.run_mod()
        self.assertEqual((kept.read_bytes(), (self.card() / SAVE).read_bytes()), (first, saved))
        self.assertRegex(rival.mod(self.mods), r"^-m[0-9]+-[0-9]+$")
        self.assertEqual(rival.mod(self.disc), "")

    def memory(self, ram, changes, *places):
        r, c = Path(self.tmp.name, "ram"), Path(self.tmp.name, "partida.bin")
        r.write_bytes(ram)
        mod.write(self.mods / "m.zip", "m", changes)
        c.write_bytes(zipfile.ZipFile(self.mods / "m.zip").read("partida.bin"))
        p = subprocess.run([self.exe, "memoria", r, c, *(str(v) for q in places for v in q)], capture_output=True, text=True, timeout=30)
        return p.returncode, p.stdout, r.read_bytes()

    def test_memory_changes_all_or_nothing(self):
        ram = bytes(range(256)) * 4
        places = (100, 50, 600), (150, 50, 200)
        code, _, out = self.memory(ram, [(110, b"ab"), (148, b"WXYZ")], *places)
        want = bytearray(ram)
        want[610:612], want[648:650], want[200:202] = b"ab", b"WX", b"YZ"
        self.assertEqual((code, out), (0, bytes(want)))
        for bad in ([(110, b"ab"), (198, b"WXYZ")], [(110, b"ab"), (90, b"c")]):
            code, said, out = self.memory(ram, bad, *places)
            self.assertEqual((code, out), (3, ram))
            self.assertIn("no tiene lugar", said)

    def test_ram_map(self):
        rng = random.Random(1)
        save = rng.randbytes(3000)
        ram = rng.randbytes(500) + save[1000:1600] + rng.randbytes(300) + save[1600:2000] + bytes(64)
        self.assertEqual(ram_map.segments(save, ram, [(1000, 1000)]), [(1000, 600, 500, 1), (1600, 400, 1400, 1)])

    @staticmethod
    def afs(files, start=None):
        pad = lambda n: -(-n // 2048) * 2048  # noqa: E731
        at = start or pad(16 + 8 * len(files))
        table, body = b"", b""
        for f in files:
            table += struct.pack("<II", at + len(body), len(f))
            body += f.ljust(pad(len(f)), b"\0")
        return (b"AFS\0" + struct.pack("<I", len(files)) + table).ljust(at, b"\0") + body

    def view(self, old, new, step=5000, pack=None):
        a, b, p, out = (Path(self.tmp.name, n) for n in ("a.afs", "b.afs", "imagenes.bin", "salida.afs"))
        a.write_bytes(old), b.write_bytes(new)
        p.write_bytes(mod.images(a, b) if pack is None else pack)
        r = subprocess.run([self.exe, "imagenes", a, p, out, str(step)], capture_output=True, text=True, timeout=30)
        return r.stdout if r.returncode else out.read_bytes()

    def test_images_read_like_a_rebuilt_afs(self):
        files = [bytes([i]) * n for i, n in enumerate((3000, 2048, 0, 1, 9000), 1)]
        longer = [files[0], b"cara" * 2000, files[2], b"x", files[4]]
        more = [*longer[:4], b"y" * 5, b"nuevo" * 900, longer[1]]
        for step in (1, 2048, 5000, 1 << 20):
            for new in (files, longer):  # misma cantidad: el primero sigue donde empezaba
                with self.subTest(step=step, n=len(new)):
                    self.assertTrue(self.view(self.afs(files, 6144), self.afs(new, 6144), step) == self.afs(new, 6144))
            self.assertTrue(self.view(self.afs(files, 6144), self.afs(more), step) == self.afs(more))

    def test_bad_images(self):
        files = [b"a" * 100, b"b" * 100]
        a = self.afs(files)
        entry = lambda *e: b"PES6IMG1" + struct.pack("<2I", *e[0]) + b"".join(struct.pack("<3I", *x) for x in e[1:]) + b"z" * 50  # noqa: E731
        for name, pack in {"vacío": b"", "corto": b"PES6IMG1", "marca": b"X" * 60, "menos archivos": entry((1, 0)), "nuevo sin contenido": entry((3, 0)),
                           "fuera": entry((2, 1), (0, 28, 51)), "enorme": entry((2, 1), (0, 0xFFFFFFFF, 0xFFFFFFFF)), "índice": entry((2, 1), (2, 28, 5)),
                           "repetido": entry((2, 2), (0, 40, 5), (0, 40, 5)), "desorden": entry((2, 2), (1, 40, 5), (0, 40, 5)), "lista cortada": entry((2, 9))}.items():
            with self.subTest(name):
                self.assertIn("imagenes.bin está dañado" if name != "lista cortada" else "dañado", self.view(a, a, pack=pack))

    def test_program_changes_all_or_nothing(self):
        ram, p = Path(self.tmp.name, "ram"), Path(self.tmp.name, "programa.bin")
        old = bytes(i * 7 & 255 for i in range(0x400000))
        new = bytearray(old)
        new[0x3A6A80:0x3A6A90] = b"lista de clubes!"
        new[0x3E6348] ^= 1
        pack = mod.program(old, bytes(new), 0)

        def run(data):
            ram.write_bytes(old), p.write_bytes(data)
            return subprocess.run([self.exe, "programa", ram, p], capture_output=True, text=True, timeout=30).stdout
        self.assertEqual(run(pack), "")
        self.assertTrue(ram.read_bytes() == new)
        last = pack[:-8] + bytes(4) + pack[-4:]  # el último registro espera otro contenido
        self.assertIn("no es el de este mod", run(last))
        self.assertTrue(ram.read_bytes() == old)
        for bad in (pack[:-1], b"PES6EXE1" + struct.pack("<3I", 0x100000, 4, 0) + bytes(4), b"PES6EXE1" + struct.pack("<3I", 0x3E9EFE, 4, 0) + bytes(4)):
            self.assertIn("dañado", run(bad))

    def test_images_follow_the_mod(self):
        records, home = mod.changes(self.old, self.new), self.disc / "mods/liga"
        mod.write(self.mods / "liga.zip", "liga", records, extra={"imagenes.bin": b"fotos", "programa.bin": b"datos"})
        self.assertEqual(self.run_mod()[2], "")
        self.assertEqual(self.extra, [str(home / "imagenes.bin"), str(home / "programa.bin")])
        self.assertEqual((home / "imagenes.bin").read_bytes(), b"fotos")
        self.run_mod()  # sin cambios en el .zip siguen puestas
        self.assertEqual(self.extra[0], str(home / "imagenes.bin"))
        self.zip()  # la versión nueva no las trae
        self.run_mod()
        self.assertEqual(self.extra, ["", ""])
        self.assertFalse((home / "imagenes.bin").exists())

    def test_images_wait_for_the_save(self):
        shutil.rmtree(self.disc / "mc0")
        mod.write(self.mods / "liga.zip", "liga", mod.changes(self.old, self.new), extra={"imagenes.bin": b"fotos"})
        self.assertEqual(self.run_mod()[2], "")
        self.assertEqual(self.extra, ["", ""])

    def test_damaged_save_or_other_disc(self):
        self.zip()
        raw = bytearray(self.normal.read_bytes())
        raw[37116] ^= 1
        self.normal.write_bytes(raw)
        self.assertIn("dañada", self.run_mod()[2])
        plain = bytearray(self.old)
        struct.pack_into("<H", plain, 677202 + 364 * 153, 7)
        self.put(self.normal, plain)
        self.assertIn("no es de este disco", self.run_mod()[2])


if __name__ == "__main__":
    unittest.main()
