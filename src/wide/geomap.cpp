#include "wide/geomap.h"
#include <initializer_list>

namespace geomap {

uint32_t colorOf(Kind k) {
    static const uint32_t kColors[kKinds] = {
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
    return kColors[k < kKinds ? k : kGround];
}

bool isEntranceTile(uint8_t t) { return t == 0x24 || t == 0x88 || (t >= 0x70 && t <= 0x73); }

Group groupOf(uint8_t t, bool blank) {
    if (isEntranceTile(t) || (t >= 0x74 && t <= 0x77) || (t >= 0x84 && t <= 0x87) || (t >= 0x89 && t <= 0x98) || (t >= 0xBC && t <= 0xBF)) return Group::Fixed;
    if (t >= 0xC4 && t <= 0xC7) return Group::Tree;
    if (t >= 0xC8 && t <= 0xDF) return Group::Rock;
    return t == 0x26 || blank ? Group::Ground : Group::Other;
}

Kind fixedKind(uint8_t t) {
    if (isEntranceTile(t)) return kEntrance;
    if (t >= 0x74 && t <= 0x77) return kPath;                  // ladder and dock
    if (t >= 0x84 && t <= 0x87) return kSand;
    if (t >= 0xBC && t <= 0xBF) return kGrave;
    return kWater;                                             // $89-$98
}

bool isShoreTile(uint8_t t) { return t >= 0x78 && t <= 0x83; }

Kind structureKindOverride(int room) {
    switch (room) {
        case 0x1F: return kGreenTree;
        case 0x3C: case 0x45: return kGreenWall;
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x70: return kBrownTree;
        default: return kKinds;
    }
}

Family familyOfColor(uint8_t nes) {
    const int hue = nes & 0x0F;
    if (hue == 0 || hue >= 0x0D) return Family::Gray;
    if (hue >= 9 && hue <= 0x0B) return Family::Green;
    if ((hue >= 1 && hue <= 3) || hue == 0x0C) return Family::Blue;
    return Family::Brown;
}

Family tileFamily(const uint8_t color[3], const int count[3]) {
    int votes[5] = {};
    bool anyLight = false;
    for (int i = 0; i < 3; i++) if (count[i] > 0 && (color[i] & 0x30)) anyLight = true;      // (brightness nibble 0 = dark)
    for (int i = 0; i < 3; i++)
        if (count[i] > 0 && (!anyLight || (color[i] & 0x30))) votes[(int)familyOfColor(color[i])] += count[i];
    static const Family order[] = {Family::Green, Family::Brown, Family::Gray, Family::Blue};     // a tie: in this order
    Family best = Family::None; int bestN = 0;
    for (Family f : order) if (votes[(int)f] > bestN) { best = f; bestN = votes[(int)f]; }
    return best;
}

Family majorityOf(const int count[5]) {
    Family best = Family::None; int bestN = 0;
    for (Family f : {Family::Green, Family::Brown, Family::Gray}) if (count[(int)f] > bestN) { best = f; bestN = count[(int)f]; }
    return best;
}

Family familyFor(Group g, Family tile, Family majority) {
    return g != Group::Other && majority != Family::None ? majority : tile;
}

Kind kindFor(Group g, Family f) {
    switch (g) {
        case Group::Rock:   return f == Family::Green ? kGreenWall : f == Family::Gray ? kGrayWall : kBrownWall;
        case Group::Tree:   return f == Family::Green ? kGreenTree : f == Family::Gray ? kGrayTree : kBrownTree;
        case Group::Ground: return f == Family::Gray ? kGrayGround : kGround;
        case Group::Other:  return f == Family::Blue ? kWater : f == Family::Green ? kGreenTree : f == Family::Gray ? kGrayTree : kBrownWall;
        case Group::Fixed:  break;
    }
    return kGround;
}

namespace {
constexpr Kind kPriority[] = {kWater, kBrownWall, kGreenWall, kGrayWall, kGreenTree, kBrownTree, kGrayTree, kSand, kGrave, kPath, kGrayGround};

// The commonest kind: a feature beats plain ground on a tie, and of two features the first in kPriority wins.
Kind pickKind(const int* count) {
    Kind best = kGround; int bestN = count[kGround];
    for (Kind k : kPriority)
        if (count[k] > bestN || (count[k] > 0 && count[k] == bestN && best == kGround)) { best = k; bestN = count[k]; }
    return best;
}
}

Kind squareOf(const Kind kinds[4]) {
    int count[kKinds] = {};
    for (int i = 0; i < 4; i++) count[kinds[i]]++;
    if (count[kEntrance] >= 2) return kEntrance;
    count[kGround] += count[kEntrance]; count[kEntrance] = 0;  // a lone entrance tile is just ground
    return pickKind(count);
}

void finishRoom(Room& room) {
    int sand = 0;
    for (auto& row : room.sq) for (uint8_t k : row) sand += k == kSand;
    if (sand >= kDesertSquares) for (auto& row : room.sq) for (uint8_t& k : row) if (k == kGround) k = kSand;
    for (int y = 1; y < kSqRows; y++)
        for (int x = 0; x < kSqCols; x++)
            if (room.sq[y][x] == kEntrance && room.sq[y - 1][x] == kWater) room.sq[y][x] = kWater;
}

}  // namespace geomap
