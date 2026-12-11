#pragma once

#include <cstdint>

#include "game/Genjutsu.h"
#include "game/GenjutsuSky.h"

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

// jutsu.txt's "genjutsu sky" lines (JutsuGame.cpp SetSettings, any thread): the black sky's
// settings (GenjutsuSky.h); logged when they change.
void SetSky(const Sky& sky);

// Each blend of the environment (the jutsu row's OnBlend, after Mushin's storm and
// legends_world's red; the game's thread): the black sky written into the blended set while the
// illusion is armed (GenjutsuSky.h), eased in and out, the game's own sky at once in a cutscene.
void OnBlend(uint8_t* set, bool cutscene);

// The camera update (RealHit's GenjutsuStrikeStep): how the stab on `target` went.
void Struck(uintptr_t target, bool landed, const char* how);

// The camera hook, once per image: true once after the swap placed Jin, with the way he now
// faces (`radians` about +Z, the game's heading), so the view turns to face it (the killer's
// back) for the stab. A swap over a second old is passed over.
bool TakeSwapFacing(float* radians);

}  // namespace tsv::genjutsu
