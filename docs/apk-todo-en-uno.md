# APK con todo incluido

Juego, ISO, registros, interruptor, aviso, comentarios e idioma. Sin el mod. Solo para los dispositivos de haveniiii: **no se sube a ningún
lado**, tampoco a los repos ni a los archivos del proyecto. Queda en `build-android/apk/pes6-todo-en-uno.apk`, que git ignora.

    PES6_ISO=<ruta> PES6_CLAVE=build-android/clave.txt PES6_AVISO=1 tools/android_apk.sh

- Cada pieza es aparte: sin `PES6_ISO` sale una APK normal con lo demás.
- La ISO (1,6 GB) va sin comprimir. La primera vez se copia a la carpeta de la app y se extrae: pide 3,5 GB libres además de la APK.
- Usa el mismo paquete y la misma firma que la normal: se instala encima de una u otra sin perder partidas ni volver a copiar la ISO.
- El límite de instalación hay que comprobarlo en el teléfono con `--install`; el script para si la ISO pasa de 1,9 GB.
