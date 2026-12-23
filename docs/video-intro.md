# Video de introducción

El video (PSS: MPEG-2 640×320 a 30 fps y PCM estéreo de 48 kHz) lo reproduce el código original del juego
sobre el IPU del runtime. Se salta con cualquier botón, como en la consola. `PES6_MOVIES=0` lo omite; hay que
usarlo con las grabaciones de botones por cuadro (`PS2X_PAD_FRAMES`), que se hicieron sin video.

Había tres causas para que no se viera:

1. **Decodificador reemplazado.** El recompilador cambiaba 17 funciones de libmpeg/libipu por sustitutos que no
   decodifican. `VIDEO_STUB` (`recomp/build_overlays.py`) las deja con su código original.
2. **Decodificador sin CPU.** El hilo principal (prioridad 21) alimenta al decodificador (41). En la consola se
   bloquea leyendo el disco [kilnan]; aquí la lectura es inmediata. `movieLoopHook` (`pes6_game.cpp`) lo baja a 41
   mientras dura el video y limita cuánto tiempo del EE salta cada cesión.
3. **Imágenes que no llegaban al GS.** Con MTVU, los paquetes del canal GIF esperaban a la siguiente lista del VIF1, y
   en el video no hay ninguna. `mtvuFrameBoundary` los vacía tras un vblank completo sin VIF1.

Con la imagen ya en pantalla aparecieron cuatro defectos más:

4. **Cuadros sucios en parte de las imágenes.** Con menos de 32 bits en cola, `IPU_TOP` devolvía 0 y libmpeg lo leía como
   fin de fila. Ahora entrega los bits que hay, alineados a la izquierda y con BUSY, que es lo que libmpeg espera.
5. **Tartamudeo de 128 ms cada 5 s desde el segundo 27.** El tiempo que el IOP gasta en atender una RPC no se descontaba,
   así que el SPU2 corría un 2,6 % rápido y vaciaba su búfer. `runGrant` (`iop_emulator.cpp`) lo descuenta.
6. **47–50 vps en el teléfono.** El sprite del video declara una textura de 1024 filas que pisa el cuadro mostrado, y ese
   cuadro se bajaba a VRAM en cada imagen. `buildDrawBatch` la limita a las 512 que se leen.
7. **CPU del decodificador.** Cola de salida contigua, DMA por ráfagas y conversión de color vectorizable; mismas cuentas.

En pantalla se recortan las franjas negras del propio video y la imagen cubre todo sin estirarse
(`g_ps2xMovieRows`); en 20:9 se pierde cerca de un 16 % del alto.

En Android los botones se ocultan durante el video y cualquier toque lo salta.

Verificado el 2026-12-22:

- Mac: las primeras 700 imágenes coinciden con ffmpeg (ningún bloque de 16x16 con más de 12 niveles de diferencia media)
  y el sonido, con el disco durante los 90 s, con una sola alineación.
- Teléfono (2x, 1080): 60,0 vps en todo el video, audio a ~48,0 kHz y sin cortes de la cola, medido con los cinco arreglos.
