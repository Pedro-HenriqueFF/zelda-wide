# Changelog

What changed for the player, newest first. Each entry is a milestone (a git tag `mN` marks it). Details of the current behaviour are in [docs/FEATURES.md](docs/FEATURES.md).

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
