# APK de prueba

Para el grupo de prueba de haveniiii: juego recompilado, registros, interruptor, aviso, comentarios e idioma. Sin el mod y **sin la ISO**:
cada persona usa su propia copia. La app no trae el juego ni indica de dónde sacarlo.

    PES6_CLAVE=build-android/clave.txt PES6_AVISO=1 tools/android_apk.sh

Con el mod 2026 dentro, para el release del repo privado (sale `pes6-2026.apk`, "Pes2026" en el teléfono; tampoco lleva la ISO):

    PES6_CLAVE=build-android/clave.txt PES6_AVISO=1 PES6_MOD=<ruta del .zip> tools/android_apk.sh --mod

Primer inicio (`IsoActivity`): un botón para elegir la copia, revisión del disco antes de copiar (`Disco.java`: código
`SLES-54203` y SHA-1 del ejecutable y de `OVER.AFS`, porque su código va recompilado en la app), espacio libre según el
tamaño del archivo y barra de avance. Queda guardada en la carpeta de la app y no se vuelve a pedir.

## Firma

Desde el 27-12-2026 las APK llevan una firma propia (`~/.config/pes6/firma`, fuera del repo, con copia aparte). `cambio-de-firma.bin` une la
firma de depuración anterior con la nueva: se instala encima de las APK ya entregadas sin borrar partidas. Después no se puede volver a
una APK con la firma anterior sin desinstalar. Si la clave se pierde, ninguna versión nueva se podrá instalar encima.
