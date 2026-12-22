#pragma once

// Ki levels' game side (ki_levels.txt; the model is KiLevel.h, the marks KiSense.h, the design
// docs/KI-LEVELS.md). SHIPPED OFF: nothing changes without the word `on` in ki_levels.txt.

#include <cstdint>
#include <string>

#include "game/HitsToKill.h"
#include "game/KiSense.h"

namespace tsv::kilevel {

// ki_levels.txt in `dir` (the game folder), live: the control thread, from gear's ReadSwitch.
// The first time it is on (with `scale`), the hits on the onryō get a lethal guard of their own
// (JinBuffsGame.h SetLethalGuard): it changes nothing while the word is off.
void ReadSwitch(const std::wstring& dir);
bool On();
// ki_levels.txt as last read (the defaults without it, or while it is off): the regions' borders, for
// the parts that sort places by region whether or not the levels are on (the economy, the campaign).
// Any thread.
struct Config;
Config ConfigNow();

// The game's thread, each image of the main view (CameraProbe.cpp MeasureGadgets): the enemies
// met (their levels, logged once each), the onryō's level, the perfect parries' and dodges'
// openings, and Ki sense's marks.
void Update(uint64_t now);

// RealHit.cpp StrikeFloorOwn: a plain strike landed on `target` (his archetype, its flags, his
// class): the multiplier of its damage by the delta (1 without `on`, with `scale off`, in a
// perfect parry's or dodge's opening on him, or when his level cannot be had). Logged.
float StrikeScale(uintptr_t target, int32_t archetype, uint32_t flags, hitskill::Kind kind);

// The render thread: Ki sense's marks now (at most `most`), for the highlight's pipeline. Each enemy
// keeps its place while it stays marked (KiSense.h Places): a place may be empty (strength 0).
int Marks(kisense::Mark* out, int most);

// Stage 2 (docs/KI-LEVELS.md 6, 7, 5).

// GearGame.cpp OnDeath (gear's lock held; this takes only its own): the drop `item` of `who` (his
// archetype, where he fell, cm) gets his Ki level (DropLevel, by `levelUnit`) unless `drops off`,
// and the Ki-slot perk by `slotUnit` where it may be. False (the item untouched): ki levels off.
// Logged.
bool OnDrop(uintptr_t who, int32_t archetype, const float at[3], float levelUnit, float slotUnit, gear::Item* item);

// The Equipment and Inventory pages' line ("Your Ki 34 (gear 32.4, Hara +2)"): "" while off.
std::string MenuText();

}  // namespace tsv::kilevel
