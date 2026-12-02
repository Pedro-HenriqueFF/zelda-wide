#include "wide/geomap.h"

namespace geomap {

bool isEntranceTile(uint8_t t) { return t == 0x24 || t == 0x88 || (t >= 0x70 && t <= 0x73); }

Cls classOf(uint8_t t) {
    if (isEntranceTile(t)) return kEntrance;
    if (t >= 0x74 && t <= 0x77) return kPath;          // ladder and dock
    if (t >= 0x84 && t <= 0x87) return kSand;
    if (t >= 0x89 && t <= 0x98) return kWater;
    if (t >= 0xBC && t <= 0xBF) return kGrave;
    if (t >= 0xC4 && t <= 0xC7) return kTrees;
    if (t >= 0xC8 && t <= 0xDF) return kRock;
    return kGround;
}

namespace {
constexpr Cls kPriority[] = {kWater, kRock, kTrees, kSand, kGrave, kPath, kGround};

// The commonest class: a feature beats ground on a tie, and of two features the first in kPriority wins.
Cls pickClass(const int* count) {
    Cls best = kGround; int bestN = count[kGround];
    for (Cls c : kPriority) {
        if (c == kGround) continue;
        if (count[c] > bestN || (count[c] > 0 && count[c] == bestN && best == kGround)) { best = c; bestN = count[c]; }
    }
    return best;
}

uint32_t fixedColor(Cls c) { return c == kWater ? kWaterColor : c == kPath ? kPathColor : c == kEntrance ? kEntranceColor : 0; }

uint32_t meanColor(const uint32_t* rgb, int n) {
    uint32_t r = 0, g = 0, b = 0;
    for (int i = 0; i < n; i++) { r += (rgb[i] >> 16) & 255; g += (rgb[i] >> 8) & 255; b += rgb[i] & 255; }
    return 0xFF000000 | ((r + n / 2) / n << 16) | ((g + n / 2) / n << 8) | ((b + n / 2) / n);
}
}

Cell squareOf(const uint8_t tile[4], const uint32_t color[4]) {
    Cls cls[4]; int count[kClasses] = {};
    for (int i = 0; i < 4; i++) { cls[i] = classOf(tile[i]); count[cls[i]]++; }
    Cell out;
    if (count[kEntrance] >= 2) { out.cls = kEntrance; out.rgb = kEntranceColor; return out; }
    const Cls best = pickClass(count);
    out.cls = best;
    if (const uint32_t f = fixedColor(best)) { out.rgb = f; return out; }
    uint32_t sel[4]; int n = 0;
    for (int i = 0; i < 4; i++) if (cls[i] == best) sel[n++] = color[i];
    out.rgb = n ? meanColor(sel, n) : meanColor(color, 4);
    return out;
}

void downsample(const Room& room, int w, int h, Cell* out) {
    for (int ty = 0; ty < h; ty++)
        for (int tx = 0; tx < w; tx++) {
            const int x0 = tx * kSqCols / w, x1 = (tx + 1) * kSqCols / w, y0 = ty * kSqRows / h, y1 = (ty + 1) * kSqRows / h;
            int count[kClasses] = {}; bool entrance = false;
            for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { count[room.sq[y][x].cls]++; entrance |= room.sq[y][x].cls == kEntrance; }
            const Cls best = pickClass(count);
            Cell cell; cell.cls = entrance ? kEntrance : best;
            if (entrance) cell.rgb = kEntranceColor;
            else if (const uint32_t f = fixedColor(best)) cell.rgb = f;
            else {
                uint32_t sel[kSqCols * kSqRows]; int n = 0;
                for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (room.sq[y][x].cls == best) sel[n++] = room.sq[y][x].rgb;
                cell.rgb = n ? meanColor(sel, n) : 0xFF000000;
            }
            out[ty * w + tx] = cell;
        }
}

}  // namespace geomap
