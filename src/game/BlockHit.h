#pragma once

// Physical blocks: an enemy's hit on Jin, met by the real blade, is given to the game as the
// other kind of hit, which seems to be its own blocked one. See "Physical blocks" in
// RE-NOTES.md.

#include <cstdint>

namespace tsv::blockhit {

// base: the game's image. If the game's code is not as expected, nothing is ever blocked.
void Install(uintptr_t base);
void Remove();
void SetOn(bool on);
bool On();  // it is on, and ready: the game's own block can be left out

// The camera update only, which is on the thread of the game's hits. `hilt` and `tip` are the
// drawn blade's ends in the world (cm), or null. `jin` is 0 when he is not the one to show.
void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands);

}  // namespace tsv::blockhit
