// What a DualSense (or any pad with rumble / a light) should do, worked out from the game's RAM; main.cpp carries it out through SDL.
// No SDL here, nothing of it is recorded in a movie (it does not change the game or the picture).
//   Rumble: when Link's health goes down (a hit, a death), stronger for more damage.
//   Light: green -> yellow -> red with his health while he plays, a calm blue elsewhere (title, file select, game over).
#pragma once
#include "core/nes.h"
#include <cstdint>

// The rumble numbers as the player set them (settings file); main.cpp fills this in, the tests keep the defaults.
struct PadFeel {
    int base = 0x4000, step = 0x1800;        // strength (of 65535): the lowest, and the addition per half heart lost
    int ms = 150, msStep = 40, deathMs = 600; // length: the shortest, the addition per half heart, and at death
};
inline PadFeel gPadFeel;

struct PadFeedback {
    bool rumble = false;                    // start a rumble now
    uint16_t low = 0, high = 0;             // motor strengths (SDL_GameControllerRumble)
    int ms = 0;
    bool setLed = false;                    // change the light to r, g, b
    uint8_t r = 0, g = 0, b = 0;
};

// Link's health in 1/255 hearts: the full hearts (low nibble of HeartValues) * 255 + HeartPartial ($FF = a whole heart; a borrow
// keeps that scale, Z_01.asm 5769-5817), and the most it can be: the containers (high nibble + 1) * 255.
int healthUnits(const Nes& nes);
int maxHealthUnits(const Nes& nes);

// The game modes in which the hearts mean something (the walk into a room, play, scrolls, caves, stairs, death).
bool heartsValid(uint8_t gameMode);

class PadFeedbackTracker {
public:
    PadFeedback update(const Nes& nes);     // once per real frame
    void resendLight() { lastLed = -1; }    // a new pad was connected: tell it the colour again
    static constexpr int kLedSteps = 16;    // the colour changes in this many steps (the light is not rewritten every frame)
private:
    int prevHealth = -1;                    // -1: not in a mode where the hearts count (no rumble for a jump when play starts)
    int lastLed = -1;
};
