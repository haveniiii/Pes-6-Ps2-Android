# Guardar y cargar

La tarjeta de memoria es una carpeta: `disc_pes6/mc0` en los datos de la app (Android) y `build/disc/mc0` (Mac).
Una carpeta por guardado: `BESLES-54203PES6OPT` (opciones) y `BESLES-54203PES6000`… (partidas).
Actualizar la app los conserva; desinstalarla los borra.

Comprobado en el Redmi el 2026-12-22, siempre cerrando la app entre guardar y cargar:

- Opciones: crear, autoguardado, sobrescribir a mano y volver a arrancar sin pantalla negra; los volúmenes cambiados se conservan.
- Liga Máster: guardar, cargar, sobrescribir y volver a cargar; también tras instalar una versión nueva encima.
- El fallo de kilnan (`OPTIONS_SAVE_BUG.md`, byte 0x1712 = 0xb2) no existe aquí: tras re-guardar sigue en 0xb3, y las
  341.086 ranuras de salto generadas coinciden con el binario en las 23 imágenes.

Arreglado: la fecha del guardado salía 13 h atrás. El reloj de la PS2 va en hora de Japón y el juego la convierte con
la zona de OsdConfig; el runtime daba hora local y perdía el horario de verano.

Comprobado en el Mac el 2026-12-23, cerrando el juego entre guardar y cargar: Copa, y Edición (va en el archivo de opciones:
se graba desde Options, no al salir de Edit). También Liga, en el espacio 2 de la misma tarjeta.

Comprobado en el Mac el 2026-12-26 con `tools/pes6_master.py` (tarjeta propia, sin Jev): 5 fechas de Liga Máster y 3 ciclos de guardar, cerrar
y cargar. Volvieron igual la fecha, el rival, los fondos y los sueldos. Dos guardados seguidos del mismo punto cambian ~350 bytes.
Falta una temporada entera. Con `PS2X_UNTHROTTLED` el juego no lee la tarjeta: no sirve para probar esto.

Sin probar: repeticiones y la ranura 2. El espacio libre siempre dice 8192 KB (no se descuenta).
