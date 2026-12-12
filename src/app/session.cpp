// See session.h.
#include "app/session.h"
#include "app/menu_input.h"
#include "app/file_menu.h"
#include "app/gamepad.h"
#include "app/pad_feedback.h"
#include "util/perf.h"
#include "game/zelda_ram.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>

// Runs the game with the picture switched off while `more()` holds (at most `maxFrames` frames): the frames nobody sees play the same game, much faster.
// Returns true when at least one frame was skipped.
template <class More> static bool runLite(Nes& nes, int maxFrames, More more) {
    int frames = 0;
    bool skipped = false;
    nes.ppu.lite = true;
    while (more() && frames++ < maxFrames) { nes.runFrame(); skipped = true; }
    nes.ppu.lite = false;
    return skipped;
}
constexpr int kMenuSlideMaxFrames = 400, kScrollMaxFrames = 600, kEnterMaxFrames = 60;   // (the inventory's slide takes ~78 frames, an overworld scroll ~60: these only stop a game that never gets there)

void Session::say(const char* fmt, ...) {
    if (quiet) return;
    va_list ap; va_start(ap, fmt); std::vprintf(fmt, ap); va_end(ap);
}

int Session::aspectMilli(double aspect) { return std::clamp((int)std::lround(aspect * 1000.0), 100, 10000); }

void Session::applyTuning(Widescreen& w, ShadowSet& s, const Tuning& t, bool switches) {
    w.applyTuning(t, switches);
    gPadLimits.swapAB = t.pad_swap_ab; gPadLimits.deadZone = t.pad_dead_zone;
    gPadLimits.triggerPress = t.trigger_press; gPadLimits.triggerRelease = std::min(t.trigger_release, t.trigger_press - 1);
    gPadLimits.flickPress = t.flick_press; gPadLimits.flickRelease = std::min(t.flick_release, t.flick_press - 1);
    gPadLimits.holdDelay = t.zoom_repeat_delay; gPadLimits.holdEvery = t.zoom_repeat_every; gPadLimits.tapHold = t.touchpad_hold;
    gPadFeel.base = t.rumble_base; gPadFeel.step = t.rumble_step; gPadFeel.ms = t.rumble_ms; gPadFeel.msStep = t.rumble_ms_step; gPadFeel.deathMs = t.rumble_death_ms;
    if (switches) { s.enabled = t.shadows; if (!t.shadows) s.clear(); }
}

