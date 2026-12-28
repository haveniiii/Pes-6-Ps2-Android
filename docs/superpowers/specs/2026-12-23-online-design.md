# Fase 2: modo online dentro del juego (esqueleto)

Camino A aprobado por haveniiii el 2026-12-24. Etapa 0 cumplida el 2026-12-24 con un teléfono; falta un segundo modelo.

## Qué se quiere

Jugar por internet sin salir del juego. Desde **NETWORK**, en el menú principal:

1. **Partida con código:** uno crea, comparte el código y el amigo entra directo.
2. **Salas públicas:** se elige una sala, se ve quién está y se reta a un partido.

Los menús nuevos deben verse como el resto de PES6. Un servidor propio conecta a los jugadores y el partido corre entre los dos teléfonos.

## Qué se averiguó

| Pregunta | Respuesta |
|---|---|
| ¿Sirve el servidor de PSP? | Sí, como base (`PES6ANDROIDPORT/server/p6lobby.py`): salas, claves, conexión directa entre teléfonos y reenvío si no se alcanzan. Faltan códigos, retos y el acuerdo del partido. |
| ¿Hay un online original? | Sí: `connect`, `netlib`, `lobby` y `https`. Está fuera de nuestra compilación, y su conexión pasa por DNAS (autenticación de Sony) y servidores de Konami. |
| ¿Alguien hizo servidores para PES6? | Sí, `juce/fiveserver` (Sixserver para PES6, licencia tipo BSD según la búsqueda; sin leer el repositorio). Reemplaza al de Konami y hablaría con el online original, no con uno nuestro. |
| ¿Dos equipos calculan el mismo partido? | Sí en Mac, si el ritmo no depende del reloj del equipo. Ver abajo. |

### La prueba de sincronía (2026-12-24)

Un partido guardado se carga en el Mac y en el teléfono con los mismos 4103 cambios de botones, y se compara toda la memoria del juego
(8.388.608 palabras):

| Comparación | Palabras distintas |
|---|---|
| Mac contra teléfono, cuadros 3201, 3300 y 6000 | 0 |
| Mac contra teléfono, cuadros 12.000 y 24.000 (5,8 min de juego) | 116 y 130, todas del marcador |
| Mac normal contra Mac acelerado, hasta el cuadro 48.000 (13 min) | 0 |

Las 116 y 130 son la posición del marcador en la lista de dibujo: se aparta más del borde cuando hay botones táctiles. No es el partido.
En esa pasada el teléfono se mantuvo en 60 fps, sin saltar cuadros, a 33,7 °C.

Lo que separaba los partidos, y qué se hizo:

| Causa | Solución |
|---|---|
| Los eventos seguían el reloj del equipo | `PS2X_CYCLE_TIMED=1`: siguen los ciclos emulados y el reloj solo marca el ritmo |
| Audio y disco en un hilo aparte | `PS2X_IOP_THREAD=0` |
| El salto de dibujo depende de ir atrasado | `PES6_SKIP=0` |
| Seno y coseno de Android y macOS redondean distinto | Uno propio (`ps2_libm.h`), igual en todos; queda siempre activo |
| La repetición de un gol lee la tarjeta de memoria (archivos y fechas de cada equipo) | En el online el juego no ve tarjeta; tampoco se tocan los guardados |
| Hora y zona horaria del equipo | Reloj propio que avanza con el partido, zona fija |
| El juego lee `VIF1_MARK` cuando se le llena la memoria de dibujo (`0x1398B0`) y el hilo gráfico contestaba según su velocidad: separó un partido en un gol | En red la lectura espera a que ese hilo termine lo pendiente (`ps2_memory.cpp`) |
| Cámara Normal contra Lejana | Resuelto: el juego calcula siempre con la más abierta y cada equipo acerca la imagen al dibujar (`docs/camara.md`) |
| Pantalla de otra proporción (16:9 contra 20:9) | Resuelto: el juego calcula siempre a 2,4:1 y cada equipo muestra su parte; una pantalla más ancha que eso lleva franjas |

**Partido completo con dos mandos**, desde la pantalla de elegir lados hasta los *highlights* finales (57.000 cuadros, Mac contra teléfono):
96 de 96 huellas iguales en ciclos, scratchpad, VU0, VU1, IOP, registros y tareas. En la RAM solo difieren:

