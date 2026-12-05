// The geography map: bakes every screen's terrain squares from its tiles (kinds from the tile id and the palette's hue) and draws
// the whole-map picture that is both the peek (hold M / the touchpad) and the minimap of style 3.
#include "wide/widescreen.h"
#include "wide/widescreen_internal.h"
#include <algorithm>
#include <cstdio>
#include <fstream>

using namespace zelda;

namespace {
// What a baked screen was made from: its layout and its two palette selections (nothing that changes when a secret is found).
int geoKey(Nes& nes, int room) {
    return (nes.cart.cpuRead(kAttrsD + room) & 0x7F) | (nes.cart.cpuRead(kAttrsA + room) & 3) << 7 | (nes.cart.cpuRead(kAttrsB + room) & 3) << 9;
}
}

void Widescreen::bakeGeo(Nes& nes, int room) {
    uint8_t tiles[OverworldMap::TILES];
    map.decodeRoom(nes.cart.cpuRead(kAttrsD + room) & 0x7F, false, tiles);     // as if no secret had been found: a bombed wall or a burnt bush keeps its original tile
    bakeGeoTiles(nes, room, tiles);
}

geomap::TileInfo Widescreen::geoTileInfo(Nes& nes, int room, uint8_t tile, bool isInner) {
    using namespace geomap;
    const int sel = (isInner ? nes.cart.cpuRead(kAttrsB + room) : nes.cart.cpuRead(kAttrsA + room)) & 3;
    const uint16_t patBase = (nes.ppu.lineCtrl[100] & 0x10) ? 0x1000 : 0;
    TileInfo t;
    for (int py = 0; py < 8; py++) {
        const uint16_t pat = patBase + tile * 16 + py;
        const uint8_t lo = nes.cart.ppuRead(pat), hi = nes.cart.ppuRead(pat + 8);
        for (int px = 0; px < 8; px++) t.n[((lo >> (7 - px)) & 1) | (((hi >> (7 - px)) & 1) << 1)]++;
    }
    for (int ci = 0; ci < 3; ci++) t.colors[ci] = (uint8_t)(refPalette[(sel << 2) | (ci + 1)] & 0x3F);
    t.group = groupOf(tile, t.n[1] + t.n[2] + t.n[3] == 0);
    t.family = tileFamily(t.colors, t.n + 1);
    return t;
}

void Widescreen::bakeGeoTiles(Nes& nes, int room, const uint8_t* tiles) {
    using namespace geomap;
    const int outer = nes.cart.cpuRead(kAttrsA + room) & 3, inner = nes.cart.cpuRead(kAttrsB + room) & 3;
    struct Info { Group group; Family family; };
    Info memo[2][256]; bool have[2][256] = {};
    auto infoOf = [&](uint8_t tile, bool isInner) -> Info {             // what the tile is and which family its colours belong to
        const int which = isInner ? 1 : 0;
        if (!have[which][tile]) { const TileInfo t = geoTileInfo(nes, room, tile, isInner); memo[which][tile] = {t.group, t.family}; have[which][tile] = true; }
        return memo[which][tile];
    };
    auto tileAt = [&](int sx, int sy, int i) { return tiles[(sx * 2 + (i >> 1)) * OverworldMap::TILE_ROWS + sy * 2 + (i & 1)]; };
    auto innerSq = [](int sx, int sy) { return sx >= 2 && sx <= 13 && sy >= 2 && sy <= 8; };     // (the squares of the inner palette: the same rule as the thumbnails)
    // Pass 1: which family do the walls, trees and ground of this screen belong to (per palette)? The commonest, so a corner tile
    // whose pixels point another way cannot be the odd one out.
    int fam[4][3][5] = {};
    for (int sy = 0; sy < kSqRows; sy++)
        for (int sx = 0; sx < kSqCols; sx++)
            for (int i = 0; i < 4; i++) {
                const bool in = innerSq(sx, sy); const Info f = infoOf(tileAt(sx, sy, i), in);
                const int g = f.group == Group::Ground ? 0 : f.group == Group::Rock ? 1 : f.group == Group::Tree ? 2 : -1;
                if (g >= 0 && f.family != Family::None) fam[in ? inner : outer][g][(int)f.family]++;
            }
    if (geos.empty()) { geos.resize(kRooms); geoKeys.assign(kRooms, -1); }
    Room& g = geos[room];
    const geomap::Kind fixedOverride = structureKindOverride(room);
    for (int sy = 0; sy < kSqRows; sy++)
        for (int sx = 0; sx < kSqCols; sx++) {
            const bool in = innerSq(sx, sy); const int sel = in ? inner : outer;
            geomap::Kind kinds[4]; int other = 0, shore = 0;
            for (int i = 0; i < 4; i++) {
                const uint8_t t = tileAt(sx, sy, i); const Info f = infoOf(t, in);
                shore += isShoreTile(t);
                other += f.group == Group::Other;
                if (f.group == Group::Fixed) { kinds[i] = fixedKind(t); continue; }
                const int gi = f.group == Group::Ground ? 0 : f.group == Group::Rock ? 1 : f.group == Group::Tree ? 2 : 0;
                kinds[i] = kindFor(f.group, familyFor(f.group, f.family, majorityOf(fam[sel][gi])));
            }
            g.sq[sy][sx] = squareOf(kinds);
            if (shore >= 2) g.sq[sy][sx] = kGround;                              // the curved edge of the land: ground, not a brown wall
            else if (other >= 2 && fixedOverride != kKinds) g.sq[sy][sx] = fixedOverride;   // this screen's structures have a kind of their own
        }
    finishRoom(g);
    geoKeys[room] = geoKey(nes, room);
}

