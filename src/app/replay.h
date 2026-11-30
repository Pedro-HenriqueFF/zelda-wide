// Replaying a movie (movie.h) without a window: the game, the compositor and the shadow games run through Session exactly as in the front-end,
// and every frame leaves two hashes: of the game's memory (RAM + the save RAM, where the overworld's tiles live) and of the picture (the canvas
// and the overlay the front-end draws on it). Comparing the hashes of two builds finds the first frame where the game or the picture changed.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "app/movie.h"
#include "core/nes.h"
#include "wide/widescreen.h"
#include "shadow/shadow.h"

struct FrameHash { uint64_t ram = 0, pic = 0; };

struct ReplayOptions {
    int dumpFrom = -1, dumpTo = -1;       // frames whose picture is written as <dumpDir>/f_NNNN.bmp (NNNN = frame + 1, as tools/sheet.py reads them)
    std::string dumpDir;
    bool quiet = true;                    // no messages of the front-end (hotkeys, perf)
    bool canvasOnly = false;              // dumps: the compositor's canvas as it is (small, exact) instead of the window with the overlay on top
    int windowHeight = 0;                 // dumps: the window's height in pixels (0 = the one recorded in the movie, at most 1080; 720 for older movies)
};

uint64_t hashPicture(const Canvas& c, const Overlay& ov);
uint64_t hashGame(Nes& nes);
bool writeBmp(const std::string& path, const Canvas& c);
// The window as the player saw it, drawn in software the way main.cpp draws it with SDL: the canvas stretched over the window (smoothed when it is
// bigger than the NES picture), the dim, the overlay pieces (cave and inventory boxes, HUD, texts) at their whole-number scales, the mist and the
// fade to black around a save (0..Session::kFadeFrames). Approximate where SDL smooths (fractionally scaled pieces are drawn sharp).
Canvas composeWindow(const Canvas& canvas, const Overlay& ov, int fade, int winW, int winH);

// `nes` has the ROM loaded (the caller checks nothing yet: the movie's ROM hash is checked here); `wide` and `shadows` are fresh. Applies the movie's
// start state, plays every frame and fills `hashes`. False with a message when the movie does not fit this ROM.
bool replayMovie(Nes& nes, Widescreen& wide, ShadowSet& shadows, const Movie& m, const ReplayOptions& opt, std::vector<FrameHash>& hashes, std::string& error);

// Hash files: a line "ZWH1 <frames> <ROM hash>", then one line per frame: both hashes in hex.
bool writeHashes(const std::string& path, uint64_t romHash, const std::vector<FrameHash>& h);
bool readHashes(const std::string& path, uint64_t& romHash, std::vector<FrameHash>& h, std::string& error);
struct HashDiff { int firstGame = -1, firstPicture = -1; size_t framesA = 0, framesB = 0; bool same() const { return firstGame < 0 && firstPicture < 0 && framesA == framesB; } };
HashDiff compareHashes(const std::vector<FrameHash>& a, const std::vector<FrameHash>& b);
