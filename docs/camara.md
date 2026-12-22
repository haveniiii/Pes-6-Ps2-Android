# Cámara lejana del partido

Tres niveles en el editor de controles (CÁMARA) o con `PS2X_CAM`: 0 normal, 1 lejana, 2 muy lejana.

El juego calcula su cámara como siempre (`0x200080`: sigue la pelota, amortigua, se acerca en las áreas). Cuando la pasa al
módulo de cámara `0x3FB0A0` (`0x1A3940`), y justo antes de que arme sus matrices (`0x12A110`), `pes6_camera.cpp` aleja y sube
el ojo mirando al mismo punto, abre el ángulo y corre el plano lejano. Recorte, nombres, cursores y texturas la siguen solos,
porque salen de esas matrices. `CameraWork` no se toca.

| Nivel | Distancia | Altura | Ángulo |
|---|---|---|---|
| 1 lejana | x1,05 | x1,12 | x1,2 |
| 2 muy lejana | x1,1 | x1,25 | x1,4 |

- Solo cambia la cámara elegida en el menú. Repeticiones, primeros planos y entradas quedan como las hizo Konami; al volver,
  pasa a la lejana en 12 cuadros. En pausa se conserva.
- El juego esconde las tribunas que su cámara no alcanza a ver (`0x20E3A0` → `0x181FE0`, `0x181F20`). Con la lejana se verían
  huecos, así que esas órdenes se saltan.

Método, direcciones y valores del nivel 2: github.com/kilnan/pes6-recomp, `pes6_camera.cpp` y `GAME_CAMERA.md` §7 (GPL-3.0).
