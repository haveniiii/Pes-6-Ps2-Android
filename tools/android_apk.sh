#!/bin/bash
# Empaqueta build-android/cmake/libmain.so en un APK sin Gradle (SDK: build-tools 35, platform 35).
#   tools/android_apk.sh [--install]
# Requiere antes: SDL3 compilado en build-android/deps/sdl-install y `cmake --build build-android/cmake --target pes6`.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK=${PES6_ANDROID_SDK:-/opt/homebrew/share/android-commandlinetools}  # ANDROID_HOME puede apuntar a otro SDK sin build-tools 35
BT=$SDK/build-tools/35.0.0
JAR=$SDK/platforms/android-35/android.jar
NDK=$SDK/ndk/27.2.12479018
DEPS=$ROOT/build-android/deps
OUT=$ROOT/build-android/apk
rm -rf "$OUT/stage" && mkdir -p "$OUT/stage/classes" "$OUT/stage/lib/arm64-v8a"

javac -nowarn -source 11 -target 11 -classpath "$JAR" -d "$OUT/stage/classes" \
    "$DEPS"/SDL3-*/android-project/app/src/main/java/org/libsdl/app/*.java \
    "$ROOT"/recomp/android/java/org/ps2recomp/pes6/*.java 2>&1 | grep -v "^warning\|^Note" || true
[ -f "$OUT/stage/classes/org/ps2recomp/pes6/Pes6Activity.class" ] || { echo "PARADA: no compilo Pes6Activity"; exit 1; }
"$BT/d8" --min-api 29 --release --lib "$JAR" --output "$OUT/stage" $(find "$OUT/stage/classes" -name '*.class')

# Registros (docs/registros.md): el certificado y las direcciones de tu servidor; la versión ubica cada fallo.
mkdir -p "$OUT/stage/assets"
if [ -f "$ROOT/recomp/android/assets/registros.crt" ]; then cp "$ROOT"/recomp/android/assets/registros.* "$OUT/stage/assets/"
else echo "AVISO: sin recomp/android/assets/registros.crt, esta APK no envía registros"; fi
echo "$(git -C "$ROOT" describe --always --dirty=-mod)_$(git -C "$ROOT/third_party/PS2Recomp" describe --always --dirty=-mod 2>/dev/null || echo x)" \
    > "$OUT/stage/assets/version.txt"

if [ -n "${PES6_CLAVE:-}" ]; then cp "$PES6_CLAVE" "$OUT/stage/assets/clave.txt"; fi  # APK de prueba con interruptor
if [ -n "${PES6_AVISO:-}" ]; then cp "$ROOT/recomp/android/aviso/github.png" "$OUT/stage/assets/"; fi  # aviso inicial y comentarios: docs/aviso.md

"$BT/aapt2" link -o "$OUT/stage/base.apk" -I "$JAR" --manifest "$ROOT/recomp/android/AndroidManifest.xml" \
    --min-sdk-version 29 --target-sdk-version 35 -A "$OUT/stage/assets"
cp "${PES6_LIBMAIN:-$ROOT/build-android/cmake/libmain.so}" "$DEPS/sdl-install/lib/libSDL3.so" \
   "$NDK/toolchains/llvm/prebuilt/darwin-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" \
   "$OUT/stage/lib/arm64-v8a/"
"$NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip" "$OUT/stage/lib/arm64-v8a/libmain.so"
(cd "$OUT/stage" && zip -q base.apk classes.dex && zip -q -r base.apk lib)
# APK con todo incluido (docs/apk-todo-en-uno.md): la ISO va sin comprimir. Solo para dispositivos propios: no se sube a ningún lado.
APK=$OUT/pes6.apk
if [ -n "${PES6_ISO:-}" ]; then
    APK=$OUT/pes6-todo-en-uno.apk
    [ "$(wc -c < "$PES6_ISO")" -lt 1900000000 ] || { echo "PARADA: la ISO pasa de 1,9 GB y la APK no sería instalable"; exit 1; }
    mkdir -p "$OUT/stage/assets" && ln -sf "$(cd "$(dirname "$PES6_ISO")" && pwd)/$(basename "$PES6_ISO")" "$OUT/stage/assets/pes6.iso"
    (cd "$OUT/stage" && zip -q -0 base.apk assets/pes6.iso)
fi

KS=$ROOT/build-android/debug.keystore  # clave de depuración local, no va a git
[ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias debug \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
"$BT/zipalign" -f -P 16 4 "$OUT/stage/base.apk" "$APK"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android "$APK"
rm "$OUT/stage/base.apk"
ls -lh "$APK"
if [ "${1:-}" = "--install" ]; then "$SDK/platform-tools/adb" install -r "$APK"; fi
