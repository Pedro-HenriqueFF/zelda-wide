// Input movies and the headless replay: the file format (every kind of mistake), recording, replaying a tiny game that reads the controller
// (same movie = same hashes, any thread count; a changed button, command, picture shape, save or thread count = a different hash at the
// right frame), hash files and picture dumps. Own fixture (a fresh game per replay): no shared state with test_wide.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "../common/test_wide_common.h"
#include "app/movie.h"
#include "app/gamepad.h"
#include "app/menu_input.h"
#include "app/file_menu.h"
#include "app/pad_feedback.h"
#include "wide/geomap.h"
#include "app/replay.h"
#include "app/session.h"
#include "util/bmp.h"
#include "util/tuning.h"
#include "wide/clouds.h"
#include "wide/lighting.h"
#include <cmath>
#include "shadow/shadow.h"
#include "util/parallel.h"

namespace {
// A stand-in for the game's file select, registration and elimination (the logic read in Z_02.asm: the cursor on a file that cannot be chosen is
// moved on by the game, START on the menu goes to the next submode, entries 3 / 4 go to modes $E / $F, SELECT cycles, START on END leaves).
struct FakeFileGame {
    uint8_t prev = 0; int initLeft = 0, frames = 0; int loaded = -1; std::vector<int> deleted; int ended = 0;
    void operator()(Nes& nes) {
        auto& r = nes.ram; frames++;
        const uint8_t pressed = (uint8_t)(nes.pad1 & ~prev), pad = nes.pad1; prev = nes.pad1;
        uint8_t& mode = r[zelda::kGameMode]; uint8_t& sub = r[zelda::kGameSubmode]; uint8_t& upd = r[zelda::kIsUpdatingMode]; uint8_t& cur = r[zelda::kCurSaveSlot];
        const auto act = [&](int i) { return r[zelda::kIsSaveSlotActive + i] != 0; };
        if (mode == zelda::kModeTitle) { mode = zelda::kModeFileSelect; upd = 0; sub = 0; return; }       // (mode 0 submode 1 = the checks, then the file select)
        if (!upd) {
            if (initLeft == 0) initLeft = 4;
            if (--initLeft == 0) {
                upd = 1; sub = 0;
                if (mode == zelda::kModeRegister) { cur = 0; while (cur < 3 && act(cur)) cur++; }
                else if (mode == zelda::kModeElimination) cur = 0;
            }
            return;
        }
        if (mode == zelda::kModeFileSelect) {
            if (sub == 0) {
                if (pressed & BTN_START) { sub = 1; return; }
                if (pressed & BTN_SELECT) cur = (uint8_t)((cur + 1) % 5);
                while (!act(cur)) cur = (uint8_t)((cur + 1) % 5);                // an entry that cannot be chosen: the game moves on
            } else if (cur < 3) { mode = zelda::kModeLoad; loaded = cur; }
            else { mode = (uint8_t)(cur + 0x0B); upd = 0; sub = 0; }
        } else if (mode == zelda::kModeRegister) {
            if ((pressed & BTN_START) && cur == 3) { ended++; mode = zelda::kModeTitle; sub = 1; upd = 1; return; }
            if (pressed & BTN_SELECT) { cur = (uint8_t)((cur + 1) % 4); while (cur < 3 && act(cur)) cur = (uint8_t)((cur + 1) % 4); }
        } else if (mode == zelda::kModeElimination) {
            if (pad == BTN_START && pressed == BTN_START) {
                if (cur == 3) { mode = zelda::kModeRegister; upd = 0; sub = 0; }
                else { deleted.push_back(cur); r[zelda::kIsSaveSlotActive + cur] = 0; }
            } else if (pressed & BTN_SELECT) cur = (uint8_t)((cur + 1) % 4);
        }
    }
};
// The synthetic ROM plus a game of a few instructions: reset puts the game in overworld play and enables the NMI; the NMI reads the controller into $20 and counts frames in $21.
std::vector<uint8_t> gameRom() {
    std::vector<uint8_t> img = makeFakeZeldaRom();
    uint8_t* bank = &img[16 + 7 * 16384];
    const uint8_t reset[] = {0x78, 0xA9, 0x05, 0x85, 0x12, 0xA9, 0x00, 0x85, 0x10, 0xA9, 0x37, 0x85, 0xEB, 0xA9, 0x78, 0x85, 0x70, 0xA9, 0x8D, 0x85, 0x84,
                             0xA9, 0x01, 0x85, 0x11, 0xA9, 0x80, 0x8D, 0x00, 0x20, 0x4C, 0x1E, 0xC0};   // mode 5 (play), overworld, room $37, Link at (120,141), NMI on
    const uint8_t nmi[] = {0xA9, 0x01, 0x8D, 0x16, 0x40, 0xA9, 0x00, 0x8D, 0x16, 0x40, 0xA2, 0x08, 0xAD, 0x16, 0x40, 0x4A, 0x26, 0x20, 0xCA, 0xD0, 0xF7, 0xE6, 0x21, 0x40};
    std::memcpy(bank, reset, sizeof reset); std::memcpy(bank + 0x40, nmi, sizeof nmi);
    bank[0x3FFA] = 0x40; bank[0x3FFB] = 0xC0; bank[0x3FFC] = 0x00; bank[0x3FFD] = 0xC0;
    return img;
}
uint64_t romHash() { auto n = std::make_unique<Nes>(); std::string e; n->cart.loadFromMemory(gameRom(), e); return Movie::romHashOf(n->cart.prgData()); }
size_t saveSize() { auto n = std::make_unique<Nes>(); std::string e; n->cart.loadFromMemory(gameRom(), e); return n->cart.saveRam().size(); }

std::vector<uint8_t> gWorld;                                    // the save RAM the fixture lays the overworld's tiles and attributes in (PlayAreaTiles lives there)
Movie makeMovie(int frames) {
    Movie m; m.romHash = romHash(); m.spinThreads = 4; m.save = gWorld;
    for (int f = 0; f < frames; f++) {
        if (f == 0) m.events.push_back({0, Movie::kEvAspect, 1778});
        if (f == 40) m.recordCommand(Session::kCmdZoomCycle);
        if (f == 70) m.events.push_back({70, Movie::kEvAspect, 1333});
        m.buttons.push_back((uint8_t)((f / 7) & 0xFF));
    }
    return m;
}

bool play(const Movie& m, std::vector<FrameHash>& h, std::string& err, int* spinThreads = nullptr, const ReplayOptions& opt = ReplayOptions(), bool* fileMenu = nullptr) {
    auto nes = std::make_unique<Nes>(); auto wide = std::make_unique<Widescreen>(); auto shadows = std::make_unique<ShadowSet>();
    if (!nes->cart.loadFromMemory(gameRom(), err)) return false;
    const bool ok = replayMovie(*nes, *wide, *shadows, m, opt, h, err);
    if (spinThreads) *spinThreads = shadows->spinThreads;
    if (fileMenu) *fileMenu = wide->fileMenu;
    return ok;
}
}