- una imagen de 16 bits en `0x14F0000–0x151FFFF`, copiada de lo dibujado: cada chip gráfico la pinta con tonos apenas distintos;
- 7 palabras de la grabación de la repetición, después del final, con forma de píxeles sueltos (interpretación, sin rastrear el origen).

La huella del online debe dejar fuera esas zonas y las listas de dibujo. El teléfono anduvo casi siempre a 59–60 fps, con bajones breves a 54–58; la
entrada al estadio corre a 30.

**Sin probar:** dos teléfonos distintos.

### Etapa 1: la conexión (en curso)

`PS2X_NET=<0|1>:<puerto>:<ip>:<puerto>` une dos copias por UDP (`ps2_lockstep.h`, `ps2_netplay.cpp`). Cada lectura de mandos es un turno: se envían
los botones propios, se esperan los del rival y ambos se juegan 5 turnos después (`PS2X_NET_DELAY`). Cada paquete repite lo no confirmado. Cada 32
turnos se compara el ciclo emulado, que cambia con cualquier diferencia: hace de huella sin leer la memoria.

- Dos copias en el Mac: 69 de 69 huellas iguales hasta el cuadro 44.400, con pausa, configuración y repeticiones.
- Con 41 ms de ping y 5 % de pérdida simulados: ninguna espera en 1.800 turnos.
- Mac contra teléfono por WiFi, 10.800 turnos (unos 4 minutos, parte del primer tiempo): 23 de 23 huellas iguales en ciclos, spr, vu, iop, io y
  tareas; ping de 3 a 9 ms; ambos a 60 en el partido desde el turno 3.600. La RAM difiere en 19 de 23: en las pruebas sin red eran los márgenes
  táctiles y la imagen, pero en esta corrida no se volcó para confirmarlo.
- Partido hasta el pitazo final entre dos copias en el Mac, una con cámara Lejana en 20:9 y otra con Normal en 16:9: 92 de 92
  huellas de ciclos, procesadores y tareas iguales. La RAM difiere solo porque el marcador se coloca para cada pantalla.
- Por WiFi, Mac (Muy lejana, 16:9) contra teléfono (Normal, 20:9), retardo 5: 10.200 turnos, 20 de 20 huellas de ciclos iguales,
  60 fps en el teléfono y batería a 31 °C. Los botones táctiles siguen al mando de cada uno (`ps2x::net::side`).
- Partido completo por WiFi con esas mismas diferencias, hasta el final del reloj: 52.200 turnos, 90 de 90 huellas de ciclos
  iguales, ninguna ventana del teléfono bajo 58 fps, batería a 36 °C.
- **Falta:** jugarlo con las manos para elegir el retardo.
- Donde el juego lee los mandos a 30 por segundo (entrada al estadio), el retardo es el doble.

### Etapas 2 a 4: servidor, menús y unión (2026-12-24)

- **Servidor** (`server/salas.py`): salas, código, retos y reenvío del partido. Cliente en `recomp/overrides/pes6_lobby.cpp`.
- **Menús** (`pes6_online_ui.h` decide qué mostrar, `pes6_online.cpp` lo dibuja): listas, título, ayuda y sonidos creados con las funciones
  del juego. El servidor se indica con `PS2X_LOBBY=<ip>:<puerto>`; el nombre se guarda en `online.txt`.
- **Unión** (`pes6_online_match.cpp`): el partido corre en un proceso aparte (en Android, `MatchActivity`). Arranca de cero a toda velocidad con
  botones guionados hasta "General Settings" (vblank 1930), así los dos equipos parten iguales sin guardar ni repartir archivos del juego. El juego
  normal queda en pausa y al volver sigue en la sala.
- **Orden de las pantallas del partido (24/12, pedido por haveniiii):** General Settings (solo quien retó o creó el código: el mando 2 se
  ignora en los dos equipos y en Android se avisa) → Select Team → camisetas → formación y estrategia → partido. Volver desde los
  equipos lleva a la configuración, y volver desde ahí devuelve a los dos a la sala. El juego trae la configuración después de las
  camisetas; `orderPages` (`pes6_online_match.cpp`) corrige el paso entre cuadros y `fadeToFormation` hace sus dos fundidos.
- **Repetición (24/12, pedido por haveniiii):** no tiene límite y la maneja quien marcó; pasados 10 s, START de cualquiera de los dos la cierra y Android
  lo avisa. `{4, 12, 2}` en `0xCBBDE0` también es el menú del entretiempo: se distinguen por el módulo cargado en `0x8F6000` (15 repetición, 13 menú).
  Comprobado con los botones de un partido real: quien marcó la cierra a los 7 s; el rival aprieta a los 5, 7 y 9 sin efecto y la cierra a los 12.
