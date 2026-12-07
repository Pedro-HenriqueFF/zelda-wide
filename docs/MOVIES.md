# Input movies: record, replay, compare

A movie (`.zwm`) is a small file with every button you pressed, frame by frame, plus the hotkeys that change the game or the picture, the window's shape and a copy of the `.sav` / `.fog` / `.beyond.txt` the run started with. It holds no ROM data (but it does hold your save). The game is deterministic, so the same movie on the same ROM always gives the same game and picture. `zelda-wide-replay` plays a movie without a window and writes a **hash** (a short fingerprint) of the game's memory and of the picture for every frame. Two runs with the same hashes played identically.

What this is for:
- **Did my change break something?** Replay your movies before and after a change; "IDENTICAL" means nothing they reach has changed, "DIFFERENT" names the first frame that did.
- **Showing a bug exactly:** replay the movie and dump the frames around the bug as lossless 60 fps pictures.
- **Comparing speed:** the same movie always does the same work, so replay times are comparable.

The commands below are PowerShell, run in the project folder (`C:\Projects\Claude\zelda-wide`). `$rom` is just a shortcut for your ROM's path; on Linux use `tools/replay.sh` and the same program options.

```
$rom = "C:\path\to\zelda.nes"
```

## 0. Build once

`tools\windows\win-build.ps1` builds both programs: `build\Release\zelda_wide.exe` (the game) and `build\Release\zelda-wide-replay.exe` (the replay).

## 1. Record a movie

```
powershell -ExecutionPolicy Bypass -File tools\windows\win-record.ps1 -Rom $rom -Name border-walk
```

This starts the game and writes `movies\border-walk.zwm` (the folder is created). Play, then close the window; the console says `Movie of N frames written`. The file is also saved every 10 seconds. The same without the script: `build\Release\zelda_wide.exe --record movies\border-walk.zwm $rom`.

- A movie starts at the title screen, so the keys you press to load your file are part of it. Do only what you want to test; 30-90 seconds is plenty.
- If you edit `<rom>.beyond.txt` while recording, that is not recorded. The same goes for `<rom>.settings.txt`: the movie stores the settings text it started with, and changes made while recording are ignored (the program says so).

## 2. Check that it replays the same

```
build\Release\zelda-wide-replay.exe $rom movies\border-walk.zwm
build\Release\zelda-wide-replay.exe $rom movies\border-walk.zwm
```

Each prints `replayed N frames in X s, digest ...`. The two digests must be equal. If they are not, something in the game is not deterministic: tell me, with the movie.

## 3. Write the baseline (the "before")

```
build\Release\zelda-wide-replay.exe $rom movies\border-walk.zwm --out movies\border-walk.hashes
```

Or for every movie in `movies\` at once (movies without a baseline get one): `powershell -ExecutionPolicy Bypass -File tools\windows\win-replay.ps1 -Rom $rom`.

## 4. After a change: compare

```
powershell -ExecutionPolicy Bypass -File tools\windows\win-replay.ps1 -Rom $rom
```

| Output | Meaning |
|---|---|
| `ok  border-walk.zwm` | game and picture identical in every frame |
| `FAILED ... the game's memory first differs at frame 812` | the game itself played differently from there (RAM or save RAM changed) |
| `FAILED ... the picture first differs at frame 812` (and no "memory" part) | only the drawing changed |
| `... the baseline has 3600 frames, this run 3000` | the movie or the baseline is not the one the other was made from |
| `this movie was recorded on another ROM` | a movie only replays on the ROM it was recorded on |

Frames are counted from 1. To look at the difference: `build\Release\zelda-wide-replay.exe $rom movies\border-walk.zwm --dump 800-830 dumps\walk` writes `dumps\walk\f_0800.bmp` ... (the folder is created; `tools/sheet.py` reads them). The pictures show the window as you saw it: the game picture with the cave and inventory boxes, the HUD, the dim and the save fade on top, at the window height recorded in the movie (at most 1080; 720 for movies recorded before this was stored). `--height 540` makes smaller files, `--canvas-only` writes the compositor's raw canvas instead (no boxes or HUD: those are drawn on top of it by the game window). It is a software redraw of what the window shows, so smoothed pieces can differ by a pixel or two. If the change is what you wanted, write new baselines: `tools\windows\win-replay.ps1 -Rom $rom -Rebase`.

## 5. Bug reports

Record a movie of the bug (start it as close to the bug as the title screen allows), note the frame number from `--dump` pictures, and send the movie, the dumped frames (zip the folder) and the `--trace` text. That is exact: no video compression, no 48 fps.

## 6. A good set of movies (one each, 30-90 s)

| Name | What to do |
|---|---|
| `border-walk` | walk across several screen borders in different directions |
| `cave-stairs` | go into a cave, stairs and out again; open the inventory |
| `dungeon` | scroll through dungeon rooms, doorways, a water room |
| `water-night` | the lake, the long ladder; press `T` until night, use the candle |
| `monsters` | stand where several screens are on the canvas; fight; boomerang across a border |
| `max-zoom` | `F4` to the widest zoom; walk; compare replay times between versions |

## 7. All the options

| Command | What it does |
|---|---|
| `zelda_wide.exe --record FILE.zwm ROM` | play and record |
| `zelda-wide-replay ROM FILE.zwm` | replay, print the digest |
| `... --out FILE.hashes` | write the per-frame hashes |
| `... --compare FILE.hashes` | compare with them: exit code 0 identical, 1 different, 2 error |
| `... --dump 800-830 DIR [--height N] [--canvas-only]` | write pictures of frames 800 to 830 (`DIR` is created): the window with boxes and HUD, `N` pixels high, or the raw canvas |
| `zelda-wide-replay --info FILE.zwm` | what the movie holds (frames, length, thread count, ...) |
| `tools\windows\win-record.ps1 -Rom ROM -Name NAME` | record into `movies\NAME.zwm` |
| `tools\windows\win-replay.ps1 -Rom ROM [-Dir movies] [-Rebase]` | replay a folder against the baselines |

## Good to know

- The hashes cover the canvas and the overlay pieces (boxes, HUD, mist) but not the window's size or the save fade, so a baseline stays valid when you change the dump options or replay a movie on another PC.
- Replay never changes your ROM, your `.sav` or your `.fog`: it plays from the copies in the movie.
- The neighbour screens' spin-up speed depends on the number of cores; the movie stores the recording machine's, so the replay agrees on any PC.
- After a change that alters the game on purpose (the monster hand-off, say), the movie's later frames differ from the first difference on: look at that frame, then write new baselines.
- `movies\`, `*.zwm` and `*.hashes` are in `.gitignore` (they contain your save file).