void Widescreen::bakeGeos(Nes& nes, int slot) {
    if (geos.empty()) { geos.resize(geomap::kRooms); geoKeys.assign(geomap::kRooms, -1); }
    uint32_t sig = 2166136261u;
    for (int i = 0; i < 16; i++) sig = (sig ^ refPalette[i]) * 16777619u;
    if (sig != geoSig) { geoSig = sig; std::fill(geoKeys.begin(), geoKeys.end(), -1); }
    int budget = 16;                                       // a few per frame, like the thumbnails
    for (int room = 0; room < 128 && budget > 0; room++) {
        if (fog && !mazeSeen(slot, room)) continue;
        if (geoKeys[room] != geoKey(nes, room)) { bakeGeo(nes, room); budget--; }
    }
}

OverlayImage Widescreen::buildGeoMap(Nes& nes, const ViewSnapshot& view, int slot) {
    // The whole 16 x 8 map, one pixel per 16 x 16 px square (the window draws it at a whole-number scale, or the minimap at a
    // fractional one: blown up, then shrunk smoothly): unseen screens in fog, a white frame round the current one and Link as a
    // blinking dot.
    using namespace geomap;
    const int M = 2, W = 16 * kSqCols, H = 8 * kSqRows;
    OverlayImage img;
    img.w = W + 2 * M; img.h = H + 2 * M;
    img.pixels.assign((size_t)img.w * img.h, 0x00000000);
    for (int y = M - 1; y < M + H + 1; y++)
        for (int x = M - 1; x < M + W + 1; x++) img.pixels[(size_t)y * img.w + x] = 0xC0000000;
    auto at = [&](int x, int y) -> uint32_t& { return img.pixels[(size_t)y * img.w + x]; };
    for (int room = 0; room < 128; room++) {
        const int cx = M + (room & 15) * kSqCols, cy = M + (room >> 4) * kSqRows;
        const bool show = (!fog || mazeSeen(slot, room)) && geoReady(room);
        for (int y = 0; y < kSqRows; y++)
            for (int x = 0; x < kSqCols; x++)
                at(cx + x, cy + y) = show ? colorOf((geomap::Kind)geos[room].sq[y][x]) : 0xFF10131F;
    }
    if (view.inOverworld) {
        const int cx = M + (view.room & 15) * kSqCols, cy = M + (view.room >> 4) * kSqRows;
        for (int x = -1; x <= kSqCols; x++) { at(cx + x, cy - 1) = 0xFFFCFCFC; at(cx + x, cy + kSqRows) = 0xFFFCFCFC; }
        for (int y = -1; y <= kSqRows; y++) { at(cx - 1, cy + y) = 0xFFFCFCFC; at(cx + kSqCols, cy + y) = 0xFFFCFCFC; }
        if (view.kind != ::Kind::Cave && !(nes.ram[kFrameCounter] & 0x10)) {   // Link blinks (about 4 times a second); not in caves, where the picture's room is not his place
            const int px = std::clamp(cx + view.linkX / 16, M + 1, M + W - 2), py = std::clamp(cy + std::max(0, view.linkY + 8 - 64) / 16, M + 1, M + H - 2);
            for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) at(px + x, py + y) = 0xFFFCFCFC;
            at(px, py) = 0xFFFC2020;
        }
    }
    img.maxWidthFrac = 0.92f; img.maxHeightFrac = 0.84f;
    return img;
}

