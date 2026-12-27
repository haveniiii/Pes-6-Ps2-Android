# Mod y ajustes

- **Primera pantalla** (`Aviso.java`): interruptor "MOD PES6 2026" (solo si la APK trae el mod; viene activado) y botón AJUSTES.
- **Ajustes** (`Ajustes.java`): resolución x1, x2 (la normal) y x4; relatos, apagado hasta que exista; y los créditos, con el texto exacto
  que pide la licencia de PES6 HD Text.

Se guardan en las preferencias "ajustes" y pasan al nativo como `PES6_MODS` y `PS2X_GS_SCALE` al abrir el juego; `env.txt` manda sobre ellos.
Si el juego ya está abierto con otros ajustes, la app avisa y ofrece cerrarlo: el nativo los lee una sola vez.

El mod se copia de la APK a `files/mod-incluido/` la primera vez que se juega con él, y otra vez solo si la APK trae otro. Desactivado, `PES6_MODS`
apunta a una carpeta que no existe: el juego original y su partida normal no cambian. En una APK sin mod se sigue usando la carpeta `mods`.

**x4 no está medido** en ningún teléfono, y la imagen final sigue en 1080 líneas (`PS2X_PRESENT_H`): falta ver si se nota y cuánto calienta.

## Online

El partido online corre siempre sin el mod: `MatchActivity` pone `PES6_ONLINE_MATCH` y `main.cpp` no carga ni la partida, ni las imágenes, ni los
cambios al ejecutable. Los dos teléfonos juegan con los datos del disco, así que da lo mismo si uno tiene el mod activado y el otro no. Del menú
solo pasan los ajustes de `PadCard` (cursor, arquero, nombre), que se revisan al llegar. Por eso `kVersion` no cambia. Visto en el código; falta
el partido real entre un teléfono con mod y otro sin él. La resolución tampoco separa: los 5 partidos del 26-12 fueron Mac a x1 contra Redmi a x2.
La primera pantalla avisa que online se juega con los equipos originales.
