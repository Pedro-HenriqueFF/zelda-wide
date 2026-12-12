# Changelog

What changed for the player, newest first. Each entry is a milestone (a git tag `mN` marks it). Details of the current behaviour are in [docs/FEATURES.md](docs/FEATURES.md).

## 135
- File select, save file first: the three files sit in outlined boxes spread evenly over the frame (the heart cursor inside the box, which takes the heart's colour); up / down move, A chooses. A file that exists moves to the top alone with PLAY, DELETE and BACK in boxes under it (DELETE asks "YES / NO", NO first; the two boxes are the same size, side by side); an empty file opens the game's name registration as a centred screen with only that new file, shown bigger, and Start finishes it. The REGISTER and ELIMINATION lines are hidden, and the game's half-built screens between these menus are covered in black. Playing, registering and deleting all run the game's own code, so the saves are written by the game. `file_menu = off` in the settings file restores the original menu.
- A deleted save file (or a new one) takes its explored map with it: registering the same name again in that slot starts unexplored. This also holds for the game's own elimination screen.
- The NAME / LIFE text of the file select frame is no longer cut off at the bottom.
- Movies recorded before this version replay with the original file select (movie format version 3 marks the new one).

## 134
- Screen changes cost less: the hidden frames the game runs while the screen changes (and the neighbour screens' frames) no longer step through the game's two waits on the status register one instruction at a time. The result is identical, but the frame that crosses a border now takes much less time (it used to run over its 16.6 ms slot and show as a small hitch).
- Settings file: `<rom>.settings.txt` holds the start-up switches and 48 numbers (day length, night and dungeon brightness, Link's sight, clouds, maze mist, water reflections, the fade and seam beyond the map, the geography map's colours, controller dead zones, rumble, swapped A/B). It is read when the program starts and again every time you save it; `Delete` writes a template with every setting.
- New defaults (from your settings): the minimap starts in the geography style, the game starts in fullscreen, the land beyond the map fades over 0.25 screens, and the land-sea seam curve is 64 px wide.
- `--perf` also writes `<rom>.perf_frames.txt`: one row per frame (the game's own frame counter, Link's place, the camera, the buttons, timing), to tell an uneven game step from an uneven picture or timing.
- `vsync = on` in the settings file shows frames on the display's refresh (read at start; off by default).
- `PrintScreen` saves a screenshot of the window (written in the background: the game does not stop while it is saved).
- `--perf` also writes `<rom>.perf_spikes.txt`: every frame with more than 14 ms of work, or one that started late or early (a missed slot and its catch-up), with the frames since the last screen change and the split into game, bookkeeping, skips, render and the other stages.
- Movies store the settings they were recorded with (older movies still play).

## 133
- Code review of the controller and map work (no change you can see). A DualSense that is switched off and on again gets its light colour back at once.

## 124-132
- Game controllers: a PS5 DualSense (USB or Bluetooth), DualShock 4, Xbox and Switch pads work, and a pad that disconnects and reconnects is picked up again. Cross / Square = A, Circle / Triangle = B, Create = Select, Options = Start. L1 / R1 zoom (hold for continuous zoom, also `+` / `-`), L2 / R2 (or `Q` / `E`) switch the B item without opening the inventory, a touchpad tap changes the minimap style, L3 + R3 is fullscreen, and flicking the right stick toggles fog, lights, cloud shadows and water effects.
- Up / down and A move and choose in the file select and the CONTINUE / SAVE / RETRY screen (Select / Start still work).
- A DualSense rumbles when Link is hurt and its light follows his hearts (`--no-pad-effects` turns both off; Bluetooth needs a setting SDL applies at start, see the README).
- Map: minimap style 3 and a big map held with `M` (or the touchpad): the whole explored overworld as flat terrain colours, with the caves and dungeons you can see as black dots (secrets stay hidden after you open them). The big map hides the minimap and is off inside caves.
- `Delete` also writes `geo_dump.txt` (every screen's map squares, tile ids and palettes) for reports about map colours.

## 123
- Windows and Linux builds are published on the GitHub Releases page whenever a release tag `v<number>` is pushed (milestone tags `m<N>` publish nothing).
- Project reorganised (no change to the game): `src/` and `tests/` in folders by layer, a layering check, `docs/` for all documents, a patch script for code reviews, a fuzz test of the ROM loader.

## 121-122
- Input movies: `--record movie.zwm` writes what you pressed; `zelda-wide-replay` plays it back without a window and gives per-frame hashes of the game and the picture, so a change can be checked against the real game, a bug shown as exact 60 fps frames, and speed compared (docs/MOVIES.md; `tools/windows/win-record.ps1`, `tools/windows/win-replay.ps1`).
- Picture dumps of a replay show the window as seen (cave and inventory boxes, HUD, dim, save fade), at the recorded window height.
- Changelog, debugging guide, implementation notes (docs/INTERNALS.md), code review.

## 117-120
- Crossing a screen border keeps Link walking: his own two leg poses, his real speed, no standing-still frames; the small hitch at the change is gone.
- Neighbour screens (shadow games, `N`) are on by default; monsters that were already moving are no longer replaced by new spawn clouds after going back and forth between two screens.

## 113-116
- The world beyond the map's edge: fog instead of black, terrain repeated outwards, the sea with waves and reflections, a fade into the fog (`B` cycles three settings), hand-made rooms below the south border (optional `<rom>.beyond.txt`), `Delete` dumps for editing them.

## 110-112
- Max zoom with ~25 neighbour screens running at a steady 60 fps (Windows); fixed a crash at max zoom with shadows on; full code review.

## 95-109
- Neighbour screens keep running on the whole canvas (monsters, fairies, items, glow, weapons, bombs, armos), also through scrolls, caves, stairs and dungeon walks; Link's boomerang follows him across screens.
- Separate switches for water reflections (`End`) and waves (`Page Down`).

## 1-94
- Widescreen overworld, fog of war, camera and glide, HUD overlay and minimap, caves and menus in boxes, sword at every border, saving, water, clouds, day/night with dynamic lights, dungeon torches/water/doorways/smooth scrolls, mazes, no sprite flicker and no slowdown in crowded rooms, optional AVX2 build, Windows tooling. The per-milestone history of this range is in the git log and the zips.
