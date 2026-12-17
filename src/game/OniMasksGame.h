#pragma once

// The Oni masks on the Oni groups' fighters (oni.txt's word `masks`; OniMasks.h has the rules,
// docs/LEGENDS-ENEMIES.md "The masks"). When a fighter is given his Oni archetype
// (legends::CallOni's swap), his model's Legends Oni mask groups are shown and the helmet and
// hair under them hidden, on the game's thread, with the game's AddGroup/RemoveGroup. One log
// line a fighter (which mask, groups shown and hidden, or why not), and one every 10 s while any
// is masked.

#include <cstdint>

namespace tsv::onimasks {

// oni.txt's `masks` (OniGroupsGame.cpp). Any thread.
void SetOn(bool on);

// A fighter just given his Oni archetype `archetype`. The game's thread only.
void Put(uintptr_t person, int32_t archetype);

// The masked fighters kept as put (a game refresh that took a mask off puts it back), the 10 s
// line. The game's thread only.
void Tick(uint64_t nowMs);

// Whether the person's model carries an Oni mask set (every group of one): 1 yes, 0 none (a
// bandit's, a ronin's model), -1 not readable. Reads only. The game's thread only.
int Carries(uintptr_t person);

// Whether the person wears a mask the mod put on (and still has it). The game's thread only.
bool Wearing(uintptr_t person);

// His head was cut off (dismember, any path: the game's head row or the mod's own head): his mask
// is no longer kept (Tick would put it back on the stump after the cut hid it). True when he was
// masked. The game's thread only.
bool Release(uintptr_t person);

}  // namespace tsv::onimasks
