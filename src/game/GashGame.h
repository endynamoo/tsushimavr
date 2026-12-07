#pragma once

#include <cstdint>
#include <string>

#include "game/DismemberGame.h"
#include "game/Gash.h"

// gash.txt (Gash.h): the game's side. Install checks the game's ADD_BLOOD_AT_FIXED_POS worker,
// the hub it calls and the model's request (each byte-checked, or found by its signature and
// checked again) and logs each as found or NOT found: with any missing there are no gashes.
// RealHit hands every real hit that landed to NoteHit (the same blow dismember.txt gets), which
// places the spots at once with the game's worker, under SEH: a fault turns gashes off until
// the game restarts, with the reason in the log.
namespace tsv::gash {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: gash.txt's state and text (logs a change). No file: on.
void SetFile(bool exists, const std::string& text);
// The camera update only (the game's thread, where every hit is made). The spots placed (0: none).
int NoteHit(const dismember::Blow& blow);

}  // namespace tsv::gash
