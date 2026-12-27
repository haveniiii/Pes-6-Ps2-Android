# Mod y ajustes

- **Primera pantalla** (`Aviso.java`): interruptor "PES 2026" (`Interruptor.java`; solo si la APK trae el mod, que viene activado), AJUSTES y CRÉDITOS.
- **Ajustes** (`Ajustes.java`): resolución x1, x2 (la normal) y x4. Relatos: próximamente.
- **Créditos:** PS2Recomp, pes6-recomp de kilnan y PES6 HD Text, con el texto exacto que pide su licencia; abajo, la firma del port.

Se guardan en las preferencias "ajustes" y pasan al nativo como `PES6_MODS` y `PS2X_GS_SCALE` al abrir el juego; `env.txt` manda sobre ellos.
Si el juego ya está abierto con otros ajustes, la app avisa y ofrece cerrarlo: el nativo los lee una sola vez.

El mod se copia de la APK a `files/mod-incluido/` la primera vez que se juega con él, y otra vez solo si la APK trae otro. Desactivado, `PES6_MODS`
apunta a una carpeta que no existe: el juego original y su partida normal no cambian. En una APK sin mod se sigue usando la carpeta `mods`.

**x4 no está medido** en ningún teléfono, y la imagen final sigue en 1080 líneas (`PS2X_PRESENT_H`): falta ver si se nota y cuánto calienta.

## Online

El interruptor decide con quién se juega: encendido, solo se ven quienes tienen el mismo `.zip`; apagado, quienes no tienen mod (incluidas las
versiones anteriores de la app). Detalle en [mods.md](mods.md). La resolución no separa: los 5 partidos del 26-12 fueron Mac a x1 contra Redmi a x2.

## Aspecto

Imita los menús de PES6 en PS2, a partir de capturas del juego corriendo: título blanco con borde negro, paneles grises de marco azul, opciones en
píldora con la elegida en amarillo, fondo del modo edición y franja de ayuda. `Pantalla.java` dibuja todo en 448 líneas y lo agranda suavizado.
Las piezas están en `Estilo.java` y el fondo en `Fondo.java`; no hay imágenes del juego.

La letra es la del mod PES6 HD Text, `recomp/fonts/letra_hd.ttf`. La genera `tools/letra_hd.py` desde `HD_original_font.bin`, con el ancho y la
separación medidos en una captura del juego. Mod PES6 HD Text Original creado por PityCharly.
