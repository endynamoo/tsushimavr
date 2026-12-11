#pragma once

#include <cstdint>

#include "xr/CombatFx.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The game's fight-start smear held off in VR play, and the watch that checks it (the rules and
// the static notes in FightBlur.h; docs/COMBAT-ENTRY-FX.md).
namespace tsv::fightblur {

// The control thread, once a second: combat_fx.txt and no_combat_fx.txt as CombatFx.h reads
// them ("keep_blur", "blur_watch <n>"). Logs what changed.
void SetSettings(const combatfx::Settings& settings);

// Every image of the main view, the game's thread: whether it is Jin's play (not a menu).
void NoteImage(bool gameplay, bool menu);

// The game's thread, each blend of the environment (CameraProbe.cpp OnSteadyBlend), first: the
// set is still the game's own. The watch reads it; then RADIAL_BLUR_STRENGTH and _MAX are held at
// 0 when FightBlur.h's Hold says so (`vr`: the headset's stereo view is on).
void OnBlend(uintptr_t owner, uint8_t* set, bool cutscene, bool vr);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// every image (OnBlend stays in the hub until P4).
feature::Feature& TableRow();

}  // namespace tsv::fightblur
