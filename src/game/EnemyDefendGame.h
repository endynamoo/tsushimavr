#pragma once

// The game side of enemy_defend.txt (EnemyDefend.h has the rules; docs/ENEMY-DEFEND.md the
// research). Addresses: game build v1053.9.1110.1020.

#include <cstdint>

#include "game/EnemyDefend.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::enemydefend {

// base: the game's image. A mid hook in the response picker (+0xA7DD5B, after it has checked
// that the hit has tags), only if the code around it is as expected; one at +0x871433 (the tag
// the game's own melee hits of Jin's katana carry); and the node watcher on EnemyDodge's hook
// of the node's reaction update (the class lines and the react-mode fallback). Call after
// enemydodge::Install.
void Install(uintptr_t base);
void Remove();
void Set(const Settings& settings);
// The tag on real hits is wanted (enemy_defend.txt on). The hook need not be in for it.
bool On();
// The hit tag of `weapon`'s ability `key`, as the game's melee hit adds it (+0x871442): the
// row's +0x68, else what the game's own hit of that ability of Jin's katana carried, else the
// last tag any of them carried (ChooseTag); 0 if none. Game thread.
uint64_t HitTag(uintptr_t weapon, uint64_t key);
// A real hit on `target` was just made (queued): when the game delivers it (event 0x24, his
// node's response picker with "he was hit"), his responses that meet its tags are raised
// (Raised), once; for kEndedMs his responses to Jin's attack ending (0x99) are raised too; and
// his node watcher counts it toward the fallback (Decide). Logged per enemy with its route.
void NoteRealHit(uintptr_t target);
// The guard rework (enemy_guards.txt `ai`): the mod's react mode on an enemy is held while the
// blade keeps meeting him (TakeBackThreat). `on` from realhit::SetGuards.
void SetHoldWhileThreatened(bool on);
// Jin's blade met `target` (stopped or not), game thread. Only an enemy the watcher counts.
void NoteThreat(uintptr_t target);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::enemydefend
