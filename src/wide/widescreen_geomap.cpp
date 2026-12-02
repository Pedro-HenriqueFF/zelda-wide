// The geography map: bakes every screen's terrain squares from its tiles (colours from the game's own palette), and draws the
// full-map peek. The minimap's style 3 lives in buildMinimap (widescreen_hud.cpp).
#include "wide/widescreen.h"
#include "wide/widescreen_internal.h"
#include <algorithm>

using namespace zelda;

void Widescreen::bakeGeo(Nes& nes, int room) {
    const uint8_t* tiles = roomTiles(nes, room);
    const int outer = nes.cart.cpuRead(kAttrsA + room) & 3, inner = nes.cart.cpuRead(kAttrsB + room) & 3;
    uint32_t pal[16];
    for (int i = 0; i < 16; i++) pal[i] = Ppu::nesColor(refPalette[(i & 3) ? i : 0]);
    const uint16_t patBase = (nes.ppu.lineCtrl[100] & 0x10) ? 0x1000 : 0;
    uint32_t memo[2][256]; bool have[2][256] = {};
    auto tileColor = [&](uint8_t tile, bool isInner) -> uint32_t {          // the mean colour of the tile's 64 pixels
        const int which = isInner ? 1 : 0;
        if (!have[which][tile]) {
            const int sel = isInner ? inner : outer;
            int r = 0, g = 0, b = 0;
            for (int py = 0; py < 8; py++) {
                const uint16_t pat = patBase + tile * 16 + py;
                const uint8_t lo = nes.cart.ppuRead(pat), hi = nes.cart.ppuRead(pat + 8);
                for (int px = 0; px < 8; px++) {
                    const int bit = 7 - px, ci = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
                    const uint32_t p = pal[ci ? (sel << 2) | ci : 0];
                    r += (p >> 16) & 255; g += (p >> 8) & 255; b += p & 255;
                }
            }
            memo[which][tile] = 0xFF000000 | ((r + 32) / 64 << 16) | ((g + 32) / 64 << 8) | ((b + 32) / 64);
            have[which][tile] = true;
        }
        return memo[which][tile];
    };
    geomap::Room& g = geos[room];
    for (int sy = 0; sy < geomap::kSqRows; sy++)
        for (int sx = 0; sx < geomap::kSqCols; sx++) {
            const bool isInner = sx >= 2 && sx <= 13 && sy >= 2 && sy <= 8;     // (the squares of the inner palette: the same rule as the thumbnails)
            uint8_t t[4]; uint32_t c[4];
            for (int i = 0; i < 4; i++) {
                const int col = sx * 2 + (i >> 1), row = sy * 2 + (i & 1);
                t[i] = tiles[col * OverworldMap::TILE_ROWS + row];
                c[i] = tileColor(t[i], isInner);
            }
            g.sq[sy][sx] = geomap::squareOf(t, c);
        }
    geoKeys[room] = thumbKey(nes, room);
}

void Widescreen::bakeGeos(Nes& nes, int slot) {
    if (geos.empty()) { geos.resize(128); geoKeys.assign(128, -1); }
    uint32_t sig = 2166136261u;
    for (int i = 0; i < 16; i++) sig = (sig ^ refPalette[i]) * 16777619u;
    if (sig != geoSig) { geoSig = sig; std::fill(geoKeys.begin(), geoKeys.end(), -1); }
    int budget = 16;                                       // a few per frame, like the thumbnails
    for (int room = 0; room < 128 && budget > 0; room++) {
        if (fog && !mazeSeen(slot, room)) continue;
        if (geoKeys[room] != thumbKey(nes, room)) { bakeGeo(nes, room); budget--; }
    }
}

OverlayImage Widescreen::buildPeekMap(Nes& nes, const ViewSnapshot& view, int slot) {
    // The whole 16 x 8 map, one pixel per 16 x 16 px square (the window draws it at a whole-number scale): unseen screens in fog,
    // a faint line between screens, a white frame round the current one and Link as a blinking dot.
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
            for (int x = 0; x < kSqCols; x++) {
                uint32_t c = show ? geos[room].sq[y][x].rgb : 0xFF10131F;
                if (x == 0 || y == 0) c = 0xFF000000 | (((c >> 16 & 255) * 3 / 4) << 16) | (((c >> 8 & 255) * 3 / 4) << 8) | ((c & 255) * 3 / 4);
                at(cx + x, cy + y) = c;
            }
    }
    if (view.inOverworld) {
        const int cx = M + (view.room & 15) * kSqCols, cy = M + (view.room >> 4) * kSqRows;
        for (int x = -1; x <= kSqCols; x++) { at(cx + x, cy - 1) = 0xFFFCFCFC; at(cx + x, cy + kSqRows) = 0xFFFCFCFC; }
        for (int y = -1; y <= kSqRows; y++) { at(cx - 1, cy + y) = 0xFFFCFCFC; at(cx + kSqCols, cy + y) = 0xFFFCFCFC; }
        if (!(nes.ram[kFrameCounter] & 0x10)) {              // Link blinks (about 4 times a second)
            const int px = std::clamp(cx + view.linkX / 16, M + 1, M + W - 2), py = std::clamp(cy + std::max(0, view.linkY + 8 - 64) / 16, M + 1, M + H - 2);
            for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) at(px + x, py + y) = 0xFFFCFCFC;
            at(px, py) = 0xFFFC2020;
        }
    }
    img.maxWidthFrac = 0.92f; img.maxHeightFrac = 0.84f;
    return img;
}
