# Partidos seguidos en caliente y pases de dibujo

Redmi, 2x/1080, COM contra COM, 10 min, con `tools/pes6_heat.py` (sin `PS2X_DEEP`). "Jugando" son ventanas de 5 s con el reloj corriendo.

| | Jugando: ventanas | media | mínimo | < 58 | batería |
|---|---|---|---|---|---|
| Antes, partidos 1 y 2 seguidos | 227 | 59,87 | 55,4 | 3 | hasta 38,6 °C |
| Con el arreglo de abajo, 1 partido | 111 | 59,92 | 58,6 | 0 | hasta 36 °C |

El segundo no es tan caliente como el primero: falta repetir dos seguidos con esta versión. Sin cortes de audio en el nuevo.

- La caída a ~15 era la primera ventana de carga al abrir el juego, no un partido.
- Entretiempo: de 50,6 a 56,7. Primeros planos y Highlights siguen bajando: 43–56.

## Causa y arreglo

En esas escenas el límite es la GPU: ~14 ms por cuadro para ~16 pantallas de relleno; 5 a 9 son copias enteras del cuadro que hacen el
desenfoque del fondo. La CPU del juego va en ~10 ms.

PES 6 alterna dibujos con y sin Z, y cada cambio cortaba el pase: en una GPU por mosaicos eso guarda y vuelve a cargar color y Z enteros.
Ahora un dibujo sin Z sigue en el pase abierto con Z (prueba ALWAYS, sin escribir). Imagen idéntica byte a byte. `gsbench` en el teléfono,
ms de GPU por grabación, 3 vueltas: festejo ~2760 → ~2600 (−6 %), otra escena de partido ~1460 → ~1125 (−23 %), repetición igual.

## Probado y descartado, medido en el teléfono

- Juntar las copias del desenfoque en un solo pase con hasta 9 lecturas: más lento (2600 → 3060–3450), aunque la imagen salía igual.
- Adivinar los adjuntos (Z, DATE) del pase siguiente: igual.
- Tratar FIX = 1,0 como escritura directa: igual.
- Coordenadas ya divididas en el vértice y sin REGION_CLAMP: −4 %, pero cambia el borde de la imagen.
- El reloj de la GPU: a ritmo real tarda lo mismo que a toda velocidad en el festejo; no baja con esa carga.

`gsvktest`: 12 de 12, con un caso nuevo para el pase compartido. Fallaba desde que el frontend junta primitivas; el programa ahora lo apaga.

## Caída a ~28 fps: textura de un solo texel sobre el propio cuadro (corregida)

APK 12, tres partidos seguidos sin descanso. El tercero (03:52–04:12) dio 28,6 fps de media, con tramos de 15–17 y otros
de 60; la lógica siguió a 60 y hubo 33 cortes de audio. Batería a 36,4 °C y el mismo tope de CPU (2400) que el segundo, que fue bien.
Los fps cambiaban de un tramo de 5 s al siguiente. El registro no dice estadio, hora ni clima (el juego los elige al azar).

| Prueba en el teléfono (APK 12) | Resultado |
|---|---|
| Lluvia, nieve (de día, ~40 s) | 60 |
| Old Trafford de noche: despejado, lluvia, nieve (~25 s) | 59–60 |
| Estadios 1–8 de la lista, de día (~25 s cada uno) | 59–60 |
| Tres partidos, 12 min de descanso antes del 3.º | medias 59,8 / 59,7 / 59,9; mínimos 52,4 / 45,6 / 56,0; hasta 37,6 °C |

En el Mac:
- Cinco partidos seguidos: pases, dibujos, envíos y texturas rehechas no crecen con el tiempo.
- Límite de la caché de texturas en 16 MB en vez de 128: no se rehacen más (33 contra 38 cada 60 cuadros). No es la caché llena.

El calor solo tampoco lo explica: el tercero de la última sesión fue bien con la batería más caliente.
Los 33 estadios de día y despejado (~25 s cada uno) tampoco la muestran.

**Causa.** De noche, el Catalonia Stadium dibuja con TEX0 = 0: una textura de 1x1 en la dirección 0, que es el propio cuadro.
El renderer no la reconocía (el ancho no coincide), así que en cada cuadro esperaba a la GPU y bajaba el target a la memoria.
Se ve en `PS2X_VK_STATS=1` como `render-to-texture syncs`, y `PS2X_VK_DBGRT=1` dice qué textura es.

**Arreglo** (runtime 5e517f6): un solo texel está en el mismo sitio con cualquier ancho, así que se copia dentro de la GPU.

| Catalonia Stadium, noche, despejado, ~100 s de juego | media | mínimo | ventanas < 58 | bajadas de target |
|---|---|---|---|---|
| APK 12 | 22,65 | 13,4 | 39 de 40 | hasta 98 cada 60 cuadros |
| APK 15 | 59,67 | 49,2 | 1 de 42 | 0 |

La imagen no cambia: la misma escena grabada, a 2x, deja la VRAM idéntica byte a byte. Caso `one_texel_of_frame` en gsvktest.

Sin comprobar: la segunda caída registrada (sesión p3) tenía las mismas bajadas de target, pero era de día y no se sabe qué
estadio era; y la primera no tenía contadores.

Con el arreglo, en el Mac, los 33 estadios de noche y despejado y los 33 de día con lluvia (una pasada corta de cada uno):
0 o 1 bajadas de target por pasada. La única que aparece (16 de 66) es una textura de 512x512 suelta, no se repite en cada cuadro.
Es una prueba de la causa, no de fps en el teléfono. Sin pasar por los 33: noche con lluvia, y nieve.
