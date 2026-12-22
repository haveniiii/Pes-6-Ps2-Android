# Port de PES6 (PS2) a Android: diseño

Fecha: 2026-12-22. Estado: **por aprobar**. Marcas: **[V]** verificado en este Mac hoy; **[K]** lo dice el proyecto de
kilnan, sin comprobar acá; **[P]** propuesta mía, corregible.

## 1. Qué se quiere

Una app Android que juegue PES6 de PS2 sin emulador, adaptada al teléfono al nivel de PES6PSP: controles FLOW con
editor, cruceta en menús, pantalla ancha, selector de ISO, audio sin cortes y 60 cuadros estables en el Redmi Note 13.
El proyecto tiene prioridad sobre `we8` (decisión de haveniiii, 22-12).

**Sería un fracaso aunque funcione** [P]: un juego que corre pero se siente como un emulador (mandos genéricos, 4:3,
tirones), o que altera la física para ganar velocidad.

**Fuera de la primera versión** [P]: online, liga chilena, parches, relatos de otros idiomas, iOS y Windows.

## 2. De dónde se parte

| Fuente | Qué se toma |
|---|---|
| `we8` | runtime (ya clonado en `third_party/PS2Recomp`, rama `pes6`, desde `ef27532`), host SDL3/Android, scripts de recompilación, banco del teléfono, puertas de verificación |
| [kilnan/pes6-recomp](https://github.com/kilnan/pes6-recomp) | direcciones y nombres de PES6, manejo de sus overlays, enlaces del SDK, 60 Hz, 16:9 |
| PES6PSP | diseño de FLOW y su editor, selector de ISO, textos y dibujo de la interfaz |

Hechos que sostienen el diseño:

- **La ISO es la que exige kilnan** [V]: SLES-54203, con SHA-1 iguales en `SLES_542.03` (`ea3bad52…`) y `OVER.AFS`
  (`14c351d2…`). Sus direcciones valen sin traducir.
- **El microcódigo VU1 de PES6 es idéntico al de WE8** [V]: 2.364 de 2.364 instrucciones en los bloques del ejecutable,
  y la huella de la imagen de 16 KB es `271034aa3b8c827a`, la misma que espera `ps2_vu1_hle.cpp`. El VU1 nativo de `we8`
  debería activarse solo. Falta verlo correr y comprobar que PES6 no use entradas que WE8 nunca usó.
- **El resto del código es distinto** [V]: solo entre 13 % y 21 % del ejecutable tiene equivalente cercano en WE8.
  Ninguna dirección de WE8 se reutiliza a ciegas.
- **Overlays** [K]: 27 imágenes (26 MWo3 y el residente), 22 sin red, que comparten rangos de memoria. Es el mismo
  formato que ya maneja `we8`. La carga pasa por `0x1FCEE0`; en `we8` es `0x1E8770`.
- **El disco trae modo de 60 Hz** [K]: se elige al arrancar. A 50 Hz el partido dibuja 25 cuadros por segundo.

## 3. Formas de hacerlo

| | A. Runtime de `we8` + mapa de kilnan | B. Llevar kilnan a Android | C. Un runtime único para los dos juegos |
|---|---|---|---|
| A favor | Android, Vulkan, VU1 nativo y banco ya existen | PES6 ya juega en Mac | un arreglo sirve a los dos |
| En contra | hay que rearmar la capa específica del juego | renderer de Metal y optimización para teléfono desde cero | cada cambio puede romper `we8` |

**Elegida: A.** haveniiii pidió una copia separada del runtime, lo que descarta C por ahora. El VU1 idéntico la refuerza:
en el perfil de kilnan [K] el VU1 era el 61 % del hilo del juego en un M3, y es justo lo que `we8` ya tiene resuelto.

## 4. Cómo queda armado

```
PES6PS2/
├─ disc/pes6.iso              no entra en git
├─ third_party/PS2Recomp/     runtime propio, git aparte, rama pes6
├─ recomp/                    host y build, copiados de we8 y adaptados
│  ├─ overrides/pes6_*.cpp    todo lo que depende de direcciones de PES6
│  └─ android/                actividad, FLOW, manifiesto
├─ tools/                     banco y puertas, copiados de we8 cuando hagan falta
├─ docs/  build*/             build* no entra en git
```

- **Regla de separación:** lo específico del juego vive en `recomp/overrides/`. El runtime no recibe direcciones de PES6.
  Hoy `host_sdl3.cpp` tiene 23 líneas con direcciones de WE8 para FLOW [V]; en este clon pasan a una tabla del juego.
- **Traer mejoras de `we8`:** con `git fetch we8` y cherry-pick. Por eso no se renombran los símbolos `g_we8*`.
- **App aparte** [P]: `org.ps2recomp.pes6`, para convivir con `we8` en el teléfono sin tocar sus datos.
- **Licencias:** el runtime y kilnan son GPL-3.0; lo que se copie de kilnan conserva autoría, y si se distribuye el APK
  hay que ofrecer el código. `pes6decomp` no declara licencia: solo se consultan direcciones, no se copia código. Ni la
  ISO ni el código generado se publican.

## 5. Etapas y cuándo se da cada una por cerrada

1. **Arranque en Mac.** Extraer, recompilar las 22 imágenes sin red y enlazar el SDK. *Cierra* con un partido COM contra
   COM completo, sin funciones faltantes, con imagen y sonido, y `PS2X_VU1_HLE=1` contra `=0` sin diferencias visibles.
2. **Primer APK y medición.** *Cierra* con un partido entero en el Redmi y su perfil por hilos (EE, VU1, GS, IOP) a 50 y a
   60 Hz. Es el punto de decisión: dice cuánto falta de verdad.
3. **60 cuadros.** Modo de 60 Hz del disco con un cuadro por vblank, y las optimizaciones de `we8` que dependen del juego
   (espera del vblank, salto de dibujo si va tarde). *Cierra* con la vara de `we8`: sin ventanas bajo 55 en la ruta
   larga y con un partido jugado a mano.
4. **Adaptación.** FLOW con los 15 contextos leídos de la memoria de PES6, cruceta en todos los menús, editor, 20:9,
   cámaras lejanas, selector de ISO y guardados. *Cierra* comparando control por control con PES6PSP.
5. **Contenido.** Parches, liga chilena y online. Cada uno tendrá su propio diseño.

**Decisión asumida** [P]: la etapa 1 usa el ritmo original y los 60 cuadros llegan en la 3, para tener antes un partido
jugable. La medición a 60 Hz se adelanta a la 2 porque define el esfuerzo.

## 6. Cómo se comprueba

- Sin `-ffast-math` ni FMA en simulación. Los cambios del camino del juego pasan por huella de estado
  (`PS2X_STATE_HASH`) contra la versión anterior en Mac.
- Imagen: VU1 nativo contra el traducido, y capturas contra PCSX2 donde haya dudas.
- Teléfono: mismas reglas que `we8` (preflight, A/B alternado, máximo dos pasadas entre enfriamientos, parar a 80 °C o
  con batería bajo 60 %). Con `we8` en pausa, el teléfono y el Mac quedan para PES6PS2.

## 7. Riesgos

| Riesgo | Señal temprana | Respuesta |
|---|---|---|
| El código principal de PES6 pesa más que el de WE8 (ejecutable 35 % mayor) | perfil de la etapa 2 | reescrituras nativas de kilnan, sus atajos de memoria y el salto de dibujo |
| PES6 usa entradas del VU1 que el nativo no cubre | contador de programas en la etapa 1 | caen en la versión traducida, que da lo mismo más lento; se agregan una a una |
| El modo de 60 Hz altera menús, vídeos o audio | etapa 2 | se usa solo en partido o se queda en 50 |
| La base de kilnan (`e5636981`) y la nuestra difieren | conflictos al portar | se porta el conocimiento, no su parche de 1,7 MB |

## 8. Lo que queda a criterio de quien construye

Orden interno de cada etapa, nombres de archivos, qué scripts de `we8` se copian y cuándo, y crear el repositorio git
local de PES6PS2. Subirlo a GitHub se consulta antes.
