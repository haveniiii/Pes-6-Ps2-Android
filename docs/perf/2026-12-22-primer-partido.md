# Primer partido de PES6 (PS2) recompilado, Mac y Redmi

> **Corrección (22-12, tarde): estas mediciones son de un juego a media velocidad.** `PES6_INTERVAL=2` no da dos pasos de
> lógica por cuadro: la función en que se basaba (`0x13AE70`) es un fundido de pantalla. El partido dibujaba 30 cuadros/s y
> avanzaba 30 pasos/s, la mitad de lo debido. "Lógica ≥ 59,8 pasos/s" medía los vblanks. Se quitó el ajuste; ver
> `2026-12-22-velocidad-real.md`.

## Qué lo destrabó

| Síntoma | Causa | Arreglo |
|---|---|---|
| Arranque detenido en la escena 0, paso 8 | `sceSdRemote` era un stub: `rSdInit` no llegaba al IOP y `libsd` nunca arrancaba | Los `sceSd*` corren el código del juego (RPC a `SDRDRV.IRX`) |
| La pausa mataba el hilo principal | `j 0x99d3c0` de `training_free` a `game` sin entrada registrada | El generador recoge saltos de cola y punteros entre imágenes (17 funciones más, 14 de `league_common`) |

## Ritmo

- En NTSC el juego da un paso de lógica por vblank (60/s) y en partido dibuja 60 cuadros/s.
- `PES6_INTERVAL=2` (predeterminado en Android) sube el intervalo de cuadro del propio juego (byte `0x4FDC11`):
  **30 dibujos/s con la lógica a 60 pasos/s**. `PES6_INTERVAL=1` en `env.txt` vuelve a 60 dibujos/s (sin medir).

## Mediciones

Redmi, APK Release con ThinLTO e IOP nativo, 540 líneas, `tools/medir_partido.py` sobre `[cuadros] dibujados/s`.

| Corrida | Tramo | Resultado |
|---|---|---|
| Mac, 1 partido completo | hasta los highlights | 30 cuadros/s; baja solo al cargar el entretiempo (26,6 y 29,2–29,4) |
| Redmi, pasada 1 | 1.555 s, sin llegar al final | 30,0 (mínimo 29,8) salvo el entretiempo (26,6 y 29,2); batería 34,2 → 37,1 °C |
| **Redmi, pasada 2** | **partido 1 completo, 1.885 s, siempre en primer plano** | **media 29,95; 373 de 377 ventanas a 29,5 o más; lógica ≥ 59,8 pasos/s; 0 cortes de audio** |
| Redmi, pasada 2 | vuelta al menú y partido 2, 380 s | 30,00, sin ventanas bajas |
| Mac, la misma entrada | partido 1 completo y 290 s del 2 | media 29,95; las mismas bajas |

Las 4 ventanas bajas del Redmi (25,9 en el entretiempo; 28,7, 24,9 y 25,7 al terminar) son cargas del juego: en el Mac
caen en los mismos segundos (26,5; 28,7, 25,1 y 25,4). Fuera de ellas hay cuadros sueltos de más de 67 ms en unas 25
ventanas, sin bajar el promedio. Batería 35,8 → 37,1 °C enchufado, máximo 61,4 °C en los sensores.

Límites: mismos equipos (Austria contra Austria) y entrada por guion; sin medir lluvia, estadios grandes ni el táctil.

**La pasada 1 no cuenta como partido completo.** A las 13:28:10 una ventana de los Servicios de Google Play tapó el
juego, Android pasó la app a `cpuset:/background` y bajó a 12–25 cuadros/s. El primer resumen no lo vio porque
sumaba `[perf]`, que en segundo plano deja de imprimirse; por eso el medidor ahora invalida esas corridas.

## Pendiente

- Al perder la pantalla la app sigue simulando: debería pausar.
- La imagen 4:3 se estira a 20:9; falta la cámara ancha (guía: doc 31 del port de PSP).
- Overlays de red y destinos hacia `training_challenge` sin revisar.
