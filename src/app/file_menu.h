// The file select, save file first (setting `file_menu`; no SDL): the cursor moves over the three save files only, A / START chooses one.
// A file that exists opens its own box (the file on top, PLAY / DELETE / BACK under it; DELETE asks again, NO is the default); an empty one goes
// straight to the game's own name registration with that file ready (only that file is shown). The game's REGISTER and ELIMINATION lines are hidden (Widescreen::patchFileSelectLines).
// Everything is done through the game's own code: PLAY presses START on the file, registration and deletion are the game's modes $E / $F,
// driven with scripted buttons in frames nobody sees (the picture is switched off, like the scroll skip), so the saved data is only ever
// written by the game. The state of the box is `Widescreen::fileBox` (the compositor draws it).
#pragma once
#include <functional>
#include "core/nes.h"
#include "wide/widescreen.h"

namespace filemenu {

using Step = std::function<void(Nes&)>;     // one frame of the game; the default runs `Nes::runFrame` with the picture switched off
void liteFrame(Nes& nes);

constexpr int kSlots = 3;
enum Phase { kNone = 0, kOptions = 1, kConfirm = 2 };            // Widescreen::FileBox::phase
enum Option { kPlay = 0, kDelete = 1, kBack = 2, kOptionCount = 3 };   // FileBox::choice in kOptions; in kConfirm 0 = NO, 1 = YES

bool ready(const Nes& nes);   // the file select's menu is up and updating (the game takes the buttons)

// One real frame at the file select: reads `pressed` (the buttons that went down), moves the cursor, runs the box, and returns the buttons the
// game should see (SELECT and START never reach it here). `hidden` = frames of the game were run without the picture (a registration or a
// deletion): the caller must reset the compositor's one-frame lag.
uint8_t step(Nes& nes, Widescreen::FileBox& box, uint8_t input, uint8_t pressed, bool& hidden, const Step& frame = liteFrame);

// What Session calls: `step`, then the registration's START rule (not in the frame a scripted run happened in).
uint8_t buttons(Nes& nes, Widescreen::FileBox& box, uint8_t input, uint8_t pressed, bool& hidden, const Step& frame = liteFrame);

// In the name registration (mode $E) START finishes the registration wherever the cursor is (the game only does it on its END line).
uint8_t registrationButtons(Nes& nes, uint8_t input, uint8_t pressed);

}  // namespace filemenu
