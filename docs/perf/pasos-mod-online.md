# Pasos en el Mac: mod en el partido online

En una copia aparte de las dos carpetas (app: esta rama; runtime: `pes6` 87be45d). `MOD` es la carpeta que tiene solo el `.zip` del mod.

## 1. Direcciones

1. Dos copias en red **sin** mod, como `tools/online_soak.py -n 1` (carpeta `build-qa/tanda/1/A`). Ya pasado el arranque, en la pantalla de
   configuración o de equipos: `echo ram1 > .../A/snap.req` y esperar los 32 MB. Repetir en la pantalla de equipos, ya en el partido, y en otro arranque.
2. `python3 tools/pes6_ram_map.py ram1 <mod.zip> build/disc/OVER.AFS --mod <mod.zip>` con cada foto. `<mod.zip>` sirve de partida en blanco (`base/`).
3. Preguntas:
   - ¿Los tramos tienen las mismas direcciones en todas las fotos?
   - ¿Qué cambios del mod quedan fuera de los tramos, y de qué son (jugadores, planteles, nombres, camisetas, escudos)?
   - ¿Hay tramos con más de una copia? ¿Cuál lee el juego?
4. Control: una foto con el juego normal y el mod en la tarjeta, comparada con la partida ya modificada de `disc/mods/<nombre>/mc0`. Debe dar las mismas
   direcciones. Así se ve si el juego, al cargar la partida, toca algo más que copiarla.
5. Con eso, llenar `kPlaces` en `recomp/mods.h`: `{partida, largo, memoria}`.

## 2. Pruebas

1. `PES6_MODS=MOD python3 tools/online_soak.py -n 1`: en los dos registros sale `[online] mod ... aplicado`, los equipos y planteles son de 2026, y el
   partido llega al final con la memoria igual en los dos lados. Si se traba antes de elegir equipos, los pasos de `kWarm` no calzan con el mod.
2. Lo mismo sin mod: todo como antes.
3. Un lado con mod y otro sin él, conectados directo: los dos cierran y `partido.txt` dice `mod`.
4. Con el servidor local (`server/salas.py`): en la sala se ven solo los de igual mod, y un código de otro grupo no entra.
5. Después, un partido entero con mod entre el Redmi y el Mac (`PES6_MODS=MOD tools/pes6_rival.py`).
