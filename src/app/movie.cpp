// See movie.h.
#include "app/movie.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
constexpr size_t kMaxBlob = 1u << 20;                          // save / fog / beyond text
constexpr uint32_t kMaxFrames = 20000000;                      // 92 hours
constexpr uint32_t kMaxEvents = 4000000;
constexpr size_t kHeaderV1 = 4 + 1 + 1 + 2 + 8 + 4 * 5;        // version 2 adds the size of the settings text (4 bytes)
constexpr size_t kHeader = kHeaderV1 + 4;
constexpr size_t kEventSize = 9;

void put32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }
uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
}

uint64_t Movie::fnv(const void* data, size_t n, uint64_t h) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

void Movie::recordFrame(uint8_t input, int aspectMilli, int windowHeight) {
    auto lastOf = [&](uint8_t kind) { for (size_t i = events.size(); i-- > 0;) if (events[i].kind == kind) return events[i].value; return 0; };
    if (aspectMilli != lastOf(kEvAspect)) events.push_back({frames(), kEvAspect, aspectMilli});
    if (windowHeight > 0 && windowHeight != lastOf(kEvWindow)) events.push_back({frames(), kEvWindow, windowHeight});
    buttons.push_back(input);
}

std::vector<uint8_t> Movie::toBytes() const {
    std::vector<uint8_t> b;
    size_t nEvents = 0;
    for (const Event& e : events) nEvents += e.frame < frames();                      // (an event after the last frame, a key pressed as the program closed, changes nothing)
    b.reserve(kHeader + save.size() + fog.size() + beyond.size() + settings.size() + buttons.size() + nEvents * kEventSize);
    put32(b, kMagic); b.push_back(version); b.push_back(flags);
    b.push_back((uint8_t)spinThreads); b.push_back((uint8_t)(spinThreads >> 8));
    put32(b, (uint32_t)romHash); put32(b, (uint32_t)(romHash >> 32));
    put32(b, (uint32_t)save.size()); put32(b, (uint32_t)fog.size()); put32(b, (uint32_t)beyond.size());
    put32(b, (uint32_t)buttons.size()); put32(b, (uint32_t)nEvents); put32(b, (uint32_t)settings.size());
    b.insert(b.end(), save.begin(), save.end()); b.insert(b.end(), fog.begin(), fog.end()); b.insert(b.end(), beyond.begin(), beyond.end());
    b.insert(b.end(), settings.begin(), settings.end());
    b.insert(b.end(), buttons.begin(), buttons.end());
    for (const Event& e : events) { if (e.frame >= frames()) continue; put32(b, e.frame); b.push_back(e.kind); put32(b, (uint32_t)e.value); }
    return b;
}

bool Movie::fromBytes(const std::vector<uint8_t>& bytes, Movie& out, std::string& error) {
    auto fail = [&](const char* m) { error = m; return false; };
    if (bytes.size() < kHeaderV1) return fail("not a movie file (too short)");
    const uint8_t* p = bytes.data();
    if (get32(p) != kMagic) return fail("not a movie file (wrong magic)");
    if (p[4] < 1 || p[4] > kVersion) return fail("unsupported movie version");
    const size_t header = p[4] == 1 ? kHeaderV1 : kHeader;
    if (bytes.size() < header) return fail("not a movie file (too short)");
    Movie m;
    m.version = p[4];
    m.flags = p[5]; m.spinThreads = (uint16_t)(p[6] | p[7] << 8);
    m.romHash = (uint64_t)get32(p + 8) | (uint64_t)get32(p + 12) << 32;
    const uint32_t nSave = get32(p + 16), nFog = get32(p + 20), nBeyond = get32(p + 24), nFrames = get32(p + 28), nEvents = get32(p + 32);
    const uint32_t nSettings = p[4] == 1 ? 0 : get32(p + 36);
    if (m.spinThreads < 1 || m.spinThreads > 64) return fail("movie: bad thread count");
    if (nSave > kMaxBlob || nFog > kMaxBlob || nBeyond > kMaxBlob || nSettings > kMaxBlob) return fail("movie: a saved file is too big");
    if (nFrames > kMaxFrames || nEvents > kMaxEvents) return fail("movie: too many frames or events");
    const size_t need = header + (size_t)nSave + nFog + nBeyond + nSettings + nFrames + (size_t)nEvents * kEventSize;
    if (bytes.size() != need) return fail(bytes.size() < need ? "movie: the file is cut short" : "movie: extra bytes at the end");
    const uint8_t* q = p + header;
    m.save.assign(q, q + nSave); q += nSave;
    m.fog.assign(q, q + nFog); q += nFog;
    m.beyond.assign(q, q + nBeyond); q += nBeyond;
    m.settings.assign(q, q + nSettings); q += nSettings;
    m.buttons.assign(q, q + nFrames); q += nFrames;
    uint32_t prev = 0;
    for (uint32_t i = 0; i < nEvents; i++, q += kEventSize) {
        Event e; e.frame = get32(q); e.kind = q[4]; e.value = (int32_t)get32(q + 5);
        if (e.frame < prev || e.frame >= nFrames) return fail("movie: events out of order or past the last frame");
        if (e.kind == kEvCommand) { if (e.value < 1 || e.value > 255) return fail("movie: bad command"); }
        else if (e.kind == kEvAspect) { if (e.value < 100 || e.value > 10000) return fail("movie: bad picture shape"); }
        else if (e.kind == kEvWindow) { if (e.value < 100 || e.value > 16384) return fail("movie: bad window height"); }
        else return fail("movie: unknown event");
        prev = e.frame; m.events.push_back(e);
    }
    out = std::move(m);
    return true;
}

bool Movie::saveFile(const std::string& path) const {
    const std::vector<uint8_t> b = toBytes();
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) { std::error_code ec; std::filesystem::create_directories(parent, ec); }      // (movies\name.zwm: the folder may not exist yet)
    const std::string tmp = path + ".tmp";
    {   std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
        f.flush();
        if (!f) return false; }
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;                   // (written whole or not at all: a crash keeps the last good file)
}

bool Movie::loadFile(const std::string& path, Movie& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { error = "cannot open " + path; return false; }
    const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return fromBytes(b, out, error);
}
