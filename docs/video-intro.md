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

En pantalla se recortan las franjas negras del propio video y la imagen cubre todo sin estirarse
(`g_ps2xMovieRows`); en 20:9 se pierde cerca de un 16 % del alto.

Verificado en el Mac el 2026-12-22: 60 vblanks/s durante todo el video, sonido igual al del disco (correlación 1,0 en
cuatro puntos entre los segundos 2 y 25, sin desfase), salto con botón y paso solo al título al terminar.
