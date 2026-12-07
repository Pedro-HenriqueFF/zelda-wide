# Source layout

`src/` is split into folders by layer. A folder may only include the layers below it (`tools/check_layers.py` checks this on every `tools/check.sh` run):

| Folder | May include | What it is |
|---|---|---|
| `util/` | nothing | `parallel.h` (`par::forRange`, the thread pool), `perf.h` (`--perf` timers), `tuning.*` (the settings file: one table of keys, parser, template), `bmp.h` (24-bit BMP writer for the dumps) |
| `core/` | util | the emulator: no knowledge of Zelda, no SDL |
| `game/` | util | what is known about Zelda 1: RAM names, the overworld decoder, the world beyond the map |
| `shadow/` | core, game, util | the neighbour screens that keep running (shadow games) |
| `wide/` | core, game, shadow, util | the widescreen compositor |
| `app/` | everything | the frame driver, movies, the replay program and the SDL game window |

How each feature works inside (where / how / keys / tests, one section each): [INTERNALS.md](INTERNALS.md). What the player sees: [FEATURES.md](FEATURES.md).

## `src/core/`
- `cpu.*` 6502 core (official opcodes, NES has no decimal mode)
- `cart.*` iNES loader, MMC1 mapper, battery RAM
- `ppu.*` PPU: registers, scrolling, background/sprites, sprite-0 hit, NMI; also outputs the layers the compositor needs
- `nes.*` bus, controller, OAM DMA, frame loop; `Nes::cloneFrom` copies a running game (used by the shadow games, whose PPU is lite: no picture, only the sprite-0 hit)

## `src/game/`
- `world.*` overworld screen decoder (reads the ROM's layout/column/square tables)
- `zelda_ram.h` the game's RAM addresses, game modes and object-slot numbers used by the front-end and the compositor
- `beyond.*`, `beyond_default.cpp` the world beyond the map's edge: zones, fade, the room-file parser and the built-in rooms (no emulator)

## `src/shadow/`
- `shadow.*` the shadow games (`ShadowGame` = one copy of the game and its spin-up, `ShadowSet` = the ones around Link, the hand-off)

## `src/wide/`
- `widescreen.h` the compositor class; `widescreen_internal.h` constants and helpers shared by its files
- `widescreen.cpp` setup, zoom, frame composition (`render`); `widescreen_state.cpp` capture of the game state, the decoded-screen cache, fog discovery
- `widescreen_world.cpp` overworld drawing (fog, secret marks), the game's room and overhang, the death-scene fade
- `widescreen_tuning.cpp` `Widescreen::applyTuning` (settings numbers and switches reach the compositor)
- `widescreen_beyond.cpp` the band of tiles past the map, the room file, the edge dumps
- `widescreen_save.cpp` ROM patches (sword at borders, save-slot hearts), SAVE handling, the fog files (`<rom>.fog`)
- `widescreen_sprites.cpp` per-frame sprite fixes, sword-beam splash, Link's sprites; `widescreen_door.cpp` doorways and left-out sprites
- `widescreen_dungeon.cpp` the frozen monsters/items/lights/water of the last frame of play that dungeon transitions replay, and the dungeon water
- `widescreen_water.cpp` water reflections and waves (the per-pixel pass, the overworld water grid); `widescreen_water_apply.cpp` the water passes for the game's own picture, the cave backdrop's water and the debug dump
- `widescreen_light.cpp` which things glow, Link's sight, the dungeon torches; `lighting.*` the day clock and the lighting pass
- `clouds.*` the cloud shadows (shapes, drift, shading); `mist.*` the maze mist and haze
- `widescreen_hud.cpp` overlay HUD, minimap and thumbnails, cave/menu/game-over overlays
- `widescreen_glide.cpp` the glide between overworld screens; `widescreen_stairs.cpp` coming out of stairs on the square Link went in by
- `widescreen_shadow.cpp` draws the shadow games' sprites, glow and water reflections

## `src/app/`
- `session.*` one real frame as the front-end plays it, without SDL (input filter for SAVE AND QUIT, the game step with the scroll / menu skips and the glide, shadow games, the hotkey `Command`s, render)
- `gamepad.*` the game-controller mapping (`PadState` -> NES buttons, dead zone; no SDL; main.cpp fills the `PadState`, opens/releases the pad on hot-plug)
- `gamepad.*` also: trigger hysteresis, the right-stick flick detector, `HoldRepeat` (continuous zoom), the L3+R3 chord, `TapHold` (touchpad tap = minimap style, hold = peek)
- `menu_input.*` B-item cycling (L2/R2, Q/E commands) and cross + A in the file select and the CONTINUE screen (no SDL)
- `geomap.*` (in wide/) the terrain kinds of the geography map (groups, families, colours, squares; no emulator); `widescreen_geomap.cpp` bakes every screen's squares from its tiles, draws the whole-map picture (the peek and the style 3 minimap)
- `pad_feedback.*` rumble when health drops and the light colour from the hearts, worked out from RAM (no SDL; main.cpp carries it out)
- `movie.*` the input-movie file format (checked on loading, no SDL)
- `replay.*` + `replay_main.cpp` (`zelda-wide-replay`) plays a movie headless and hashes game and picture per frame, writes picture dumps
- `main.cpp` the SDL window (also draws the overlay pictures at window resolution), input, frame pacing, save files, `--record`

## `tests/`
- `core/test_core.cpp` CPU, MMC1, PPU, clone/lite PPU, shadow lifecycle on a mock game; `world/test_world.cpp` the screen decoder
- `wide/test_wide.cpp` runs the sections in `wide/test_wide_*.cpp` in order on a shared context (`common/test_wide_common.*`); later sections rely on state left by earlier ones
- `movie/test_movie.cpp` movie format, replay determinism and sensitivity on a tiny game, hash files, dumps (own fixture)

## `tools/`
- `check.sh` build + all tests + layering check + `main.cpp` syntax check (+ `--san`, `--zip N`); `check_layers.py` the layering rule above; `sdl_stub/` a fake `SDL.h` for the syntax check
- `review.sh` + `review_deadcode.py` strict warnings and dead-code candidates for the periodic code review; `ramcmp.py` RAM constants against the disassembly; `review-patch.sh` the patch of everything changed since a tag (for the review)
- `replay.sh` replays a folder of movies against their baselines; `sheet.py` contact sheets of video frames; `linux-update.sh` puts a milestone zip over the project folder
- `windows/` the PowerShell counterparts: `win-build.ps1`, `win-sdl.ps1` (prebuilt SDL2), `win-update.ps1`, `win-test.ps1`, `win-record.ps1`, `win-replay.ps1`, `win-review-patch.ps1`

## `docs/`
- `FEATURES.md`, `INTERNALS.md`, `ARCHITECTURE.md` (this file), `BUILDING.md`, `DEBUGGING.md`, `MOVIES.md`; `dev/` holds the working documents of the development sessions (`STATE.md`, `OPEN_ITEMS.md`, `verified-facts.md`); `images/` the screenshot
