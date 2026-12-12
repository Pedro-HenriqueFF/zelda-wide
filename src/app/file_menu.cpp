// See file_menu.h. The game's side (Z_02.asm): UpdateMode1Menu_Sub0 / _Sub1 (file select: START = next submode, then entry 3 = REGISTER -> mode $E,
// entry 4 = ELIMINATE -> mode $F), UpdateModeERegister (START on the END line writes the names and goes to mode 0 submode 1, the file select),
// UpdateModeFElimination (START on a slot = DeleteSlot, START on END = mode $E), UpdateModeEandF_Idle (SELECT = the next slot; mode $E skips used ones).
#include "app/file_menu.h"
#include "game/zelda_ram.h"

namespace filemenu {
namespace {
constexpr int kRegisterEntry = 3, kEliminateEntry = 4;           // the file select's entries after the three files (CurSaveSlot)
constexpr int kMaxWait = 300;                                    // frames to wait for a mode to be up (the init of a mode takes about 10)
constexpr int kMaxSelects = 5;

void idle(Nes& nes, const Step& f) { nes.pad1 = 0; f(nes); }
void press(Nes& nes, const Step& f, uint8_t buttons) { idle(nes, f); nes.pad1 = buttons; f(nes); nes.pad1 = 0; }   // (a frame without buttons first: the game sees the press, not a held button)
bool up(const Nes& nes, uint8_t mode) { return nes.ram[zelda::kGameMode] == mode && nes.ram[zelda::kIsUpdatingMode] != 0; }
template <class Done> bool waitFor(Nes& nes, const Step& f, Done done) {
    for (int i = 0; i < kMaxWait; i++) { if (done()) return true; idle(nes, f); }
    return done();
}
bool active(const Nes& nes, int slot) { return slot >= 0 && slot < kSlots && nes.ram[zelda::kIsSaveSlotActive + slot] != 0; }

// An empty file: REGISTER (entry 3), then the game's SELECT moves the cursor on to the free file (mode $E starts on the first free one).
bool runRegister(Nes& nes, int slot, const Step& f) {
    nes.ram[zelda::kCurSaveSlot] = kRegisterEntry;
    press(nes, f, BTN_START);
    if (!waitFor(nes, f, [&] { return up(nes, zelda::kModeRegister); })) return false;
    for (int n = 0; n < kMaxSelects && nes.ram[zelda::kCurSaveSlot] != slot; n++) press(nes, f, BTN_SELECT);
    idle(nes, f);
    return true;
}

// A used file: ELIMINATE (entry 4), START on the file, then the way out the game itself has: END -> mode $E -> END -> the file select.
bool runDelete(Nes& nes, int slot, const Step& f) {
    nes.ram[zelda::kCurSaveSlot] = kEliminateEntry;
    press(nes, f, BTN_START);
    if (!waitFor(nes, f, [&] { return up(nes, zelda::kModeElimination); })) return false;
    nes.ram[zelda::kCurSaveSlot] = (uint8_t)slot;
    press(nes, f, BTN_START);                                    // DeleteSlot (the game needs ButtonsPressed == START exactly)
    nes.ram[zelda::kCurSaveSlot] = kRegisterEntry;               // the END line
    press(nes, f, BTN_START);
    if (!waitFor(nes, f, [&] { return up(nes, zelda::kModeRegister); })) return false;
    nes.ram[zelda::kCurSaveSlot] = kRegisterEntry;
    press(nes, f, BTN_START);                                    // END of the registration: the names are copied and the file select comes back
    return waitFor(nes, f, [&] { return ready(nes); });
}
}  // namespace

void liteFrame(Nes& nes) { nes.ppu.lite = true; nes.runFrame(); nes.ppu.lite = false; }

bool ready(const Nes& nes) {
    return nes.ram[zelda::kGameMode] == zelda::kModeFileSelect && nes.ram[zelda::kGameSubmode] == 0 && nes.ram[zelda::kIsUpdatingMode] != 0;
}

uint8_t step(Nes& nes, Widescreen::FileBox& box, uint8_t input, uint8_t pressed, bool& hidden, const Step& frame) {
    hidden = false;
    const uint8_t raw = input;
    box.swallow &= raw; input &= (uint8_t)~box.swallow;           // buttons held since a scripted run stay away from the game until they are let go (else the A that chose
                                                                   // the file would type a letter, the START that chose it would end the registration)
    auto& cur = nes.ram[zelda::kCurSaveSlot];
    if (nes.ram[zelda::kGameMode] == zelda::kModeRegister && nes.ram[zelda::kIsUpdatingMode]) { if (cur < kSlots) box.regSlot = cur; } else box.regSlot = -1;
    if (!ready(nes)) { box.phase = kNone; box.choice = 0; box.ready = false; return input; }    // (the cursor's file is kept for the next time)
    if (!box.ready) {                                           // the file select has just come up: start on a file that exists
        box.ready = true; box.phase = kNone; box.choice = 0;
        if (box.slot < 0 || box.slot >= kSlots) box.slot = 0;
        if (!active(nes, box.slot)) for (int s = 0; s < kSlots; s++) if (active(nes, s)) { box.slot = s; break; }
    }
    input &= (uint8_t)~(BTN_SELECT | BTN_START);
    const bool next = pressed & (BTN_DOWN | BTN_SELECT), prev = pressed & BTN_UP, ok = pressed & (BTN_A | BTN_START), back = pressed & BTN_B;
    const bool left = pressed & BTN_LEFT, right = pressed & BTN_RIGHT;
    const int slot = box.slot;
    if (box.phase == kNone) {
        if (next) box.slot = (slot + 1) % kSlots;
        else if (prev) box.slot = (slot + kSlots - 1) % kSlots;
        else if (ok) {
            if (active(nes, slot)) { box.phase = kOptions; box.choice = kPlay; }
            else {
                runRegister(nes, slot, frame);                   // the game's registration, the free file ready
                hidden = true; box.swallow = raw; input = 0;
                box.phase = kNone; box.choice = 0; box.ready = false; box.regSlot = slot;
            }
        }
    } else if (box.phase == kOptions) {
        if (next || right) box.choice = (box.choice + 1) % kOptionCount;
        else if (prev || left) box.choice = (box.choice + kOptionCount - 1) % kOptionCount;
        else if (back) box.phase = kNone;
        else if (ok) {
            if (box.choice == kPlay) { nes.ram[zelda::kCurSaveSlot] = (uint8_t)slot; box.phase = kNone; box.ready = false; return (uint8_t)(input | BTN_START); }
            if (box.choice == kDelete) { box.phase = kConfirm; box.choice = 0; }                    // NO first
            else box.phase = kNone;
        }
    } else {
        if (left) box.choice = 1;                               // YES on the left, NO on the right (as in SAVE AND QUIT)
        else if (right) box.choice = 0;
        else if (prev || next) box.choice ^= 1;
        else if (back) { box.phase = kOptions; box.choice = kDelete; }
        else if (ok) {
            if (box.choice == 1) {
                const bool done = runDelete(nes, slot, frame);
                hidden = true; box.swallow = raw; input = 0;
                box.phase = kNone; box.choice = 0; box.ready = done;         // (the cursor stays on the file that is gone)
            } else { box.phase = kOptions; box.choice = kDelete; }
        }
    }
    if (ready(nes)) cur = kRegisterEntry;                       // the game's own cursor is parked on REGISTER (always allowed: it never moves on by itself); ours is drawn by the compositor
    return input;
}

uint8_t buttons(Nes& nes, Widescreen::FileBox& box, uint8_t input, uint8_t pressed, bool& hidden, const Step& frame) {
    input = step(nes, box, input, pressed, hidden, frame);
    return hidden ? input : registrationButtons(nes, input, pressed);
}

uint8_t registrationButtons(Nes& nes, uint8_t input, uint8_t pressed) {
    if (nes.ram[zelda::kGameMode] == zelda::kModeRegister && nes.ram[zelda::kIsUpdatingMode] && (pressed & BTN_START)) nes.ram[zelda::kCurSaveSlot] = kRegisterEntry;
    return input;
}

}  // namespace filemenu
