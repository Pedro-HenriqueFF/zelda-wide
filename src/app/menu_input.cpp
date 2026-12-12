#include "app/menu_input.h"
#include "game/zelda_ram.h"

namespace menuinput {

namespace {
constexpr int kBItemSlots = 9, kLetterSlot = 0x0F, kPotionSlot = 7, kBowSlot = 3, kArrowSlot = 2;
constexpr int kBoomerangItem = 0x1D, kMagicBoomerangItem = 0x1E;   // the game looks at these two (Items + $1D / $1E) for the boomerang pseudo-slot 0
constexpr int kFileEntries = 5;                                    // 3 save slots, REGISTER, ELIMINATE
constexpr int kContinueEntries = 3;                                // CONTINUE, SAVE, RETRY
}

bool cycleBItem(Nes& nes, int dir) {
    auto& ram = nes.ram;
    const uint8_t was = ram[zelda::kSelectedItem];
    int y = was < kBItemSlots ? was : kPotionSlot;                 // (the letter is drawn in the potion's place)
    int found = 0;                                                 // no item at all: slot 0, as the game does
    for (int n = 0; n <= kBItemSlots; n++) {                       // the game checks 10 steps
        y = (y + (dir < 0 ? kBItemSlots - 1 : 1)) % kBItemSlots;
        if (y == 0) { if (ram[zelda::kItems + kBoomerangItem] || ram[zelda::kItems + kMagicBoomerangItem]) { found = 0; break; } continue; }
        if (y == kBowSlot) continue;                               // the bow itself cannot be selected
        if (ram[zelda::kItems + y]) { if (y == kArrowSlot && !ram[zelda::kBow]) continue; found = y; break; }
        if (y == kPotionSlot && ram[zelda::kItems + kLetterSlot]) { found = ram[zelda::kPotion] ? kPotionSlot : kLetterSlot; break; }
    }
    ram[zelda::kSelectedItem] = (uint8_t)found;
    return found != was;
}

uint8_t menuButtons(Nes& nes, uint8_t input, uint8_t pressed, bool fileSelect) {
    auto& ram = nes.ram;
    if (!ram[zelda::kIsUpdatingMode]) return input;                // (the screen is still being set up)
    const uint8_t mode = ram[zelda::kGameMode];
    if (mode == zelda::kModeFileSelect && ram[zelda::kGameSubmode] == 0) {
        if (!fileSelect) return input;
        const int cur = ram[zelda::kCurSaveSlot];
        if (pressed & BTN_DOWN) input |= BTN_SELECT;               // the game's own "next" (it skips entries that cannot be chosen)
        else if (pressed & BTN_UP) {
            for (int k = 1; k < kFileEntries; k++) {               // the game only moves forward: put the cursor two before the target, then press SELECT once
                const int target = ((cur % kFileEntries) - k + kFileEntries) % kFileEntries;
                if (!ram[zelda::kIsSaveSlotActive + target]) continue;
                ram[zelda::kCurSaveSlot] = (uint8_t)((target + kFileEntries - 1) % kFileEntries);
                input |= BTN_SELECT;
                break;
            }
        }
        if (pressed & BTN_A) input |= BTN_START;
    } else if (mode == zelda::kModeContinue && ram[zelda::kGameSubmode] < kContinueEntries) {
        const int cur = ram[zelda::kGameSubmode];                  // the selection IS the submode; the cursor is drawn from it every frame
        if (pressed & BTN_DOWN) ram[zelda::kGameSubmode] = (uint8_t)((cur + 1) % kContinueEntries);
        else if (pressed & BTN_UP) ram[zelda::kGameSubmode] = (uint8_t)((cur + kContinueEntries - 1) % kContinueEntries);
        if (pressed & BTN_A) input |= BTN_START;
    }
    return input;
}

}  // namespace menuinput
