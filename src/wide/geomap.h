// The "geography" map of the overworld (minimap style 3 and the full-map peek): every screen is 16 x 11 squares (2 x 2 tiles
// each), every square one terrain class with a flat colour, instead of a blurred miniature of the picture. Water, paths over water
// and entrances have fixed colours; the others keep the screen's real palette colour, so brown and white mountains stay different.
// No emulator in here: the compositor feeds it tile ids and colours (tests do the same by hand).
#pragma once
#include <cstdint>

namespace geomap {

enum Cls : uint8_t { kGround, kWater, kRock, kTrees, kSand, kGrave, kPath, kEntrance, kClasses };

constexpr int kSqCols = 16, kSqRows = 11;                  // one screen: 32 x 22 tiles
constexpr uint32_t kWaterColor = 0xFF2038EC, kPathColor = 0xFFC8B070, kEntranceColor = 0xFFFCFCFC;

struct Cell { uint32_t rgb = 0xFF000000; uint8_t cls = kGround; };
struct Room { Cell sq[kSqRows][kSqCols]; };

// The class of a tile id (ids from the disassembly and the user's dumps: verified-facts sections 3 and 13). Unknown ids are ground.
Cls classOf(uint8_t tile);
// The tiles the game warps through on the overworld: $24 (black cave mouth), $88, $70-$73 (stairs) (`HandleWarpOW`, Z_05.asm 7350-7356).
bool isEntranceTile(uint8_t tile);

// One square from its four tiles and their mean palette colours (0xFFRRGGBB): an entrance if two or more tiles are entrance tiles,
// else the commonest class (a tie goes to water, rock, trees, sand, graves, paths, then ground).
Cell squareOf(const uint8_t tile[4], const uint32_t color[4]);

// A screen as w x h cells (w <= 16, h <= 11): each cell takes the commonest class of the squares under it, an entrance wins.
void downsample(const Room& room, int w, int h, Cell* out);

}  // namespace geomap