- **Volver a jugar un partido para buscar una separación:** `PS2X_NET_PLAY=<archivo>` usa las líneas `[pad]` de los dos registros, sin rival, y anota el
  ciclo cada 32 turnos.
- **Al abrir la app ya no aparece el diálogo de 50/60 Hz:** se pone NTSC y se entra solo a su "Start Game".
- **Camino de los paquetes:** se prueban a la vez la dirección pública, la del WiFi y el servidor; en cuanto hay ida y vuelta directa, solo esa.
- Comprobado en el Mac con dos copias: reto, partido, salida a la sala, segundo reto, todo por el servidor (`PS2X_NET_NODIRECT=1`), rival que
  se cae (10 s y vuelve con aviso) y entrada al estadio con 42 ms y 2 % de pérdida: 16 huellas de 16 iguales y ninguna espera.

## Caminos para el partido

| | A. Mismo partido en los dos (elegido) | B. Uno manda y el otro recibe | C. Revivir el online original |
|---|---|---|---|
| Qué viaja | Solo los botones | Posiciones y balón | Lo que use Konami |
| A favor | Nadie tiene ventaja, sin saltos de jugadores, muy pocos datos | Tolera mejor equipos desiguales | Trae pantallas ya hechas |
| En contra | Los dos sienten un pequeño retardo fijo; si uno se frena, se frenan los dos; exige datos idénticos | Correcciones visibles y retardo para quien no manda, como en PSP; hay que construirlo | Recompilar cuatro partes, imitar la red de PS2 y reemplazar DNAS y Konami; el más largo e incierto |

El retardo de A se ajusta con el ping: se estiman 4–6 cuadros (70–100 ms) en una conexión normal; **hay que medirlo jugando**.
Adelantar y corregir (*rollback*) no cabe: un cuadro cuesta 11–12 ms de 16,7 y habría que recalcular varios.

## Piezas

```
 PES6 en el teléfono A                               PES6 en el teléfono B
 ┌───────────────────────┐                          ┌───────────────────────┐
 │ Menús NETWORK         │                          │ Menús NETWORK         │
 │ Cliente online        │◄──── salas, retos ──────►│ Cliente online        │
 │ Sincronía del partido │        servidor          │ Sincronía del partido │
 └──────────┬────────────┘                          └──────────┬────────────┘
            └───────── botones, directo (o por reenvío) ───────┘
```

- **Menús:** NETWORK deja de abrir el online de Konami y abre los nuestros, con las ventanas, letras, cursor y sonidos del juego.
- **Cliente online:** conexión, salas, código, retos y ping. Adapta `online.c` de PSP.
- **Sincronía:** cada cuadro espera los botones de ambos. Cada segundo compara una huella del partido, sin las listas de dibujo, para detectar si se separó.
- **Servidor:** servicio aparte del de PSP, en el mismo VPS y con otro puerto, para no tocar lo que ya funciona.

## Pantallas

```
 NETWORK                     SALAS PÚBLICAS                SALA 1             5/16
 ──────────────              ───────────────────────       ───────────────────────────
 ◉ CREAR PARTIDA             ◉ Sala 1         5/16         ◉ Jugador A   Libre    28 ms
   ENTRAR CON CÓDIGO           Sala 2         2/16           Jugador B   Jugando  41 ms
   SALAS PÚBLICAS              Sala 3         0/16           Jugador C   Libre    35 ms
   MI NOMBRE
                             ✕ Entrar   △ Volver           ✕ Retar      △ Volver

 CREAR PARTIDA               RETO                          ANTES DEL PARTIDO
 ──────────────              ───────────────────────       ───────────────────────────
 Código:  K7M4Q2             Jugador A te reta             Equipo de cada uno (en secreto)
 Esperando rival…            Ping 28 ms                    10 min · Estadio · Clima
 ✕ Compartir   △ Cancelar    ◉ ACEPTAR   RECHAZAR          LISTO / LISTO
```

## Reglas del servidor

- Sin cuentas ni contraseñas al principio: un nombre y una identidad anónima guardada en el teléfono.
- Códigos de 6 caracteres sin letras confusas, con vencimiento y límite de intentos.
- Solo se enfrentan quienes tienen la misma versión del juego y los mismos datos. Cámara y pantalla son de cada jugador y no cambian el partido. Los partidos online usan los datos originales, sin ediciones locales.
- Reto con vencimiento; quien está jugando no recibe retos.
- En una conexión directa cada jugador conoce la IP del otro, igual que en PSP.

