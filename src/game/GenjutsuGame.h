#pragma once

#include <cstdint>

#include "game/Genjutsu.h"

// Genjutsu, the game's side (Genjutsu.h has the rules and the design; docs/JUTSU.md 2.2, the
// seventh spell). The cast arms it (the jutsu's Ask, the XR thread); the damage step's guard (JinBuffsGame.h
// SetLethalGuard, the game's thread) spares the killing hit and triggers it; the camera update
// (jutsu::GameStep) pays, ends it on a cutscene or a menu, and runs the swap: the smoke, the
// slowdown, the banner, both placed (PlaceJinGame.h PlaceNow), then Jin's stab
// (realhit::GenjutsuStrike).
namespace tsv::genjutsu {

// The XR thread: the cast. `spend`: `resolve` of Ki (or Resolve) is taken on the camera update.
// False (nothing armed, nothing paid): the damage step's hook is not in (safe mode, or the code
// not found), or Jin is down.
// `power` (Jutsu.h PowerOf): over 1 (two hands), Jin is also healed at the swap (Genjutsu.h HealTo).
bool Arm(bool spend, float resolve, float power = 1.0f);
// Any thread: it waits for a killing hit now.
bool Armed();
// Any thread: it is ended without a trigger (`why` for the log); false if it was not armed.
bool Cancel(const char* why);

// Any thread (RealHit's NoteAttackerOfJin): `attacker`'s hit is on Jin now.
void NoteAttacker(uintptr_t attacker);

// The camera update (jutsu::GameStep): the pay, the ends, the swap and the stab's time.
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// The camera update (RealHit's GenjutsuStrikeStep): how the stab on `target` went.
void Struck(uintptr_t target, bool landed, const char* how);

}  // namespace tsv::genjutsu
