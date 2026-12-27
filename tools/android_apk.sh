#!/bin/bash
# Empaqueta build-android/cmake/libmain.so en un APK sin Gradle (SDK: build-tools 35, platform 35).
#   tools/android_apk.sh [--install]              pes6.apk; con PES6_CLAVE, pes6-grupo.apk (docs/apk-de-prueba.md)
#   tools/android_apk.sh --mod [--install]        pes6-2026.apk: la del grupo (PES6_CLAVE) con el mod (PES6_MOD) dentro y sin la ISO
#   tools/android_apk.sh --personal [--install]   pes6-PERSONAL.apk con la ISO dentro, y el mod si se da PES6_MOD: no se comparte ni se sube
#                                                 (docs/apk-personal.md)
# Requiere antes: SDL3 compilado en build-android/deps/sdl-install y `cmake --build build-android/cmake --target pes6`.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK=${PES6_ANDROID_SDK:-/opt/homebrew/share/android-commandlinetools}  # ANDROID_HOME puede apuntar a otro SDK sin build-tools 35
BT=$SDK/build-tools/35.0.0
JAR=$SDK/platforms/android-35/android.jar
NDK=$SDK/ndk/27.2.12479018
DEPS=$ROOT/build-android/deps
OUT=$ROOT/build-android/apk
PERSONAL= CONMOD= INSTALL=
for a; do case $a in --personal) PERSONAL=1;; --mod) CONMOD=1;; --install) INSTALL=1;; *) echo "PARADA: opción desconocida $a"; exit 2;; esac; done
CLAVE=${PES6_CLAVE:-} APK=$OUT/pes6.apk LABEL=PES6 ICONO=
[ -z "$PERSONAL" ] || [ -z "$CONMOD" ] || { echo "PARADA: --personal y --mod no van juntas"; exit 2; }
if [ -n "$PERSONAL$CONMOD" ] && [ -n "${PES6_MOD:-}" ]; then
    # sin -q: grep saldría antes y pipefail daría por malo un .zip bueno
    [ -f "$PES6_MOD" ] && unzip -l "$PES6_MOD" | grep 'partida\.bin' >/dev/null || { echo "PARADA: PES6_MOD debe ser la ruta del .zip del mod"; exit 1; }
    ICONO=$ROOT/recomp/android/res-2026
fi
if [ -n "$PERSONAL" ]; then
    # Archivo de clave propio, para apagarla sin tocar la del grupo. La ISO solo entra por aquí.
    CLAVE=$ROOT/build-android/clave-personal.txt APK=$OUT/pes6-PERSONAL.apk LABEL="PES6 PERSONAL"
    [ -z "${PES6_CLAVE:-}" ] || { echo "PARADA: --personal usa $CLAVE, no PES6_CLAVE"; exit 1; }
    [ -f "$CLAVE" ] || { echo "PARADA: falta $CLAVE"; exit 1; }
    ! cmp -s "$CLAVE" "$ROOT/build-android/clave.txt" || { echo "PARADA: la clave personal es la del grupo"; exit 1; }
    [ -f "${PES6_ISO:-}" ] || { echo "PARADA: PES6_ISO debe ser la ruta de la ISO"; exit 1; }
    if [ -n "${PES6_MOD:-}" ]; then LABEL=Pes2026
    else echo "AVISO: sin PES6_MOD, esta APK no lleva el mod"; fi
    [ "$(wc -c < "$PES6_ISO")" -lt 4000000000 ] || { echo "PARADA: la ISO no cabe en una APK (tope de 4 GB)"; exit 1; }
elif [ -n "${PES6_ISO:-}" ]; then echo "PARADA: la ISO solo va en la APK --personal"; exit 1
elif [ -n "$CONMOD" ]; then
    [ -n "${PES6_MOD:-}" ] && [ -f "$CLAVE" ] || { echo "PARADA: --mod necesita PES6_MOD y PES6_CLAVE"; exit 1; }
    ! cmp -s "$CLAVE" "$ROOT/build-android/clave-personal.txt" || { echo "PARADA: la clave personal no va en una APK que se comparte"; exit 1; }
    APK=$OUT/pes6-2026.apk LABEL=Pes2026
elif [ -n "${PES6_MOD:-}" ]; then echo "PARADA: el mod solo va con --mod o --personal"; exit 1
elif [ -n "$CLAVE" ]; then APK=$OUT/pes6-grupo.apk
fi
rm -rf "$OUT/stage" && mkdir -p "$OUT/stage/classes" "$OUT/stage/lib/arm64-v8a"

