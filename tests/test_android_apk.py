"""Empaquetado: la ISO solo entra en la APK PERSONAL. Con un SDK de mentira; no compila nada."""
import os
import shutil
import subprocess
import zipfile
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
pytestmark = pytest.mark.skipif(not (shutil.which("zip") and shutil.which("unzip")), reason="sin zip")


@pytest.fixture
def repo(tmp_path):
    r = tmp_path / "r"
    (r / "tools").mkdir(parents=True)
    shutil.copy(ROOT / "tools/android_apk.sh", r / "tools")
    shutil.copytree(ROOT / "recomp/android", r / "recomp/android")
    (r / "recomp/fonts").mkdir()
    shutil.copy(ROOT / "recomp/fonts/letra_hd.ttf", r / "recomp/fonts")
    deps, sdk = r / "build-android/deps", tmp_path / "sdk"
    ndk = sdk / "ndk/27.2.12479018/toolchains/llvm/prebuilt/darwin-x86_64"
    for f in (deps / "SDL3-x/android-project/app/src/main/java/org/libsdl/app/A.java", deps / "sdl-install/lib/libSDL3.so", deps.parent / "cmake/libmain.so",
              deps.parent / "debug.keystore", ndk / "sysroot/usr/lib/aarch64-linux-android/libc++_shared.so", r / "clave.txt"):
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("x")
    bt = sdk / "build-tools/35.0.0"
    fake = {bt / "d8": 'while [ "$1" != --output ]; do shift; done; echo x > "$2/classes.dex"',
            bt / "aapt2": '[ "$1" != compile ] || exit 0; while [ $# -gt 0 ]; do case $1 in -o) o=$2;; --manifest) m=$2;; -A) a=$2;; esac; shift; done; cp "$m" "${o%/*}/m.xml"\n'
                          'cd "$a/.." && zip -q "$o" m.xml && zip -q -r "$o" assets',
            bt / "zipalign": 'cp "$5" "$6"', bt / "apksigner": ":", ndk / "bin/llvm-strip": ":",
            tmp_path / "bin/javac": 'while [ "$1" != -d ]; do shift; done; mkdir -p "$2/org/ps2recomp/pes6"; echo x > "$2/org/ps2recomp/pes6/Pes6Activity.class"'}
    for p, body in fake.items():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("#!/bin/bash\n" + body + "\n")
        p.chmod(0o755)
    (tmp_path / "mi iso").mkdir()
    (tmp_path / "mi iso/juego.iso").write_bytes(b"disco" * 1000)

    (tmp_path / "firma").mkdir()
    (tmp_path / "firma/pes6.keystore").write_text("x")

    def run(*args, **env):
        e = {k: v for k, v in os.environ.items() if not k.startswith("PES6_")}
        p = subprocess.run(["bash", r / "tools/android_apk.sh", *args], capture_output=True, text=True,
                           env={**e, "PATH": "%s:%s" % (tmp_path / "bin", e["PATH"]), "PES6_ANDROID_SDK": str(sdk), "PES6_FIRMA": str(tmp_path / "firma"), **env})
        return p.returncode, p.stdout + p.stderr
    with zipfile.ZipFile(tmp_path / "mi iso/mod.zip", "w") as z:
        z.writestr("mod.txt", "nombre=x")
        z.writestr("partida.bin", "PES6MOD1")
    run.mod = str(tmp_path / "mi iso/mod.zip")
    run.out, run.build, run.iso = r / "build-android/apk", r / "build-android", str(tmp_path / "mi iso/juego.iso")
    return run


def names(p):
    return zipfile.ZipFile(p).namelist()


def test_grupo_sin_iso(repo):
    (repo.build / "clave.txt").write_text("a" * 32)
    code, out = repo(PES6_CLAVE=str(repo.build / "clave.txt"), PES6_AVISO="1")
    assert code == 0, out
    apk = repo.out / "pes6-grupo.apk"
    assert not any(n.endswith(".iso") for n in names(apk)) and "assets/clave.txt" in names(apk) and "assets/aviso.txt" in names(apk) and "assets/letra_hd.ttf" in names(apk)
    assert 'label="PES6"' in zipfile.ZipFile(apk).read("m.xml").decode()
    code, out = repo(PES6_CLAVE=str(repo.build / "clave.txt"), PES6_ISO=repo.iso)
    assert code != 0 and "solo va en la APK --personal" in out
    code, out = repo(PES6_CLAVE=str(repo.build / "clave.txt"), PES6_MOD=repo.mod)
    assert code != 0 and "solo va con --mod" in out


