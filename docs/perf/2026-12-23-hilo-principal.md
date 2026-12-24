# Caída de fps del segundo tiempo y alivio del hilo del juego

## Qué pasó

Partido en el Redmi, 19:16:43–19:17:16: de 60 a 19–30 dibujos por segundo, con la lógica en 60. Google Play Services se reinició solo
(`GmsRestartGmsService`) y arrancó 28 procesos. El aviso térmico llegó 10 s después y seguía activo cuando el juego se recuperó.

## Reparto del procesador

Android divide cada núcleo por grupos (app en pantalla y el resto, `cpu.shares` iguales) y la parte de la app se reparte por nice.
IopThread estaba a −20 y GameThread a −8. Ahora GameThread −20 y GifStage, VU1 e IopThread −10 (`keepHotThreadsOnBigCores`).

| Procesos compitiendo | Antes | Ahora |
|---|---|---|
| 6 | 55–58 dibujos/s | 58–59 |
| 8 | lógica 34, cortes de audio +40 | lógica 42, +8 |

Son una o dos ventanas por caso. Descartado: ADPF (10,8 contra 10,9 ms de trabajo; los núcleos rápidos ya van a 2,8 GHz).

## Copia de las listas de dibujo en el hilo gráfico

GameThread usaba ~10,8 ms por vblank en un tiro libre. El 15 % era `sceDmaSend` (0x145200), casi todo memcpy: ~1 MB por cuadro en
miles de trozos. Ahora copia el worker de VU1 (`deferDmaCopies`), con dos reglas halladas comparando cada envío con su origen:

- Debajo de `0x5F0000` (3 % de los bytes) el juego reescribe entre un envío y otro: se copia al enviar. Vistos `0x3FC000` y `0x402800`.
  Hasta el 24/12 el límite era `0x430000`: `0x43D480`–`0x43E0F0` también se reescribe, y según quién llegara primero el VU1 leía listas
  cambiadas y la pantalla quedaba negra o rota (`[VU1 reserved lower]`). `PS2X_DMA_CHECK=1` avisa si aparece otra.
- El resto dura un cuadro **del juego**: `finishDmaCopies` cierra lo pendiente en cada vblank y al terminar cada cuadro (`0x121310`).
  Solo con el vblank fallaba, porque con retraso caben dos cuadros en uno (matrices de jugadores en `0x48xxxx`).

Verificación en Mac con el worker atrasado a propósito: partido completo con goles, repeticiones, tiros libres y entretiempo,
13.040.000 envíos, 0 diferencias. `PES6_DMA_DEFER=0` la apaga. Sin verificar: prórroga, penales, entrenamiento y Edit.

Medido en el Redmi alternando con y sin copia diferida cada 4 s en el mismo partido, y comparando tramos vecinos:

| Tanda | Ahorro mediano por vblank | A favor |
|---|---|---|
| 1 | 0,37 ms | 20 de 23 |
| 2 | 0,83 ms | 18 de 21 |
| Solo con el reloj avanzando (tandas 1 y 2) | −0,12 y 0,48 ms | 2 de 5 y 4 de 6 |

Con la jugada detenida es consistente; en juego abierto hay pocas muestras y no concluye. En el perfil, `memmove` del GameThread bajó de
11,4 % a 4,4 % (2,6 % es el cierre de fin de cuadro). El resto está repartido entre miles de funciones recompiladas, salvo
`writeIORegister` (5,9 % inclusivo).
