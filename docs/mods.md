# Carpeta mods

Se deja un `.zip` en la carpeta `mods` y se abre el juego. Para volver al juego original, se saca el `.zip`.

- Android: `Android/data/<paquete>/files/mods/` (la app crea la carpeta).
- Mac: `mods/` en la carpeta desde la que se abre el juego, o la que diga `PES6_MODS`.

Qué hace la app al abrir (`recomp/mods.h`):

1. Lee el primer `.zip` por nombre. Solo se usa uno a la vez.
2. Copia la partida de opciones normal a `<disco>/mods/<nombre>/mc0` y le aplica los cambios. El juego usa esa tarjeta.
3. Si el `.zip` trae caras y camisetas, las deja en `<disco>/mods/<nombre>/`. Cada lectura de `0_TEXT.AFS` toma de ahí los archivos
   cambiados y del disco el resto; no se hace otra copia del disco.
4. El disco y la tarjeta normal nunca se escriben. Lo que se guarde con el mod puesto (opciones, ligas) queda en la tarjeta del mod.

Con un `.zip` nuevo del mismo nombre, los cambios se aplican otra vez desde la partida normal: se pierden las opciones guardadas con el
mod anterior, no las ligas. Si no hay partida de opciones, se usa la que trae el `.zip` en `base/`; si tampoco la trae, el juego
pregunta si guarda una (Save) y el mod entra en el arranque siguiente. Si el `.zip` está
dañado, el juego abre sin mod y avisa (en el Mac, en la consola).

## Online

- **Con quién:** la huella del `.zip` (crc32 y tamaño) se suma a `online::version()`. El servidor ya junta solo a quienes mandan lo mismo, en salas,
  códigos y retos: no cambia. Sin mod se manda lo de siempre, así que las versiones anteriores cuentan como mod apagado.
- **Al empezar el partido** cada lado manda además el crc32 en su ficha (`PadCard`). Si no coincide, o el mod no cargó, se cierra con un aviso.
- **Los datos:** el partido no lee tarjetas. Las imágenes y los cambios al ejecutable entran igual que siempre; los de `partida.bin` se escriben en la
  memoria (`patchMemory`) en el primer turno, antes de elegir equipos y en el mismo punto en los dos. Lo que cada uno haya editado no participa.
- **Direcciones** (`kPlaces`): el juego tiene la partida entera, descifrada y en el mismo orden, desde `0x1834AA4`: un dato está en esa dirección más
  su posición. Medido con `tools/pes6_ram_map.py`.
- **Si el mod no carga:** la app avisa, abre sin él y en las salas aparece sin mod. Si carga al abrir pero no en el proceso del partido
  (`PES6_ONLINE_MOD` dice con cuál se armó la sala), el partido se cierra en los dos lados con un aviso.
- **Probado en el Mac (27-12-2026):** un partido completo con mod en los dos lados, 276 comparaciones de memoria iguales, y otro sin mod, 274 iguales.
  Uno con mod contra uno sin él se cierra en los dos.

## El archivo

`mod.txt` (`nombre=...` y `formato=1`) y `partida.bin`: `PES6MOD1` y registros `{u32 posición, u32 largo, bytes}` sobre la partida
descifrada (posiciones en [datos-del-juego.md](datos-del-juego.md)). Lo arma `tools/pes6_mod.py` comparando dos partidas; van solo los registros que cambian.

Con `write(..., base=carpeta)` incluye además una partida de opciones en blanco, recién creada por el juego. Ese `.zip` lleva datos del
juego: no se publica ni se sube al repositorio.

Dos archivos opcionales, que también arma `tools/pes6_mod.py`. Llevan datos del juego: ese `.zip` tampoco se publica.

- `imagenes.bin` (`images`): los archivos de `0_TEXT.AFS` cambiados o nuevos. `PES6IMG1`, cuántos archivos hay en total, cuántos cambian,
  `{u32 archivo, u32 posición aquí, u32 largo}` en orden, y los datos (los repetidos van una vez). El juego no lee la posición de cada
  archivo: suma los largos desde el 0. Por eso la tabla se rehace entera, seguida y a sectores de 2.048 bytes.
- `programa.bin` (`program`): datos del ejecutable que cambian en memoria, como la cantidad de archivos y la lista de camisetas.
  `PES6EXE1` y registros `{u32 dirección, u32 largo, u32 crc32 de lo que había, bytes}`. Si algo no coincide, no se aplica nada.

Necesita `IoPaths::cdVirtual` en el runtime (rama `mod-imagenes`).

## Comprobado el 2026-12-26

- **Caras y camisetas, sin abrir el juego:** con el mod completo, los 10.141 archivos leídos así son idénticos a los de la copia del disco
  probada en el juego, y el ejecutable también.
- **Mac, disco original y sin partida guardada:** entra en la primera apertura y en la segunda. Las dos caras comparadas de frente (Barella y
  una ya aprobada) salen iguales píxel a píxel; bien los uniformes de PSG, Parma y dos clubes agregados (Liverpool y Newcastle). Un tiempo
  de Madrid–Barcelona sin fallos. Sin el `.zip` vuelven los jugadores originales; disco y tarjetas quedan idénticos.
- **Redmi, mod completo:** Real Madrid–Barcelona entero, con alargue y penales: 59,1 fps de media en 685 s (mínimo de una ventana 41,3), lógica
  59,6 de 60, sin cortes de audio, hasta 66 °C. Antes, un partido entero de selecciones: 59,6 fps. Cuadros de más de 300 ms solo al entrar o salir
  de los menús entre tiempos. Cara y uniforme de un jugador revisados en el editor. No hay medición del mismo partido sin el mod.

- **Mac, mod completo (177 equipos, 4.054 jugadores):** carga, se guarda una liga con el mod puesto y vuelve a cargar, también después de
  cambiar el `.zip`. Al sacarlo vuelven los originales y la partida normal queda idéntica byte a byte.
- **Android:** entra en la primera apertura, sin opciones guardadas. Con los textos en HD y el arreglo del Catalonia Stadium (runtime 5e517f6),
  Juventus–Bologna de noche ahí: 59,4 fps de media en 220 s (mínimo 49,4, probablemente en un gol), sin bajadas de target, hasta 70,8 °C.
  Falta un partido entero hasta el final.
