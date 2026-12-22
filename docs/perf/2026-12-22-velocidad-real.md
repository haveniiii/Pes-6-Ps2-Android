# Velocidad real del partido: 60 pasos de lógica por segundo

PES6 en NTSC da **un paso de lógica por cuadro del bucle principal** y dibuja en todos: el partido es de 60 y 60. Un tiempo de
5 min son 18.000 pasos (`0x591E0C`). La medida es `[pes6] logica/s` (contador `0x510FD4`), que `tools/medir_partido.py` exige.

## Cuando el teléfono no llega a dibujar 60

El juego trae un salto de dibujo que solo usa en las escenas 9, 12 y 13 (`0x121180`): con `gp-0x5BEC` = 1, `0x120E80` corre solo
las tareas que la lógica necesita; con el bit 0 de `0x3FAE65`, `0x1210E0` espera el vblank en vez de enviar la imagen.
`frameEndHook` (`pes6_game.cpp`) lo activa en la escena 8 si el último vblank llegó más de 4 ms tarde, hasta 3 seguidos.
`PES6_SKIP`: 0 nunca, 1 si va tarde (por defecto), 2 uno de cada dos (prueba).

## Redmi, 2x / 1080 líneas, COM contra jugador quieto, ventanas de 5 s, con una captura cada 30 s

| Versión | Lógica/s | Dibujados/s |
|---|---|---|
| Intervalo 2 (anterior) | 30 | 30 |
| Intervalo 1, sin salto | 40-60 (vblanks) | media 50,4, mínimo 37,6 |
| **Intervalo 1, con salto** | **59,9-60,1** | 35,5-57,8 |
