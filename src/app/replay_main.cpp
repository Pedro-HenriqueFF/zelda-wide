// zelda-wide-replay: plays an input movie (see movie.h) without a window and checks or writes the per-frame hashes (replay.h).
#include "app/movie.h"
#include "core/nes.h"
#include "app/replay.h"
#include "shadow/shadow.h"
#include "wide/widescreen.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

static int usage(const char* exe) {
    std::fprintf(stderr,
        "Usage: %s [--out FILE] [--compare FILE] [--dump FIRST-LAST DIR [--height N] [--canvas-only]] <zelda.nes> <movie.zwm>\n"
        "       %s --info <movie.zwm>\n"
        "  --out FILE      write the per-frame hashes (the baseline of a movie)\n"
        "  --compare FILE  compare with a baseline: exit 0 when identical, 1 at the first difference (frames are counted from 1)\n"
        "  --dump A-B DIR  write the pictures of frames A..B as DIR/f_NNNN.bmp (python3 tools/sheet.py reads them): the window as it was seen,\n"
        "                  with the boxes and the HUD on top; --height N sets its height (default: the recorded one, at most 1080),\n"
        "                  --canvas-only writes the compositor's raw canvas instead\n", exe, exe);
    return 2;
}

int main(int argc, char** argv) {
    std::string rom, moviePath, outPath, comparePath, dumpDir;
    int dumpFrom = -1, dumpTo = -1;
    bool info = false, canvasOnly = false;
    int windowHeight = 0;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--info") info = true;
        else if (a == "--canvas-only") canvasOnly = true;
        else if (a == "--height") { const char* v = next(); if (!v || (windowHeight = std::atoi(v)) < 100 || windowHeight > 8192) return usage(argv[0]); }
        else if (a == "--out" || a == "--compare") { const char* v = next(); if (!v) return usage(argv[0]); (a == "--out" ? outPath : comparePath) = v; }
        else if (a == "--dump") {
            const char* r = next(); const char* d = next();
            if (!r || !d || std::sscanf(r, "%d-%d", &dumpFrom, &dumpTo) != 2 || dumpFrom < 1 || dumpTo < dumpFrom) return usage(argv[0]);
            dumpDir = d; dumpFrom--; dumpTo--;
        }
        else if (a.rfind("--", 0) == 0) return usage(argv[0]);
        else if (info) moviePath = a;
        else if (rom.empty()) rom = a;
        else moviePath = a;
    }
    if (moviePath.empty() || (!info && rom.empty())) return usage(argv[0]);

    Movie movie; std::string err;
    if (!Movie::loadFile(moviePath, movie, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    if (info) {
        std::printf("%u frames (%.1f s), %zu events, ROM hash %016llx, recorded with %u threads, save %zu bytes, fog %zu, beyond file %zu%s%s\n",
                    movie.frames(), movie.frames() / 60.0988, movie.events.size(), (unsigned long long)movie.romHash, (unsigned)movie.spinThreads,
                    movie.save.size(), movie.fog.size(), movie.beyond.size(), (movie.flags & Movie::kNoWide) ? ", --no-wide" : "", (movie.flags & Movie::kNoFog) ? ", --no-fog" : "");
        return 0;
    }

    static Nes nes;                                   // large; keep off the stack
    if (!nes.cart.load(rom, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    static Widescreen wide;
    static ShadowSet shadows;
    ReplayOptions opt; opt.dumpFrom = dumpFrom; opt.dumpTo = dumpTo; opt.dumpDir = dumpDir; opt.canvasOnly = canvasOnly; opt.windowHeight = windowHeight;
    std::vector<FrameHash> hashes;
    const auto t0 = std::chrono::steady_clock::now();
    if (!replayMovie(nes, wide, shadows, movie, opt, hashes, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    uint64_t digest = 0;
    for (const FrameHash& h : hashes) digest = Movie::fnv(&h, sizeof h, digest ? digest : 1469598103934665603ull);
    std::printf("replayed %zu frames in %.1f s (%.0f fps), digest %016llx\n", hashes.size(), sec, sec > 0 ? hashes.size() / sec : 0.0, (unsigned long long)digest);

    if (!outPath.empty()) {
        if (!writeHashes(outPath, movie.romHash, hashes)) { std::fprintf(stderr, "cannot write %s\n", outPath.c_str()); return 2; }
        std::printf("hashes written to %s\n", outPath.c_str());
    }
    if (!comparePath.empty()) {
        std::vector<FrameHash> base; uint64_t baseRom = 0;
        if (!readHashes(comparePath, baseRom, base, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
        const HashDiff d = compareHashes(base, hashes);
        if (d.same()) { std::printf("IDENTICAL: %zu frames, game and picture\n", hashes.size()); return 0; }
        std::printf("DIFFERENT:");
        if (d.firstGame >= 0) std::printf(" the game's memory first differs at frame %d;", d.firstGame + 1);
        if (d.firstPicture >= 0) std::printf(" the picture first differs at frame %d;", d.firstPicture + 1);
        if (d.framesA != d.framesB) std::printf(" the baseline has %zu frames, this run %zu;", d.framesA, d.framesB);
        std::printf("\n(look at it with --dump FIRST-LAST DIR)\n");
        return 1;
    }
    return 0;
}
