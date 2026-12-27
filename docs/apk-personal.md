# APK PERSONAL (con la ISO y el mod dentro)

Para otro Android de haveniiii. **No se comparte y no se sube a ningún lado**: ni repos, ni archivos del proyecto, ni la carpeta de entregas
del grupo. Queda en `build-android/apk/pes6-PERSONAL.apk`, que git ignora. La APK del grupo es otra y nunca lleva ISO.

    PES6_ISO=<ruta> PES6_MOD=<ruta del .zip> tools/android_apk.sh --personal

- La ISO solo entra con `--personal`; el mod, con `--personal` o `--mod` (docs/apk-de-prueba.md). Sin esas opciones el script se detiene si recibe
  `PES6_ISO` o `PES6_MOD`, o si encuentra una ISO o un .zip en los assets.
- `PES6_MOD` es opcional. Con él, la app lleva el ícono de PES6 2026 (`recomp/android/res-2026`) y el interruptor del mod (docs/ajustes.md). El .zip lleva
  datos del juego: nunca va al repo.
- Con el mod se llama "Pes2026" en el teléfono y lleva el ícono con "2026"; sin el mod, "PES6 PERSONAL". El archivo es siempre
  `pes6-PERSONAL.apk` y no se comparte. Usa el mismo paquete que las demás, así que se instala encima sin borrar partidas. Tiene su propia clave en el interruptor.
- El primer inicio no pide nada: copia la ISO de la APK, la revisa y la extrae. Necesita unas tres veces el tamaño de la ISO, contando la APK.
- Mismo paquete que las otras: en un mismo teléfono se reemplazan entre sí, sin borrar partidas.
- Una APK no puede pasar de 4 GB (formato ZIP que lee Android). Que un teléfono la instale hay que probarlo. Si no, APK del grupo e ISO por separado.
