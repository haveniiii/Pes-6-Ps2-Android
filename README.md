<p align="center">
  <img src="docs/img/icon.png" width="128" alt="PES6 icon">
</p>

<h1 align="center">Pes 6 Ps2-Android</h1>

<p align="center">
  <b>Pro Evolution Soccer 6 (PS2), running natively on Android — no emulator.<br>2026 squads built in.</b>
</p>

<p align="center">
  <a href="../../releases/latest"><b>⬇ Download the APK</b></a> · bring your own PES6 ISO
</p>

<p align="center">
  <img src="docs/img/match.jpg" width="49%" alt="A match">
  <img src="docs/img/menu.jpg" width="49%" alt="The start menu">
</p>

---

## Features

- **The PS2 game:** the console version, with real saves.
- **PES 2026:** updated squads, faces and kits built in. One switch in the start menu goes back to the original game.
- **Sharp picture:** renders at twice the PS2 resolution by default, with x1 and x4 in the settings.
- **Made for a phone:** touch controls you can move and resize, widescreen, HD text and a clean match HUD.
- **Controllers:** touch controls hide when a controller connects and come back when it disconnects.
- **Online:** public rooms or a private code, with matches played directly between phones when the network allows it.
  You only see players with the same choice of squads, so both phones load the same match.
- **Spanish and English** app menus, chosen from the phone's language.
- **New version notice:** on start, the app says when there is a newer version and links to it. You can close it and keep playing.
- **Feedback from the app:** comments are kept without internet and sent later.

## Status

This is a test version. Full matches run, locally and online. On a Redmi Note 13 4G, a full local match at x2 averaged
59.5 fps, with drops in the heaviest moments. Other phones, longer online sessions and Master League still need testing. The 2026 squads are
still in progress: some kits and players are not finished.

## How it works

- **Static recompilation:** the game's PS2 code is translated ahead of time to native ARM64. It is not emulated.
- **System layer:** a runtime that replaces the PS2's system, graphics (Vulkan), audio, memory card and network.
- **Your own copy:** the APK does not include the ISO. On first launch you choose yours and the app checks and copies it.
- **Online:** a small lobby server introduces the players, and relays the match only when a direct path fails.

## Getting started

1. Download the APK from [**Releases**](../../releases/latest) and install it.
2. Put your PES6 ISO (PS2, Europe, `SLES-54203`) on the phone.
3. Open **Pes2026**, tap **Jugar** (**Play**), choose the file and wait until it is ready.

You need a 64-bit ARM phone with Android 10 or newer, Vulkan and room for a copy of the disc. New versions install over
the old one and keep your saves.

## Building

You need your own copy of the game. The runtime goes in `third_party/PS2Recomp` and elfio in `third_party/elfio`; neither
is part of this repository. `recomp/build.sh <ISO>` prepares the disc and builds the desktop version.
`tools/android_apk.sh` packages the Android one; with `--mod` it adds the 2026 squads, a file that is not in this repository. Generated code never goes into git.

The online and feedback addresses in this repository are examples (`servidor.example`). To use your own server, run
`server/salas.py` and `server/registros.py`, and set its address in `Pes6Activity.java` and `recomp/android/assets/registros.txt`.

Notes on each part are in `docs/`, in Spanish.

## Credits

- **[PS2Recomp](https://github.com/ran-j/PS2Recomp)** by ran-j and contributors: the recompiler and runtime this port grew from.
- **[pes6-recomp](https://github.com/kilnan/pes6-recomp)** by kilnan: camera, font and data formats.
- **PES6 HD Text:** Mod PES6 HD Text Original creado por PityCharly.
- **Port** by Haveni.

## Legal

This repository contains no PES6 executables, data, audio or textures. The APK does not include the ISO: everyone needs
their own copy of the game. It does include the 2026 squads; names, photos, crests and kits in them belong to their owners. Pro Evolution Soccer is a trademark of Konami. This project is not affiliated with
Konami or Sony.

Licensed under the **GNU GPL-3.0** (`LICENSE`), like PS2Recomp and pes6-recomp. The HD text font has its own license in
`recomp/fonts`.