def test_sin_la_firma_no_sale_una_apk_que_se_entrega(repo, tmp_path):
    (repo.build / "clave.txt").write_text("a" * 32)
    code, out = repo(PES6_CLAVE=str(repo.build / "clave.txt"), PES6_FIRMA=str(tmp_path / "nada"))
    assert code != 0 and "falta la firma" in out


def test_con_mod_y_sin_iso(repo):
    key = repo.build / "clave.txt"
    key.write_text("a" * 32)
    env = {"PES6_CLAVE": str(key), "PES6_AVISO": "1", "PES6_MOD": repo.mod}
    assert "ISO solo va" in repo("--mod", **env, PES6_ISO=repo.iso)[1]
    assert "necesita" in repo("--mod", PES6_CLAVE=str(key))[1] and "necesita" in repo("--mod", PES6_MOD=repo.mod)[1]
    assert "no van juntas" in repo("--mod", "--personal", PES6_ISO=repo.iso)[1]
    (repo.build / "clave-personal.txt").write_text("a" * 32)
    assert "clave personal" in repo("--mod", **env)[1] and not list(repo.out.glob("*.apk"))
    (repo.build / "clave-personal.txt").write_text("b" * 32)
    code, out = repo("--mod", **env)
    assert code == 0, out
    assert [p.name for p in repo.out.glob("*.apk")] == ["pes6-2026.apk"]
    z = zipfile.ZipFile(repo.out / "pes6-2026.apk")
    assert z.read("assets/pes6-2026.zip") == Path(repo.mod).read_bytes() and z.getinfo("assets/pes6-2026.zip").compress_type == zipfile.ZIP_STORED
    assert not any(n.lower().endswith(".iso") for n in z.namelist()) and z.read("assets/clave.txt") == b"a" * 32
    assert 'label="Pes2026"' in z.read("m.xml").decode()


@pytest.mark.parametrize("colado", ["registros.ISO", "registros.zip"])
def test_disco_o_mod_colado_en_los_assets(repo, colado):
    (repo.build.parent / "recomp/android/assets").mkdir(exist_ok=True)
    (repo.build.parent / "recomp/android/assets/registros.crt").write_text("x")
    (repo.build.parent / "recomp/android/assets" / colado).write_text("x")
    code, out = repo()
    assert code != 0 and "se comparte" in out and not list(repo.out.glob("*.apk"))


def test_personal(repo):
    key = repo.build / "clave-personal.txt"
    assert "falta" in repo("--personal", PES6_ISO=repo.iso)[1]
    key.write_text("b" * 32)
    assert "PES6_ISO" in repo("--personal")[1]
    assert "PES6_CLAVE" in repo("--personal", PES6_ISO=repo.iso, PES6_CLAVE="x")[1]
    (repo.build / "clave.txt").write_text("b" * 32)
    assert "es la del grupo" in repo("--personal", PES6_ISO=repo.iso)[1]
    (repo.build / "clave.txt").write_text("a" * 32)
    assert not list(repo.out.glob("*.apk"))
    code, out = repo("--personal", PES6_ISO=repo.iso)
    assert code == 0, out
    z = zipfile.ZipFile(repo.out / "pes6-PERSONAL.apk")
    assert z.read("assets/pes6.iso") == b"disco" * 1000 and z.getinfo("assets/pes6.iso").compress_type == zipfile.ZIP_STORED
    assert z.read("assets/clave.txt") == b"b" * 32 and 'label="PES6 PERSONAL"' in z.read("m.xml").decode()
    assert [p.name for p in repo.out.glob("*.apk")] == ["pes6-PERSONAL.apk"]
    assert not any(n.endswith(".zip") for n in z.namelist()) and "no lleva el mod" in out
    assert "ruta del .zip" in repo("--personal", PES6_ISO=repo.iso, PES6_MOD=repo.iso)[1]
    code, out = repo("--personal", PES6_ISO=repo.iso, PES6_MOD=repo.mod)
    assert code == 0, out
    z = zipfile.ZipFile(repo.out / "pes6-PERSONAL.apk")
    assert z.read("assets/pes6-2026.zip") == Path(repo.mod).read_bytes() and z.read("assets/pes6.iso") == b"disco" * 1000
    assert 'label="Pes2026"' in z.read("m.xml").decode() and "PERSONAL" not in z.read("m.xml").decode()
    icon = "mipmap-xxxhdpi/icono_fondo.png"
    assert (repo.out / "stage/res" / icon).read_bytes() == (ROOT / "recomp/android/res-2026" / icon).read_bytes()
    code, out = repo()  # la siguiente APK normal no hereda la ISO
    assert code == 0 and not any(n.endswith(".iso") for n in names(repo.out / "pes6.apk"))
    assert not any(n.endswith(".zip") for n in names(repo.out / "pes6.apk"))
