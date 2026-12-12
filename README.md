# Zelda Wide

[![CI](https://github.com/Pedro-HenriqueFF/zelda-wide/actions/workflows/ci.yml/badge.svg)](https://github.com/Pedro-HenriqueFF/zelda-wide/actions/workflows/ci.yml)

A from-scratch NES emulator (6502, MMC1, PPU) with an SDL2 front-end, built to play *The Legend of Zelda* with a **widescreen overworld**,
**fog of war** and a lot of extra polish, because owning the renderer makes it possible. The game itself runs unmodified underneath.

![Zelda Wide](docs/images/screenshot.png)

> **You must supply your own ROM.** No game data is included or needed to build. Target ROM: `Legend of Zelda, The (U) (PRG0) [!].nes`.
> This is an unofficial fan project, not affiliated with or endorsed by Nintendo.

Current version: **milestone 135**. Windows and Linux builds of each release are on the [Releases](https://github.com/Pedro-HenriqueFF/zelda-wide/releases) page. Playable start to finish except for sound (not implemented).

## What it does

- **Widescreen overworld** decoded straight from the ROM around the game's own picture, with a Link-centred camera, zoom and a glide between screens (Link keeps walking, legs and all).
- **No black border:** mountains, trees and sea continue past the edge of the map and fade into the fog; the rooms below the map are hand-made (built in; an optional text file replaces them).
- **Fog of war** and a minimap: unexplored screens fade into the fog, hidden secrets of explored screens are hinted at. The minimap has four styles (`F8`): the game's grey map, screens seen in blue, a scaled-down picture of each screen, and a **simplified geography**: the whole explored map in flat terrain colours (water, ground and gray ground, sand, brown / green / gray walls, green / brown / gray trees and structures, graves, paths), with the caves and dungeons you can see as black dots (secret entrances stay hidden even after you open them). Hold `M` (or the touchpad) to **peek at the same map big** in the overworld (not inside caves); the minimap steps aside while you do, and Link shows on it as a blinking red dot.
- **Neighbour screens running** (on by default, `N` switches them off): monsters, fairies and items of the screens next to Link keep moving in the margins, glowing and glittering like on his own screen (every screen you can see, whatever the zoom). The overworld never stops: through scrolls, caves and stairs (and the walk into a dungeon), and what Link left (monsters, a dropped item, an armos that woke, a burning candle's glow) is still there when he comes back.
- **Atmosphere:** day/night cycle with dynamic light, cloud shadows, water reflections and waves, torches and water in dungeons, mist in the Lost Woods.
- **Quality of life:** transparent corner HUD, caves and the inventory in framed boxes, sword and sprites completed at the screen borders,
  smooth dungeon scrolling, no sprite flicker or slowdown in crowded rooms (the NES behaviour is one key away), saving with `F10`.
- The per-pixel effects run on several threads; the author's Windows PC holds about 60 fps even at the highest zoom.

Not implemented: audio, and widescreen caves/dungeons (they use the big centred picture). Every feature in detail: **[docs/FEATURES.md](docs/FEATURES.md)**.

## Quick start

You need a C++17 compiler, CMake and SDL2 (CMake downloads SDL2 itself if it is not installed).

```
# Linux / WSL
sudo apt install build-essential cmake libsdl2-dev
cmake -B build && cmake --build build -j
./build/zelda_wide /path/to/zelda.nes
```

On Windows run `powershell -ExecutionPolicy Bypass -File tools\windows\win-build.ps1`, then `build\Release\zelda_wide.exe path\to\zelda.nes`.
All the details (Visual Studio, MinGW, incremental updates, AVX2, prebuilt SDL2): **[docs/BUILDING.md](docs/BUILDING.md)**.

The game saves next to the ROM as `<romname>.sav` (and `<romname>.fog` for the explored map).

## Controls

| NES | Keyboard |
|-----|----------|
| D-pad | Arrow keys or WASD |
| A / B | X / Z |
| Start / Select | Enter / Tab (or Right Shift, Backspace) |

Game controllers work too, a PS5 DualSense included (USB or Bluetooth; DualShock 4, Xbox and Switch pads as well):

| Pad (PS5 names) | Function |
|-----------------|----------|
| Cross or Square | A (sword) |
| Circle or Triangle | B (item) |
| Create / Options | Select (the game's pause) / Start |
| D-pad or left stick | the cross |
| L1 / R1 | zoom - / + (hold for continuous zoom) |
| L2 / R2 | previous / next B item (keyboard: `Q` / `E`) |
| Touchpad: tap / hold | minimap style / the whole map while held (keyboard: hold `M`) |
| L3 + R3 (both stick clicks) | fullscreen |
| Right stick, flicked up / right / down / left | fog / day-night and lights / cloud shadows / water effects |

A DualSense also **rumbles when Link is hurt** and its **light follows his hearts** (green, yellow, red; calm blue outside the game); `--no-pad-effects` turns both off. Over Bluetooth this needs SDL's extended reports, which the game switches on at start: other programs that read the pad the old way may then see odd buttons until you switch the pad off and on again (USB is unaffected; `--no-pad-effects` leaves the pad alone). The console line printed when the pad opens says whether it is wired and whether rumble and light are available. A pad that disconnects and reconnects is picked up again; the console prints the name of the pad in use.

On the **file select** you pick a save file first: the three files sit in outlined boxes spread evenly over the frame, and the box under the heart cursor takes the heart's colour. Up / down (or Select) move the cursor, A (or Start) chooses. A file that exists moves to the top alone with PLAY, DELETE and BACK in boxes under it (DELETE asks again with YES / NO; NO is preselected); an empty file goes straight to the name registration, a centred screen with only that new file shown bigger, and Start finishes it. The game's own REGISTER and ELIMINATION lines are hidden (`file_menu = off` in the settings file brings the original menu back). On the **CONTINUE / SAVE / RETRY** screen up / down move the cursor and A chooses (Select / Start still work). With the inventory open, Select asks SAVE AND QUIT.

| Key | Function |
|-----|----------|
| `F1` | day/night cycle and lights |
| `F2` | fog of war (off = reveal the map) |
| `B` | how far the world beyond the map reaches (3 fade settings; default land 0.25 + sea 3.5 screens) |
| `F3` | widescreen on/off |
| `Q` / `E` | previous / next B item |
| `F4` / `+` / `-` | zoom (hold `+` / `-` for continuous zoom) |
| `F5` | reset the game |
| `F6` | big/small caves and dungeons |
| `F7` | HUD overlay on/off |
| `F8` | minimap style (grey / blue / picture / geography) |
| `F9` | caves in a box |
| `F10` | save the game (also SELECT in the inventory) |
| `F11` | fullscreen |
| `F12` | cloud shadows |
| `End` / `Page Down` | water reflections / water waves |
| `N` | neighbour screens running on/off (default on) |
| `Insert` | the NES's own sprite limits and slowdown on/off |
| `` ` `` | fast-forward while held |

`PrintScreen` saves the window as a BMP (`screenshot_<date>_<time>.bmp`). Settings (start-up switches, light, clouds, water, map colours, controller numbers) live in an optional `<rom>.settings.txt` that is read again whenever you save it; `Delete` writes a template with every setting, its default and range (see [FEATURES.md](docs/FEATURES.md), *Settings file*).

More keys (debug dumps with `Home`, `Page Up` and `Delete`) and the command line options (`--no-wide`, `--no-fog`, `--no-pad-effects`, `--trace`, `--perf`, `--record`) are in [FEATURES.md](docs/FEATURES.md) and [docs/DEBUGGING.md](docs/DEBUGGING.md). What changed in each version: [CHANGELOG.md](CHANGELOG.md).

## Input movies

`zelda_wide --record movie.zwm zelda.nes` records what you press (and the hotkeys) frame by frame, together with the save file the run started from: a few KB per minute, no ROM inside. `zelda-wide-replay zelda.nes movie.zwm --out movie.hashes` plays it back without a window and writes a hash of the game and of the picture for every frame; after a change, `--compare movie.hashes` says "IDENTICAL" or names the first frame that differs, and `--dump 100-160 dir` writes those pictures. `tools\windows\win-record.ps1` records into `movies\`; `tools\windows\win-replay.ps1` / `tools/replay.sh` replay a whole folder against its baselines. Step by step: [docs/MOVIES.md](docs/MOVIES.md).

## Tests

No ROM or SDL needed: the tests run on a synthetic ROM.

```
cmake -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

On Windows `tools\windows\win-test.ps1` runs them and names the crashing section if there is one. `tools/check.sh` (Linux/WSL) is the fast development loop
(incremental build, all tests, sanitizer mode with `--san`); `tools/linux-update.sh` and `tools\windows\win-update.ps1` update the folder from a new zip without rebuilding everything.

## Project layout

```
src/        by layer: util/ (threads, timers), core/ (the emulator), game/ (what is known about Zelda 1), shadow/ (neighbour screens),
            wide/ (the widescreen compositor), app/ (frame driver, input movies, headless replay, the SDL window)
tests/      headless tests: core/, world/, wide/ (compositor on a synthetic ROM), movie/
tools/      check.sh (build + tests), review and replay scripts, windows/ (PowerShell build, update, test, movie scripts)
docs/       FEATURES.md, BUILDING.md, ARCHITECTURE.md (file map), INTERNALS.md (how each feature is built), DEBUGGING.md, MOVIES.md, dev/ (working documents), images/
```

A file-by-file map is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Contributions are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

## How this was made

This project was written with **Claude** (Anthropic's AI assistant), in conversation, on the **free plan**, using mostly **Claude Sonnet 5.5** on High/Medium
effort. The author directed the work, tested every change on the real game and reported what looked or behaved wrong; Claude wrote the code, the tests and the
documentation. The automated tests in `tests/` check the behaviour, but expect rough edges.

## Acknowledgments

- The research into how the game works relies on the excellent public disassembly
  [aldonunez/zelda1-disassembly](https://github.com/aldonunez/zelda1-disassembly).
- [SDL2](https://www.libsdl.org/) for window, input and rendering.
- *The Legend of Zelda* is a trademark and copyright of Nintendo. This project contains no Nintendo code or data.

## License

[MIT](LICENSE) for the code in this repository. The game itself is not covered and not included.
