#include "app/gamepad.h"
#include "core/nes.h"
#include <cstdlib>

uint8_t padButtons(const PadState& p) {
    uint8_t b = 0;
    if (p.south || p.west) b |= gPadLimits.swapAB ? BTN_B : BTN_A;
    if (p.east || p.north) b |= gPadLimits.swapAB ? BTN_A : BTN_B;
    if (p.back)  b |= BTN_SELECT;
    if (p.start) b |= BTN_START;
    if (p.up || p.stickY < -gPadLimits.deadZone)    b |= BTN_UP;
    if (p.down || p.stickY > gPadLimits.deadZone)   b |= BTN_DOWN;
    if (p.left || p.stickX < -gPadLimits.deadZone)  b |= BTN_LEFT;
    if (p.right || p.stickX > gPadLimits.deadZone)  b |= BTN_RIGHT;
    return b;
}

bool triggerHeld(bool wasDown, int axis) { return wasDown ? axis > gPadLimits.triggerRelease : axis > gPadLimits.triggerPress; }

PadState padPressed(const PadState& before, const PadState& now) {
    PadState r;
    r.l1 = now.l1 && !before.l1;
    r.r1 = now.r1 && !before.r1;
    r.l2 = now.l2 && !before.l2;
    r.r2 = now.r2 && !before.r2;
    return r;
}

bool padFullscreenChord(const PadState& before, const PadState& now) {
    return now.l3 && now.r3 && !(before.l3 && before.r3);
}

Flick FlickDetector::update(int x, int y) {
    const int ax = std::abs(x), ay = std::abs(y);
    if (!armed) { if (ax < gPadLimits.flickRelease && ay < gPadLimits.flickRelease) armed = true; return Flick::None; }
    if (ax < gPadLimits.flickPress && ay < gPadLimits.flickPress) return Flick::None;
    armed = false;
    if (ax >= ay) return x > 0 ? Flick::Right : Flick::Left;
    return y > 0 ? Flick::Down : Flick::Up;
}

bool HoldRepeat::update(bool down) {
    if (!down) { held = 0; return false; }
    const int n = held++;
    if (n == 0) return true;
    return n >= gPadLimits.holdDelay && (n - gPadLimits.holdDelay) % gPadLimits.holdEvery == 0;
}

Tap TapHold::update(bool down) {
    if (down) {
        if (++frames == gPadLimits.tapHold) { holding = true; return Tap::HoldStart; }
        return Tap::None;
    }
    const bool wasHolding = holding, wasDown = frames > 0;
    frames = 0; holding = false;
    return wasHolding ? Tap::HoldEnd : wasDown ? Tap::Tap : Tap::None;
}
