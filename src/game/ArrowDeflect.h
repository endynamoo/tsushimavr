#pragma once

// arrow_deflect.txt: the real blade deflects arrows. The game's arrows are followed in
// flight (RE-NOTES.md "Arrows in flight"); when one heads for Jin and the blade is in its
// path, or swings into it, or is held across the line in front of him, LB goes down on
// the virtual pad just before it lands, and the game deflects it (with its Deflect
// technique). A swing gets the tighter timing of a perfect deflect. Only reads the game:
// no hooks.

#include <cstdint>

#include "game/ArrowPath.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::arrows {

// base: the game's image. If the game's code is not as expected, nothing is followed.
void Install(uintptr_t base);
void Set(const Config& config);
bool On();

// The camera update only (the thread of the game's hits), after blockhit::Update. `hilt`
// and `tip` are the drawn blade's ends in the world (cm), or null.
void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands);

// Any thread: where the arrows that came at Jin in the last `withinMs` were loosed (world cm), the
// newest first, at most `most`; how many. Kanashibari (KanashibariGame.cpp) binds an archer who
// shot at the onryō even when the census does not have him, and keeps a bound archer's arrow off it.
int RecentLaunches(float (*out)[3], int most, uint64_t withinMs);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::arrows
