#pragma once

#include <cstdint>

#include "game/EnemyReaction.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// An enemy plays one of his own reactions, the game's side (EnemyReaction.h has the rules and
// what the game does). Every game address is checked at start (its bytes, and the two places
// the game's own code reaches through); one that is not as expected leaves the mod as it was
// before, with a `reaction:` line saying which. A call into the game that faults turns it off
// until the game restarts.
namespace tsv::enemyreaction {

void Install(uintptr_t base);
void Remove();
bool Ready();

// The control thread: enemy_block_anim.txt and kage_kill_anim.txt (EnemyReaction.h Switch).
void SetSwitches(Switch block, Switch kill);

// The game thread, RealHit: his guard (weapon, shield or guard window) stopped swing `swing` of
// the player's blade. `skip` (GuardSkip) says why another of the game's reactions plays for it,
// or is nullptr: then he plays his own Blocked reaction (enemy_block_anim.txt). True if it
// started.
bool OnGuarded(uintptr_t person, uintptr_t jin, uint32_t swing, const char* skip);

// The game thread, Kage-Kubi's cut (kage_kill_anim.txt, off by default): he plays his own Kill
// reaction. True if it started; the caller's killing hit then waits for the Death step.
bool OnKageCut(uintptr_t person, uintptr_t jin);

// The game thread, the parry kick (ParryKick.h, parry_kick.txt): he plays his own reaction
// `code` (3 Stun, 1 Break). Needs no switch of its own: parry_kick.txt is the switch. True if it
// started.
bool OnKicked(uintptr_t person, uintptr_t jin, int code);

// The game thread, the guard stagger (GuardStagger.h, guard_stagger.txt, its switch): he plays his
// own reaction `code` (9 Blocked, 1 Break), alone. `what` is said in the log line. True if it
// started. `overMove`: over an attack of his own that he breaks off (EnemyAIReact.h break_off).
bool OnAsked(uintptr_t person, uintptr_t jin, int code, const char* what, bool overMove = false);

// The game thread: the resource id of his own reaction `code` (his half of that outcome: the lookup
// +0xB4ED70 the game's Describe uses), without playing it; 0 when he has none or it cannot be read.
// EnemyAI's React part asks it to tell a parry of his own from the shared recoil clip.
uint64_t ReactionId(uintptr_t person, uintptr_t jin, int code);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::enemyreaction
