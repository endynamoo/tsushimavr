#pragma once

// Physical blocks: when the real blade meets an enemy's attack on Jin, the game is never
// asked for its hit. An attack asks for the same one many times, from a sword's own code
// and from the physics contacts, so this is where both ask. See RE-NOTES.md.

#include <cstdint>

#include "game/BladeBlock.h"

namespace tsv::blockhit {

// base: the game's image. If the game's code is not as expected, nothing is ever blocked.
void Install(uintptr_t base);
void Remove();
void SetOn(bool on);
bool On();  // it is on, and ready: the game's own block can be left out

// The camera update only, which is on the thread of the game's hits. `hilt` and `tip` are the
// drawn blade's ends in the world (cm), or null. `jin` is 0 when he is not the one to show.
void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands);

// The last attack that was met. Any thread.
struct Met {
    uint32_t number = 0;  // from 1, and a new one for each
    blade::Guard guard = blade::Guard::None;
    bool twoHands = false;
    float at[3] = {};    // in the world (cm)
    float move[3] = {};  // how the enemy's blade moved there (cm/s), or 0
};
// `age` is in seconds. False if there was none.
bool Last(Met* met, float* age);

// Shows something else that stopped the blade in the same way: sparks, a push by `move`
// (cm/s), and a clash in the controllers.
void Show(blade::Guard guard, bool twoHands, const float at[3], const float move[3]);

// The camera update only: the blade is meeting this person's attack, or just did, so it
// does not hit them.
bool Clashes(uintptr_t person);

}  // namespace tsv::blockhit