## Etapas

Cada una termina en algo que se puede probar. **Si la 0 falla, se elige otro camino antes de hacer menús.**

| Etapa | Listo cuando |
|---|---|
| 0. Sincronía | El ritmo ya no depende del reloj; un partido completo con dos mandos da la misma huella en Mac y en teléfono, sin perder fps |
| 1. Partido entre dos | Mac contra teléfono, conectados a mano, juegan un partido completo; se mide el retardo |
| 2. Servidor | Código, salas y retos pasan sus pruebas en el Mac |
| 3. Menús | NETWORK abre las pantallas nuevas con el estilo del juego en 20:9 |
| 4. Unión | De retar a jugar y volver a la sala: revancha, abandono, corte y llamada entrante |
| 5. Internet real | WiFi contra 4G y 4G contra 4G, directo y por reenvío; se publica el servidor |

## Riesgos

1. **Procesadores distintos** podrían redondear distinto. Mac y un teléfono dan lo mismo; falta un segundo modelo de teléfono.
2. **Memoria:** durante el partido hay dos juegos abiertos; en un teléfono con poca, Android podría cerrar el que quedó en pausa.
3. **Fps:** la caída de un teléfono afecta a los dos.

## Fuera de esta fase

Ranking, chat, espectadores, 2 contra 2, copas online, parches de datos. El texto en alta definición va aparte (`angelballay/pes6-hd-text`), después de la etapa 0.

## Lados y ajustes de jugador

- Quien reta es siempre local (mando 1) y el otro visitante. La pantalla "Player Settings" la pasa el arranque guionado; desde la pausa se puede abrir para cambiar velocidad y cursor del arquero, pero el lado se repone en cada cuadro (`lockSides`).
- Sobre el futbolista va siempre el nombre de usuario (el de las salas), nunca el número ni el nombre del futbolista; no se puede cambiar en línea. La velocidad es de cada uno y no afecta al rival.
- Velocidad del cursor y cursor del arquero salen del registro del mando 1 de cada jugador (`0x3AA200`), que el juego llena desde el archivo de opciones al abrir. Viajan en cada paquete (`Card`), y tras el primer turno los dos equipos escriben los dos registros y llaman a `0x24D1B0`.
- La configuración de botones guardada no viaja: el partido empieza con la normal y se puede cambiar en la pausa.

## Mismo disco

Solo se ven y juegan entre sí quienes tienen la misma versión y el mismo contenido de la ISO (`game` = versión + huella de todo el archivo,
`pes6_disc_id.h`). La huella se calcula en segundo plano al entrar a NETWORK y queda en `disco.txt` mientras no cambien el tamaño ni la fecha.
Cuando haya equipos o jugadores modificados fuera de la ISO, esos datos deben entrar en la misma huella.

## Pausa online

- Cada jugador tiene 3 pausas de 70 s como máximo por partido. START solo la pide: toma efecto (y se descuenta) cuando el balón sale de juego. Con una pedida, la del otro no hace nada.
- **Cada jugador tiene su propio menú de pausa completo, en su equipo, y lo que hace uno no toca lo del otro** (pedido por haveniiii).
  Los dos guardan el estado del partido en el mismo punto y siguen a solas, cada uno solo con su mando (`ps2x::net::stepAside`).
  Quien termina espera; al terminar los dos, ambos vuelven al estado guardado y aplican los cambios de los dos.
- Viajan: formación, táctica y sustituciones (paquete del online original de Konami: `0x361A20` lo arma, `0x361B80` lo aplica), el
  cursor (`PadCard`) y la configuración de botones (`0x591970`, 36 bytes por mando).
- Al volver se llama a `0x8FC480`, lo mismo que hace el menú al cerrarse: así entran las sustituciones y el pateador o lanzador elegido.
- **No se conserva** lo que se cambie en la pausa en Camera Type, Screen Settings y Sound Settings: es memoria del partido y lo separaría.
- Salir del partido (Quit Match) desde la pausa lo corta para los dos: el rival ve que se perdió la conexión.
- A los 70 s se cierra sola con botones del propio juego (`recomp/overrides/pes6_online_pause.h`); si algo no responde en 15 s más, el
  jugador se da por terminado igual. El tiempo se cuenta en turnos. En repeticiones y escenas START sigue siendo del juego.
  Mientras se prepara un saque (`{4, 10}`, `{4, 13}`) queda pedida y en la tanda de penales (`{4, 5}`) no hace nada: ahí START abría la pausa
  original, compartida y sin límite (visto el 25/12).
