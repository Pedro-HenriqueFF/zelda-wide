#include "app/pad_feedback.h"
#include "game/zelda_ram.h"
#include <algorithm>

namespace {
constexpr int kHalfHeart = 128;                          // 1/255 hearts
constexpr int kRumbleBase = 0x4000, kRumbleStep = 0x1800, kRumbleMsBase = 150, kRumbleMsStep = 40, kRumbleMaxHalves = 6;
constexpr int kDeathMs = 600;
constexpr int kCalmLed = -2;                             // "calm blue" as an led-state value
}

int healthUnits(const Nes& nes) {
    return (nes.ram[zelda::kHeartValues] & 0x0F) * 255 + nes.ram[zelda::kHeartPartial];
}
int maxHealthUnits(const Nes& nes) { return ((nes.ram[zelda::kHeartValues] >> 4) + 1) * 255; }

bool heartsValid(uint8_t m) {
    return (m >= zelda::kModeEnter && m <= zelda::kModeScroll) || (m >= zelda::kModeCellar && m <= zelda::kModeShortcut) ||
           m == zelda::kModeStairs || m == zelda::kModeDeath;
}

PadFeedback PadFeedbackTracker::update(const Nes& nes) {
    PadFeedback fb;
    const bool valid = heartsValid(nes.ram[zelda::kGameMode]);
    int led = kCalmLed;
    if (valid) {
        const int health = healthUnits(nes), maxH = std::max(1, maxHealthUnits(nes));
        if (prevHealth >= 0 && health < prevHealth) {
            const int halves = std::min(kRumbleMaxHalves, (prevHealth - health + kHalfHeart - 1) / kHalfHeart);
            fb.rumble = true;
            fb.low = (uint16_t)std::min(0xFFFF, kRumbleBase + halves * kRumbleStep);
            fb.high = (uint16_t)(fb.low / 2);
            fb.ms = health == 0 ? kDeathMs : kRumbleMsBase + halves * kRumbleMsStep;
            if (health == 0) fb.low = fb.high = 0xFFFF;
        }
        prevHealth = health;
        led = std::clamp(health * (kLedSteps - 1) / maxH, 0, kLedSteps - 1);     // 0 = empty .. kLedSteps-1 = full
    } else prevHealth = -1;
    if (led != lastLed) {
        lastLed = led; fb.setLed = true;
        if (led == kCalmLed) { fb.r = 0; fb.g = 64; fb.b = 255; }
        else {                                            // red (empty) -> yellow (half) -> green (full)
            const int t = led * 510 / (kLedSteps - 1);    // 0..510
            fb.r = (uint8_t)std::min(255, 510 - t); fb.g = (uint8_t)std::min(255, t); fb.b = 0;
        }
    }
    return fb;
}
