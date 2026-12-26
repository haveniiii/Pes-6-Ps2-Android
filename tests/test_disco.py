"""El primer inicio reconoce el disco exacto antes de copiarlo. Compila Disco.java con el JDK."""
import hashlib
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import extract_disc  # noqa: E402

JAVA = ROOT / "recomp/android/java/org/ps2recomp/pes6/Disco.java"
MAIN = """package org.ps2recomp.pes6;
public class Main { public static void main(String[] a) throws Exception {
    String[][] sums = {{"SLES_542.03", a[0]}, {"OVER.AFS", a[1]}};
    for (int i = 2; i < a.length; i++) { byte[] f = java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(a[i]));
        Disco d = Disco.revisar((at, b, n) -> { int k = (int) Math.max(0, Math.min(n, f.length - at)); if (k > 0) System.arraycopy(f, (int) at, b, 0, k); return k; }, sums);
        System.out.println(d.tipo + ":" + d.codigo); } } }"""
ELF, OVER = b"elf" * 1000, b"over" * 700000  # OVER pasa de un bloque de lectura


def iso(files, lba=20, size=2048):
    """Un ISO mínimo: índice en el sector 16, carpeta principal en el 20 y los archivos detrás."""
    root, data = b"", b""
    for name, body in files:
        rec = bytearray(33 + len(name) + (len(name) + 1) % 2)
        rec[0], rec[32] = len(rec), len(name)
        struct.pack_into("<I", rec, 2, 21 + len(data) // 2048)
        struct.pack_into("<I", rec, 10, len(body))
        rec[33:33 + len(name)] = name
        root += rec
        data += body + bytes(-len(body) % 2048)
    pvd = bytearray(2048)
    pvd[:6] = b"\x01CD001"
    struct.pack_into("<I", pvd, 158, lba)
    struct.pack_into("<I", pvd, 166, size)
    return bytes(16 * 2048) + pvd + bytes(3 * 2048) + root.ljust(2048, b"\0") + data


def test_las_sumas_son_las_de_la_compilacion():
    text = JAVA.read_text()
    assert extract_disc.ELF_NAME in text and extract_disc.ELF_SHA1 in text and extract_disc.OVER_SHA1 in text


@pytest.mark.skipif(shutil.which("javac") is None, reason="sin JDK")
def test_disco(tmp_path):
    elf, over = (b"SLES_542.03;1", ELF), (b"OVER.AFS;1", OVER)
    good = iso([(b"\0", b""), (b"\1", b""), elf, over])
    cases = {"CORRECTO:SLES-54203": [good, iso([over, elf, (b"0_TEXT.AFS;1", b"otros datos")])],
             "COMPRIMIDO:": [b"PK\x03\x04" + good, b"7z\xbc\xaf'\x1c", b"Rar!\x1a\x07", b"MComprHD", b"CISO" + good],
             "OTRO_CODIGO:SLES-78920": [iso([(b"SLES_789.20;1", ELF), over])],
             "MODIFICADO:SLES-54203": [iso([(elf[0], ELF[:-1] + b"X"), over]), iso([elf, (over[0], OVER[:-1] + b"X")]), iso([elf]), good[:-4096]],
             "OTRO_DISCO:": [iso([(b"README.TXT;1", b"")]), iso([elf], lba=0xFFFFFFFF), iso([elf], size=0xFFFFFFFF), good[:20 * 2048]],
             "NO_ES_DISCO:": [b"", b"hola", bytes(50000), good[:16 * 2048 + 10]]}
    files, want = [], []
    for kind, datas in cases.items():
        for d in datas:
            files.append(tmp_path / ("f%d" % len(files)))
            files[-1].write_bytes(d)
            want.append(kind)
    (tmp_path / "Main.java").write_text(MAIN)
    subprocess.run(["javac", "-nowarn", "-d", tmp_path, tmp_path / "Main.java", JAVA], check=True, capture_output=True)
    sums = [hashlib.sha1(b).hexdigest() for b in (ELF, OVER)]
    out = subprocess.run(["java", "-cp", tmp_path, "org.ps2recomp.pes6.Main", *sums, *files], check=True, capture_output=True, text=True).stdout.split()
    assert out == want