bool Widescreen::dumpGeo(Nes& nes, const char* path) {
    using namespace geomap;
    if (refLuma <= 0) return false;                        // no normal overworld picture seen yet: the palettes are not known
    if (geos.empty()) { geos.resize(kRooms); geoKeys.assign(kRooms, -1); }
    std::ofstream out(path);
    if (!out) return false;
    static const char kKindLetters[] = ".,swpmghtoaxe";    // in Kind order
    static const char* kGroupNames[] = {"ground", "rock", "tree", "other", "fixed"};
    static const char* kFamilyNames[] = {"none", "brown", "green", "gray", "blue"};
    char b[200];
    out << "# Zelda Wide - geography dump (Delete key). One block per screen, 16 x 11 squares; each cell is a kind letter and the four tile ids of the\n"
           "# square: top-left, top-right, bottom-left, bottom-right. Kinds: . ground  , gray ground  s sand  w water  p path  m brown wall  g green wall\n"
           "# h gray wall  t green tree  o brown tree  a gray tree  x grave  e entrance. Screens are decoded as if no secret had been found.\n"
           "# Palettes: the NES colour numbers of entries 1-3 of each background palette.\n";
    for (int sel = 0; sel < 4; sel++) {
        std::snprintf(b, sizeof b, "palette %d: %02X %02X %02X   (backdrop %02X)\n", sel, refPalette[(sel << 2) | 1] & 0x3F, refPalette[(sel << 2) | 2] & 0x3F, refPalette[(sel << 2) | 3] & 0x3F, refPalette[0] & 0x3F);
        out << b;
    }
    for (int room = 0; room < kRooms; room++) {
        if (geoKeys[room] != geoKey(nes, room)) bakeGeo(nes, room);          // (every screen, seen or not)
        uint8_t tiles[OverworldMap::TILES];
        map.decodeRoom(nes.cart.cpuRead(kAttrsD + room) & 0x7F, false, tiles);
        const int attrB = nes.cart.cpuRead(kAttrsB + room) & 0xFC;           // the entrance: 0 none, below $40 a dungeon (level = value / 4), else a cave type (HandleWarpOW, Z_05.asm)
        std::string entrance = attrB == 0 ? "none" : attrB < 0x40 ? "dungeon level " + std::to_string(attrB >> 2) : "cave type " + std::to_string(attrB >> 2);
        std::snprintf(b, sizeof b, "\nroom %02X  column %d row %d  outer palette %d  inner palette %d  entrance: %s\n", room, room & 15, room >> 4, nes.cart.cpuRead(kAttrsA + room) & 3, nes.cart.cpuRead(kAttrsB + room) & 3, entrance.c_str());
        out << b;
        bool used[2][256] = {};
        for (int sy = 0; sy < kSqRows; sy++) {
            std::string line = " ";
            for (int sx = 0; sx < kSqCols; sx++) {
                const bool isInner = sx >= 2 && sx <= 13 && sy >= 2 && sy <= 8;
                const uint8_t t[4] = {tiles[(sx * 2) * OverworldMap::TILE_ROWS + sy * 2], tiles[(sx * 2 + 1) * OverworldMap::TILE_ROWS + sy * 2],
                                      tiles[(sx * 2) * OverworldMap::TILE_ROWS + sy * 2 + 1], tiles[(sx * 2 + 1) * OverworldMap::TILE_ROWS + sy * 2 + 1]};
                for (int i = 0; i < 4; i++) used[isInner ? 1 : 0][t[i]] = true;
                std::snprintf(b, sizeof b, " %c%02X%02X%02X%02X", kKindLetters[geos[room].sq[sy][sx] % kKinds], t[0], t[1], t[2], t[3]);
                line += b;
            }
            out << line << "\n";
        }
        for (int which = 0; which < 2; which++)
            for (int tile = 0; tile < 256; tile++) {
                if (!used[which][tile]) continue;
                const TileInfo t = geoTileInfo(nes, room, (uint8_t)tile, which == 1);
                std::snprintf(b, sizeof b, "  tile %02X (%s palette): %s, %s family; pixels %d/%d/%d/%d; colours %02X %02X %02X\n", tile, which ? "inner" : "outer", kGroupNames[(int)t.group], kFamilyNames[(int)t.family], t.n[0], t.n[1], t.n[2], t.n[3], t.colors[0], t.colors[1], t.colors[2]);
                out << b;
            }
    }
    return (bool)out;
}
