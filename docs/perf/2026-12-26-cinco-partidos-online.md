# 5 partidos online seguidos, Redmi Note 13 contra el Mac (26-12-2026)

Partidos de 5 minutos, sin enfriar entre medio, con el cable cargando, mismo Wi-Fi, conexión directa, 2x/1080. `tools/pes6_serie.py -n 5`.

| Partido | Final | Ping mediano / máx (ms) | Retardo al jugar | fps medio / peor tramo | Cuadros parejos | Tramos lentos | °C procesador / batería |
|---|---|---|---|---|---|---|---|
| 1 | completo | 4,6 / 13 | 3 | 60,0 / 59,7 | 98,5 % | 7 de 115 | 66,5 / 39,2 |
| 2 | completo | 5,1 / 21 | 3 | 60,0 / 59,6 | 98,7 % | 7 de 112 | 68,0 / 39,8 |
| 3 | completo | 5,3 / 10 | 3 | 59,9 / 57,7 | 98,2 % | 11 de 115 | 68,8 / 40,2 |
| 4 (alargue) | completo | 5,2 / 16 | 3 | 60,0 / 59,0 | 98,4 % | 11 de 183 | 70,0 / 40,5 |
| 5 | completo | 5,3 / 12 | 3 | 59,9 / 55,0 | 98,7 % | 11 de 116 | 70,0 / 40,4 |

- fps: tramos con el partido dibujándose. "Lento": audio bajo 47.000 muestras/s en ~5 s.
- De 47 tramos lentos, la mayoría cae en menús, cargas y presentaciones. Con el reloj del partido corriendo: 7 de 359.
- En los tramos con esperas, esperó siempre el Mac y nunca el Redmi: el que llega tarde es el teléfono. Con esta red, más retardo no lo arregla.
- Sin medir aquí: dos teléfonos, red móvil, lluvia o nieve, sin cable.

## Qué son los cuadros tarde con el partido corriendo

Partido local de 5 minutos en el Redmi con `PS2X_DEEP` (una fila por vblank) y `PS2X_SLOW_LOG=1`, los dos registros alineados.
60 cuadros tarde (más de 25 ms) con el reloj corriendo:

| Causa | Cuadros | Tiempo perdido |
|---|---|---|
| El juego no manda nada que dibujar durante 1 a 3 vblanks (cambios de toma); CPU y GPU con margen | 33 | 893 ms |
| Había trabajo y el cuadro salió 8 a 25 ms tarde, casi todos 25–31 ms | 27 | 290 ms |

- Todos los de más de 45 ms son del primer grupo: son pausas del propio juego, no falta de potencia.
- Lo que depende del teléfono suma 0,3 s en el partido. No se cambió nada: no hay una causa principal que corregir.
- Un solo partido local, COM contra COM. En las escenas sigue mandando la GPU (`2026-12-26-calor-y-pases.md`).
- Con `PS2X_IOP_THREAD=0 PS2X_CYCLE_TIMED=1` en el juego normal, la tarjeta de memoria no aparece al abrir. Son ajustes del partido online,
  que no usa la tarjeta; no ponerlos en `env.txt`.