javac -nowarn -source 11 -target 11 -classpath "$JAR" -d "$OUT/stage/classes" \
    "$DEPS"/SDL3-*/android-project/app/src/main/java/org/libsdl/app/*.java \
    "$ROOT"/recomp/android/java/org/ps2recomp/pes6/*.java 2>&1 | grep -v "^warning\|^Note" || true
[ -f "$OUT/stage/classes/org/ps2recomp/pes6/Pes6Activity.class" ] || { echo "PARADA: no compilo Pes6Activity"; exit 1; }
"$BT/d8" --min-api 29 --release --lib "$JAR" --output "$OUT/stage" $(find "$OUT/stage/classes" -name '*.class')

# Registros (docs/registros.md): el certificado y las direcciones de tu servidor; la versión ubica cada fallo.
mkdir -p "$OUT/stage/assets"
cp "$ROOT/recomp/fonts/letra_hd.ttf" "$OUT/stage/assets/"  # letra de los menús de la app
if [ -f "$ROOT/recomp/android/assets/registros.crt" ]; then cp "$ROOT"/recomp/android/assets/registros.* "$OUT/stage/assets/"
else echo "AVISO: sin recomp/android/assets/registros.crt, esta APK no envía registros"; fi
echo "$(git -C "$ROOT" describe --always --dirty=-mod)_$(git -C "$ROOT/third_party/PS2Recomp" describe --always --dirty=-mod 2>/dev/null || echo x)" \
    > "$OUT/stage/assets/version.txt"

if [ -n "$CLAVE" ]; then cp "$CLAVE" "$OUT/stage/assets/clave.txt"; fi  # APK de prueba con interruptor
if [ -n "${PES6_AVISO:-}$PERSONAL" ]; then echo 1 > "$OUT/stage/assets/aviso.txt"; fi  # aviso inicial y comentarios: docs/aviso.md

sed "s/android:label=\"PES6\"/android:label=\"$LABEL\"/" "$ROOT/recomp/android/AndroidManifest.xml" > "$OUT/stage/AndroidManifest.xml"
cp -R "$ROOT/recomp/android/res" "$OUT/stage/res"
if [ -n "$ICONO" ]; then cp -R "$ICONO/." "$OUT/stage/res/"; fi  # el ícono con "2026"
"$BT/aapt2" compile --dir "$OUT/stage/res" -o "$OUT/stage/res.zip"
"$BT/aapt2" link "$OUT/stage/res.zip" -o "$OUT/stage/base.apk" -I "$JAR" --manifest "$OUT/stage/AndroidManifest.xml" \
    --min-sdk-version 29 --target-sdk-version 35 -A "$OUT/stage/assets"
cp "${PES6_LIBMAIN:-$ROOT/build-android/cmake/libmain.so}" "$DEPS/sdl-install/lib/libSDL3.so" \
   "$NDK/toolchains/llvm/prebuilt/darwin-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" \
   "$OUT/stage/lib/arm64-v8a/"
"$NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip" "$OUT/stage/lib/arm64-v8a/"*.so  # sin las rutas de este computador
(cd "$OUT/stage" && zip -q base.apk classes.dex && zip -q -r base.apk lib)
if [ -n "$PERSONAL" ]; then  # sin comprimir y después de aapt2, que la cargaría entera en memoria
    ln -s "$(cd "$(dirname "$PES6_ISO")" && pwd)/$(basename "$PES6_ISO")" "$OUT/stage/assets/pes6.iso"
    (cd "$OUT/stage" && zip -q -0 base.apk assets/pes6.iso)
# sin -q: grep saldría antes, unzip fallaría por la tubería rota y pipefail daría por buena la APK
elif unzip -l "$OUT/stage/base.apk" | grep -i 'assets/.*\.\(iso\|zip\)' >/dev/null; then echo "PARADA: hay una ISO o un mod en una APK que se comparte"; exit 1
fi
if [ -n "$PERSONAL$CONMOD" ] && [ -n "${PES6_MOD:-}" ]; then
    cp "$PES6_MOD" "$OUT/stage/assets/pes6-2026.zip"
    (cd "$OUT/stage" && zip -q -0 base.apk assets/pes6-2026.zip)
fi

# La firma propia vive fuera del repo. cambio-de-firma.bin prueba que viene de la de depuración: así se instala encima de las APK
# anteriores sin borrar nada (Android 9 o más nuevo, que es más de lo que pide la app). Al revés no se puede volver.
FIRMA=${PES6_FIRMA:-$HOME/.config/pes6/firma}
KS=$ROOT/build-android/debug.keystore
if [ -f "$FIRMA/pes6.keystore" ]; then
    SIGN=(--ks "$FIRMA/pes6.keystore" --ks-pass "file:$FIRMA/contrasena.txt" --lineage "$FIRMA/cambio-de-firma.bin" --rotation-min-sdk-version 28 --v1-signing-enabled false --v2-signing-enabled false)
elif [ -n "$PERSONAL$CLAVE" ]; then echo "PARADA: falta la firma en $FIRMA; sin ella no se instala encima de las APK ya entregadas"; exit 1
else SIGN=(--ks "$KS" --ks-pass pass:android --key-pass pass:android)
fi
[ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias debug \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
"$BT/zipalign" -f -P 16 4 "$OUT/stage/base.apk" "$APK"
"$BT/apksigner" sign "${SIGN[@]}" "$APK" || { rm -f "$APK"; echo "PARADA: no se pudo firmar"; exit 1; }
rm "$OUT/stage/base.apk"
ls -lh "$APK"
if [ -n "$INSTALL" ]; then "$SDK/platform-tools/adb" install -r "$APK"; fi
