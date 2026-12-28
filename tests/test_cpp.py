"""Compila y ejecuta los tests C++ (sin el runtime de PS2Recomp)."""
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CXX = shutil.which("clang++") or shutil.which("g++")


@unittest.skipIf(CXX is None, "sin compilador C++")
class CppTest(unittest.TestCase):
    def _run(self, test_src, *srcs, std="c++17", args=(), libs=()):
        with tempfile.TemporaryDirectory() as d:
            exe = os.path.join(d, "t")
            cmd = [CXX, "-std=" + std, "-Wall", "-Wextra", "-Werror", "-I", os.path.join(ROOT, "recomp", "overrides"),
                   "-I", os.path.join(ROOT, "third_party", "PS2Recomp", "ps2xRuntime", "include"),
                   os.path.join(ROOT, "tests", "cpp", test_src), *[os.path.join(ROOT, s) for s in srcs], "-o", exe, *libs]
            c = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, "compilación falló:\n" + c.stderr[-3000:])
            r = subprocess.run([exe, *args], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_read_overlay_header(self):
        self._run("test_header.cpp", "recomp/overrides/pes6_overlays.cpp")

    def test_overlay_manager(self):
        self._run("test_overlay_manager.cpp", "recomp/overrides/pes6_overlays.cpp")

    def test_online_pause(self):
        self._run("test_online_pause.cpp")

    def test_hdtext(self):
        self._run("test_hdtext.cpp", "recomp/overrides/pes6_hdtext.cpp", libs=("-lz",),
                  args=(os.path.join(ROOT, "recomp", "fonts", "HD_original_font.bin"),))

    def test_controls(self):
        self._run("test_controls.cpp")

    def _run_gen(self, name, functions, edit=lambda t: t):  # contra funciones del juego recompiladas, que solo están en este Mac
        out = os.path.join(ROOT, "build", "recomp", "output")
        gens = [os.path.join(out, f"fn_{a:08X}_0x{a:x}.cpp") for a in functions]
        sse = os.path.join(ROOT, "build", "tools", "_deps", "sse2neon-src")
        if not all(map(os.path.exists, [*gens, sse])):
            self.skipTest("sin código generado")
        lib = os.path.join(ROOT, "third_party", "PS2Recomp")
        inc = [sse, out, os.path.join(lib, "ps2xIOP", "include"), os.path.join(lib, "ps2xRuntime", "src", "lib"),
               os.path.join(lib, "ps2xRuntime", "src", "lib", "Kernel")]
        with tempfile.TemporaryDirectory() as tmp:
            gen = os.path.join(tmp, "gen.cpp")
            with open(gen, "w") as f:
                for g in gens:
                    with open(g) as src:
                        f.write(edit(src.read()))
            self._run(name, std="gnu++20", libs=("-O2", "-w", "-DUSE_SSE2NEON", f'-DGEN="{gen}"', *("-I" + i for i in inc), "-Wl,-undefined,dynamic_lookup"))

    def test_box(self):
        self._run_gen("test_box.cpp", [0x134120])

    def test_double(self):
        def alone(text):  # sin el motor: las llamadas van directo a la función
            text = re.sub(r"runtime->dispatchGuestBranch\(rdram, ctx, (\w+),[^;{]*?\"\)", r"call(rdram, ctx, \1)", text)
            return text.replace("runtime->eeCheckpointDue()", "false")
        self._run_gen("test_double.cpp", [0x11F538, 0x11F610, 0x11F6D0, 0x11D6A0, 0x11F930, 0x11F988, 0x11F9F0, 0x11FC78], alone)

    def test_situation(self):
        self._run("test_situation.cpp")

    def test_libm(self):
        self._run("test_libm.cpp", std="c++20")

    def test_cadence(self):
        self._run("test_cadence.cpp")

    def test_lockstep(self):
        self._run("test_lockstep.cpp")

    def test_online_ui(self):
        self._run("test_online_ui.cpp", std="c++20")

    def test_pad_card(self):
        self._run("test_pad_card.cpp")

    def test_touch_pad(self):
        sdl = "/opt/homebrew"
        if not os.path.exists(sdl + "/include/SDL3/SDL.h"):
            self.skipTest("sin SDL3")
        self._run("test_touch_pad.cpp", std="gnu++20", libs=("-DPS2X_HAS_VULKAN=1", "-Wno-error", "-I" + os.path.join(ROOT, "third_party/PS2Recomp/ps2xRuntime/src/lib"),
                  "-I" + sdl + "/include", "-L" + sdl + "/lib", "-lSDL3"))

    def test_disc_id(self):
        self._run("test_disc_id.cpp")

    def test_online_touch(self):
        self._run("test_online_touch.cpp", std="c++20")

    def test_chat(self):
        self._run("test_chat.cpp")

    def test_online_final(self):
        self._run("test_online_final.cpp", std="c++20")

    def test_online_end(self):
        self._run("test_online_end.cpp")

    def test_replay_limit(self):
        self._run("test_replay_limit.cpp")

    def test_lobby(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.bind(("127.0.0.1", 0))
            port = str(s.getsockname()[1])
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        now, later = os.path.join(d.name, "acceso.json"), os.path.join(d.name, "despues.json")
        for path, estado in ((now, "sin-online"), (later, "activa")):
            with open(path, "w") as f:
                json.dump({hashlib.sha256(b"clave").hexdigest()[:16]: {"nombre": "x", "estado": estado, "telefonos": {}}}, f)
        server = subprocess.Popen([sys.executable, os.path.join(ROOT, "server", "salas.py"), "--host", "127.0.0.1", "--port", port,
                                   "--room", "Uno", "--room", "Dos", "--acceso", now], stderr=subprocess.DEVNULL)
        try:
            self._run("test_lobby.cpp", "recomp/overrides/pes6_lobby.cpp", args=(port, now, later))
        finally:
            server.terminate()
            server.wait()


if __name__ == "__main__":
    unittest.main()
