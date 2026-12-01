// A 24-bit BMP writer shared by the debug dumps (the squares sheet) and the replay's picture dumps. No dependencies.
#pragma once
#include <cstdint>
#include <cstdio>
#include <vector>

namespace util {
// Pixels are 0x??RRGGBB, top row first (the file stores them bottom-up). False when the size is unusable or the file cannot be written.
inline bool writeBmp24(const char* path, int w, int h, const uint32_t* px) {
    if (w <= 0 || h <= 0 || !px) return false;
    const int stride = (w * 3 + 3) & ~3;
    const uint32_t size = 54 + (uint32_t)stride * (uint32_t)h;
    uint8_t hd[54] = {'B', 'M'};
    auto put32 = [&](int o, uint32_t v) { for (int k = 0; k < 4; k++) hd[o + k] = (uint8_t)(v >> (8 * k)); };
    put32(2, size); put32(10, 54); put32(14, 40); put32(18, (uint32_t)w); put32(22, (uint32_t)h); hd[26] = 1; hd[28] = 24; put32(34, (uint32_t)stride * (uint32_t)h);
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    bool ok = std::fwrite(hd, 1, 54, f) == 54;
    std::vector<uint8_t> row((size_t)stride, 0);
    for (int y = h - 1; y >= 0 && ok; y--) {
        for (int x = 0; x < w; x++) { const uint32_t c = px[(size_t)y * w + x]; row[(size_t)x * 3] = (uint8_t)c; row[(size_t)x * 3 + 1] = (uint8_t)(c >> 8); row[(size_t)x * 3 + 2] = (uint8_t)(c >> 16); }
        ok = std::fwrite(row.data(), 1, row.size(), f) == row.size();
    }
    return std::fclose(f) == 0 && ok;
}
}
