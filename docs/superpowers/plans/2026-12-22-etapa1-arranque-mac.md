# Etapa 1: PES6 PS2 arranca y juega un partido en Mac

> Ejecución: nativa, en la misma sesión y tarea por tarea (superpowers:executing-plans). Marcar cada paso al cerrarlo.

**Meta:** `build/cmake/pes6` arranca desde la ISO, muestra los menús y juega un partido COM contra COM completo.

**Arquitectura:** el pipeline de `we8` (extraer, analizar, recompilar residente y overlays, enlazar con el runtime) con
la capa del juego reescrita para SLES-54203. El runtime es el clon propio, rama `pes6`.

**Spec:** `docs/superpowers/specs/2026-12-22-port-pes6-ps2-design.md`

## Restricciones

- Nada de `we8` se modifica; se copia de su commit `3f081dd`.
- Direcciones de PES6 solo en `recomp/`, nunca en el runtime. No se renombran los símbolos `g_we8*` del runtime.
- Sin `-ffast-math` ni FMA nuevo en simulación.
- Git nunca incluye `disc/`, `build*/`, `referencias/`, `third_party/`, ISO, AFS, ELF, estados ni capturas del juego.
- De kilnan (GPL-3.0) se copia con autoría. `pes6decomp` no se usa.

## Datos fijados

| Dato | Valor |
|---|---|
| ELF | `SLES_542.03`, SHA-1 `ea3bad52bcc53acc5f007d0d286644245946260c`, base `0x100000`, entrada `0x100008` |
| Overlays | `OVER.AFS`, SHA-1 `14c351d2805b2072887ea4b044af92419f03bd6d`, 37 entradas MWo3, ids únicos |
| Cabecera MWo3 | `0x40`; `text` cuenta desde `load+0x40`; el código real empieza en `load+0x80` |
| Solo datos (texto todo ceros) | 11: 2 gameanime2_dummy, 3 leagueWork, 28 a 34 realcondition*, 37 dlheaparea, 39 filelist (carga en `0x03000000`) |
| Red, no se recompilan | 4 netlib, 21 lobby, 24 connect, 26 https |
| Carga de overlay | `0x1FCEE0(a0 = cabecera, a1 = offset del BSS)` |
| Kernel | `0x10F5C8` (busca patrones en la BIOS) devuelve 0; `0x10E1C8` (busca "dev9") devuelve -1 |

## Qué vigilar

- ISO equivocada o cortada: la extracción falla nombrando el archivo y el SHA, sin dejar un build a medias.
- Overlay de solo datos: se activa, desaloja a los que pisa y no detiene el juego.
- Entrar a un modo de red: mensaje claro en el log, sin ejecutar código de otro overlay.
- Volver de un partido al menú y jugar otro: los overlays que comparten ranura se recargan bien.
- Tarjeta de memoria ausente o vacía: el juego llega igual al menú.

---

### Tarea 1: proyecto, extracción y mapa de overlays

**Archivos:** `.gitignore`, `tools/{afs,ovl,extract_disc}.py`, `recomp/build_overlays.py`, `recomp/elf_config.py` (era
`slus_config.py`), `tests/`.

**Produce:** `build/disc/{SLES_542.03,manifest.json,ovl/*.elf}`; cada entrada del manifiesto lleva `code_off` (offset
desde `load` de la primera instrucción, o `null` si es solo datos) y `recompile` (bool).

- [ ] Prueba: con un overlay sintético relleno hasta `0x80`, `code_off == 0x80`; con texto en ceros, `None` y
      `recompile == False`; `netlib.ovl` da `recompile == False`.
- [ ] Prueba: `plan_jobs` arranca el código en `load + code_off`, y `images_cpp` declara una imagen vacía por cada overlay
      no recompilado dentro de la RAM.
- [ ] Adaptar los scripts hasta que pasen, junto con las pruebas heredadas.
- [ ] Extraer la ISO real: 37 overlays, 22 recompilados.
- [ ] Commit.

### Tarea 2: herramientas y código generado

- [ ] Compilar `ps2_analyzer` y `ps2_recomp` del clon en `build/tools`.
- [ ] `recomp/build.sh` genera `build/recomp/{output,ovl}` sin errores del recompilador.
- [ ] Contrastar los inicios de función con los que nombra kilnan (`docs/function_names.tsv`): los que falten se explican o
      se agregan. Un inicio que falta es un cuelgue futuro.
- [ ] Commit de scripts y del resumen de números.

### Tarea 3: capa del juego y enlace

**Archivos:** `recomp/overrides/{pes6_game,pes6_overlays}.{cpp,h}`, `recomp/main.cpp`, `recomp/CMakeLists.txt`.

- [ ] Ubicar en PES6 las funciones del SDK que `we8` enlaza a mano, por coincidencia de código con WE8 (mismas librerías,
      direcciones enmascaradas); contrastar con `sdk_extra_bindings.txt` de kilnan. Cada una con coincidencia única.
- [ ] Prueba C++ del gestor de overlays: imagen vacía desaloja y no registra nada.
- [ ] `pes6` compila y enlaza.
- [ ] Commit.

### Tarea 4: arranque hasta el menú

- [ ] Correr y seguir `[missing function]`, SIF, CD y tarjeta hasta ver el título; cada fallo por causa raíz.
- [ ] Captura del título y del menú principal, y `activate` de `bootset`, `title` y `select` en el log.
- [ ] Commit por cada causa cerrada.

### Tarea 5: partido completo

- [ ] Guion de mando que llega a un partido COM contra COM.
- [ ] Partido completo sin funciones faltantes, con sonido, y vuelta al menú; un segundo partido.
- [ ] `PS2X_VU1_HLE=1` contra `=0`: contador de programas sin versión nativa y capturas comparadas.
- [ ] Números de vps en Mac y lista de fallos vistos en `docs/`. Commit.