void Session::command(Command c) {
    switch (c) {
        case kCmdReset:           nes.reset(); wide.resetLag(); break;
        case kCmdFog:             wide.fog = !wide.fog; say("Fog of war: %s\n", wide.fog ? "on" : "off (map revealed)"); break;
        case kCmdInteriorsBig:    wide.interiorsBig = !wide.interiorsBig; say("Caves and dungeons: %s\n", wide.interiorsBig ? "big picture" : "same view as the overworld"); break;
        case kCmdHudOverlay:      wide.hudOverlay = !wide.hudOverlay; say("HUD: %s\n", wide.hudOverlay ? "overlay in the corners" : "original bar on top"); break;
        case kCmdMinimap: {
            wide.minimapStyle = (wide.minimapStyle + 1) % 4;
            static const char* names[] = {"original (grey)", "discovered screens in blue", "scaled-down map", "simplified geography"};
            say("Minimap: %s\n", names[wide.minimapStyle]);
            break;
        }
        case kCmdSave:            if (nes.ram[zelda::kGameMode] == zelda::kModePlay && saveFade == 0) { saveFade = 1; say("Saving the game...\n"); } break;
        case kCmdLighting:        wide.lighting = !wide.lighting; say("Day/night and lights: %s\n", wide.lighting ? "on" : "off"); break;
        case kCmdSkipTime:        wide.dayClock.skip(0.10); say("Time of day: %02d:%02d\n", (int)wide.dayClock.hour(), (int)(std::fmod(wide.dayClock.hour(), 1.0) * 60)); break;
        case kCmdLightning:       wide.dayClock.bolt = 0; say("Lightning (visible when it is dark)\n"); break;
        case kCmdShadows:         shadows.enabled = !shadows.enabled; if (!shadows.enabled) shadows.clear(); say("Neighbour screens running (shadow games): %s\n", shadows.enabled ? "on" : "off"); break;
        case kCmdFadeMode:        wide.fadeMode = (wide.fadeMode + 1) % beyond::kFadeModes; say("Edge of the world fades: %s\n", beyond::fadeName(wide.fadeMode)); break;
        case kCmdWaterReflections: wide.waterReflections = !wide.waterReflections; say("Water reflections: %s\n", wide.waterReflections ? "on" : "off"); break;
        case kCmdWaterWaves:      wide.waterWaves = !wide.waterWaves; say("Water waves: %s\n", wide.waterWaves ? "on" : "off"); break;
        case kCmdNesLimits:       wide.nesLimits = !wide.nesLimits; say("NES limits (sprite flicker and slowdown): %s\n", wide.nesLimits ? "on" : "off"); break;
        case kCmdClouds:          wide.cloudShadow = !wide.cloudShadow; say("Cloud shadows: %s\n", wide.cloudShadow ? "on" : "off"); break;
        case kCmdCaveBox:         wide.caveBox = !wide.caveBox; say("Caves: %s\n", wide.caveBox ? "in a box over the overworld" : "replace the picture"); break;
        case kCmdZoomCycle:       wide.cycleZoom(); say("View height: %d px\n", wide.viewHeight); break;
        case kCmdZoomIn:          wide.adjustZoom(-16); break;   // smaller view = bigger picture
        case kCmdZoomOut:         wide.adjustZoom(+16); break;
        case kCmdItemPrev: case kCmdItemNext:        // the B item, while playing (the open inventory has its own way)
            if (nes.ram[zelda::kGameMode] == zelda::kModePlay && nes.ram[zelda::kMenuState] == 0 && saveFade == 0 && !wide.saveConfirm)
                menuinput::cycleBItem(nes, c == kCmdItemNext ? 1 : -1);
            break;
        case kCmdPeekOn:          wide.peekMap = true; break;       // hold: the whole map over the picture
        case kCmdPeekOff:         wide.peekMap = false; break;
        case kCmdWater: {                            // reflections and waves together: off if either is on
            const bool on = !(wide.waterReflections || wide.waterWaves);
            wide.waterReflections = wide.waterWaves = on;
            say("Water effects: %s\n", on ? "on" : "off");
            break;
        }
        case kCmdWidescreen:      if (wide.available()) { wide.enabled = !wide.enabled; say("Widescreen: %s\n", wide.enabled ? "on" : "off"); } break;
        default: break;
    }
}

