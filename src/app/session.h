// One real frame of the game the way the front-end plays it, without SDL: the input filter (SAVE AND QUIT question), the game step with the
// scroll / menu skips and the glide, the shadow games, the hotkey commands and the render call. main.cpp (window, pacing, files) and the headless
// replay (movie.h, replay.h) both drive it, so a recorded movie runs exactly the code the player ran.
#pragma once
#include <cstdint>
#include "core/nes.h"
#include "wide/widescreen.h"
#include "shadow/shadow.h"

class Session {
public:
    // Hotkeys that change what the game or the picture does (the debug dump keys and the window keys are not commands). Values are stored in
    // movies: only ever append.
    enum Command : uint8_t {
        kCmdNone = 0, kCmdReset, kCmdFog, kCmdInteriorsBig, kCmdHudOverlay, kCmdMinimap, kCmdSave, kCmdLighting, kCmdSkipTime, kCmdLightning,
        kCmdShadows, kCmdFadeMode, kCmdWaterReflections, kCmdWaterWaves, kCmdNesLimits, kCmdClouds, kCmdCaveBox, kCmdZoomCycle, kCmdZoomIn,
        kCmdZoomOut, kCmdWidescreen, kCmdItemPrev, kCmdItemNext, kCmdWater, kCmdPeekOn, kCmdPeekOff, kCmdCount
    };
    static constexpr int kFadeFrames = 60;                    // frames of the fade to black before / from black after SAVE AND QUIT

    Session(Nes& n, Widescreen& w, ShadowSet& s) : nes(n), wide(w), shadows(s) {}
    bool quiet = false;                                       // no messages on stdout (the replay)

    // The settings file (util/tuning.h) reaches the compositor and the shadows here; `switches` also sets the start-up switches.
    static void applyTuning(Widescreen& w, ShadowSet& s, const Tuning& t, bool switches);
    void command(Command c);
    void stepFrame(uint8_t rawInput);                         // the input filter + the emulation of one real frame (call before render)
    void render(int aspectMilli, Canvas& out);                // the aspect (width / height) in thousandths: the compositor's canvas depends on it, so movies store it
    static int aspectMilli(double aspect);                    // 1000 * aspect, rounded, clamped to a sane window shape
    int fadeLevel();                                          // 0..kFadeFrames: how black the front-end draws the screen around a save (advances the fade)

private:
    Nes& nes; Widescreen& wide; ShadowSet& shadows;
    int saveFade = 0, fadeIn = 0, holdBlack = 0;
    uint8_t prevInput = 0;
    int lastHandOffsNo = 0;
    bool warned = false, glideRenderTiming = false;
    void say(const char* fmt, ...);
};
