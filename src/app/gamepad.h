// Game-controller input without SDL: main.cpp fills a PadState from the SDL_GameController, the tests fill it by hand.
// SDL names buttons by position, so one layout fits a DualSense (PS5), a DualShock 4, Xbox and Switch pads:
//   south button (Cross)  = NES A (the sword)       east button (Circle) = NES B (the item)
//   Back (Create / Share) = SELECT (also: save)     Start (Options)      = START
//   D-pad and left stick  = the cross.          L1 / R1 (shoulders) = zoom - / + (main.cpp, once per press).
#pragma once
#include <cstdint>

struct PadState {
    bool south = false, east = false, back = false, start = false;
    bool up = false, down = false, left = false, right = false;      // the D-pad
    bool l1 = false, r1 = false;                                     // the shoulder buttons
    int16_t stickX = 0, stickY = 0;                                  // left stick, -32768..32767 (y grows downwards)
};

constexpr int kPadDeadZone = 12000;    // about 37% of the stick's travel

// The NES buttons (BTN_* of core/nes.h) the pad presses. Opposite directions are NOT cancelled here (the caller does it for
// the keyboard and the pad together).
uint8_t padButtons(const PadState& p);

// The buttons that are down in `now` and were not in `before` (the shoulders, the NES buttons are not looked at): what a frame's press is.
PadState padPressed(const PadState& before, const PadState& now);
