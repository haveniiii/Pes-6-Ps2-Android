# Textos en HD

Las letras del juego se dibujan a 2x en el mismo lugar y con el mismo tamaño que las del disco.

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
   entrega una versión de 256x256.
3. Los menús (fuente `wkm`) usan la letra del mod, ajustada a la caja de tinta de la del disco: las de PS2 son cerca de
   un 35 % más grandes que las de PC. Las demás fuentes se suavizan a partir de su propio dibujo.

El marcador del partido no usa estas fuentes y queda igual. Una página cargada desde un estado guardado sigue como la
original hasta que el juego vuelve a pintarla.

Las direcciones y el formato de las fuentes vienen de [kilnan/pes6-recomp](https://github.com/kilnan/pes6-recomp) (GPL-3.0).

## Medido el 26-12-2026

- **Online (Mac):** un partido completo con un lado en HD y el otro sin HD: terminó, 6 pausas, 193 comparaciones de memoria, todas iguales.
- **Teléfono, 2x, misma APK con `PES6_HDTEXT=1` y `0`, con el balón en juego (50 s, empezando con el chip a 40 °C):** 59,5 cuadros/s con HD y
  58,7 sin HD, lógica a 60 en los dos. Las jugadas no son idénticas: sirve para descartar un costo grande, no para medir décimas.
- **Elegir equipo:** 60,0 y 60,0. **Formación:** 59,9 con HD y 57,0 sin HD.
- **Bajada vista una vez:** en el saque inicial quieto, con HD, los últimos 5 s cayeron a 50,7. En el Mac, con el juego quieto, el HD no rehace
  ninguna textura en 40 s (3 rondas con y sin HD a la vez, cuadros parecidos). No parece venir del HD; la causa no se confirmó.
- **Vistos en el Mac:** los teclados de acentos y símbolos de la edición (comparados con y sin HD), la edición de un jugador, la Liga Máster hasta
  la primera semana, la pausa y los cambios.
- **Sin probar:** ASan no llegó a terminar.
- **Costo durante el juego (Mac, 45 s):** el HD rehace 21 páginas de 1945 texturas; sin HD, en otra jugada, fueron 3373 texturas. Los tirones
  de los goles y repeticiones vienen de las texturas de la escena. `PS2X_VK_STATS=1` imprime `[hd] pages N, us N` por cada 60 cuadros.
- **Por qué 2x y no 4x:** el juego se dibuja a 2x y la GPU acababa usando el nivel de 256. A la vista queda igual; recolorear una página baja
  de 1,20 a 0,21 ms y la textura ocupa cuatro veces menos. Subir `kZoom` y `kHdZoom` juntos si algún día se dibuja a más de 2x.
- **Costo en el teléfono (APK 14, unos 63 s de partido):** las letras HD fueron 56 páginas y 106 ms en total, el 6 % del trabajo de texturas; el
  segundo más cargado sumó 17 ms en 10 páginas. Con HD 58,4 cuadros/s y sin HD 59,6, en jugadas distintas: con HD tocó una con 702 texturas
  rehechas en 60 cuadros, casi todas de la escena.
