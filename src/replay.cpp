// See replay.h.
#include "replay.h"
#include "session.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

uint64_t hashPicture(const Canvas& c, const Overlay& ov) {
    const int dims[2] = {c.w, c.h};
    uint64_t h = Movie::fnv(dims, sizeof dims);
    h = Movie::fnv(c.pixels.data(), c.pixels.size() * sizeof(uint32_t), h);
    h = Movie::fnv(&ov.dim, sizeof ov.dim, h);
    for (const OverlayImage& im : ov.images) {
        const int d[2] = {im.w, im.h};
        h = Movie::fnv(d, sizeof d, h);
        h = Movie::fnv(im.pixels.data(), im.pixels.size() * sizeof(uint32_t), h);
    }
    const int md[2] = {ov.mistW, ov.mistH};
    h = Movie::fnv(md, sizeof md, h);
    return Movie::fnv(ov.mist.data(), ov.mist.size() * sizeof(uint32_t), h);
}

uint64_t hashGame(Nes& nes) {
    uint64_t h = Movie::fnv(nes.ram, sizeof nes.ram);
    const std::vector<uint8_t>& sram = nes.cart.saveRam();
    return Movie::fnv(sram.data(), sram.size(), h);
}

bool writeBmp(const std::string& path, const Canvas& c) {
    if (c.w <= 0 || c.h <= 0 || c.pixels.size() < (size_t)c.w * (size_t)c.h) return false;
    const int rowBytes = (c.w * 3 + 3) & ~3;
    const uint32_t size = 54 + (uint32_t)rowBytes * (uint32_t)c.h;
    std::vector<uint8_t> b(size, 0);
    auto w32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; i++) b[o + i] = (uint8_t)(v >> (8 * i)); };
    b[0] = 'B'; b[1] = 'M'; w32(2, size); w32(10, 54); w32(14, 40); w32(18, (uint32_t)c.w); w32(22, (uint32_t)c.h); b[26] = 1; b[28] = 24;
    for (int y = 0; y < c.h; y++) {
        uint8_t* row = &b[54 + (size_t)(c.h - 1 - y) * rowBytes];                       // (BMP rows run bottom to top)
        for (int x = 0; x < c.w; x++) {
            const uint32_t p = c.pixels[(size_t)y * c.w + x];
            row[x * 3] = (uint8_t)p; row[x * 3 + 1] = (uint8_t)(p >> 8); row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
    return (bool)f;
}

namespace {
inline uint32_t blendOver(uint32_t dst, uint32_t src, int a) {          // straight alpha: src over dst
    if (a <= 0) return dst;
    if (a >= 255) return 0xFF000000u | (src & 0xFFFFFFu);
    auto ch = [&](int sh) { return ((((src >> sh) & 255) * a + ((dst >> sh) & 255) * (255 - a)) / 255) & 255; };
    return 0xFF000000u | (uint32_t)ch(16) << 16 | (uint32_t)ch(8) << 8 | (uint32_t)ch(0);
}
// Smooth (bilinear) or nearest sample of an ARGB picture at the point (u, v) in its own pixels; returns the colour and its alpha.
inline uint32_t sampleAt(const std::vector<uint32_t>& px, int w, int h, float u, float v, bool smooth) {
    if (!smooth) { const int x = std::clamp((int)std::floor(u), 0, w - 1), y = std::clamp((int)std::floor(v), 0, h - 1); return px[(size_t)y * w + x]; }
    u -= 0.5f; v -= 0.5f;
    const int x0 = (int)std::floor(u), y0 = (int)std::floor(v);
    const float fx = u - x0, fy = v - y0;
    auto at = [&](int x, int y) { return px[(size_t)std::clamp(y, 0, h - 1) * w + std::clamp(x, 0, w - 1)]; };
    const uint32_t p00 = at(x0, y0), p10 = at(x0 + 1, y0), p01 = at(x0, y0 + 1), p11 = at(x0 + 1, y0 + 1);
    uint32_t out = 0;
    for (int sh = 0; sh <= 24; sh += 8) {
        const float top = ((p00 >> sh) & 255) * (1 - fx) + ((p10 >> sh) & 255) * fx, bot = ((p01 >> sh) & 255) * (1 - fx) + ((p11 >> sh) & 255) * fx;
        out |= (uint32_t)std::clamp((int)std::lround(top * (1 - fy) + bot * fy), 0, 255) << sh;
    }
    return out;
}
}

Canvas composeWindow(const Canvas& canvas, const Overlay& ov, int fade, int winW, int winH) {
    Canvas out; out.w = std::max(winW, 1); out.h = std::max(winH, 1);
    out.pixels.assign((size_t)out.w * out.h, 0xFF000000u);
    if (canvas.w <= 0 || canvas.h <= 0 || canvas.pixels.size() < (size_t)canvas.w * canvas.h) return out;
    // the canvas fills the window, keeping its shape (SDL's logical size: bars where the shapes differ)
    const float s = std::min((float)out.w / canvas.w, (float)out.h / canvas.h);
    const int dw = (int)std::lround(canvas.w * s), dh = (int)std::lround(canvas.h * s), dx0 = (out.w - dw) / 2, dy0 = (out.h - dh) / 2;
    const bool smooth = canvas.h > Ppu::H;
    for (int y = 0; y < dh && y + dy0 < out.h; y++)
        for (int x = 0; x < dw && x + dx0 < out.w; x++)
            out.pixels[(size_t)(y + dy0) * out.w + x + dx0] = 0xFF000000u | (sampleAt(canvas.pixels, canvas.w, canvas.h, (x + 0.5f) / s, (y + 0.5f) / s, smooth) & 0xFFFFFFu);
    auto fillBlack = [&](int a) { if (a > 0) for (uint32_t& p : out.pixels) p = blendOver(p, 0, a); };
    if (ov.active()) {
        fillBlack((int)(ov.dim * 255.0f));
        for (size_t i = 0; i < ov.images.size() && i < 8; i++) {                          // (the same pieces, scales and places as main.cpp)
            const OverlayImage& img = ov.images[i];
            if (img.w <= 0 || img.h <= 0 || img.pixels.size() < (size_t)img.w * (size_t)img.h) continue;
            float scale;
            if (img.heightPerScale > 0 && img.sharpScale) scale = (float)out.h / img.heightPerScale;
            else if (img.heightPerScale > 0)              scale = (float)(out.h / img.heightPerScale);
            else scale = (float)(int)std::min(img.maxWidthFrac * out.w / img.w, img.maxHeightFrac * out.h / img.h);
            if (scale < 1.0f) scale = 1.0f;
            const int pw = (int)std::lround(img.w * scale), ph = (int)std::lround(img.h * scale);
            const int px0 = (int)(img.anchorX * out.w - img.pivotX * pw), py0 = (int)(img.anchorY * out.h - img.pivotY * ph);
            for (int y = std::max(0, -py0); y < ph && y + py0 < out.h; y++)
                for (int x = std::max(0, -px0); x < pw && x + px0 < out.w; x++) {
                    const uint32_t p = sampleAt(img.pixels, img.w, img.h, (x + 0.5f) * img.w / pw, (y + 0.5f) * img.h / ph, false);
                    uint32_t& d = out.pixels[(size_t)(y + py0) * out.w + x + px0];
                    d = blendOver(d, p, (int)(p >> 24));
                }
        }
        if (ov.mistW > 0 && ov.mist.size() == (size_t)ov.mistW * ov.mistH)
            for (int y = 0; y < out.h; y++)
                for (int x = 0; x < out.w; x++) {
                    const uint32_t p = sampleAt(ov.mist, ov.mistW, ov.mistH, (x + 0.5f) * ov.mistW / out.w, (y + 0.5f) * ov.mistH / out.h, true);
                    uint32_t& d = out.pixels[(size_t)y * out.w + x];
                    d = blendOver(d, p, (int)(p >> 24));
                }
    }
    fillBlack(fade * 255 / Session::kFadeFrames);
    return out;
}

bool replayMovie(Nes& nes, Widescreen& wide, ShadowSet& shadows, const Movie& m, const ReplayOptions& opt, std::vector<FrameHash>& hashes, std::string& error) {
    hashes.clear();
    if (Movie::romHashOf(nes.cart.prgData()) != m.romHash) { error = "this movie was recorded on another ROM"; return false; }
    if (!m.save.empty()) {
        if (!nes.cart.hasBattery() || m.save.size() != nes.cart.saveRam().size()) { error = "the movie's save file does not fit this ROM"; return false; }
        nes.cart.saveRam() = m.save;
    }
    nes.reset();
    wide.shadows = &shadows;
    std::string wideErr;
    if (!wide.init(nes, wideErr)) wide.enabled = false;
    if (m.flags & Movie::kNoWide) wide.enabled = false;
    if (m.flags & Movie::kNoFog) wide.fog = false;
    if (!m.fog.empty()) wide.loadFogData(m.fog);
    if (!m.beyond.empty()) wide.loadBeyond(std::string(m.beyond.begin(), m.beyond.end()));
    shadows.spinThreads = m.spinThreads;

    if (opt.dumpFrom >= 0 && !opt.dumpDir.empty()) { std::error_code ec; std::filesystem::create_directories(opt.dumpDir, ec); }   // (the folder may not exist yet)
    Session session(nes, wide, shadows);
    session.quiet = opt.quiet;
    Canvas canvas;
    int aspect = 1333, windowHeight = 0;
    size_t ev = 0;
    hashes.reserve(m.frames());
    for (uint32_t f = 0; f < m.frames(); f++) {
        for (; ev < m.events.size() && m.events[ev].frame == f; ev++) {
            const Movie::Event& e = m.events[ev];
            if (e.kind == Movie::kEvAspect) aspect = e.value;
            else if (e.kind == Movie::kEvWindow) windowHeight = e.value;
            else if (e.value < Session::kCmdCount) session.command((Session::Command)e.value);
            else { error = "the movie holds a command this version does not know"; return false; }
        }
        session.stepFrame(m.buttons[f]);
        session.render(aspect, canvas);
        const int fade = session.fadeLevel();                                           // (drawing only; advances the fade of a save)
        FrameHash fh; fh.ram = hashGame(nes); fh.pic = hashPicture(canvas, wide.overlay);
        hashes.push_back(fh);
        if ((int)f >= opt.dumpFrom && (int)f <= opt.dumpTo && !opt.dumpDir.empty()) {
            char name[32]; std::snprintf(name, sizeof name, "/f_%04u.bmp", f + 1);
            int winH = opt.windowHeight > 0 ? opt.windowHeight : windowHeight > 0 ? std::min(windowHeight, 1080) : 720;
            const Canvas shown = opt.canvasOnly ? Canvas() : composeWindow(canvas, wide.overlay, fade, (int)std::lround(winH * aspect / 1000.0), winH);
            if (!writeBmp(opt.dumpDir + name, opt.canvasOnly ? canvas : shown)) { error = "cannot write " + opt.dumpDir + name; return false; }
        }
    }
    return true;
}

bool writeHashes(const std::string& path, uint64_t romHash, const std::vector<FrameHash>& h) {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    char line[64];
    std::snprintf(line, sizeof line, "ZWH1 %zu %016llx\n", h.size(), (unsigned long long)romHash); f << line;
    for (const FrameHash& x : h) { std::snprintf(line, sizeof line, "%016llx %016llx\n", (unsigned long long)x.ram, (unsigned long long)x.pic); f << line; }
    f.flush();
    return (bool)f;
}

bool readHashes(const std::string& path, uint64_t& romHash, std::vector<FrameHash>& h, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = "cannot open " + path; return false; }
    std::string magic; size_t n = 0; unsigned long long rh = 0;
    f >> magic >> n >> std::hex >> rh;
    if (!f || magic != "ZWH1") { error = path + ": not a hash file"; return false; }
    if (n > 20000000) { error = path + ": too many frames"; return false; }
    h.clear();
    for (size_t i = 0; i < n; i++) {
        unsigned long long a = 0, b = 0;
        f >> std::hex >> a >> b;
        if (!f) { error = path + ": the file is cut short"; return false; }
        h.push_back({(uint64_t)a, (uint64_t)b});
    }
    romHash = rh;
    return true;
}

HashDiff compareHashes(const std::vector<FrameHash>& a, const std::vector<FrameHash>& b) {
    HashDiff d; d.framesA = a.size(); d.framesB = b.size();
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        if (d.firstGame < 0 && a[i].ram != b[i].ram) d.firstGame = (int)i;
        if (d.firstPicture < 0 && a[i].pic != b[i].pic) d.firstPicture = (int)i;
    }
    return d;
}
