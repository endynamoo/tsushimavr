#pragma once

// Physical blocks: when the real blade meets an enemy's attack on Jin, the game is never
// asked for its hit. See "Kind 1 is not a block" in RE-NOTES.md for what did not work.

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
