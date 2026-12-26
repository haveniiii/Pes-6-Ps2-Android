"""El primer inicio reconoce el disco por el principio del archivo. Compila Disco.java con el JDK."""
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
pytestmark = pytest.mark.skipif(shutil.which("javac") is None, reason="sin JDK")
MAIN = """package org.ps2recomp.pes6;
public class Main { public static void main(String[] a) throws Exception {
    for (String f : a) { byte[] b = java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(f)); System.out.println(Disco.revisar(b, b.length)); } } }"""


def iso(name, lba=20, size=2048):
    b = bytearray(2048 * 22)
    b[16 * 2048:16 * 2048 + 6] = b"\x01CD001"
    struct.pack_into("<I", b, 16 * 2048 + 158, lba)
    struct.pack_into("<I", b, 16 * 2048 + 166, size)
    b[20 * 2048 + 33:20 * 2048 + 33 + len(name)] = name
    return bytes(b)


def test_disco(tmp_path):
    good = iso(b"SLES_542.03;1")
    cases = {"CORRECTO": [good], "COMPRIMIDO": [b"PK\x03\x04" + good, b"7z\xbc\xaf'\x1c", b"Rar!\x1a\x07", b"MComprHD", b"CISO" + good],
             "OTRO_DISCO": [iso(b"SLUS_123.45;1"), iso(b"SLES_542.03;1", lba=0xFFFFFFFF), iso(b"SLES_542.03;1", size=0xFFFFFFFF), good[:20 * 2048]],
             "NO_ES_DISCO": [b"", b"hola", bytes(50000), good[:16 * 2048 + 10]]}
    files, want = [], []
    for kind, datas in cases.items():
        for d in datas:
            files.append(tmp_path / ("f%d" % len(files)))
            files[-1].write_bytes(d)
            want.append(kind)
    (tmp_path / "Main.java").write_text(MAIN)
    subprocess.run(["javac", "-nowarn", "-d", tmp_path, tmp_path / "Main.java", ROOT / "recomp/android/java/org/ps2recomp/pes6/Disco.java"], check=True, capture_output=True)
    out = subprocess.run(["java", "-cp", tmp_path, "org.ps2recomp.pes6.Main", *files], check=True, capture_output=True, text=True).stdout.split()
    assert out == want
