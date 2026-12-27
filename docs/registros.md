# Registros de errores, rendimiento y red

Van en todas las APK desde el 26-12-2026. La app pregunta una vez al abrir; sin un sí no mide, no guarda y no envía nada.
Se apaga, o se borra lo enviado, en la rueda de ajustes, botón REGISTROS.

| Se envía | Nunca se envía |
|---|---|
| Cuándo se sale de la app, se apaga la pantalla o se corta la red; cuánto detuvo Android la app y la causa de cada corte online | |
| Escena, motivo y señal del cierre; biblioteca, clase y posición de cada llamada; escala (x1, x2, x4) | Nombre propio o del rival, IP, códigos de partida |
| Fps, peor cuadro, velocidad de cada segundo, cortes de audio y, en los segundos lentos, qué parte del juego se demoró, por partido | Ubicación, cuentas, partidas guardadas, archivos del juego |
| Temperatura, batería y estado térmico cada 30 s | Botones pulsados, capturas, líneas del registro |
| Ping, esperas, directo o por el servidor, cortes; WiFi o datos | |
| Chip gráfico, versión de su driver, si mezcla transparencias por el camino normal o el alterno, y el primer error que dio | |
| Marca y modelo, versión de Android, versión de la APK, un número al azar por teléfono | |

- **Cuándo:** al salir de un partido y al abrir la app (lo que quedó de la vez anterior, también si se cayó). Nunca durante un partido.
- **Filtro doble:** `Resumen.java` arma el resumen solo con números y palabras de una lista cerrada, y `server/registros.py` vuelve a
  filtrar con `CAMPOS`. Para agregar un dato hay que ponerlo en los dos y en el texto del permiso.
- **Dónde:** el servidor de la app. Borra a los
  30 días y no pasa de 300 MB. La IP solo se usa en memoria para el límite de pedidos.
- **Cifrado:** la app solo confía en el certificado de su servidor. La llave privada no sale de ahí. Si se
  pierde, las APK ya entregadas dejan de enviar.
- El servidor de salas ya no anota los nombres de los jugadores ni la IP.

## Usar

Sin `registros.crt`, `tools/android_apk.sh` avisa y la APK no pregunta ni envía. `apk` es el commit de este repo y el del runtime. Para
convertir una `pila` en funciones hace falta el `libmain.so` sin recortar de esa misma APK (`llvm-symbolizer`).
Un cierre con `motivo` 6 es que la app no respondía por 5 s: `espera` dice qué esperaba Android y `hilos` dónde estaban la pantalla (`main`) y
el juego (`SDLThread`). `escala` y esos dos necesitan el `server/registros.py` nuevo en el VPS; el anterior los descarta y guarda el resto.
`apk` es la versión con la que se jugó, anotada al empezar la sesión; "anterior" si venía de una APK que no la anotaba (0.2 o antes).
En la 0.2 y anteriores no valen `temp`, `bateria` ni `cargando` del Redmi: Android le dio a la app siempre 23,6 grados y 85 %. Desde la
siguiente el nivel sale del medidor, y si el aviso no calza con él, la muestra va sin `temp`.
Desde la 0.5, cada partido trae `vel` (% de la velocidad normal en cada segundo), `bajas` (los 40 peores segundos: velocidad bajo 90 o menos de 50 cuadros dibujados, `cuad`) y `normal` (el
promedio de los segundos buenos, para comparar). Cómo leer una baja: `max` menor que en `normal` es
calor o ahorro de energía (es el tope que el teléfono permite en ese momento; falta si no deja leerlo); `mhz` solo no dice nada, porque baja cuando hay poco que hacer; `prim` o
`draw` mayores es una escena pesada; `red` alto es esperar al rival; `gpu` alto, la GPU; `cola` alto, otra app usando el procesador; `ee`, `vu` o
`gif` cerca de 100 dicen qué hilo no da más. `rep_vel` cerca de 100 es una repetición a su velocidad: la cámara lenta es del juego.
Al volver a abrir, el registro anterior queda en `pes6.ant.log` y `partido.ant.log`.
