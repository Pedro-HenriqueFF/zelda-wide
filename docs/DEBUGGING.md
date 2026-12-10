# Debugging and bug reports

Everything the program can tell you about itself, and what to send with a bug report. Never attach the ROM.

## Command line

| Option | What it does |
|---|---|
| `--trace` | prints the game mode, scene and decisions per frame (`[trace] ...` lines); redirect to a file for a report |
| `--perf` | time per stage in the window title and in `<rom>.perf.txt` (render, world, water, light, shadows, screen-change timing); frames over 14 ms of work, or late / early ones, go to `<rom>.perf_spikes.txt`; every frame is a CSV row in `<rom>.perf_frames.txt` (game frame counter, Link, camera, buttons, timing; up to 40000 rows); send both for a stutter. The slow frames go to the spikes file with the frames since the last screen change and the stage split: send it for hitches |
| `--verify` | on each screen change prints `[verify] screen $NN: x/y tiles differ from the game's live screen`: the ROM decoder against what the game laid out (a screen that differs a lot is shown as the game's own picture) |
| `--record movie.zwm` | records the input of the run (see MOVIES.md) |
| `--no-wide`, `--no-fog` | switch the widescreen / the fog off for comparison |
| `--no-pad-effects` | no rumble and no light colour on the controller |

Environment: `ZW_THREADS=n` limits the worker threads (1 = single thread, the easiest to reason about).

## Dump keys (files are written to the folder the program was started from)

| Key | File | Use it for |
|---|---|---|
| `Home` | `water_debug.txt` | water reflections wrong or missing: tile ids/flags of the screen, Link's data, grid totals |
| `Page Up` | `shadow_debug.txt` | neighbour monsters wrong: state of every shadow, hand-off counters, the last 80 lifecycle events |
| `Delete` | `edge_dump.txt`, `squares.txt`, `squares_sheet.bmp`, `beyond_builtin.txt`, `geo_dump.txt` (every screen's map squares: kind letter and tile ids, the palettes, the entrance type) | the world beyond the map: border screens, the game's squares, the built-in rooms as an editable file |

`PrintScreen` saves the window as `screenshot_<date>_<time>.bmp`. `Delete` also writes `<rom>.settings.txt` (the template of every setting) when you have none, else `settings_current.txt`.

Press the key right while the problem is on screen (a screen change or a scroll moves on within a second).

## Other switches that help to narrow a problem down

`N` shadow games, `End` / `Page Down` water reflections / waves, `F1` day/night and lights, `F2` fog, `F3` widescreen, `F9` cave boxes, `F12` clouds, `B` fade of the world beyond the map, `Insert` the NES limits (sprite flicker and slowdown). If turning one off makes the problem go away, say so in the report.

## Input movies

`--record movie.zwm` records the input of a run; `zelda-wide-replay` plays it back without a window and hashes the game and the picture of every frame, or writes any frames as pictures. How to use it, step by step: [MOVIES.md](MOVIES.md).

## What to put in a bug report

1. The version (the README's "Current version" line, or the commit) and the OS / how you built it.
2. Where it happens (screen number in the window title, caves, dungeon level) and the zoom level.
3. A movie of it (`--record`) with the frame numbers, or a 60 fps video or a screenshot, and the output of `--trace` if it is a flicker or a one-frame glitch.
4. The matching dump file from the table above, if there is one.
5. Whether it also happens with `ZW_THREADS=1`, and which switch above changes it.
