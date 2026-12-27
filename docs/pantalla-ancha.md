# Pantalla ancha y controles táctiles

PES6 de PS2 dibuja para 4:3. El port lo recompone para el ancho real de la pantalla (20:9, 16:9 o el que sea) sin
estirar nada. Todo vive en `recomp/overrides/pes6_wide.cpp`; con un aspecto de 4:3 no hace nada.

## Cómo funciona

- `k = (4/3) / aspecto`: 0,6 en 20:9 y 0,75 en 16:9.
- **3D:** la proyección se multiplica por `k` en X. Se ve más cancha a los lados, no una imagen estirada.
- **2D:** las listas de dibujo se corrigen después de que el juego las arma. Cada objeto se angosta por `k` (queda en su
  proporción) y se coloca según qué es: fondo, franja, tabla, panel, texto o pieza suelta.

| Pieza | Qué se hace |
|---|---|
| Fondo de pantalla | cubre todo en proporción; se recorta arriba y abajo |
| Portada (logo pintado en el fondo) | entera; el centro en proporción y solo los costados se estiran |
| Franja de lado a lado | se alarga y se tiñe con la paleta del port |
| Franja que nace en un costado | solo se alarga la punta que toca el borde |
| Tabla ancha (≥ 440 puntos, sin huecos) | se ensancha, y sus columnas se reparten |
| Panel y lo que lleva encima | se mueven juntos hacia su costado |
| Título y ayuda de abajo | siempre en la esquina izquierda |

Una franja toca el borde con una pieza de 30 puntos o más. El resalte de un botón, al latir, también llega al borde, pero
con esquinas de 12: por eso existe `kBandPiece`.

## HUD del partido

Marcador y reloj en una placa arriba a la izquierda, un panel por jugador en las esquinas de abajo y el radar enmarcado al
centro. Los números, nombres, escudos y puntos los sigue dibujando el juego. Las listas omiten los elementos ocultos, así
que se clasifican por posición y nunca por índice.

## Controles táctiles

`host_sdl3.cpp` (toques) y `Pes6Activity.java` (dibujo) repiten las mismas posiciones: si cambia una, cambia la otra.

- **L1, L2, R1 y R2** son botones propios, dispuestos como en el DualShock. En el partido muestran su función según la
  pantalla *Button Configuration* del juego, tipo 1: L1 cambio de cursor, R1 correr, L2 estrategia, R2 controles especiales.
- En los menús hay cruceta y un rombo compacto. El contenido les deja 150 puntos libres por lado (`g_edge`).
- Con un mando conectado los controles táctiles no se dibujan ni responden y los menús usan todo el ancho; L2 y R2 son los gatillos. Al
  desconectarlo vuelven solos (Android tarda hasta 3 s en avisar). Todo lo táctil se suelta en el cambio (`touchReset`).
- Cuenta como mando si tiene palanca, X y círculo (`realPad`): algunos teléfonos anuncian así el lector de huellas. Si uno de esos pasa el
  filtro, tocar la pantalla trae los controles mientras ese mando no se haya usado.
- Reporte de un tester (27-12-2026): jugó la 0.2 en una Retroid Pocket 5 y el mando integrado sirve. No detalló botones, sticks ni gatillos, y
  la 0.2 todavía no esconde los controles táctiles.
- SELECT, ajustes y START van arriba a la derecha.
- La rueda de ajustes abre el editor de posiciones; se guardan en `layout.txt`.

Para ver en el Mac los márgenes del teléfono: `PS2X_TOUCH_UI=1`.

## Resolución

Por defecto 2× (`PS2X_GS_SCALE=2`) y 1080 líneas (`PS2X_PRESENT_H=1080`). Partido medido en el Redmi el 2026-12-22:

| Pasada | Duración | Media | Ventanas < 29,5 | vps mínimo | Cortes de audio |
|---|---|---|---|---|---|
| 1.ª a 2× | 355 s | 29,83 | 3 de 71 | 49,4 | 7 |
| 2.ª a 2× | 290 s | 30,00 | 0 de 58 | 59,9 | 0 |
| Versión final, con L1/L2/R1/R2 | 255 s | 29,96 | 1 de 51 (28,9) | 56,6 | 1 |

Las dos primeras pasadas son anteriores a los botones L2/R2 y a los márgenes de los menús. La final trae un tirón aislado
de 181 ms a los 145 s de partido. Causa sin confirmar: se sospecha de la compilación de shaders que aún no estaban en
`pipelines.bin`. Máximo del teléfono: 65,7 °C.

## Sin comprobar

Revisado en el Mac el 22-12-2026: entretiempo, resultado, Copa, Liga, Liga Máster, International Challenge, Random Selection,
Training, Edit, Options y PES-Shop. El 23-12-2026: copa de 32 con fase de grupos y editor de emblemas. Sin revisar: las
negociaciones de Liga Máster con una oferta en curso.

El editor de emblemas guarda la imagen copiándola del cuadro en un rectángulo fijo (0x2601A0, dos copias con distinto fondo).
Mientras dura (`copyOf`), lo que toca ese rectángulo y los recortes sueltos no se mueven; antes guardaba un pedazo de fondo.
La línea fina a la derecha y abajo de la miniatura guardada también sale con `PES6_WIDE=0`; no se comparó con una PS2.
A 1x, una línea vertical de 1 punto puede perderse al comprimirse a 0,6; a 2x, como corre el teléfono, sale completa.

Las pantallas que no salen con las reglas generales están en `g_pages` (`pes6_wide.cpp`): se reconocen por un objeto suyo
(escena, clave y caja) y desde ahí sus zonas mandan.