void Session::stepFrame(uint8_t rawInput) {
    uint8_t input = rawInput;
    const uint8_t pressed = (uint8_t)(input & ~prevInput);
    prevInput = input;
    if (Widescreen::menuOpenForSave(nes)) {
        // SELECT asks "SAVE AND QUIT?" (YES / NO); the game sees no buttons while the question is up.
        if (saveFade == 0 && wide.saveConfirmInput(nes, pressed)) { saveFade = 1; say("Saving the game...\n"); }
        input &= (uint8_t)~BTN_SELECT;
        if (wide.saveConfirm || saveFade > 0) input = 0;
    } else {
        wide.saveConfirm = false;
        if (wide.fileMenuOn()) {                              // the file select, save file first (it may run the game's registration / deletion in frames nobody sees)
            bool hidden = false;
            input = filemenu::step(nes, wide.fileBox, input, pressed, hidden);
            input = filemenu::registrationButtons(nes, input, pressed);
            if (hidden) wide.resetLag();
        } else wide.fileBox = Widescreen::FileBox();
        input = menuinput::menuButtons(nes, input, pressed, !wide.fileMenuOn());
    }
    const auto pEmu = perf::now();
    if (saveFade > 0 && saveFade < kFadeFrames) {
        saveFade++;
    } else if (wide.gliding()) {
        { perf::Scope ps(perf::kShadowStep); shadows.animate(&nes); }                                   // the monsters of the neighbouring screens keep moving while the camera glides
    } else if (!wide.mazeFading()) {
        nes.pad1 = input;
        if (saveFade >= kFadeFrames) { saveFade = 0; holdBlack = 1; wide.requestSave(nes); }
        { perf::Scope ps(perf::kCapture); wide.prepareFrame(nes); }
        { perf::Scope ps(perf::kGame); nes.runFrame(); }                                           // (--perf splits the frame: the game, the compositor's bookkeeping, the skips)
        { perf::Scope ps(perf::kCapture); wide.afterFrame(nes); }
        { perf::Scope ps(perf::kShadowStep); shadows.update(nes); }                                 // the shadow games of the neighbouring screens (N)
        if (shadows.handOffsNo != lastHandOffsNo) { lastHandOffsNo = shadows.handOffsNo; say("[shadows] hand-off NOT done: %s\n", shadows.lastHandOffNo.c_str()); }   // (the screen's monsters start afresh: Page Up writes shadow_debug.txt with the events before it)

        // Scrolling to the next overworld screen (mode 7) is skipped: fast-forward the game's own scroll
        // animation without showing it, then let Link walk the few pixels the game moved him (startGlide).
        // Everything else (walking out of a cave, dungeon scrolls) plays normally.
        if (wide.enabled && wide.available()) {
            perf::Scope skipScope(perf::kSkip);
            // The inventory screen (MenuState: 8 = open on the overworld, 7 in dungeons) normally slides down over
            // 78 frames and back up again. Skip both slides: it simply appears, and disappears, whole.
            const int mode0 = nes.ram[zelda::kGameMode];
            if (mode0 == zelda::kModePlay || mode0 == zelda::kModeCellar || mode0 == zelda::kModeCave || mode0 == zelda::kModeShortcut) {
                const int openState = nes.ram[zelda::kCurLevel] == 0 ? 8 : 7;
                const bool skipped = runLite(nes, kMenuSlideMaxFrames, [&] { return nes.ram[zelda::kMenuState] != 0 && nes.ram[zelda::kMenuState] != openState; });
                if (skipped) {
                    nes.runFrame();            // show the first frame of the final picture
                    wide.resetLag();
                }
            }
            const auto pSkip0 = perf::now();
            const bool skipped = runLite(nes, kScrollMaxFrames, [&] { return nes.ram[zelda::kCurLevel] == 0 && (nes.ram[zelda::kGameMode] == zelda::kModeScroll || nes.ram[zelda::kGameMode] == zelda::kModeLeave) && !wide.keepScroll(nes); });   // (the scroll nobody sees: about 60 frames of game logic without the picture; the last frame below is drawn)
            if (skipped) {
                const auto pSkip1 = perf::now();
                // The game's own frames after the scroll (mode 4: the rows are copied, Link stands still) are skipped too, up to the
                // moment he is given back to the player: the glide then ends where the game goes on, with no pause in his walk.
                runLite(nes, kEnterMaxFrames, [&] { return nes.ram[zelda::kCurLevel] == 0 && nes.ram[zelda::kGameMode] == zelda::kModeEnter; });
                const auto pSkip2 = perf::now();
                shadows.carryTiles(nes);   // the statues of armos that woke here are gone before the first picture of the screen (N)
                nes.runFrame();            // let the game finish its first frame on the new screen
                wide.resetLag();
                shadows.armHandOff(nes);  // the monsters of the shadow of this screen take over once the game has made its own (N5)
                const auto pSkip3 = perf::now();
                wide.startGlide(nes);
                if (perf::enabled) {                                                                  // what a screen change costs in this one frame (--perf)
                    const auto ms = [](perf::Clock::time_point a, perf::Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
                    say("[perf] screen change: scroll skip %.1f ms, mode-4 skip %.1f, tiles+frame %.1f, startGlide %.1f (probe included)\n", ms(pSkip0, pSkip1), ms(pSkip1, pSkip2), ms(pSkip2, pSkip3), ms(pSkip3, perf::now()));
                    glideRenderTiming = true;
                }
            }
        }
    }

    perf::add(perf::kEmu, pEmu);
    if (nes.cpu.badOpcode >= 0 && !warned) {
        std::fprintf(stderr, "Warning: CPU hit unofficial opcode $%02X at PC=$%04X\n", nes.cpu.badOpcode, nes.cpu.pc);
        warned = true;
    }
}

void Session::render(int aspectMilli, Canvas& out) {
    const auto pRender = perf::now();
    wide.render(nes, aspectMilli / 1000.0, out);
    perf::add(perf::kRender, pRender);
    if (glideRenderTiming) { glideRenderTiming = false; say("[perf] first picture of the screen change: render %.1f ms\n", std::chrono::duration<double, std::milli>(perf::Clock::now() - pRender).count()); }
}

int Session::fadeLevel() {
    if (holdBlack > 0 && (++holdBlack > 8) && nes.ram[zelda::kGameMode] != zelda::kModeSave) { holdBlack = 0; fadeIn = kFadeFrames; }
    const int f = saveFade > 0 ? saveFade : holdBlack > 0 ? kFadeFrames : fadeIn;
    if (saveFade == 0 && holdBlack == 0 && fadeIn > 0) fadeIn--;
    return std::min(f, kFadeFrames);
}
