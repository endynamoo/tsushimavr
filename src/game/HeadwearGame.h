#pragma once

#include <cstdint>
#include <string>

#include "game/Headwear.h"

// Jin's hair, mask and helmet in the view only (Headwear.h, docs/HEADWEAR.md): the game's side.
// Install finds the two places where the game skips a skinned draw whose mesh is empty and the
// palette binder they both call (each byte-checked, or found by its signature and checked
// again), and the main view's and Jin's globals, and logs each as found or NOT found. Nothing is
// hooked until a part is hidden or the probe is on; with any piece missing, nothing is hidden
// (the probe still runs on what was found). The skips are mid hooks that only set ZF on the
// game's own je for an empty mesh: his draw in the main view, in first person, of a part the
// player hides; every other draw (his shadow above all) is the game's.
namespace tsv::headwear {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread, every half second: the switch files in `dir` (logs a change; hooks
// the game the first time a part is hidden or the probe is on; the probe's lines).
void Poll(const std::wstring& dir);
// From Jin's pose hook whenever the player sees through his eyes (play or a cutscene from his
// eyes). Parts are hidden only within 150 ms of it.
void NoteFirstPerson();

}  // namespace tsv::headwear
