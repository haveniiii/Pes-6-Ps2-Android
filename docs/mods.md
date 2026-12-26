# Carpeta mods

Se deja un `.zip` en la carpeta `mods` y se abre el juego. Para volver al juego original, se saca el `.zip`.

- Android: `Android/data/<paquete>/files/mods/` (la app crea la carpeta).
- Mac: `mods/` en la carpeta desde la que se abre el juego, o la que diga `PES6_MODS`.

Qué hace la app al abrir (`recomp/mods.h`):

1. Lee el primer `.zip` por nombre. Solo se usa uno a la vez.
2. Copia la partida de opciones normal a `<disco>/mods/<nombre>/mc0` y le aplica los cambios. El juego usa esa tarjeta.
3. El disco y la tarjeta normal nunca se escriben. Lo que se guarde con el mod puesto (opciones, ligas) queda en la tarjeta del mod.

Con un `.zip` nuevo del mismo nombre, los cambios se aplican otra vez desde la partida normal: se pierden las opciones guardadas con el
mod anterior, no las ligas. Si no hay partida de opciones, el juego crea la suya y el mod entra en el arranque siguiente. Si el `.zip` está
dañado, el juego abre sin mod y avisa (en el Mac, en la consola).

El partido online no usa ninguna tarjeta: todos juegan con los datos del disco, con mod o sin él. Llevar el mod al online exige que
los dos tengan el mismo, y sumar su huella a `online::version()`.

## El archivo

`mod.txt` (`nombre=...` y `formato=1`) y `partida.bin`: `PES6MOD1` y registros `{u32 posición, u32 largo, bytes}` sobre la partida
descifrada (posiciones en [datos-del-juego.md](datos-del-juego.md)). Lo arma `tools/pes6_mod.py` comparando dos partidas; van solo los registros que cambian.

## Comprobado el 2026-12-26, en el Mac

Con un `.zip` de 3 clubes (5 KB), Madrid y Barcelona salen con sus planteles y formaciones nuevos; al sacarlo vuelven los originales. La
partida normal queda idéntica byte a byte. Sin probar: Android, guardar una liga con el mod puesto y el mod completo.
