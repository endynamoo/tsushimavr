#pragma once

#include <cstdint>
#include <string>

#include "game/HitsToKill.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// damage.txt (HitsToKill.h): the game's side. The difficulty is the game's own getter
// (+0x51F3A0, checked by its bytes); each strike's least is noted by RealHit's MakeHit and made
// good at the game's damage function (the damage hook, or legends' for a swapped Oni, whose
// `hits` would cut it again).
namespace tsv::hitskill {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: the file's state and text (logs a change).
void SetFile(bool exists, const std::string& text);
// Any thread.
Config Current();
// The game's thread: the game's difficulty, 0 easy .. 3 lethal, or -1 when not known.
int GameDifficulty();

// The game's thread: the mod's strike on `target` must land at least `least` (above 0).
void NoteLeast(uintptr_t target, float least);
// The game's thread, in the damage function: `amount` (below 0 is damage) of a hit on `target`,
// raised to the noted least when it is the mod's (`mod`; the note is used up).
float Floored(uintptr_t target, bool mod, float amount);
// The game's thread, at the start of the damage function (after legends' OnDamage).
void OnDamage(uintptr_t target, uintptr_t hit);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::hitskill
