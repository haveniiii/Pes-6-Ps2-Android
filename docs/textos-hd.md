# Textos en HD

Las letras del juego se dibujan a 4x en el mismo lugar y con el mismo tamaño que las del disco.

> Mod PES6 HD Text Original creado por PityCharly.

La letra es `recomp/fonts/HD_original_font.bin`, de [PES6 HD Text](https://github.com/angelballay/pes6-hd-text) (MIT con
atribución obligatoria; basada en Roboto, Apache 2.0). Las licencias están en `recomp/fonts`. No necesita Kitserver.

- **Cambiar de letra:** configurar con `-DPES6_HD_FONT=<ruta a otro HD_*.bin>`.
- **Apagarlo:** `PES6_HDTEXT=0`.
- **En el Mac:** pide `PS2X_GS_RENDERER=vk PS2X_GS_VARIANTS=1 PS2X_GS_HWLINEAR=1` y se nota con `PS2X_GS_SCALE=2`; en Android van
  puestos. Sin el filtro del sampler no hay textos en HD.

## Cómo funciona

1. El juego pinta cada letra en una página de 128x128 (`0x1E14C0`) y la guarda en su textura (`0x151080`).
   `pes6_hdtext_hook.cpp` lee en ese momento qué letra es y dónde quedó. No escribe en la memoria del juego, porque en red
   debe ser igual en todos los equipos.
2. Cuando el renderizador Vulkan decodifica una página de 16 colores, `pes6_hdtext.cpp` la reconoce por su contenido y
   entrega una versión de 512x512.
3. Los menús (fuente `wkm`) usan la letra del mod, ajustada a la caja de tinta de la del disco: las de PS2 son cerca de
   un 35 % más grandes que las de PC. Las demás fuentes se suavizan a partir de su propio dibujo.

El marcador del partido no usa estas fuentes y queda igual. Una página cargada desde un estado guardado sigue como la
original hasta que el juego vuelve a pintarla.

Las direcciones y el formato de las fuentes vienen de [kilnan/pes6-recomp](https://github.com/kilnan/pes6-recomp) (GPL-3.0).
