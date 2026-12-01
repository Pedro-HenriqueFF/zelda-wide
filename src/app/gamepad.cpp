#include "app/gamepad.h"
#include "core/nes.h"

uint8_t padButtons(const PadState& p) {
    uint8_t b = 0;
    if (p.south) b |= BTN_A;
    if (p.east)  b |= BTN_B;
    if (p.back)  b |= BTN_SELECT;
    if (p.start) b |= BTN_START;
    if (p.up || p.stickY < -kPadDeadZone)    b |= BTN_UP;
    if (p.down || p.stickY > kPadDeadZone)   b |= BTN_DOWN;
    if (p.left || p.stickX < -kPadDeadZone)  b |= BTN_LEFT;
    if (p.right || p.stickX > kPadDeadZone)  b |= BTN_RIGHT;
    return b;
}

PadState padPressed(const PadState& before, const PadState& now) {
    PadState r;
    r.l1 = now.l1 && !before.l1;
    r.r1 = now.r1 && !before.r1;
    return r;
}
