#pragma once

// The game side of enemy_defend.txt (EnemyDefend.h has the rules; docs/ENEMY-DEFEND.md the
// research). Addresses: game build v1053.9.1110.1020.

#include <cstdint>

#include "game/EnemyDefend.h"

namespace tsv::enemydefend {

// base: the game's image. A mid hook in the response picker (+0xA7DD5B, after it has checked
// that the hit has tags), only if the code around it is as expected.
void Install(uintptr_t base);
void Remove();
void Set(const Settings& settings);
// The tag on real hits is wanted (enemy_defend.txt on). The hook need not be in for it.
bool On();
// The hit tag of `weapon`'s ability `key` (its row +0x68), as the game's melee hit adds it
// (+0x871442); 0 if the weapon has no such row or the row no tag. Remembered per weapon and key.
uint64_t HitTag(uintptr_t weapon, uint64_t key);
// A real hit on `target` was just made (queued): when the game delivers it (event 0x24, his
// node's response picker with "he was hit"), his responses that meet its tags are raised
// (Raised), once. Logged either way, so a bout shows what his class responds to.
void NoteRealHit(uintptr_t target);

}  // namespace tsv::enemydefend
