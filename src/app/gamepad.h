// Game-controller input without SDL: main.cpp fills a PadState from the SDL_GameController, the tests fill it by hand.
// SDL names buttons by position, so one layout fits a DualSense (PS5), a DualShock 4, Xbox and Switch pads:
//   south button (Cross)  = NES B (the item)        east button (Circle) = NES A (the sword)
//   Back (Create / Share) = SELECT (also: save)     Start (Options)      = START
//   D-pad and left stick  = the cross.
#pragma once
#include <cstdint>

struct PadState {
    bool south = false, east = false, back = false, start = false;
    bool up = false, down = false, left = false, right = false;      // the D-pad
    int16_t stickX = 0, stickY = 0;                                  // left stick, -32768..32767 (y grows downwards)
};

constexpr int kPadDeadZone = 12000;    // about 37% of the stick's travel

// The NES buttons (BTN_* of core/nes.h) the pad presses. Opposite directions are NOT cancelled here (the caller does it for
// the keyboard and the pad together).
uint8_t padButtons(const PadState& p);
