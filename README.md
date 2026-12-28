<p align="center">
  <img src="docs/img/icon.png" width="128" alt="PES6 icon">
</p>

<h1 align="center">Pes 6 Ps2-Android</h1>

<p align="center">
  <b>Pro Evolution Soccer 6 (PS2), running natively on Android. No emulator.<br>2026 squads built in.</b>
</p>

<p align="center">
  Needs your own disc image: <b><code>SLES-54203</code></b> (PS2, Europe)
</p>

<p align="center">
  <a href="../../releases/latest"><b>⬇ Download Pes6-26.apk</b></a>
</p>

<p align="center">
  <img src="docs/img/match.jpg" width="49%" alt="A match with the 2026 squads and touch controls">
  <img src="docs/img/menu.jpg" width="49%" alt="The start menu, with the PES 2026 switch">
  <img src="docs/img/match-clean.jpg" width="49%" alt="Manchester City vs Arsenal, 2026 squads, touch controls hidden">
  <img src="docs/img/match-2006.jpg" width="49%" alt="Barcelona vs Milan, original 2006 squads, touch controls hidden">
</p>

---

## What you need

| | |
|---|---|
| **Phone** | 64-bit ARM, Android 10 or newer, Vulkan 1.1 |
| **Game** | Your own `SLES-54203` ISO: the original disc, unmodified, as an uncompressed `.iso` |
| **Free space** | Twice the size of your ISO, plus about 300 MB. The app checks before copying |

Other regions, patched discs and compressed files do not work. The app tells you what is wrong with the file.

## Install

1. Download `Pes6-26.apk` from [**Releases**](../../releases/latest) and open it. Android may ask you to allow installs from your browser or files app.
2. Put your ISO on the phone.
3. Open **Pes6 26**, tap **Play**, choose the ISO and wait for the copy to finish. This happens only once.

**Updating:** install the new version over the old one. Do not uninstall first: uninstalling deletes your saves.

## Features

- **The PS2 game**, with its own modes and saves.
- **PES 2026:** updated squads, faces and kits. One switch in the start menu goes back to the original game.
- **Touch controls** you can move and resize. The buttons change with the play: attack, defence, set pieces.
- **Controllers:** touch controls hide when one connects and come back when it disconnects.
- **Widescreen, HD text** and three camera distances.
- **Resolution setting:** x2 is the default. Try x1 if your phone struggles; x4 is too heavy for the phone we tested.
- **App menus in Spanish and English**, following the phone's language. The game's own menus stay as they are on your disc.

## Online

Open **NETWORK** in the game's main menu.

- **Play a friend:** create a match and share the code.
- **Play anyone:** join one of three public rooms, up to 16 players each, and challenge someone.
- **Who you can play:** only people with the same app version and the same PES 2026 switch, on or off.
- **Pauses:** three per player and match, up to 70 seconds each. They start when the ball goes out of play.
- **Touch menu:** the online menu works by touch or with a controller.
- **Your record:** wins, goals, best streak and last five matches.
- **After the match:** rematch if both accept, today's series, match details and ping.
- **Mute** anyone who keeps challenging you.

Matches connect the two phones directly when the network allows it, and go through the server when it does not.

## Status

This is a beta. Full matches run, locally and online.

- **Tested most on** a Redmi with Snapdragon 685. Other phones need more testing.
- **Online:** some matches may still cut out. We are looking into it.
- **Master League:** saving and loading work, but a full season has not been tested.
- **2026 squads:** some kits and players are not finished.

Found a problem? Use **Send feedback** in the start menu.

## Privacy

- **On start**, the app asks our server whether your version is still active and whether there is a newer one.
- **Logs are optional.** The app asks once, and you can turn them off or delete them from the settings wheel, under **LOGS**. They cover errors, performance, connection quality and phone model.
- **Feedback and logs** are deleted after 30 days.
- **In a direct online match**, your phone and your opponent's see each other's IP address.

## How it works

The game's PS2 code is translated ahead of time to native ARM64 code. A runtime replaces the console around it: graphics (Vulkan), audio, memory card and network.

<details>
<summary><b>Building from source</b></summary>

<br>

You need your own copy of the game. The runtime goes in `third_party/PS2Recomp` and elfio in `third_party/elfio`; neither is part of this repository.

- `recomp/build.sh <ISO>` prepares the disc and builds the desktop version.
- `tools/android_apk.sh` packages the Android one. With `--mod` it adds the 2026 squads, a file that is not in this repository.
- Generated code never goes into git.

To use your own server, run `server/salas.py` and `server/registros.py`, and set its address in `Pes6Activity.java` and `recomp/android/assets/registros.txt`. The addresses in this repository are examples.

Notes on each part are in `docs/`, in Spanish.

</details>

## Credits

- **[PS2Recomp](https://github.com/ran-j/PS2Recomp)** by ran-j and contributors: the recompiler and runtime this port grew from.
- **[pes6-recomp](https://github.com/kilnan/pes6-recomp)** by kilnan: camera, font and data formats.
- **PES6 HD Text:** Mod PES6 HD Text Original creado por PityCharly.
- **Port** by haveniiii.

## Legal

The APK does not include the game: everyone needs their own copy. This repository contains no PES6 executables, data, audio or textures. The APK does include the 2026 squads; the names, photos, crests and kits in them belong to their owners. Pro Evolution Soccer is a trademark of Konami. This project is not affiliated with Konami or Sony.

Licensed under the **GNU GPL-3.0** (`LICENSE`), like PS2Recomp and pes6-recomp. The HD text font has its own license in `recomp/fonts`.
