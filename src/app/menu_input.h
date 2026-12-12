// Button handling the front-end adds on top of the game's own (no SDL): the B item can be cycled while playing (L2 / R2, Q / E),
// and the file select and the CONTINUE / SAVE / RETRY screen are driven with the cross (up / down) and A instead of SELECT / START.
#pragma once
#include "core/nes.h"

namespace menuinput {

// The B item becomes the next (dir = 1) or previous (dir = -1) one Link owns, by the game's own rule for the inventory
// (`FindAndSelectOccupiedItemSlot`, Z_05.asm 8090: slots 0-8 in order, the bow is skipped, the arrow needs the bow, the potion
// slot falls back to the letter, slot 0 needs a boomerang). Returns true when the selection changed.
bool cycleBItem(Nes& nes, int dir = 1);

// File select (submode 0 = the menu) and the CONTINUE / SAVE / RETRY question (the selection is not made yet): DOWN moves the
// cursor to the next entry, UP to the previous one, A chooses (the game sees START). `pressed` = the buttons that went down this
// frame. Returns the buttons the game should see. Elimination and name registration are left as the game has them.
uint8_t menuButtons(Nes& nes, uint8_t input, uint8_t pressed, bool fileSelect = true);   // fileSelect = false: the file select is left alone (the save-file-first menu, app/file_menu.h, drives it)

}  // namespace menuinput
