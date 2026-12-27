# APK PERSONAL (con la ISO dentro)

Para otro Android de haveniiii. **No se comparte y no se sube a ningún lado**: ni repos, ni archivos del proyecto, ni la carpeta de entregas
del grupo. Queda en `build-android/apk/pes6-PERSONAL.apk`, que git ignora. La APK del grupo es otra y nunca lleva ISO.

    PES6_ISO=<ruta> tools/android_apk.sh --personal

- La ISO solo entra con `--personal`. Sin esa opción el script se detiene si recibe `PES6_ISO` o si encuentra una ISO en la APK.
- Se llama "PES6 PERSONAL" en el teléfono, dice PERSONAL en el aviso y tiene su propia clave en el interruptor.
- El primer inicio no pide nada: copia la ISO de la APK, la revisa y la extrae. Necesita unas tres veces el tamaño de la ISO, contando la APK.
- Mismo paquete que las otras: en un mismo teléfono se reemplazan entre sí, sin borrar partidas.
- Una APK no puede pasar de 4 GB (formato ZIP que lee Android). Que un teléfono la instale hay que probarlo. Si no, APK del grupo e ISO por separado.
