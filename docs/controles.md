# Controles táctiles

## Correr no es apretar R1

El juego lee el mando una vez por cuadro y escribe las órdenes de cada jugador (`0x99E470`): `+0xB0` botones mantenidos,
`+0xB4` recién apretados, `+0xB8` copia de los mantenidos. Correr mira los mantenidos (0x800). Las combinaciones miran los
recién apretados: `0xADA530` convierte el tiro en "Chip shot 2 (Low)", vaselina baja, si llega un R1 mientras carga la barra.

Antes, el stick al borde apretaba R1: cruzar el borde mientras se tiraba daba una vaselina baja sin querer. Ahora el stick, el
botón Dash y el control lento piden una marcha (`g_ps2xGait`: 1 correr, 2 lento) y `pes6_controls.cpp` la suma solo a los
mantenidos, después de que el juego lee el mando. El mando virtual (`0xCB62B0`) no la ve.

- Un botón real manda: con R2 apretado el stick no corre, porque R1+R2 es el Super Cancel.
- El botón R1 sigue siendo R1, con todas sus combinaciones.

Medido en el Mac el 23-12-2026, entrenamiento libre y un partido, cruzando el borde cuatro veces durante cada tiro:

| | Tiros | Cambiaron a vaselina baja |
|---|---|---|
| R1 (antes) | 7 | 7 |
| Marcha (ahora) | 5 | 0 |

Velocidad (p90): sin correr 22,8; con R1 30,6; con el stick 32,3. Los pases (`0xA7C090`) no consultan R1.

## Palancas

El mando emulado abría en digital (0x41) y PES6 no pide cambiarlo: en la PS2 lo hace la persona con el botón ANALOG. Ahora abre con
ANALOG encendido (`Pad.cpp`, `PS2X_PAD_ANALOG=0` lo apaga). Con eso llega la palanca derecha, que hace la marsellesa. El
movimiento sigue siendo de 8 direcciones: con la palanca a 30° el jugador corre a 43°, y a 20° corre a 0°.

## Botones según el momento

`pes6_situation.h` lee la memoria y `host_sdl3.cpp` (`kFlowTable`, `kFlowLabel`) dice qué hace y cómo se llama cada botón. Un nombre
vacío esconde el botón. Prueba: `tests/cpp/test_situation.cpp`.

| Dato | Dirección |
|---|---|
| Estado por niveles | `0xCBBDE0`: 4,1 se juega; 4,12,1 festejo o escena; 4,12,2 repetición, Highlights y menú del entretiempo (módulo en `0x8F6004`: 15 visor, 13 menú); nivel 0 distinto de 4, entrada |
| Balón parado | `0x591F24`: 1 tiro libre, 2 lateral, 3 córner, 4 penal, 5 adelantado, 6 saque de arco, 7 saque inicial, 8 tanda de penales |
| Equipo sin la pelota | `0x591E67 + equipo` = 1 |
| Pelota a los pies / en manos del arquero | `0x591E4C` / `0x591F14` |
| Cursor del mando | `0x592800 + 0x28*n`: +0 mando, +1 equipo, +0x10 jugador |
| Jugador | `0x58E5B0 + 0x240*id`: +0x16 clase de acción |

En la repetición, X pasa a la siguiente y START sale. START también salta la entrada al estadio (X no) y el festejo: 0,8 s contra 17 s.
La repetición de un gol trae su propio menú (guardar, ver, salir) y ahí aparece la cruceta.

## Jugadas

Salen de la lista "Controls" del propio juego (Training, Controls). Comprobadas en el entrenamiento mirando la clase de acción:

| Jugada | Botones | Resultado |
|---|---|---|
| Bicicleta | L1 dos veces, o R2 tres veces | clase 64 |
| Marsellesa | una vuelta rápida de la palanca derecha | clase 64, acción 4; salió 2 de 3 veces con la pelota dominada |
| Vaselina | L1+□ | clase 4, variante 1 (una vez) |
| Vaselina baja | □ y luego R1 | clase 4, variante 2 |
| Escaparse con patada larga | corriendo, R1 dos o tres veces | clase 25 |
| Amague de tiro | □ y luego X | clase 64, acción 2 |

Sin comprobar una por una: tiro controlado (□ y R2), pared (L1+X), centros, tiros libres con segundo pateador, barrera,
penales y niveles de ataque con L2.

En el teléfono se vieron el 23-12-2026: entrada, saque inicial, defensa, arquero con la pelota, repetición, penal pateando y atajando, y
entrenamiento libre. Los gestos (deslizar sobre un botón) no se pudieron probar con el stick a la vez: `adb` toca con un solo dedo.
