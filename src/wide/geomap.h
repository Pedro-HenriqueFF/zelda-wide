// The "geography" map of the overworld (minimap style 3 and the full-map peek: one picture, the minimap is the big map smaller).
// Every square of a screen (16 x 11 per screen, 2 x 2 tiles each) gets ONE terrain kind and every kind one flat colour: no
// averaging, so a curved green wall is the same green as a straight one. What a tile is comes from its id (ground, walls, trees,
// water ...; every other tile that is not blank is a "structure": a statue, a bush, a shore ...), which family it belongs to
// (green / brown / gray / blue) from the hue of its palette colours. No emulator in here: the compositor feeds in tile ids and
// NES colour numbers (the tests do it by hand).
#pragma once
#include <cstdint>

namespace geomap {

enum Kind : uint8_t { kGround, kGrayGround, kSand, kWater, kPath, kBrownWall, kGreenWall, kGrayWall, kGreenTree, kBrownTree, kGrayTree, kGrave, kEntrance, kKinds };

constexpr int kSqCols = 16, kSqRows = 11;                       // one screen in squares
constexpr int kRooms = 128;
constexpr int kDesertSquares = 6;                               // a screen with this many sand squares is a desert: its ground turns to sand

// One flat colour per kind (0xFFRRGGBB).
// The colour of each kind on the map (0xAARRGGBB); the settings file changes them (Widescreen::applyTuning).
inline uint32_t gKindColors[kKinds] = {
    0xFFF8D8A0,   // ground
    0xFF686868,   // gray ground
    0xFFF0CC50,   // sand: yellower than the ground
    0xFF2038EC,   // water
    0xFFC8B070,   // path
    0xFF784A14,   // brown wall
    0xFF4E7A38,   // green wall
    0xFFA0A0A0,   // gray wall
    0xFF1C8C24,   // green trees: more saturated than the green wall
    0xFF9C5A18,   // brown trees: a little orange, like autumn leaves
    0xFF8C8CA8,   // gray trees
    0xFF8C8C98,   // graves
    0xFF000000,   // entrance
};
uint32_t colorOf(Kind kind);

struct Room { uint8_t sq[kSqRows][kSqCols] = {}; };             // a Kind per square

// What a tile is, before its family is known. Fixed tiles have a kind of their own (entrances, paths, sand, water, graves).
enum class Group { Ground, Rock, Tree, Other, Fixed };
enum class Family { None, Brown, Green, Gray, Blue };

// What the bake found out about one tile under one palette (also what the Delete dump prints).
struct TileInfo {
    Group group = Group::Ground; Family family = Family::None;
    int n[4] = {};                       // pixels per palette entry (0 = the background)
    uint8_t colors[3] = {};              // the NES colours of entries 1-3
};

// Overworld tiles the game warps through: $24 (black cave mouth), $88, $70-$73 (stairs) (`HandleWarpOW`, Z_05.asm 7350-7356).
bool isEntranceTile(uint8_t tile);
// `blank` = the tile has no colour of its own (every pixel is the background): that is ground too, like $26.
Group groupOf(uint8_t tile, bool blank);
Kind fixedKind(uint8_t tile);                                   // the kind of a Fixed tile

// The family of an NES colour number: hue nibble 9-B green, 1-3 and C blue, 0 and D-F (grays, black, white) gray, the rest brown.
Family familyOfColor(uint8_t nesColor);
// The family of a tile from its (up to) three palette colours and how many pixels use each: the family with most pixels, counting
// only colours that are not dark (a dark outline must not turn a green wall brown), unless all of them are dark. None: no pixel.
Family tileFamily(const uint8_t color[3], const int count[3]);

// The commonest family of a screen's (and palette's) walls, trees or ground, from how many tiles of each family there are (indexed by
// Family): only green, brown and gray count; None when there are none.
Family majorityOf(const int count[5]);
// The family a tile is given: a wall, tree or ground tile follows the majority of its screen (so a corner tile whose pixels point
// another way cannot be the odd one out); a structure (Other) keeps its own, as a shore must stay blue.
Family familyFor(Group group, Family tile, Family majority);

// The kind a tile of this group and family becomes: Rock green / gray / brown walls, Tree green / gray / brown trees, Ground gray or
// plain, Other (a structure) water if it is blue, else green trees / gray trees / brown walls.
Kind kindFor(Group group, Family family);

// A square from the kinds of its four tiles: an entrance if two or more are entrance tiles, else the commonest kind (a tie goes to
// water, walls, trees, sand, graves, paths, then ground).
Kind squareOf(const Kind kinds[4]);

// Hand-picked corrections, found with the Delete dump (m132). The palette cannot tell the ink of a structure from the ground colour it
// is drawn on, so a few squares come out the wrong colour:
// - the curved edge of the land at a river mouth or a lake corner (tiles $78-$83, the shore squares of the game) is ground;
bool isShoreTile(uint8_t tile);
// - the structure squares (two or more structure tiles) of some screens have a fixed kind: the trunks round the dungeon entrance of
//   screen $1F are green trees, the structures round the entrances of $3C and $45 are green mountain (green wall), the dead tree
//   stumps of screens $10-$13 and $70 are brown trees. kKinds: no correction.
Kind structureKindOverride(int room);

// What needs the whole screen: desert ground becomes sand, and an entrance with water straight above it (the foot of a waterfall)
// is water too.
void finishRoom(Room& room);

}  // namespace geomap