- "Play again" en el menú del final juega otro partido sin descargar `game.ovl`: las 3 pausas se renuevan en la entrada al estadio (escena 9).
- **Causa probable, no demostrada:** el 2026-12-24 un partido Mac-teléfono se separó una vez al volver de una pausa. No se repitió en unas 105 pausas sin
  la corrección (59 contra el teléfono). Desde entonces se reponen también las variables de cámara y pantalla ancha (`onAside`), y si vuelve a
  pasar el registro trae `[net] pausa guardada` y los últimos 128 turnos (`[paso]`): el primero distinto entre los dos equipos es el punto.
  Alterar esos datos de cámara en un solo lado reproduce la separación. Con la corrección, el 25/12 terminaron 20 partidos completos entre dos
  copias en el Mac (`tools/online_soak.py`, los 18 últimos en una sola tanda sin fallas): 6 pausas o más por partido y la memoria igual en todas
  las comparaciones. Falta repetirlo entre teléfonos y por redes distintas.
- START no pide pausa en los 90 cuadros siguientes a una escena: ahí era para saltarla.
- En Android hay un icono pequeño: arriba mientras está pedida; abajo, con los segundos y las que quedan, mientras dura o mientras se espera al rival. En el Mac solo queda en el registro.

## Multijugador táctil (desde el 28-12-2026)

- El menú se llama Multijugador. En Android lo tapa una pantalla propia (`Multijugador.java`) que se toca directo; debajo, el juego sigue manejando la suya,
  y el mando entra por ahí. `pes6_online_touch.h` lleva lo que se muestra y trae lo que se toca. En el Mac se ve la lista del juego.
- Un toque lleva el nombre de la fila, sin el ping: si la lista cambió mientras se tocaba, no se elige a otro.
- "Opciones del juego" está **oculta** (`Ui::kOptionsRow`) hasta probar un partido entero entre dos teléfonos con opciones distintas. Sale del online y abre OPTIONS del menú principal. **Falta probarlo en vivo**, igual que volver con un toque: se escribe el botón
  en `0x8DC270`.
- Estadísticas: `estadisticas.txt`, una línea por partido (`G 2 1 20261228 NICO`: resultado, goles, fecha y rival). El resultado va aparte de los goles: un partido ganado por penales es G y los
  goles de la tanda no se suman. Los cortes no cuentan. **Falta escribir la línea al terminar**, que depende de reconocer el menú del final.
- Menú del final: `pes6_online_end.h` tiene las reglas de la revancha de a dos. **Falta conectarlo.**

## Final del partido

- `pes6_online_final.h` (qué se ve y qué quiere cada uno), `pes6_online_end.h` (el acuerdo de los dos), `FinalPartido.java` (pantalla y chat).
- Lo que viaja es la elección de cada uno, como botones que no existen en un mando. Al coincidir, los dos equipos aprietan lo mismo en el menú del juego (`EndPress`).
- Si el rival sale o se cae estando ahí, el otro se queda viendo la pantalla.
- **Apagado** salvo con `PES6_FINAL=1` hasta la prueba en vivo. `Moment::over()` separa el final de los descansos con el tiempo en curso (`0x591DCD`: 0 y 1 los tiempos, 2 y 3 el alargue, 4 la tanda), el marcador y los goles de la tanda. Alargue (`0x183618E`: 0 no, 1 sí, 2 gol de plata, 3 gol de oro) y penales (`0x183618F`: 0 no, 1 sí) se leen al empezar a jugar; si no cuadran, en un empate queda el menú del juego. Falta confirmar esa dirección en el Redmi.
- Por equipo, desde `0xCBD8E0 + equipo × 0x2F4` (16 bits), comparado con "Result" en dos partidos: goles `+8`, tanda `+0xC` (un partido), remates `+0xE`, al arco `+0x12`, faltas `+0x14`, fuera de juego `+0x16`, córners `+0x18` más `+0x1A`, posesión en proporción `+0x20`.
- El chat se lee y se envía desde el hilo de la pantalla, nunca desde una regla de `onPads` (la sesión está tomada). No se guarda ni se registra.
