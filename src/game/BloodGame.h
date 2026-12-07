#pragma once

#include <cstdint>
#include <string>

#include "game/Blood.h"

// blood.txt (Blood.h): the game's side. Install finds the game's blood scale getter and the
// places that use what it gives (each byte-checked, or found by its signature and checked
// again), logs each as found or NOT found, and puts a mid hook on each found one: a place
// not found keeps the game's own amount. With the game's Blood option off the scale is 0 and
// nothing changes.
namespace tsv::blood {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: blood.txt's state and text (logs a change). No file: on, x2.5.
void SetFile(bool exists, const std::string& text);
// The mod's own katana blood (BladeWipe.h Config::amount): how much a bloody blade carries.
float BladeAmount();

}  // namespace tsv::blood
