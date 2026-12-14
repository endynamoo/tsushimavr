#pragma once

#include <cstdint>
#include <string>

#include "game/Kanashibari.h"

// Shuradō: Kanashibari, the game's side (Kanashibari.h has the rules and the design). The cast
// (the jutsu's Ask, the XR thread) asks the realm open or closed; the camera update (jutsu::
// GameStep, the game's thread) opens it (the pull, the bind), pins the bound, counts the kills
// and pays their Ki, and closes it; the pose hook freezes the bound; RealHit asks for the frontal
// parry; the damage step's harm guard keeps the bound's hits off the onryō; the jutsu row's blend
// writes the red.
namespace tsv::kanashibari {

// The XR thread, when kanashibari.txt changes (or first).
void SetSettings(bool exists, const std::string& text);
// Any thread: the jutsu may be cast (kanashibari.txt there and not `off`).
bool Enabled();

// Any thread: the realm is open (or its opening asked).
bool Open();
// The XR thread, the cast: open it (false: the jutsu is not enabled). Its enemies are found on
// the camera update; with none in reach the cast is refunded there.
bool AskOpen();
// The XR thread, the sign again while it is open: close it.
void AskClose();

// The camera update (jutsu::GameStep): the opening, the pins, the kills, the closing.
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// The jutsu row's blend (the game's thread), after Genjutsu's black sky: the red.
void OnBlend(uint8_t* set, bool cutscene);

// The pose hook (CameraProbe.cpp, any worker thread), every job but Jin's: a bound enemy's pose is
// taken once and written back every job after. One atomic load unless the realm holds someone.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

// RealHit (the camera update): a blade from `from` (world cm) meets `target`: true when he is
// bound and it comes from in front of him (the parry; logged by the caller).
bool Parries(uintptr_t target, const float from[3]);
// Any thread: `person` is bound in the realm now.
bool IsBound(uintptr_t person);
// Any thread (RealHit's NoteAttackerOfJin): `attacker`'s hit is on the onryō now.
void NoteAttacker(uintptr_t attacker);

}  // namespace tsv::kanashibari