int main() {
    const bool stages = std::getenv("ZW_TIME") != nullptr;                // (ZW_TIME=1: name each stage on stderr, so a crash shows where it was)
    auto stage = [&](const char* name) { if (stages) { std::fprintf(stderr, "[movie test] %s\n", name); std::fflush(stderr); } };
    { auto ctx = std::make_unique<Ctx>(); if (!ctx->setup()) return 1; gWorld = ctx->nes->cart.saveRam(); }
    // ---- game controller (PS5 / any SDL pad): the mapping, without SDL ----
    stage("gamepad");
    {
        auto press = [](auto set) { PadState p; set(p); return padButtons(p); };
        CHECK_EQ(padButtons(PadState{}), 0);
        CHECK_EQ(press([](PadState& p) { p.south = true; }), BTN_A);        // Cross = A (the sword)
        CHECK_EQ(press([](PadState& p) { p.east = true; }),  BTN_B);        // Circle = B (the item)
        CHECK_EQ(press([](PadState& p) { p.back = true; }),  BTN_SELECT);   // Create
        CHECK_EQ(press([](PadState& p) { p.start = true; }), BTN_START);    // Options
        CHECK_EQ(press([](PadState& p) { p.up = true; }),    BTN_UP);
        CHECK_EQ(press([](PadState& p) { p.down = true; }),  BTN_DOWN);
        CHECK_EQ(press([](PadState& p) { p.left = true; }),  BTN_LEFT);
        CHECK_EQ(press([](PadState& p) { p.right = true; }), BTN_RIGHT);
        // the left stick: a dead zone, then the four directions (y grows downwards)
        CHECK_EQ(press([](PadState& p) { p.stickX = kPadDeadZone; p.stickY = -kPadDeadZone; }), 0);              // exactly on the edge: still centred
        CHECK_EQ(press([](PadState& p) { p.stickX = kPadDeadZone + 1; }),  BTN_RIGHT);
        CHECK_EQ(press([](PadState& p) { p.stickX = -kPadDeadZone - 1; }), BTN_LEFT);
        CHECK_EQ(press([](PadState& p) { p.stickY = kPadDeadZone + 1; }),  BTN_DOWN);
        CHECK_EQ(press([](PadState& p) { p.stickY = -kPadDeadZone - 1; }), BTN_UP);
        CHECK_EQ(press([](PadState& p) { p.stickX = 32767; p.stickY = -32768; }), BTN_RIGHT | BTN_UP);          // full travel, diagonal
        // stick and D-pad together add up; buttons are independent of the stick
        CHECK_EQ(press([](PadState& p) { p.up = true; p.stickX = 30000; p.east = true; p.south = true; }), BTN_UP | BTN_RIGHT | BTN_A | BTN_B);
        CHECK_EQ(press([](PadState& p) { p.west = true; }),  BTN_A);        // Square = A too
        CHECK_EQ(press([](PadState& p) { p.north = true; }), BTN_B);        // Triangle = B too
        CHECK_EQ(press([](PadState& p) { p.west = true; p.north = true; }), BTN_A | BTN_B);
        // triggers with hysteresis: pressed past 16000, held until below 8000
        CHECK(!triggerHeld(false, kTriggerPress)); CHECK(triggerHeld(false, kTriggerPress + 1));
        CHECK(triggerHeld(true, kTriggerRelease + 1)); CHECK(!triggerHeld(true, kTriggerRelease));
        // the front-end actions are not NES buttons
        CHECK_EQ(press([](PadState& p) { p.l2 = p.r2 = p.l3 = p.r3 = p.touchpad = true; p.rightX = 32767; p.rightY = -32768; }), 0);
        CHECK_EQ(press([](PadState& p) { p.l1 = true; p.r1 = true; }), 0);
        { PadState up, l, r, both; l.l1 = true; r.r1 = true; both.l1 = both.r1 = true;
          CHECK(padPressed(up, l).l1 && !padPressed(up, l).r1); CHECK(padPressed(up, r).r1 && !padPressed(up, r).l1);
          CHECK(!padPressed(l, l).l1);                                                    // held: no new press
          CHECK(padPressed(l, both).r1 && !padPressed(l, both).l1);                       // r1 added while l1 is held
          CHECK(!padPressed(both, up).l1 && !padPressed(both, up).r1); }                  // released: nothing
        { PadState up, t; t.l2 = true; CHECK(padPressed(up, t).l2 && !padPressed(t, t).l2 && !padPressed(up, t).r2);
          t = PadState{}; t.r2 = true; CHECK(padPressed(up, t).r2 && !padPressed(up, t).l2);
          t = PadState{}; t.touchpad = true; CHECK(!padPressed(up, t).touchpad); }                  // (the touchpad is a TapHold, not an edge)
        // touchpad: a short press is a tap, a long one a hold that ends on release
        { TapHold th; CHECK(th.update(false) == Tap::None);
          CHECK(th.update(true) == Tap::None); CHECK(th.update(false) == Tap::Tap);                          // 1 frame down: tap
          for (int f = 0; f < TapHold::kHoldFrames - 1; f++) th.update(true);                                // 14 frames down in all
          CHECK(th.update(false) == Tap::Tap);                                                               // still a tap
          Tap got = Tap::None; int starts = 0;
          for (int f = 0; f < 40; f++) { got = th.update(true); if (got == Tap::HoldStart) starts++; }
          CHECK_EQ(starts, 1); CHECK(th.update(false) == Tap::HoldEnd); CHECK(th.update(false) == Tap::None);   // one start, one end, no tap
          CHECK(th.update(true) == Tap::None); CHECK(th.update(false) == Tap::Tap); }                        // and it starts over
        // the geography kinds (wide/geomap.h): the tile id says what a tile is, the hue of its palette colours which family
        { using namespace geomap;
          CHECK(familyOfColor(0x00) == Family::Gray && familyOfColor(0x2D) == Family::Gray && familyOfColor(0x0F) == Family::Gray && familyOfColor(0x30) == Family::Gray && familyOfColor(0x3E) == Family::Gray);
          CHECK(familyOfColor(0x17) == Family::Brown && familyOfColor(0x28) == Family::Brown && familyOfColor(0x36) == Family::Brown && familyOfColor(0x07) == Family::Brown);
          CHECK(familyOfColor(0x09) == Family::Green && familyOfColor(0x1A) == Family::Green && familyOfColor(0x2B) == Family::Green);
          CHECK(familyOfColor(0x11) == Family::Blue && familyOfColor(0x22) == Family::Blue && familyOfColor(0x13) == Family::Blue && familyOfColor(0x2C) == Family::Blue);
          { const uint8_t col[3] = {0x29, 0x17, 0x0F}; const int cnt[3] = {30, 10, 20};
            CHECK(tileFamily(col, cnt) == Family::Green); }                                                   // the most pixels; the black outline does not vote
          { const uint8_t col[3] = {0x29, 0x07, 0x0F}; const int cnt[3] = {5, 40, 12};                         // a curved green wall: mostly a dark brown outline
            CHECK(tileFamily(col, cnt) == Family::Green); }                                                   // (dark colours are left out while a lighter one is there)
          { const uint8_t col[3] = {0x09, 0x07, 0x0F}; const int cnt[3] = {3, 5, 2};
            CHECK(tileFamily(col, cnt) == Family::Brown); }                                                   // all dark: they all vote
          { const uint8_t col[3] = {0x29, 0x17, 0x10}; const int cnt[3] = {10, 10, 0};
            CHECK(tileFamily(col, cnt) == Family::Green); }                                                   // a tie: green first
          { const uint8_t col[3] = {0x29, 0x17, 0x10}; const int cnt[3] = {0, 0, 0}; CHECK(tileFamily(col, cnt) == Family::None); }
          { const uint8_t col[3] = {0x22, 0x37, 0x0F}; const int cnt[3] = {40, 10, 14}; CHECK(tileFamily(col, cnt) == Family::Blue); }   // a shore tile that is mostly water
          CHECK(groupOf(0x26, false) == Group::Ground && groupOf(0x9C, true) == Group::Ground && groupOf(0x00, true) == Group::Ground);   // plain ground, or a tile with no colour of its own
          CHECK(groupOf(0xC4, false) == Group::Tree && groupOf(0xC7, false) == Group::Tree && groupOf(0xC8, false) == Group::Rock && groupOf(0xDF, false) == Group::Rock && groupOf(0xCE, false) == Group::Rock);
          CHECK(groupOf(0x9C, false) == Group::Other && groupOf(0xA0, false) == Group::Other && groupOf(0xB4, false) == Group::Other && groupOf(0xE0, false) == Group::Other && groupOf(0x78, false) == Group::Other);   // statues, bushes, shores...: structures
          CHECK(groupOf(0x24, false) == Group::Fixed && groupOf(0x70, false) == Group::Fixed && groupOf(0x88, false) == Group::Fixed && groupOf(0x74, false) == Group::Fixed && groupOf(0x85, false) == Group::Fixed);
          CHECK(groupOf(0x90, false) == Group::Fixed && groupOf(0x89, false) == Group::Fixed && groupOf(0x98, false) == Group::Fixed && groupOf(0x99, false) == Group::Other && groupOf(0xBC, false) == Group::Fixed);
          CHECK(fixedKind(0x24) == kEntrance && fixedKind(0x73) == kEntrance && fixedKind(0x88) == kEntrance && fixedKind(0x75) == kPath && fixedKind(0x86) == kSand && fixedKind(0x93) == kWater && fixedKind(0xBD) == kGrave);
          CHECK(kindFor(Group::Rock, Family::Green) == kGreenWall && kindFor(Group::Rock, Family::Gray) == kGrayWall && kindFor(Group::Rock, Family::Brown) == kBrownWall && kindFor(Group::Rock, Family::None) == kBrownWall);
          CHECK(kindFor(Group::Tree, Family::Green) == kGreenTree && kindFor(Group::Tree, Family::Gray) == kGrayTree && kindFor(Group::Tree, Family::Brown) == kBrownTree);
          CHECK(kindFor(Group::Ground, Family::Gray) == kGrayGround && kindFor(Group::Ground, Family::Brown) == kGround && kindFor(Group::Ground, Family::Green) == kGround && kindFor(Group::Ground, Family::None) == kGround);
          CHECK(kindFor(Group::Other, Family::Blue) == kWater && kindFor(Group::Other, Family::Green) == kGreenTree && kindFor(Group::Other, Family::Gray) == kGrayTree && kindFor(Group::Other, Family::Brown) == kBrownWall);
          { int c[5] = {0, 3, 9, 1, 40};                                                                         // None, Brown, Green, Gray, Blue
            CHECK(majorityOf(c) == Family::Green);                                                             // (blue never counts: water and shores are not walls)
            int d[5] = {7, 4, 4, 0, 0}; CHECK(majorityOf(d) == Family::Green);                                 // a tie: green first
            int e[5] = {7, 0, 0, 0, 3}; CHECK(majorityOf(e) == Family::None);
            int f[5] = {0, 2, 0, 5, 0}; CHECK(majorityOf(f) == Family::Gray); }
          CHECK(familyFor(Group::Rock, Family::Brown, Family::Green) == Family::Green);                         // a brown corner tile in a green screen: green
          CHECK(familyFor(Group::Tree, Family::Brown, Family::Gray) == Family::Gray && familyFor(Group::Ground, Family::Brown, Family::Gray) == Family::Gray);
          CHECK(familyFor(Group::Rock, Family::Brown, Family::None) == Family::Brown);                         // nothing to follow: its own
          CHECK(familyFor(Group::Other, Family::Blue, Family::Green) == Family::Blue);                         // a shore stays blue
          { const geomap::Kind k[4] = {kWater, kWater, kWater, kGround}; CHECK(squareOf(k) == kWater); }
          { const geomap::Kind k[4] = {kGreenTree, kGround, kGround, kGround}; CHECK(squareOf(k) == kGround); }                // ground is the commonest
          { const geomap::Kind k[4] = {kBrownTree, kBrownTree, kGround, kGround}; CHECK(squareOf(k) == kBrownTree); }          // a tie: the feature wins
          { const geomap::Kind k[4] = {kBrownWall, kBrownWall, kGreenTree, kGreenTree}; CHECK(squareOf(k) == kBrownWall); }    // two features: the wall first
          { const geomap::Kind k[4] = {kGrayGround, kGrayGround, kGround, kGround}; CHECK(squareOf(k) == kGrayGround); }       // gray ground beats plain on a tie
          { const geomap::Kind k[4] = {kEntrance, kEntrance, kGround, kGround}; CHECK(squareOf(k) == kEntrance); }             // two entrance tiles: a cave mouth
          { const geomap::Kind k[4] = {kEntrance, kGround, kGround, kGround}; CHECK(squareOf(k) == kGround); }                 // one: nothing
          { const geomap::Kind k[4] = {kEntrance, kBrownWall, kBrownWall, kGround}; CHECK(squareOf(k) == kBrownWall); }
          { const geomap::Kind k[4] = {kEntrance, kEntrance, kEntrance, kEntrance}; CHECK(squareOf(k) == kEntrance); }         // stairs
          // colours: the adjustments, and each kind has its own flat colour
          { auto sat = [](uint32_t v) { const int r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255, mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)); return mx ? (mx - mn) * 100 / mx : 0; };
            auto luma = [](uint32_t v) { return (v >> 16 & 255) + (v >> 8 & 255) + (v & 255); };
            CHECK(sat(colorOf(kGreenTree)) > sat(colorOf(kGreenWall)) + 20);                                          // green trees: more saturated than green walls
            CHECK((colorOf(kBrownTree) >> 16 & 255) > (colorOf(kBrownWall) >> 16 & 255) && (colorOf(kBrownTree) >> 8 & 255) > (colorOf(kBrownWall) >> 8 & 255));   // brown trees: lighter, more orange
            CHECK(sat(colorOf(kSand)) > sat(colorOf(kGround)) + 20 && (colorOf(kSand) & 255) < (colorOf(kGround) & 255));   // sand: more yellow than the ground
            CHECK(luma(colorOf(kGrayWall)) > luma(colorOf(kGrayGround)) + 100);                                       // gray walls: lighter than the gray ground
            CHECK(sat(colorOf(kGrayGround)) == 0 && sat(colorOf(kGrayWall)) == 0);
            CHECK(colorOf(kEntrance) == 0xFF000000u && colorOf((geomap::Kind)200) == colorOf(kGround));
            for (int a = 0; a < kKinds; a++) for (int b = a + 1; b < kKinds; b++) CHECK(colorOf((geomap::Kind)a) != colorOf((geomap::Kind)b)); }   // (every kind is told apart)
          // the hand-picked corrections (m132): shore tiles and the screens whose structures have a fixed kind
          CHECK(!isShoreTile(0x77) && isShoreTile(0x78) && isShoreTile(0x7B) && isShoreTile(0x83) && !isShoreTile(0x84) && !isShoreTile(0x26));
          CHECK(structureKindOverride(0x1F) == kGreenTree);                                                  // the trunks round the dungeon entrance of $1F
          CHECK(structureKindOverride(0x3C) == kGreenWall && structureKindOverride(0x45) == kGreenWall);     // the structures round the entrances of $3C and $45: green mountain
          for (int room : {0x10, 0x11, 0x12, 0x13, 0x70}) CHECK(structureKindOverride(room) == kBrownTree);  // the dead tree stumps
          for (int room : {0x00, 0x0F, 0x14, 0x1E, 0x20, 0x37, 0x3B, 0x3D, 0x44, 0x46, 0x6F, 0x71, 0x7F}) CHECK(structureKindOverride(room) == kKinds);   // (every other screen: none; $37 has the same stump tiles)
          // finishRoom: a desert turns its ground to sand; the foot of a waterfall is water
          { auto room = std::make_unique<Room>();
            for (int n = 0; n < kDesertSquares - 1; n++) room->sq[n][3] = kSand;
            finishRoom(*room); CHECK(room->sq[10][10] == kGround && room->sq[0][3] == kSand);                        // one sand square short: still ground
            room->sq[kDesertSquares - 1][3] = kSand; finishRoom(*room);
            CHECK(room->sq[10][10] == kSand && room->sq[0][0] == kSand);                                             // a desert: all the ground is sand
            room->sq[10][11] = kGrayGround; finishRoom(*room); CHECK(room->sq[10][11] == kGrayGround);               // (gray ground stays)
            auto r2 = std::make_unique<Room>(); r2->sq[3][5] = kWater; r2->sq[4][5] = kEntrance; r2->sq[7][8] = kBrownWall; r2->sq[8][8] = kEntrance;
            r2->sq[0][2] = kEntrance; r2->sq[5][2] = kEntrance; r2->sq[4][2] = kWater;
            finishRoom(*r2);
            CHECK(r2->sq[4][5] == kWater);                                                                           // water above: the waterfall cave is water
            CHECK(r2->sq[8][8] == kEntrance && r2->sq[0][2] == kEntrance);                                           // a wall above, or the screen's top row: a real entrance
            CHECK(r2->sq[5][2] == kWater); }
        }
        // fullscreen: both stick clicks, once
        { PadState up, one, both; one.l3 = true; both.l3 = both.r3 = true;
          CHECK(!padFullscreenChord(up, one)); CHECK(padFullscreenChord(up, both)); CHECK(padFullscreenChord(one, both));
          CHECK(!padFullscreenChord(both, both)); CHECK(!padFullscreenChord(both, one)); }
        // the right stick: one flick per push, the larger axis wins, re-armed near the centre
        { FlickDetector f;
          CHECK(f.update(0, 0) == Flick::None); CHECK(f.update(kFlickPress - 1, 0) == Flick::None);        // not far enough
          CHECK(f.update(0, -kFlickPress) == Flick::Up);
          CHECK(f.update(0, -32768) == Flick::None);                                                        // still pushed: nothing more
          CHECK(f.update(0, kFlickRelease + 1000) == Flick::None); CHECK(f.update(0, -kFlickPress) == Flick::None);   // not back at the centre yet
          CHECK(f.update(100, 100) == Flick::None);
          CHECK(f.update(0, kFlickPress) == Flick::Down); f.update(0, 0);
          CHECK(f.update(-kFlickPress, 0) == Flick::Left); f.update(0, 0);
          CHECK(f.update(kFlickPress, 0) == Flick::Right); f.update(0, 0);
          CHECK(f.update(30000, -26000) == Flick::Right); f.update(0, 0);                                    // diagonal: the larger axis
          CHECK(f.update(-26000, 30000) == Flick::Down); }
        // holding a key / button: once at once, then after 12 frames every 2nd frame
        { HoldRepeat h; std::string got;
          for (int f = 0; f < 20; f++) got += h.update(true) ? '1' : '0';
          CHECK(got == "10000000000010101010");
          CHECK(!h.update(false)); CHECK(h.update(true));                                                   // released: starts over
          HoldRepeat g; for (int f = 0; f < 5; f++) g.update(true); g.update(false);
          CHECK(g.update(true)); }

    }
    // ---- SELECT = next B item; the cross and A in the file select and the CONTINUE screen ----
    stage("menu input");
    {
        auto ctx = std::make_unique<Ctx>(); if (!ctx->setup()) return 1;
        Nes& nes = *ctx->nes;
        auto clearItems = [&] { for (int i = 0; i < 0x20; i++) nes.ram[zelda::kItems + i] = 0; nes.ram[zelda::kSelectedItem] = 0; };
        auto sel = [&] { return (int)nes.ram[zelda::kSelectedItem]; };
        // cycleBItem: the game's rule (slots 0-8, bow skipped, arrow needs the bow, potion -> letter, boomerang pseudo-slot 0)
        clearItems(); nes.ram[zelda::kItems + 1] = 1; nes.ram[zelda::kItems + 4] = 1;         // bombs, candle
        nes.ram[zelda::kSelectedItem] = 1;
        CHECK(menuinput::cycleBItem(nes)); CHECK_EQ(sel(), 4);
        CHECK(menuinput::cycleBItem(nes)); CHECK_EQ(sel(), 1);                                // wraps round
        nes.ram[zelda::kItems + 3] = 1;                                                       // the bow slot is never chosen
        CHECK(menuinput::cycleBItem(nes)); CHECK_EQ(sel(), 4);
        nes.ram[zelda::kSelectedItem] = 1; nes.ram[zelda::kItems + 2] = 1; nes.ram[zelda::kBow] = 0;   // an arrow without the bow is skipped
        menuinput::cycleBItem(nes); CHECK_EQ(sel(), 4);
        nes.ram[zelda::kSelectedItem] = 1; nes.ram[zelda::kBow] = 1;                          // with the bow it is chosen
        menuinput::cycleBItem(nes); CHECK_EQ(sel(), 2);
        clearItems(); nes.ram[zelda::kItems + 1] = 1; nes.ram[zelda::kItems + 0x1D] = 1;      // a boomerang makes slot 0 available
        nes.ram[zelda::kSelectedItem] = 1; menuinput::cycleBItem(nes); CHECK_EQ(sel(), 0);
        menuinput::cycleBItem(nes); CHECK_EQ(sel(), 1);
        clearItems(); nes.ram[zelda::kItems + 1] = 1; nes.ram[zelda::kItems + 0x0F] = 1;      // letter without potion: slot $0F, then on
        nes.ram[zelda::kSelectedItem] = 1; menuinput::cycleBItem(nes); CHECK_EQ(sel(), 0x0F);
        menuinput::cycleBItem(nes); CHECK_EQ(sel(), 1);
        nes.ram[zelda::kItems + 7] = 1; nes.ram[zelda::kPotion] = 1; nes.ram[zelda::kSelectedItem] = 1;   // a potion: its own slot
        menuinput::cycleBItem(nes); CHECK_EQ(sel(), 7);
        clearItems(); nes.ram[zelda::kItems + 4] = 1; nes.ram[zelda::kSelectedItem] = 4;       // the only item: nothing changes
        CHECK(!menuinput::cycleBItem(nes)); CHECK_EQ(sel(), 4);
        clearItems(); nes.ram[zelda::kSelectedItem] = 6; menuinput::cycleBItem(nes); CHECK_EQ(sel(), 0);   // no items: slot 0
        nes.ram[zelda::kSelectedItem] = 0x0F; nes.ram[zelda::kItems + 1] = 1; menuinput::cycleBItem(nes); CHECK_EQ(sel(), 1);   // (a stray value never indexes out of range)

        // the file select: DOWN = the game's SELECT, UP = the entry before, A = START
        nes.ram[zelda::kIsUpdatingMode] = 1; nes.ram[zelda::kGameMode] = zelda::kModeFileSelect; nes.ram[zelda::kGameSubmode] = 0;
        for (int i = 0; i < 5; i++) nes.ram[zelda::kIsSaveSlotActive + i] = 1;
        nes.ram[zelda::kCurSaveSlot] = 2;
        CHECK_EQ(menuinput::menuButtons(nes, BTN_DOWN, BTN_DOWN), BTN_DOWN | BTN_SELECT);
        CHECK_EQ(nes.ram[zelda::kCurSaveSlot], 2);                                           // (the game moves it)
        CHECK_EQ(menuinput::menuButtons(nes, BTN_UP, BTN_UP), BTN_UP | BTN_SELECT);
        CHECK_EQ(nes.ram[zelda::kCurSaveSlot], 0);                                           // the game's +1 lands on entry 1
        nes.ram[zelda::kCurSaveSlot] = 0; nes.ram[zelda::kIsSaveSlotActive + 4] = 0;         // wraps round past entry 4 (cannot be chosen): the target is 3
        menuinput::menuButtons(nes, BTN_UP, BTN_UP); CHECK_EQ(nes.ram[zelda::kCurSaveSlot], 2);   // (cursor put on 2, the game's +1 lands on 3)
        nes.ram[zelda::kCurSaveSlot] = 1; nes.ram[zelda::kIsSaveSlotActive + 0] = 0;         // entries 0 and 4 cannot be chosen: UP from 1 skips them to 3
        menuinput::menuButtons(nes, BTN_UP, BTN_UP); CHECK_EQ(nes.ram[zelda::kCurSaveSlot], 2);
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A | BTN_START);
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, 0), BTN_A);                              // held, not pressed: nothing
        nes.ram[zelda::kGameSubmode] = 1;                                                    // not the menu any more (loading)
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A);
        nes.ram[zelda::kGameSubmode] = 0; nes.ram[zelda::kIsUpdatingMode] = 0;               // still being set up
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A);
        nes.ram[zelda::kIsUpdatingMode] = 1; nes.ram[zelda::kGameMode] = 0x0F;               // elimination: never remapped (A would delete a file)
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A);

        // CONTINUE / SAVE / RETRY: the selection is the submode
        nes.ram[zelda::kGameMode] = zelda::kModeContinue; nes.ram[zelda::kGameSubmode] = 0;
        menuinput::menuButtons(nes, BTN_DOWN, BTN_DOWN); CHECK_EQ(nes.ram[zelda::kGameSubmode], 1);
        menuinput::menuButtons(nes, BTN_DOWN, BTN_DOWN); menuinput::menuButtons(nes, BTN_DOWN, BTN_DOWN); CHECK_EQ(nes.ram[zelda::kGameSubmode], 0);
        menuinput::menuButtons(nes, BTN_UP, BTN_UP); CHECK_EQ(nes.ram[zelda::kGameSubmode], 2);
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A | BTN_START);
        nes.ram[zelda::kGameSubmode] = 0x81;                                                 // already chosen (flashing): the cross does nothing
        menuinput::menuButtons(nes, BTN_DOWN, BTN_DOWN); CHECK_EQ(nes.ram[zelda::kGameSubmode], 0x81);
        CHECK_EQ(menuinput::menuButtons(nes, BTN_A, BTN_A), BTN_A);

        // backwards: the same rule, the other way round
        clearItems(); nes.ram[zelda::kItems + 1] = 1; nes.ram[zelda::kItems + 4] = 1; nes.ram[zelda::kItems + 0x1D] = 1;   // boomerang, bombs, candle
        nes.ram[zelda::kSelectedItem] = 1; CHECK(menuinput::cycleBItem(nes, -1)); CHECK_EQ(sel(), 0);
        menuinput::cycleBItem(nes, -1); CHECK_EQ(sel(), 4);                                   // wraps round the other way
        nes.ram[zelda::kItems + 3] = 1; nes.ram[zelda::kItems + 2] = 1; nes.ram[zelda::kBow] = 1; nes.ram[zelda::kSelectedItem] = 4;
        menuinput::cycleBItem(nes, -1); CHECK_EQ(sel(), 2);                                   // (the bow slot 3 is skipped)
        menuinput::cycleBItem(nes, -1); CHECK_EQ(sel(), 1);
        nes.ram[zelda::kSelectedItem] = 0x0F; menuinput::cycleBItem(nes, -1); CHECK_EQ(sel(), 4);   // a stray value never indexes out of range

        // through Session::command: item cycling only while playing; the old SELECT does nothing of the kind
        { auto shadows = std::make_unique<ShadowSet>(); Session sess(nes, ctx->ws, *shadows); sess.quiet = true;
          clearItems(); nes.ram[zelda::kItems + 1] = 1; nes.ram[zelda::kItems + 4] = 1;
          ctx->setState(zelda::kModePlay, 0x77); nes.ram[zelda::kMenuState] = 0; nes.ram[zelda::kSelectedItem] = 1;
          sess.stepFrame(0); sess.command(Session::kCmdItemNext); CHECK_EQ(sel(), 4);
          sess.command(Session::kCmdItemNext); CHECK_EQ(sel(), 1);
          sess.command(Session::kCmdItemPrev); CHECK_EQ(sel(), 4);
          sess.stepFrame(BTN_SELECT); sess.stepFrame(0); CHECK_EQ(sel(), 4);                   // SELECT is the game's pause now: no item change
          nes.ram[zelda::kMenuState] = 8; sess.command(Session::kCmdItemNext); CHECK_EQ(sel(), 4);    // the open inventory
          nes.ram[zelda::kMenuState] = 3; sess.command(Session::kCmdItemNext); CHECK_EQ(sel(), 4);    // the inventory sliding open
          nes.ram[zelda::kMenuState] = 0; nes.ram[zelda::kGameMode] = zelda::kModeScroll; sess.command(Session::kCmdItemNext); CHECK_EQ(sel(), 4);   // not playing
          sess.command(Session::kCmdPeekOn); CHECK(ctx->ws.peekMap); sess.command(Session::kCmdPeekOff); CHECK(!ctx->ws.peekMap);
          // water: both effects together
          ctx->ws.waterReflections = true; ctx->ws.waterWaves = false; sess.command(Session::kCmdWater);
          CHECK(!ctx->ws.waterReflections && !ctx->ws.waterWaves);                             // either on -> both off
          sess.command(Session::kCmdWater); CHECK(ctx->ws.waterReflections && ctx->ws.waterWaves); }

        // the rumble and the light (pad_feedback): from the hearts in RAM
        { auto setHearts = [&](int containers, int full, int partial, uint8_t mode) {
              nes.ram[zelda::kHeartValues] = (uint8_t)(((containers - 1) << 4) | full); nes.ram[zelda::kHeartPartial] = (uint8_t)partial; nes.ram[zelda::kGameMode] = mode; };
          setHearts(3, 2, 0xFF, zelda::kModePlay);
          CHECK_EQ(healthUnits(nes), 765); CHECK_EQ(maxHealthUnits(nes), 765);
          CHECK(heartsValid(zelda::kModePlay) && heartsValid(zelda::kModeScroll) && heartsValid(zelda::kModeCave) && heartsValid(zelda::kModeDeath));
          CHECK(heartsValid(zelda::kModeEnter) && heartsValid(zelda::kModeCellar) && heartsValid(zelda::kModeShortcut) && heartsValid(zelda::kModeStairs));
          CHECK(!heartsValid(zelda::kModeTitle) && !heartsValid(zelda::kModeFileSelect) && !heartsValid(zelda::kModeContinue) && !heartsValid(zelda::kModeEndLevel));
          PadFeedbackTracker t;
          PadFeedback f = t.update(nes);
          CHECK(!f.rumble && f.setLed && f.g == 255 && f.r == 0 && f.b == 0);                  // full health: green
          f = t.update(nes); CHECK(!f.setLed && !f.rumble);                                   // unchanged: nothing happens, the light is not rewritten
          setHearts(3, 2, 0x7F, zelda::kModePlay);                                             // half a heart lost
          f = t.update(nes); CHECK(f.rumble && f.low > 0 && f.ms > 0 && f.setLed);
          const int small = f.low; const int smallMs = f.ms;
          setHearts(3, 0, 0x7F, zelda::kModePlay);                                             // two hearts lost: harder and longer
          f = t.update(nes); CHECK(f.rumble && f.low > small && f.ms > smallMs);
          CHECK(f.setLed && f.r > f.g);                                                         // low health: reddish
          setHearts(3, 1, 0xFF, zelda::kModePlay);                                             // healing: no rumble
          f = t.update(nes); CHECK(!f.rumble);
          setHearts(3, 0, 0, zelda::kModeDeath);                                               // death: full strength, long
          f = t.update(nes); CHECK(f.rumble && f.low == 0xFFFF && f.ms >= 500 && f.r == 255 && f.g == 0);
          setHearts(3, 2, 0xFF, zelda::kModeContinue);                                         // GAME OVER screen: calm light, hearts do not count
          f = t.update(nes); CHECK(!f.rumble && f.setLed && f.b == 255 && f.r == 0);
          setHearts(3, 2, 0xFF, zelda::kModePlay);                                             // a new game: hearts "jump" up, never a rumble
          f = t.update(nes); CHECK(!f.rumble);
          setHearts(3, 0, 0x10, zelda::kModeFileSelect); f = t.update(nes);                   // (not valid: prev forgotten)
          setHearts(3, 0, 0x10, zelda::kModePlay); f = t.update(nes); CHECK(!f.rumble);       // entering play with less health than before: no rumble
          t.resendLight(); f = t.update(nes); CHECK(f.setLed);                                 // a new pad gets the colour again
          setHearts(1, 0, 0xFF, zelda::kModePlay); PadFeedbackTracker t2; t2.update(nes);      // one container at full: green; the max is read from the containers
          CHECK_EQ(maxHealthUnits(nes), 255);
          gPadFeel.base = 1000; gPadFeel.step = 100; gPadFeel.ms = 10; gPadFeel.msStep = 5; gPadFeel.deathMs = 77;       // the player's rumble numbers (settings file)
          setHearts(3, 2, 0xFF, zelda::kModePlay); PadFeedbackTracker t3; t3.update(nes);
          setHearts(3, 2, 0x7F, zelda::kModePlay); f = t3.update(nes); CHECK_EQ(f.low, 1100); CHECK_EQ(f.ms, 15);
          setHearts(3, 0, 0, zelda::kModeDeath); f = t3.update(nes); CHECK_EQ(f.low, 0xFFFF); CHECK_EQ(f.ms, 77);
          gPadFeel = PadFeel(); }
    }
    // ---- the settings file (util/tuning.h) ----
    stage("file menu");
    {   // the file select, save file first: the box, the cursor, the game's own registration and elimination driven with scripted buttons
        auto nes_h = std::make_unique<Nes>(); Nes& nes = *nes_h;
        FakeFileGame game; filemenu::Step stepGame = [&](Nes& n) { game(n); };
        Widescreen::FileBox box; bool hidden = false;
        auto setup = [&](bool a0, bool a1, bool a2) {
            std::memset(nes.ram, 0, sizeof nes.ram); game = FakeFileGame(); box = Widescreen::FileBox(); hidden = false;
            nes.ram[zelda::kGameMode] = zelda::kModeFileSelect; nes.ram[zelda::kIsUpdatingMode] = 1; nes.ram[zelda::kGameSubmode] = 0;
            nes.ram[zelda::kIsSaveSlotActive] = a0; nes.ram[zelda::kIsSaveSlotActive + 1] = a1; nes.ram[zelda::kIsSaveSlotActive + 2] = a2;
            nes.ram[zelda::kIsSaveSlotActive + 3] = nes.ram[zelda::kIsSaveSlotActive + 4] = 1;
        };
        auto press = [&](uint8_t b) { return filemenu::step(nes, box, b, b, hidden, stepGame); };    // one frame of this button going down
        auto ramOf = [&](uint16_t a) { return nes.ram[a]; };
        setup(false, true, true);                                                  // browse: starts on the first file that exists, moves over the three files only
        press(0); CHECK_EQ(box.slot, 1); CHECK_EQ(box.phase, 0);
        CHECK_EQ(ramOf(zelda::kCurSaveSlot), 3);                                   // the game's cursor is parked on REGISTER (always chosen), so it never moves ours
        CHECK_EQ(press(BTN_DOWN), BTN_DOWN); CHECK_EQ(box.slot, 2);
        press(BTN_DOWN); CHECK_EQ(box.slot, 0);       // (an empty file can be under the cursor)
        press(BTN_UP); CHECK_EQ(box.slot, 2);
        CHECK_EQ(press(BTN_START), 0);                                             // the game never sees START / SELECT here
        CHECK_EQ(box.phase, (int)filemenu::kOptions);                              // (START chose the used file)
        game(nes); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 3);                        // one game frame later the cursor is still where we parked it
        press(BTN_B); CHECK_EQ(box.phase, 0);
        CHECK_EQ(press(BTN_SELECT), 0); CHECK_EQ(box.slot, 0);                     // SELECT = the next file
        press(BTN_A);                                                              // an empty file: the game's registration, the file ready
        CHECK(hidden); CHECK_EQ(ramOf(zelda::kGameMode), zelda::kModeRegister); CHECK_EQ(ramOf(zelda::kIsUpdatingMode), 1); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 0);
        CHECK(game.loaded < 0 && game.deleted.empty());
        {   // the A / START that chose the empty file must not reach the game's registration (a letter typed / the registration ended at once)
            const uint8_t keys[2] = {BTN_A, BTN_START};
            for (int k = 0; k < 2; k++) {
                setup(true, true, false); filemenu::buttons(nes, box, 0, 0, hidden, stepGame); box.slot = 2;
                uint8_t out = filemenu::buttons(nes, box, keys[k], keys[k], hidden, stepGame);          // the press: registration runs, the game sees nothing of it
                CHECK(hidden); CHECK_EQ(out, 0); CHECK_EQ(ramOf(zelda::kGameMode), zelda::kModeRegister); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 2); CHECK_EQ(box.regSlot, 2);
                for (int f = 0; f < 3; f++) {                                                           // still held: still nothing
                    out = filemenu::buttons(nes, box, keys[k], 0, hidden, stepGame);
                    CHECK_EQ(out, 0); nes.pad1 = out; game(nes);
                }
                CHECK_EQ(game.ended, 0); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 2);
                CHECK_EQ(filemenu::buttons(nes, box, 0, 0, hidden, stepGame), 0);                        // let go
                CHECK_EQ(filemenu::buttons(nes, box, keys[k], keys[k], hidden, stepGame), keys[k]);      // a new press is the game's (START: the registration ends)
                CHECK_EQ(ramOf(zelda::kCurSaveSlot), k == 1 ? 3 : 2);
            }
        }
        setup(true, false, false); box.slot = 0; press(0);                          // two free files: the game starts on the first one, SELECT moves on to the chosen one
        press(BTN_DOWN); press(BTN_DOWN); CHECK_EQ(box.slot, 2);
        press(BTN_A); CHECK_EQ(ramOf(zelda::kGameMode), zelda::kModeRegister); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 2);
        setup(true, true, true); press(0);                                         // PLAY: the game sees START on that file
        press(BTN_DOWN); CHECK_EQ(box.slot, 1);
        press(BTN_A); CHECK_EQ(box.phase, (int)filemenu::kOptions); CHECK_EQ(box.choice, (int)filemenu::kPlay);
        press(BTN_DOWN); CHECK_EQ(box.choice, (int)filemenu::kDelete); press(BTN_DOWN); CHECK_EQ(box.choice, (int)filemenu::kBack); press(BTN_DOWN); CHECK_EQ(box.choice, 0);
        press(BTN_UP); CHECK_EQ(box.choice, (int)filemenu::kBack);
        press(BTN_A); CHECK_EQ(box.phase, 0);                                      // BACK closes the box
        press(BTN_A); const uint8_t go = press(BTN_A);                             // box again, then PLAY
        CHECK(go & BTN_START); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 1); CHECK_EQ(box.phase, 0);
        game.prev = 0; nes.pad1 = go; game(nes); nes.pad1 = 0; game(nes); CHECK_EQ(game.loaded, 1);   // (and the game loads that file)
        setup(true, true, true); press(0); press(BTN_DOWN);                         // DELETE: asks first, NO is the default
        press(BTN_A); press(BTN_DOWN); press(BTN_A); CHECK_EQ(box.phase, (int)filemenu::kConfirm); CHECK_EQ(box.choice, 0);
        press(BTN_A); CHECK_EQ(box.phase, (int)filemenu::kOptions); CHECK(game.deleted.empty());   // NO: back to the options
        press(BTN_A); CHECK_EQ(box.phase, (int)filemenu::kConfirm); press(BTN_B); CHECK_EQ(box.phase, (int)filemenu::kOptions); CHECK(game.deleted.empty());   // B too
        press(BTN_A); press(BTN_LEFT); CHECK_EQ(box.choice, 1); press(BTN_RIGHT); CHECK_EQ(box.choice, 0); press(BTN_LEFT);
        press(BTN_A);                                                              // YES: the game's own elimination, then its way back to the file select
        CHECK(hidden); CHECK_EQ(game.deleted.size(), (size_t)1); CHECK_EQ(game.deleted[0], 1); CHECK_EQ(game.ended, 1);
        CHECK(filemenu::ready(nes)); CHECK_EQ(ramOf(zelda::kIsSaveSlotActive + 1), 0); CHECK(ramOf(zelda::kIsSaveSlotActive) && ramOf(zelda::kIsSaveSlotActive + 2));
        CHECK_EQ(box.slot, 1); CHECK_EQ(box.phase, 0); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 3); // the cursor stays on the empty file
        setup(true, true, true); nes.ram[zelda::kGameSubmode] = 1; box.phase = 1; box.ready = true;      // the game has taken over (loading): the box is gone, nothing is touched
        CHECK_EQ(press(BTN_A), BTN_A); CHECK_EQ(box.phase, 0); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 0);
        // START ends the registration wherever the cursor is; elsewhere nothing changes
        setup(true, true, true); nes.ram[zelda::kGameMode] = zelda::kModeRegister; nes.ram[zelda::kCurSaveSlot] = 1;
        filemenu::registrationButtons(nes, BTN_A, BTN_A); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 1);
        filemenu::registrationButtons(nes, BTN_START, BTN_START); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 3);
        nes.ram[zelda::kCurSaveSlot] = 1; nes.ram[zelda::kGameMode] = zelda::kModePlay; filemenu::registrationButtons(nes, BTN_START, BTN_START); CHECK_EQ(ramOf(zelda::kCurSaveSlot), 1);
        // a game that never gets there does not hang the menu (the waits are bounded)
        setup(true, true, true); press(0); filemenu::Step deaf = [](Nes&) {}; int guard = 0; filemenu::Step counting = [&](Nes&) { guard++; };
        box.slot = 1; box.phase = filemenu::kConfirm; box.choice = 1; nes.pad1 = 0; filemenu::step(nes, box, BTN_A, BTN_A, hidden, counting);
        CHECK(guard > 0 && guard < 2000); CHECK(hidden); (void)deaf;
        {   // a deleted (or new) file takes its explored map with it: the next game in that slot, same name or not, starts unexplored
            auto n4 = std::make_unique<Nes>(); auto w4h = std::make_unique<Widescreen>(); Widescreen& w4 = *w4h; std::string e4;
            CHECK(n4->cart.loadFromMemory(makeFakeZeldaRom(), e4)); CHECK(w4.init(*n4, e4)); w4.enabled = true;
            auto menuUp = [&](int a0, int a1, int a2, bool updating) { n4->ram[zelda::kGameMode] = zelda::kModeFileSelect; n4->ram[zelda::kGameSubmode] = 0; n4->ram[zelda::kIsUpdatingMode] = updating;
                                                                         n4->ram[zelda::kIsSaveSlotActive] = a0; n4->ram[zelda::kIsSaveSlotActive + 1] = a1; n4->ram[zelda::kIsSaveSlotActive + 2] = a2; w4.prepareFrame(*n4); };
            menuUp(1, 1, 0, true);                                                       // the first look: nothing is forgotten
            w4.setDiscoveredForTest(0, 5, true); w4.setDiscoveredForTest(1, 6, true);
            menuUp(1, 1, 0, true); CHECK(w4.discoveredForTest(0, 5) && w4.discoveredForTest(1, 6));
            menuUp(0, 1, 0, false); CHECK(w4.discoveredForTest(0, 5));                   // flags of a menu that is still building are not trusted
            menuUp(0, 1, 0, true);                                                       // file 0 deleted
            CHECK(!w4.discoveredForTest(0, 5)); CHECK(w4.discoveredForTest(1, 6)); CHECK(w4.fogFileDirty());
            w4.setDiscoveredForTest(0, 7, true); menuUp(0, 1, 0, true); CHECK(w4.discoveredForTest(0, 7));   // (nothing changed: kept)
            menuUp(1, 1, 0, true); CHECK(!w4.discoveredForTest(0, 7));                   // a new file in that slot starts clean
            w4.setDiscoveredForTest(1, 8, true); n4->ram[zelda::kGameMode] = zelda::kModeElimination;      // the game's own elimination screen counts too
            n4->ram[zelda::kIsSaveSlotActive + 1] = 0; w4.prepareFrame(*n4); CHECK(!w4.discoveredForTest(1, 6) && !w4.discoveredForTest(1, 8));
        }
        {   // Session: the menu is wired in (on: the box, the cursor parked, START / SELECT kept from the game; off: the old cross + A)
            auto nes3 = std::make_unique<Nes>(); auto wide3 = std::make_unique<Widescreen>(); auto sh3 = std::make_unique<ShadowSet>(); std::string err3;
            CHECK(nes3->cart.loadFromMemory(gameRom(), err3)); nes3->reset(); wide3->shadows = sh3.get();
            CHECK(wide3->init(*nes3, err3)); wide3->enabled = true; sh3->enabled = false;
            Session sess(*nes3, *wide3, *sh3); sess.quiet = true;
            for (int f = 0; f < 4; f++) sess.stepFrame(0);                          // (the little game has run its reset code)
            auto toSelect = [&] { nes3->ram[zelda::kGameMode] = zelda::kModeFileSelect; nes3->ram[zelda::kGameSubmode] = 0; nes3->ram[zelda::kIsUpdatingMode] = 1;
                                  for (int i = 0; i < 5; i++) { nes3->ram[zelda::kIsSaveSlotActive + i] = 1; }
                                  nes3->ram[zelda::kIsSaveSlotActive] = 0; wide3->fileBox = Widescreen::FileBox(); };
            toSelect(); wide3->fileMenu = true;
            sess.stepFrame(0); CHECK_EQ(wide3->fileBox.slot, 1);                    // the first file that exists
            sess.stepFrame(BTN_DOWN); CHECK_EQ(wide3->fileBox.slot, 2); CHECK_EQ(nes3->ram[zelda::kCurSaveSlot], 3); CHECK((nes3->pad1 & BTN_SELECT) == 0);   // (the game never gets the cross as a SELECT)
            sess.stepFrame(0); sess.stepFrame(BTN_START); CHECK_EQ(wide3->fileBox.phase, (int)filemenu::kOptions); CHECK((nes3->pad1 & (BTN_START | BTN_SELECT)) == 0);
            toSelect(); wide3->fileMenu = false;
            sess.stepFrame(0); sess.stepFrame(BTN_DOWN); CHECK(nes3->pad1 & BTN_SELECT); CHECK_EQ(wide3->fileBox.phase, 0);     // the old way: the game's own SELECT
        }
        // movies: the new file select is recorded from version 3 on; older movies play with the game's own
        {
            Movie m = makeMovie(3); CHECK_EQ((int)m.version, (int)Movie::kVersion); CHECK(Movie::kVersion >= 3);
            std::vector<FrameHash> h; std::string err; bool fm = false;
            CHECK(play(m, h, err, nullptr, ReplayOptions(), &fm)); CHECK(fm);                              // a new movie: the save-file-first menu (the default)
            m.settings = {'f', 'i', 'l', 'e', '_', 'm', 'e', 'n', 'u', '=', 'o', 'f', 'f', '\n'};
            CHECK(play(m, h, err, nullptr, ReplayOptions(), &fm)); CHECK(!fm);                              // the setting is the movie's
            Movie old = makeMovie(3); old.version = 2; old.settings = {'f', 'i', 'l', 'e', '_', 'm', 'e', 'n', 'u', '=', 'o', 'n', '\n'};
            CHECK(play(old, h, err, nullptr, ReplayOptions(), &fm)); CHECK(!fm);                           // recorded before it existed: the game's own file select, whatever the file says
            Movie back; CHECK(Movie::fromBytes(old.toBytes(), back, err)); CHECK_EQ((int)back.version, 2);   // (an old movie stays old)
            std::vector<uint8_t> raw = m.toBytes(); raw[4] = Movie::kVersion + 1; CHECK(!Movie::fromBytes(raw, back, err));
        }
        {   // the compositor: the REGISTER / ELIMINATION lines blanked in the ROM (and restored), the box drawn only while it is up
            std::vector<uint8_t> img = makeFakeZeldaRom();
            static const uint8_t sig[41] = {0x22, 0xA6, 0x12, 0x1B, 0x0E, 0x10, 0x12, 0x1C, 0x1D, 0x0E, 0x1B, 0x24, 0x22, 0x18, 0x1E, 0x1B, 0x24, 0x17, 0x0A, 0x16, 0x0E,
                                            0x22, 0xE6, 0x10, 0x0E, 0x15, 0x12, 0x16, 0x12, 0x17, 0x0A, 0x1D, 0x12, 0x18, 0x17, 0x24, 0x16, 0x18, 0x0D, 0x0E, 0xFF};
            std::memcpy(&img[16 + 3 * 16384 + 0x1234], sig, sizeof sig);
            auto n2 = std::make_unique<Nes>(); std::string e; CHECK(n2->cart.loadFromMemory(img, e));
            auto w_h = std::make_unique<Widescreen>(); Widescreen& w = *w_h; std::string werr;
            CHECK(w.init(*n2, werr)); w.enabled = true;
            const std::vector<uint8_t>& prg = n2->cart.prgData();
            auto at = [&](size_t i) { return prg[3 * 16384 + 0x1234 + i]; };
            w.fileMenu = true; w.prepareFrame(*n2);
            CHECK_EQ(at(3), 0x24); CHECK_EQ(at(20), 0x24); CHECK_EQ(at(24), 0x24); CHECK_EQ(at(39), 0x24);       // the letters are spaces ...
            CHECK(at(0) == 0x22 && at(2) == 0x12 && at(21) == 0x22 && at(23) == 0x10 && at(40) == 0xFF);          // ... the record headers and the end marker stay
            w.fileMenu = false; w.prepareFrame(*n2);
            bool same = true; for (size_t i = 0; i < sizeof sig; i++) same = same && at(i) == sig[i];
            CHECK(same);                                                                                           // off again: the game's own text
            w.fileMenu = true; w.enabled = false; w.prepareFrame(*n2); CHECK_EQ(at(3), 0x1B);                       // widescreen off: the game's own file select
            w.enabled = true;
            n2->ram[zelda::kGameMode] = zelda::kModeFileSelect;
            for (int a = 0; a < 0x400; a++) n2->cart.ppuWrite((uint16_t)a, 0xFF);           // font tiles $00-$3F: every pixel set (the fixture has no art)
            const uint32_t mark = 0x00123456;
            auto overlayOf = [&](int frames) -> const OverlayImage* {
                Canvas out; for (int k = 0; k < frames; k++) w.render(*n2, 16.0 / 9.0, out);
                for (const OverlayImage& im : w.overlay.images) if (im.w == Ppu::W && im.h == Ppu::H && im.heightPerScale == Ppu::H) return &im;
                return nullptr;
            };
            auto px = [&](const OverlayImage* im, int x, int y) { return im->pixels[(size_t)y * im->w + x]; };
            auto whites = [&](const OverlayImage* im) { int n = 0; for (uint32_t p : im->pixels) n += (p & 0xFFFFFF) == 0xFCFCFC; return n; };
            n2->ppu.fbColor[(87 + 24 * 2 + 3) * Ppu::W + 60] = mark;                       // a pixel of file 2's line (x 60, 3 rows down)
            w.fileBox = Widescreen::FileBox();
            { const OverlayImage* im = overlayOf(3);                                        // the file select is not up yet: the screen is covered (no half-built screen)
              CHECK(im && px(im, 100, 100) == 0xFF000000 && px(im, 0, 0) == 0xFF000000 && im->sharpScale); }
            w.fileBox.ready = true; w.fileBox.slot = 1; int counts[3] = {0, 0, 0};
            for (int ph = 0; ph < 3; ph++) {
                w.fileBox.phase = ph; w.fileBox.choice = ph == 2 ? 1 : 0;
                const OverlayImage* im = overlayOf(3); CHECK(im != nullptr);
                if (im) counts[ph] = whites(im);
            }
            CHECK(counts[0] > 100 && counts[1] > 100 && counts[2] > 100); CHECK(counts[0] != counts[1] && counts[1] != counts[2]);
            w.fileBox.phase = 0; { const OverlayImage* im = overlayOf(3);                    // browsing: file 2's pixel in the third box (y 77 + 84), moved right
                CHECK(im && px(im, 65, 161 + 7 + 3) == (0xFF000000 | mark)); CHECK(im && px(im, 100, 130) == 0xFF000000);
                CHECK(im && px(im, 100, 77 + 42) == 0xFFB71E7B);                              // the chosen file (1) has a box in the heart's colour ...
                CHECK(im && px(im, 100, 77) == 0xFFFCFCFC && px(im, 100, 161) == 0xFFFCFCFC); // ... the others a white one
                CHECK(im && px(im, 100, 70) == 0 && px(im, 100, 71) == 0 && px(im, 100, 72) == 0xFF000000);   // (the NAME / LIFE text of the frame is not covered)
                CHECK(im && px(im, 37, 77 + 17) == 0xFFFCFCFC && px(im, 218, 77 + 17) == 0xFFFCFCFC);   // equal room left and right of the boxes (8 from the frame) ...
                CHECK(im && px(im, 36, 100) == 0xFF000000 && px(im, 220, 100) == 0xFF000000 && px(im, 100, 195) == 0xFF000000 && px(im, 100, 196) == 0xFF000000); }
            w.fileBox.slot = 2; w.fileBox.phase = 1; { const OverlayImage* im = overlayOf(3);   // chosen: that file alone, on top
                CHECK(im && px(im, 65, 77 + 7 + 3) == (0xFF000000 | mark)); CHECK(im && px(im, 65, 161 + 7 + 3) == 0xFF000000); }
            w.fileBox.phase = 2; { const OverlayImage* im = overlayOf(3);                       // the question: YES and NO the same size, side by side in the middle
                int left = -1, right = -1; for (int x = 0; x < 256; x++) if (px(im, x, 152) == 0xFFFCFCFC || px(im, x, 152) == 0xFFB71E7B) { if (left < 0) left = x; right = x; }
                CHECK(left + right == 255 || left + right == 254); CHECK(right - left + 1 == 2 * 56 + 12); }
            n2->ram[zelda::kGameMode] = zelda::kModeRegister; n2->ram[zelda::kIsUpdatingMode] = 1; n2->ram[zelda::kCurSaveSlot] = 2;   // the name registration: only the new file, bigger, on a black screen
            n2->ppu.fbColor[(46 + 24 * 2 + 5) * Ppu::W + 90] = mark;
            w.fileBox.regSlot = 2; { const OverlayImage* im = overlayOf(3);
                CHECK(im && px(im, 55, 63 + 5 * 2) == (0xFF000000 | mark) && px(im, 56, 63 + 5 * 2 + 1) == (0xFF000000 | mark)); CHECK(im && px(im, 90, 46 + 24 * 2 + 5) == 0xFF000000);
                int hearts = 0; if (im) for (uint32_t p : im->pixels) hearts += p == 0xFFB71E7B; CHECK(hearts > 50); }
            w.fileBox.regSlot = -1; { const OverlayImage* im = overlayOf(3); CHECK(im && px(im, 100, 100) == 0xFF000000); }      // (registration not up yet: covered)
            n2->ram[zelda::kGameMode] = zelda::kModeTitle; n2->ram[zelda::kGameSubmode] = 0; CHECK(overlayOf(3) == nullptr);     // the title screen is the game's own
            n2->ram[zelda::kGameSubmode] = 1; CHECK(overlayOf(3) != nullptr);                                                  // (the file check after a registration: covered)
        }
    }

    stage("settings");
    {
        const std::vector<tuning::Entry>& table = tuning::entries();
        Tuning def;
        bool same = true, uniq = true, inRange = true;
        for (size_t i = 0; i < table.size(); i++) {
            same = same && std::fabs(def.get(i) - table[i].def) < 1e-4;
            inRange = inRange && table[i].def >= table[i].lo && table[i].def <= table[i].hi;
            for (size_t j = 0; j < i; j++) uniq = uniq && std::string(table[i].name) != table[j].name;
        }
        CHECK(same && uniq && inRange && table.size() > 50);                      // the struct starts with the table's defaults
        {   // the program starts with the table's defaults whether or not a settings file exists (the member defaults and the table must agree)
            auto w_h = std::make_unique<Widescreen>(); Widescreen& w = *w_h; ShadowSet sh;
            CHECK(w.enabled == def.wide && w.fog == def.fog && w.hudOverlay == def.hud_overlay && w.minimapStyle == def.minimap_style && w.caveBox == def.cave_boxes && w.interiorsBig == def.big_interiors);
            CHECK(w.viewHeight == def.view_height && w.lighting == def.daynight && w.cloudShadow == def.clouds && w.waterReflections == def.water_reflections && w.waterWaves == def.water_waves);
            CHECK(sh.enabled == def.shadows && w.fadeMode == def.fade_mode && w.extendWorld == def.extend_world && w.nesLimits == def.nes_limits && w.fileMenu == def.file_menu);
            CHECK(w.dayClock.dayFrames == def.day_frames && w.dayClock.boltMin == def.lightning_min && w.dayClock.boltSpread == def.lightning_spread && w.clouds.edge == def.cloud_edge && w.clouds.speedScale == def.cloud_speed);
            CHECK(w.clouds.maxDark == 256 * def.cloud_shade / 100 && beyond::fadeFor(0).land == def.fade_land_a && beyond::fadeFor(1).land == def.fade_land_b && beyond::fadeFor(0).sea == def.fade_sea && beyond::gSeamWidth == def.seam_width);
            CHECK(gPadLimits.deadZone == def.pad_dead_zone && gPadLimits.triggerPress == def.trigger_press && gPadLimits.triggerRelease == def.trigger_release && gPadLimits.flickPress == def.flick_press && gPadLimits.flickRelease == def.flick_release);
            CHECK(gPadLimits.holdDelay == def.zoom_repeat_delay && gPadLimits.holdEvery == def.zoom_repeat_every && gPadLimits.tapHold == def.touchpad_hold && gPadLimits.swapAB == def.pad_swap_ab);
            CHECK(gPadFeel.base == def.rumble_base && gPadFeel.step == def.rumble_step && gPadFeel.ms == def.rumble_ms && gPadFeel.msStep == def.rumble_ms_step && gPadFeel.deathMs == def.rumble_death_ms);
            bool colours = true; const uint32_t want[geomap::kKinds] = {def.map_ground, def.map_gray_ground, def.map_sand, def.map_water, def.map_path, def.map_brown_wall, def.map_green_wall, def.map_gray_wall, def.map_green_tree, def.map_brown_tree, def.map_gray_tree, def.map_grave, def.map_entrance};
            for (int k = 0; k < geomap::kKinds; k++) colours = colours && geomap::colorOf((geomap::Kind)k) == 0xFF000000u + want[k];
            CHECK(colours);
        }
        auto parseOf = [](const std::string& text, Tuning& t, std::vector<std::string>& w) { return tuning::parse(text, t, w); };
        {   // what a good file looks like: any case, spaces, comments of three kinds, a comment after a value, switch words, colours
            Tuning t; std::vector<std::string> w;
            CHECK(parseOf("fog = off\n  Day_Frames = 1200 \nnight_floor=0.3 ; comment\n# c\n\n; c\n// c\nmap_water = #102030\nmap_sand = 0xABCDEF\npad_swap_ab = YES\nminimap_style = 3\nmaze_dim = 99.6\n", t, w));
            CHECK(w.empty());
            CHECK(!t.fog && t.day_frames == 1200 && t.night_floor == 0.3f && t.map_water == 0x102030u && t.map_sand == 0xABCDEFu && t.pad_swap_ab && t.minimap_style == 3);
            CHECK_EQ(t.maze_dim, 100);                                            // a whole number: rounded
            CHECK(t.wide && t.maze_haze == 70);                                   // what the file does not name keeps its default
        }
        {   // mistakes: skipped or clamped with a line number, the rest is read
            Tuning t; std::vector<std::string> w;
            CHECK(parseOf("fog = off\nday_frames = 5\nbogus = 1\nmaze_dim = abc\nwide = maybe\nnight_floor = nan\nmap_water = 12345\nno equals sign\nview_height = 1e999\nmaze_haze = 9\n", t, w));
            CHECK_EQ(w.size(), 8); CHECK(!t.fog);
            CHECK_EQ(t.day_frames, 600);                                          // clamped to the lowest
            CHECK(w[0].find("line 2") == 0 && w[0].find("day_frames") != std::string::npos);
            CHECK(w[1].find("unknown key") != std::string::npos && w[1].find("line 3") == 0);
            CHECK_EQ(t.maze_dim, 120); CHECK(t.wide); CHECK(t.night_floor == 0.17f); CHECK(t.map_water == 0x2038ECu); CHECK_EQ(t.view_height, 448);   // not understood: kept
            CHECK_EQ(t.maze_haze, 9);                                             // ... and the line after the mistakes still counts
            Tuning hi; std::vector<std::string> w2; parseOf("cloud_edge = 1e6\nlightning_spread = -5\n", hi, w2);
            CHECK(hi.cloud_edge == 100.f && hi.lightning_spread == 1 && w2.size() == 2);          // clamped to the highest / lowest
        }
        {   // a line taken out of the file gives its default back; a file with binary bytes or too long is refused whole
            Tuning t; std::vector<std::string> w; t.fog = false; t.day_frames = 777;
            CHECK(parseOf("", t, w) && t.fog && t.day_frames == 36000);
            t.day_frames = 777; w.clear();
            CHECK(!parseOf(std::string("fog = off\n\0\n", 12), t, w) && t.day_frames == 777 && !w.empty());
            w.clear(); CHECK(!parseOf(std::string(tuning::kMaxText + 1, 'a'), t, w) && t.day_frames == 777 && !w.empty());
            w.clear(); CHECK(parseOf(std::string(tuning::kMaxText, ' '), t, w) && w.empty());     // the limit itself is fine
        }
        {   // the template names every key once, with the values given, and reads back to the same numbers without a warning
            Tuning t;
            for (size_t i = 0; i < table.size(); i++) t.set(i, i % 2 ? table[i].hi : table[i].lo);
            const std::string text = tuning::templateText(t);
            Tuning back; std::vector<std::string> w; CHECK(parseOf(text, back, w)); CHECK(w.empty());
            bool all = true, once = true;
            for (size_t i = 0; i < table.size(); i++) {
                all = all && std::fabs(back.get(i) - t.get(i)) < 1e-3;
                size_t n = 0, at = 0; const std::string key = "\n" + std::string(table[i].name) + " = ";
                while ((at = text.find(key, at)) != std::string::npos) { n++; at++; }
                once = once && n == 1;
            }
            CHECK(all && once);
            CHECK(text.find("# ---- Light and day") != std::string::npos && text.find("(default 36000, 600 to 20000000)") != std::string::npos);
        }
        {   // the numbers reach the program: switches only when asked, pad numbers always, the trigger and flick releases stay below their presses
            auto w_h = std::make_unique<Widescreen>(); auto s_h = std::make_unique<ShadowSet>(); Widescreen& w = *w_h; ShadowSet& sh = *s_h;
            Tuning t; t.fog = false; t.shadows = false; t.minimap_style = 1; t.view_height = 300; t.fade_mode = 2; t.day_frames = 1000; t.cloud_shade = 50;
            t.trigger_press = 1000; t.trigger_release = 31000; t.flick_press = 2000; t.flick_release = 31000; t.pad_swap_ab = true; t.rumble_base = 100;
            t.cloud_edge = 30.f; t.cloud_speed = 2.f; t.map_water = 0x112233; t.peek_dim = 0.25f; t.fade_land_a = 1.5f; t.fade_sea = 2.0f; t.seam_width = 100.f;
            Session::applyTuning(w, sh, t, false);
            CHECK(w.fog && sh.enabled && w.minimapStyle == 3 && w.viewHeight == 448 && w.fadeMode == 0);      // switches untouched
            CHECK(w.dayClock.dayFrames == 1000 && w.clouds.maxDark == 128 && w.tune.peek_dim == 0.25f && w.clouds.edge == 30.f && w.clouds.speedScale == 2.f);
            CHECK(gPadLimits.swapAB && gPadLimits.triggerRelease == 999 && gPadLimits.flickRelease == 1999 && gPadFeel.base == 100);
            CHECK(geomap::colorOf(geomap::kWater) == 0xFF112233u && beyond::fadeFor(0).land == 1.5f && beyond::fadeFor(0).sea == 2.0f && beyond::fadeFor(1).sea == 2.0f && beyond::gSeamWidth == 100.f);
            {   // every kind has its own colour key (a swapped pair would show here)
                Tuning c; c.map_ground = 0x010000; c.map_gray_ground = 0x020000; c.map_sand = 0x030000; c.map_water = 0x040000; c.map_path = 0x050000; c.map_brown_wall = 0x060000;
                c.map_green_wall = 0x070000; c.map_gray_wall = 0x080000; c.map_green_tree = 0x090000; c.map_brown_tree = 0x0A0000; c.map_gray_tree = 0x0B0000; c.map_grave = 0x0C0000; c.map_entrance = 0x0D0000;
                Session::applyTuning(w, sh, c, false);
                bool kinds = true; for (int k = 0; k < geomap::kKinds; k++) kinds = kinds && geomap::colorOf((geomap::Kind)k) == 0xFF000000u + (uint32_t)(k + 1) * 0x10000;
                CHECK(kinds);
            }
            Session::applyTuning(w, sh, t, false);
            Session::applyTuning(w, sh, t, true);
            CHECK(!w.fog && !sh.enabled && w.minimapStyle == 1 && w.viewHeight == 300 && w.fadeMode == 2);
            Session::applyTuning(w, sh, Tuning(), true);                          // (back to the defaults: later tests share these numbers)
            CHECK(w.fog && sh.enabled && !gPadLimits.swapAB && gPadLimits.triggerRelease == kTriggerRelease && gPadFeel.base == 0x4000 && geomap::colorOf(geomap::kWater) == 0xFF2038ECu);
            CHECK(beyond::fadeFor(0).land == 0.25f && beyond::gSeamWidth == 64.f);
        }
        {   // a controller with swapped buttons: south / west press B
            PadState p; p.south = true; gPadLimits.swapAB = true;
            const uint8_t b = padButtons(p); gPadLimits.swapAB = false;
            CHECK((b & BTN_B) && !(b & BTN_A) && (padButtons(p) & BTN_A));
            gPadLimits.deadZone = 20000; PadState s; s.stickX = 15000; const uint8_t none = padButtons(s); gPadLimits.deadZone = kPadDeadZone;
            CHECK(none == 0 && (padButtons(s) & BTN_RIGHT));                      // the dead zone is the player's
        }
        {   // the day's length and the lightning's pace; the night's floor
            lighting::Clock c1, c2; c1.dayFrames = 1000; c2.dayFrames = 4000; c1.phase = c2.phase = 0.1;
            for (int i = 0; i < 100; i++) { c1.step(); c2.step(); }
            CHECK(std::fabs(c1.phase - 0.2) < 1e-6 && std::fabs(c2.phase - 0.125) < 1e-6);
            lighting::Clock a, b; a.boltMin = 100; a.boltSpread = 1; a.nextBolt = 1; b = a; a.phase = b.phase = 0.75;
            a.step(); CHECK_EQ(a.nextBolt, 100);                                  // the next one comes boltMin (+ 0..spread-1) frames later
            CHECK(lighting::overworldAmbient(0.f, 0.3f) == 0.3f && lighting::overworldAmbient(1.f, 0.3f) == 1.0f);
        }
        {   // clouds: a new edge is rasterised again, the speed scales the drift
            CloudField f, g; f.init(7); g.init(7);
            const auto& c0 = f.cloud(0);
            const float wx = c0.x + c0.shape[0].cx, wy = c0.y + c0.shape[0].cy;
            CHECK_EQ(f.strengthAt(wx, wy), 255);                                  // (this rasterises it with the normal edge)
            f.setLook(400.f, 1.f); CHECK(f.strengthAt(wx, wy) < 255);
            const float x0 = g.cloud(0).x, y0 = g.cloud(0).y; g.setLook(11.f, 0.f); for (int i = 0; i < 50; i++) g.step();
            CHECK(std::fabs(g.cloud(0).x - x0) < 0.01f && std::fabs(g.cloud(0).y - y0) < 0.01f);      // (the wrap-around rounds a little)
            CloudField h; h.init(7); h.setLook(11.f, 2.f); CloudField k; k.init(7); for (int i = 0; i < 50; i++) { h.step(); k.step(); }
            CHECK(std::fabs(h.cloud(0).x - x0) > std::fabs(k.cloud(0).x - x0) * 1.5f || std::fabs(h.cloud(0).y - y0) > std::fabs(k.cloud(0).y - y0) * 1.5f);
        }
    }
    // ---- the file format ----
    stage("file format");
    {
        Movie m = makeMovie(100);
        m.save = {1, 2, 3}; m.fog = {4, 5}; m.beyond = {'a', 'b', 'c', 'd'}; m.flags = Movie::kNoFog;
        const std::vector<uint8_t> b = m.toBytes();
        Movie r; std::string err;
        CHECK(Movie::fromBytes(b, r, err));
        CHECK(r.buttons == m.buttons && r.save == m.save && r.fog == m.fog && r.beyond == m.beyond);
        CHECK(r.romHash == m.romHash && r.spinThreads == 4 && r.flags == Movie::kNoFog && r.events.size() == m.events.size());
        CHECK_EQ(r.events[1].kind, Movie::kEvCommand); CHECK_EQ(r.events[1].value, Session::kCmdZoomCycle); CHECK_EQ(r.events[1].frame, 40);
        { Movie x = m; x.settings = {'f', 'o', 'g'}; Movie y; std::string e6; CHECK(Movie::fromBytes(x.toBytes(), y, e6) && y.settings == x.settings && y.beyond == x.beyond); }   // the settings text travels with the movie
        { Movie x = makeMovie(10); auto v = x.toBytes(); v[4] = 1; v.erase(v.begin() + 36, v.begin() + 40);                // a version 1 file (no settings field) still loads
          Movie y; std::string e7; CHECK(Movie::fromBytes(v, y, e7)); CHECK(y.buttons == x.buttons && y.settings.empty() && y.events.size() == x.events.size()); }
        // recording: an aspect event only when the shape changes
        Movie rec; rec.recordFrame(1, 1333); rec.recordFrame(2, 1333); rec.recordCommand(Session::kCmdFog); rec.recordFrame(3, 1778);
        CHECK_EQ(rec.frames(), 3); CHECK_EQ(rec.events.size(), 3);
        { Movie w; w.recordFrame(0, 1333, 720); w.recordFrame(0, 1333, 720); w.recordFrame(0, 1333, 900); w.recordFrame(0, 1333, 0);          // the window's height: an event only when it changes (0 = unknown)
          int n = 0; for (const Movie::Event& e : w.events) n += e.kind == Movie::kEvWindow; CHECK_EQ(n, 2); }
        CHECK(rec.events[1].kind == Movie::kEvCommand && rec.events[1].frame == 2 && rec.events[2].kind == Movie::kEvAspect && rec.events[2].frame == 2);
        // every kind of mistake is refused with a message, never a crash
        auto bad = [&](std::vector<uint8_t> v, const char* what) { Movie x; std::string e; const bool ok = Movie::fromBytes(v, x, e); if (ok || e.empty()) { std::printf("not refused: %s\n", what); } CHECK(!ok && !e.empty()); };
        bad({}, "empty"); bad(std::vector<uint8_t>(b.begin(), b.begin() + 20), "short header");
        bad(std::vector<uint8_t>(b.begin(), b.end() - 1), "cut short");
        { auto v = b; v.push_back(0); bad(v, "extra byte"); }
        { auto v = b; v[0] ^= 1; bad(v, "magic"); }
        { auto v = b; v[4] = 9; bad(v, "version"); }
        { auto v = b; v[39] = 0x7F; bad(v, "huge settings size"); }
        { auto v = b; v[6] = 0; v[7] = 0; bad(v, "zero threads"); }
        { auto v = b; v[19] = 0x7F; bad(v, "huge save size"); }
        { auto v = b; v[31] = 0x7F; bad(v, "huge frame count"); }
        { auto v = b; v[35] = 0x7F; bad(v, "huge event count"); }
        { Movie x = m; x.events[2].frame = 3; bad(x.toBytes(), "events out of order"); }
        { auto v = b; v[v.size() - 9] = 100; bad(v, "event past the last frame"); }        // (the last event record starts 9 bytes from the end: frame, kind, value)
        { Movie x = m; x.events[1].value = 0; bad(x.toBytes(), "command 0"); }
        { Movie x = m; x.events[0].value = 5; bad(x.toBytes(), "tiny aspect"); }
        { Movie x = m; x.events[1].kind = 9; bad(x.toBytes(), "unknown event"); }
        { Movie x = m; x.events[0].kind = Movie::kEvWindow; x.events[0].value = 50; bad(x.toBytes(), "tiny window"); }
        { Movie x = m; x.events[0].kind = Movie::kEvWindow; x.events[0].value = 100000; bad(x.toBytes(), "huge window"); }
        { Movie x = m; x.events[0].kind = Movie::kEvWindow; x.events[0].value = 720; Movie y; std::string e5; CHECK(Movie::fromBytes(x.toBytes(), y, e5)); }
        { Movie x; x.romHash = 1; x.buttons.push_back(0); x.events.push_back({0, Movie::kEvCommand, 1}); auto v = x.toBytes(); v[28] = 0; v.erase(v.begin() + 40); bad(v, "event in an empty movie"); }   // (frame count 0, the button byte removed)
        { Movie x = makeMovie(10); x.recordCommand(Session::kCmdFog); x.events.push_back({10, Movie::kEvCommand, 1}); Movie y; std::string e3; CHECK(Movie::fromBytes(x.toBytes(), y, e3)); CHECK_EQ(y.events.size(), x.events.size() - 2); }   // (events after the last frame are left out)
        std::string e; Movie x;
        CHECK(!Movie::loadFile("no_such_movie.zwm", x, e) && !e.empty());
        // random damage: never a crash, and what is accepted is consistent
        srand(7);
        for (int i = 0; i < 3000; i++) {
            auto v = b; for (int k = 0; k < 1 + rand() % 3; k++) v[(size_t)rand() % v.size()] = (uint8_t)rand();
            if (i % 5 == 0) v.resize((size_t)rand() % v.size());
            Movie y; std::string e2; if (Movie::fromBytes(v, y, e2)) CHECK(y.toBytes().size() == v.size());
        }
        // saving makes the folder (--record movies\\name.zwm on a fresh checkout) and says no when it cannot
        { std::error_code ec; std::filesystem::remove_all("movie_test_dir", ec);
          Movie one = makeMovie(5); CHECK(one.saveFile("movie_test_dir/sub/one.zwm")); Movie back; std::string e4; CHECK(Movie::loadFile("movie_test_dir/sub/one.zwm", back, e4) && back.frames() == 5);
          CHECK(!one.saveFile("movie_test_dir/sub/one.zwm/inside.zwm"));                  // (the parent is a file)
          std::filesystem::remove_all("movie_test_dir", ec); }
        CHECK(m.saveFile("movie_test.zwm")); Movie f; CHECK(Movie::loadFile("movie_test.zwm", f, err) && f.buttons == m.buttons); std::remove("movie_test.zwm");
    }
    // ---- replay ----
    stage("replay");
    {
        std::string err; std::vector<FrameHash> a, b;
        const Movie m = makeMovie(120);
        CHECK(play(m, a, err)); CHECK_EQ(a.size(), 120);
        CHECK(play(m, b, err)); CHECK(compareHashes(a, b).same());                       // the same movie twice: the same game and picture
        const int saved = par::maxThreads();
        par::maxThreads() = 1; std::vector<FrameHash> one; CHECK(play(m, one, err));
        par::maxThreads() = 4; std::vector<FrameHash> four; CHECK(play(m, four, err));
        par::maxThreads() = saved;
        CHECK(compareHashes(one, four).same() && compareHashes(a, one).same());          // ... on any number of threads
        CHECK(a[10].ram != a[11].ram || a[11].ram != a[12].ram);                          // (the game does run: it counts frames)
        { Movie x = m; x.events.insert(x.events.begin() + 1, {0, Movie::kEvWindow, 600}); std::vector<FrameHash> h; CHECK(play(x, h, err)); CHECK(compareHashes(a, h).same()); }   // (the window's height only matters for dumps)
        // a changed button: the game's memory differs from that frame on (the NMI that reads it runs within a frame), the picture does not depend on it
        { Movie x = m; x.buttons[50] ^= 0x10; std::vector<FrameHash> h; CHECK(play(x, h, err));
          const HashDiff d = compareHashes(a, h); CHECK(d.firstGame >= 50 && d.firstGame <= 51); CHECK(!d.same()); }
        // a command (the zoom) and the picture's shape change the picture and not the game
        { Movie x = m; x.events.erase(x.events.begin() + 1); std::vector<FrameHash> h; CHECK(play(x, h, err));
          const HashDiff d = compareHashes(a, h); CHECK_EQ(d.firstGame, -1); CHECK(d.firstPicture >= 40 && d.firstPicture <= 41); }
        { Movie x = m; x.events[0].value = 1333; std::vector<FrameHash> h; CHECK(play(x, h, err));
          const HashDiff d = compareHashes(a, h); CHECK_EQ(d.firstGame, -1); CHECK(d.firstPicture >= 0 && d.firstPicture <= 1); }
        // the start state: the save RAM is part of the game's memory
        { Movie x = m; x.save.assign(saveSize(), 0x5A); std::vector<FrameHash> h; CHECK(play(x, h, err));
          const HashDiff d = compareHashes(a, h); CHECK_EQ(d.firstGame, 0); }
        { Movie x = m; x.save.assign(saveSize() + 1, 0); std::vector<FrameHash> h; CHECK(!play(x, h, err) && !err.empty()); }
        { Movie x = m; x.romHash ^= 1; std::vector<FrameHash> h; CHECK(!play(x, h, err) && err.find("another ROM") != std::string::npos); }
        { Movie x = m; x.events.push_back({100, Movie::kEvCommand, 200}); std::vector<FrameHash> h; CHECK(!play(x, h, err) && err.find("command") != std::string::npos); }
        { Movie x = m; x.flags = Movie::kNoWide; std::vector<FrameHash> h; CHECK(play(x, h, err)); CHECK_EQ(compareHashes(a, h).firstGame, -1); CHECK(compareHashes(a, h).firstPicture >= 0); }
        // the settings of the recording reach the replay; a file that does not parse is the defaults; the command line flags win over the file
        { Movie x = m; const std::string txt = "view_height = 176\n"; x.settings.assign(txt.begin(), txt.end()); std::vector<FrameHash> h; CHECK(play(x, h, err));
          const HashDiff d = compareHashes(a, h); CHECK_EQ(d.firstGame, -1); CHECK(d.firstPicture >= 0 && d.firstPicture <= 1); }
        { Movie x = m; const std::string txt = "bogus = 1\nfog = maybe\n"; x.settings.assign(txt.begin(), txt.end()); std::vector<FrameHash> h; CHECK(play(x, h, err)); CHECK(compareHashes(a, h).same()); }
        { Movie x = m; x.flags = Movie::kNoWide; std::vector<FrameHash> h0; CHECK(play(x, h0, err));
          const std::string txt = "wide = on\n"; x.settings.assign(txt.begin(), txt.end()); std::vector<FrameHash> h; CHECK(play(x, h, err)); CHECK(compareHashes(h0, h).same()); }
        { Movie x = m; const std::string txt = "wide = off\n"; x.settings.assign(txt.begin(), txt.end()); std::vector<FrameHash> h; CHECK(play(x, h, err));
          CHECK(!compareHashes(a, h).same()); }
        stage("shadow spin threads");
        // the thread count of the recording machine reaches the shadow games' spin-up speed
        { int st = 0; std::vector<FrameHash> h; CHECK(play(m, h, err, &st)); CHECK_EQ(st, 4);
          auto sp = std::make_unique<ShadowSet>(); ShadowSet& s = *sp; s.spinThreads = 1; const int slow = s.spinStepsFor(1); s.spinThreads = 8; const int fast = s.spinStepsFor(1);
          CHECK(fast > slow); CHECK_EQ(fast, ShadowSet::spinSteps(1, 8)); s.forceSpinSteps = 5; CHECK_EQ(s.spinStepsFor(1), 5); }
        stage("picture dumps");
        // picture dumps
        {   // (no exceptions and no open files when the folder is removed: Windows refuses to delete an open file and throws)
            ReplayOptions o; o.dumpFrom = 2; o.dumpTo = 3; o.dumpDir = "movie_test_dump"; std::error_code ec;
            std::filesystem::remove_all(o.dumpDir, ec); o.dumpDir = "movie_test_dump/nested";      // (a folder that does not exist: the replay makes it)
            std::vector<FrameHash> h; CHECK(play(m, h, err, nullptr, o));
            bool has3, has4, has5, bmp = false;
            { std::ifstream f3("movie_test_dump/nested/f_0003.bmp", std::ios::binary), f4("movie_test_dump/nested/f_0004.bmp", std::ios::binary), f5("movie_test_dump/nested/f_0005.bmp", std::ios::binary);
              has3 = (bool)f3; has4 = (bool)f4; has5 = (bool)f5; char mg[2] = {}; f3.read(mg, 2); bmp = mg[0] == 'B' && mg[1] == 'M'; }
            CHECK(has3 && has4 && !has5 && bmp);
            std::filesystem::remove_all("movie_test_dump", ec);
            // dumps show the window (the recorded height, the picture's shape) unless asked for the raw canvas
            auto bmpDims = [](const char* path, int& w, int& h) { std::ifstream f(path, std::ios::binary); unsigned char hd[26] = {}; f.read((char*)hd, 26); w = hd[18] | hd[19] << 8; h = hd[22] | hd[23] << 8; };
            Movie mw = m; mw.events.insert(mw.events.begin() + 1, {0, Movie::kEvWindow, 600});
            ReplayOptions ow; ow.dumpFrom = 2; ow.dumpTo = 2; ow.dumpDir = "movie_test_dump/win"; CHECK(play(mw, h, err, nullptr, ow));
            ReplayOptions oc = ow; oc.canvasOnly = true; oc.dumpDir = "movie_test_dump/raw"; CHECK(play(mw, h, err, nullptr, oc));
            ReplayOptions oh2 = ow; oh2.windowHeight = 300; oh2.dumpDir = "movie_test_dump/h300"; CHECK(play(mw, h, err, nullptr, oh2));
            int w1 = 0, h1 = 0, w2 = 0, h2 = 0, w3 = 0, h3 = 0;
            bmpDims("movie_test_dump/win/f_0003.bmp", w1, h1); bmpDims("movie_test_dump/raw/f_0003.bmp", w2, h2); bmpDims("movie_test_dump/h300/f_0003.bmp", w3, h3);
            CHECK(w1 == 1067 && h1 == 600);                               // (600 high, the 1.778 shape of the recording)
            CHECK(w3 == 533 && h3 == 300);                                // (--height wins over the recorded one)
            CHECK(w2 != w1 && h2 != h1 && w2 > 0);                        // (the raw canvas keeps its own size)
            std::filesystem::remove_all("movie_test_dump", ec);
        }
        stage("window picture");
        {   // composeWindow: the canvas stretched, bars, the dim, pieces at their whole-number scale, the mist and the save fade
            Canvas c; c.w = 256; c.h = 240; c.pixels.assign(256 * 240, 0xFF102030u);
            Overlay none;
            auto rgb = [](const Canvas& x, int px, int py) { return x.pixels[(size_t)py * x.w + px] & 0xFFFFFFu; };
            Canvas w1 = composeWindow(c, none, 0, 512, 480); CHECK(w1.w == 512 && w1.h == 480); CHECK_EQ(rgb(w1, 256, 240), 0x102030u); CHECK_EQ(rgb(w1, 0, 0), 0x102030u);
            Canvas w2 = composeWindow(c, none, 0, 800, 480); CHECK_EQ(rgb(w2, 5, 240), 0u); CHECK_EQ(rgb(w2, 400, 240), 0x102030u);          // (bars on the sides)
            Overlay dim; dim.dim = 0.5f; Canvas w3 = composeWindow(c, dim, 0, 512, 480); CHECK_EQ(rgb(w3, 100, 100), 0x081018u);
            Overlay pieces; OverlayImage red; red.w = 4; red.h = 4; red.pixels.assign(16, 0xFFFF0000u); red.maxWidthFrac = red.maxHeightFrac = 0.5f; pieces.images.push_back(red);   // 4x4 at scale 60 in the middle
            OverlayImage glass; glass.w = 2; glass.h = 2; glass.pixels.assign(4, 0x80000000u); glass.anchorX = glass.anchorY = glass.pivotX = glass.pivotY = 0; glass.maxWidthFrac = glass.maxHeightFrac = 0.1f; pieces.images.push_back(glass);
            OverlayImage empty; pieces.images.push_back(empty); OverlayImage cut; cut.w = 8; cut.h = 8; cut.pixels.assign(3, 0xFFFFFFFFu); pieces.images.push_back(cut);   // (malformed pieces are skipped)
            Canvas w4 = composeWindow(c, pieces, 0, 512, 480);
            CHECK_EQ(rgb(w4, 256, 240), 0xFF0000u); CHECK_EQ(rgb(w4, 150, 130), 0xFF0000u); CHECK_EQ(rgb(w4, 100, 300), 0x102030u); CHECK_EQ(rgb(w4, 5, 5), 0x070F17u);
            Overlay mist; mist.mistW = mist.mistH = 2; mist.mist.assign(4, 0xFFFFFFFFu); Canvas w5 = composeWindow(c, mist, 0, 512, 480); CHECK_EQ(rgb(w5, 300, 300), 0xFFFFFFu);
            Canvas w6 = composeWindow(c, none, Session::kFadeFrames, 512, 480); CHECK_EQ(rgb(w6, 256, 240), 0u);
            Canvas w7 = composeWindow(c, none, Session::kFadeFrames / 2, 512, 480); CHECK_EQ(rgb(w7, 256, 240), 0x081018u);
            Canvas bad; bad.w = 0; bad.h = 0; Canvas w8 = composeWindow(bad, none, 0, 64, 64); CHECK(w8.w == 64 && w8.h == 64);                       // (an empty canvas: a black window, no crash)
        }
        stage("hash files");
        // hash files
        { CHECK(writeHashes("movie_test.hashes", m.romHash, a)); std::vector<FrameHash> r; uint64_t rh = 0;
          CHECK(readHashes("movie_test.hashes", rh, r, err) && rh == m.romHash && compareHashes(a, r).same());
          std::vector<FrameHash> shorter(a.begin(), a.end() - 5); const HashDiff d = compareHashes(a, shorter); CHECK(!d.same() && d.firstGame < 0 && d.framesA == 120 && d.framesB == 115);
          std::ifstream in("movie_test.hashes"); std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); in.close();
          { std::ofstream o("movie_test.hashes", std::ios::trunc); o << all.substr(0, all.size() / 2); } CHECK(!readHashes("movie_test.hashes", rh, r, err) && !err.empty());
          { std::ofstream o("movie_test.hashes", std::ios::trunc); o << "XXXX 3 0\n"; } CHECK(!readHashes("movie_test.hashes", rh, r, err));
          { std::ofstream o("movie_test.hashes", std::ios::trunc); o << "ZWH1 999999999 0\n"; } CHECK(!readHashes("movie_test.hashes", rh, r, err));
          CHECK(!readHashes("no_such.hashes", rh, r, err)); std::remove("movie_test.hashes"); }
        stage("random commands");
        {   // stress: random buttons, every command, odd window shapes and heights on a replay (the sanitizers watch; twice the same = the same hashes)
            uint32_t rs = std::getenv("ZW_SEED") ? (uint32_t)std::atoi(std::getenv("ZW_SEED")) : 99;
            auto rnd = [&]() { rs = rs * 1664525u + 1013904223u; return rs >> 8; };
            Movie x = makeMovie(0); const int frames = std::getenv("ZW_ITER") ? std::atoi(std::getenv("ZW_ITER")) / 2 : 300;
            for (int f = 0; f < frames; f++) {
                if (rnd() % 9 == 0) x.recordCommand((uint8_t)(1 + rnd() % (Session::kCmdCount - 1)));
                x.recordFrame((uint8_t)rnd(), 100 + (int)(rnd() % 9901), rnd() % 4 == 0 ? 100 + (int)(rnd() % 4000) : 0);
            }
            std::vector<FrameHash> h1, h2; CHECK(play(x, h1, err)); CHECK(play(x, h2, err)); CHECK_EQ(h1.size(), (size_t)frames); CHECK(compareHashes(h1, h2).same());
        }
        {   // the shared BMP writer: a 3 x 2 picture (rows padded to 4 bytes), top row first, and the ways it says no
            const uint32_t px[6] = {0xFF0000, 0x00FF00, 0x0000FF, 0x112233, 0x445566, 0x778899};
            CHECK(util::writeBmp24("movie_test.bmp", 3, 2, px));
            std::ifstream f("movie_test.bmp", std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); f.close();
            CHECK_EQ(b.size(), 54 + 2 * 12); CHECK(b[0] == 'B' && b[1] == 'M' && b[18] == 3 && b[22] == 2 && b[28] == 24);
            CHECK(b[54] == 0x33 && b[55] == 0x22 && b[56] == 0x11);                                  // (the bottom row is stored first: pixel 3 = 0x112233 -> B G R = 33 22 11)
            CHECK(b[54 + 12] == 0x00 && b[54 + 13] == 0x00 && b[54 + 14] == 0xFF);                   // (the top row second: pixel 0 = 0xFF0000 -> B G R = 00 00 FF)
            std::remove("movie_test.bmp");
            CHECK(!util::writeBmp24("movie_test.bmp", 0, 2, px) && !util::writeBmp24("movie_test.bmp", 3, 2, nullptr) && !util::writeBmp24("no_such_dir/x.bmp", 3, 2, px));
        }
        CHECK_EQ(Session::aspectMilli(1.7778), 1778); CHECK_EQ(Session::aspectMilli(0.0), 100); CHECK_EQ(Session::aspectMilli(99.0), 10000);
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
