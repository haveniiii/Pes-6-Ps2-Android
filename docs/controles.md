# Controles táctiles

## Correr no es apretar R1

El juego lee el mando una vez por cuadro y escribe las órdenes de cada jugador (`0x99E470`): `+0xB0` botones mantenidos,
`+0xB4` recién apretados, `+0xB8` copia de los mantenidos. Correr mira los mantenidos (0x800). Las combinaciones miran los
recién apretados: `0xADA530` vuelve controlado un tiro si llega un R1 durante el disparo.

Antes, el stick al borde apretaba R1: cruzar el borde mientras se tiraba daba un tiro controlado sin querer. Ahora el stick, el
botón Dash y el control lento piden una marcha (`g_ps2xGait`: 1 correr, 2 lento) y `pes6_controls.cpp` la suma solo a los
mantenidos, después de que el juego lee el mando. El mando virtual (`0xCB62B0`) no la ve.

- Un botón real manda: con R2 apretado el stick no corre, porque R1+R2 es el Super Cancel.
- El botón R1 sigue siendo R1, con todas sus combinaciones.

Medido en el Mac el 23-12-2026, entrenamiento libre y un partido, cruzando el borde cuatro veces durante cada tiro:

| | Tiros | Salieron controlados |
|---|---|---|
| R1 (antes) | 7 | 7 |
| Marcha (ahora) | 5 | 0 |

Velocidad (p90): sin correr 22,8; con R1 30,6; con el stick 32,3. Los pases (`0xA7C090`) no consultan R1.
