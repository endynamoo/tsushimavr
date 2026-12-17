#pragma once

#include <cstdint>

// Downed and suffering (Suffering.h), the game's side: a blow of the mod's that must kill for real
// is noted as it is asked for (RealHit.cpp MakeHit), and its hit gets the game's own true-death
// flag at the damage function (HitLog.cpp), so nobody is left moaning by a Mushin kill.
namespace tsv::suffering {

// base: the game's image. Checks the damage function's test of the flag; nothing is written when
// it is not as expected.
void Install(uintptr_t base);
// The game's thread: a hit on `target` that must kill for real, if it kills. `who`: a literal.
void NoteBlow(uintptr_t target, const char* who);
// Any thread: who asked for his true death in the last second, or null.
const char* Asked(uintptr_t target);
// The game's thread, at the start of the damage function, after every change of the hit's amount.
void OnDamage(uintptr_t target, uintptr_t hit, bool byJin);

}  // namespace tsv::suffering
