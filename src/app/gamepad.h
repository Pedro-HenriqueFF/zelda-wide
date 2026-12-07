// Game-controller input without SDL: main.cpp fills a PadState from the SDL_GameController, the tests fill it by hand.
// SDL names buttons by position, so one layout fits a DualSense (PS5), a DualShock 4, Xbox and Switch pads:
//   south (Cross) and west (Square)    = NES A (the sword)       east (Circle) and north (Triangle) = NES B (the item)
//   Back (Create / Share) = SELECT (the game's pause)             Start (Options)                    = START
//   D-pad and left stick  = the cross
//   L1 / R1 = zoom - / + (continuous while held)                  L2 / R2 = previous / next B item
//   touchpad: tap = minimap style, hold = the whole map          L3 + R3 (both stick clicks) = fullscreen
//   right stick, flicked up / right / down / left = fog / day-night and lights / cloud shadows / water effects
// The shoulder, trigger, touchpad and stick actions are front-end commands (main.cpp); only the NES buttons go through padButtons.
#pragma once
#include <cstdint>

struct PadState {
    bool south = false, east = false, west = false, north = false, back = false, start = false;
    bool up = false, down = false, left = false, right = false;      // the D-pad
    bool l1 = false, r1 = false, l2 = false, r2 = false;             // shoulders; triggers past their threshold (see triggerHeld)
    bool l3 = false, r3 = false, touchpad = false;                   // stick clicks, DualSense touchpad click
    int16_t stickX = 0, stickY = 0;                                  // left stick, -32768..32767 (y grows downwards)
    int16_t rightX = 0, rightY = 0;                                  // right stick
};

constexpr int kPadDeadZone = 12000;      // left stick: about 37% of the travel
constexpr int kTriggerPress = 16000, kTriggerRelease = 8000;      // a trigger (0..32767) counts as pressed past the first, released below the second
constexpr int kFlickPress = 24000, kFlickRelease = 8000;          // right stick: a flick is a push past about 73%; it re-arms near the centre

// The numbers above and the repeat / hold timings as the player set them (settings file); main.cpp fills this in, the tests keep the defaults.
struct PadLimits {
    int deadZone = kPadDeadZone, triggerPress = kTriggerPress, triggerRelease = kTriggerRelease, flickPress = kFlickPress, flickRelease = kFlickRelease;
    int holdDelay = 12, holdEvery = 2;      // zoom keys: frames before the repeat starts, then one action every holdEvery frames
    int tapHold = 15;                        // touchpad: frames of holding before a tap becomes a hold
    bool swapAB = false;                     // south / west = B and east / north = A instead
};
inline PadLimits gPadLimits;

// The NES buttons (BTN_* of core/nes.h) the pad presses. Opposite directions are NOT cancelled here (the caller does it for
// the keyboard and the pad together).
uint8_t padButtons(const PadState& p);

// A trigger axis with hysteresis: pressed past kTriggerPress, stays pressed until it falls below kTriggerRelease.
bool triggerHeld(bool wasDown, int axis);

// The buttons that are down in `now` and were not in `before` (only the front-end ones: shoulders, triggers).
PadState padPressed(const PadState& before, const PadState& now);

// One button, two meanings: a short press is a tap, holding it longer than kHoldFrames starts a hold that ends when it is released.
// update() is called once a frame with "is it down".
enum class Tap { None, Tap, HoldStart, HoldEnd };
struct TapHold {
    static constexpr int kHoldFrames = 15;               // a quarter of a second
    int frames = 0; bool holding = false;
    Tap update(bool down);
};

// Both stick clicks went down together (fullscreen).
bool padFullscreenChord(const PadState& before, const PadState& now);

// The right stick as four one-shot switches: the direction of a flick (the larger axis past kFlickPress) once, then nothing until
// the stick is back near the centre.
enum class Flick { None, Up, Down, Left, Right };
struct FlickDetector {
    bool armed = true;
    Flick update(int x, int y);
};

// Key / button held -> one action when it goes down, then after a delay a steady repeat (the zoom). update() is called once a
// frame with "is it down" and says whether to act this frame.
struct HoldRepeat {
    static constexpr int kDelay = 12, kEvery = 2;       // frames before the repeat starts, then one action every kEvery frames
    int held = 0;
    bool update(bool down);
};
