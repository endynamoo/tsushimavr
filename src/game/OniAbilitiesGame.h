#pragma once

#include <cstdint>

// The Legends Oni's abilities on our Oni, the game's side (OniAbilities.h has the rules; oni.txt
// `abilities`, on with no word). The Oni archers lob the arrow mortar at the samurai, the Oni
// shieldmen throw the shield molotov, through the game's own ammo spawn and launch
// (SmokeAtPointGame.h Throw, the Oni its owner). Fed by onigroups' look at its groups.
namespace tsv::oniabilities {

// The control thread (onigroups::SetSettings): oni.txt's `abilities` (and oni.txt there at all).
void SetOn(bool on);

// The game's thread, onigroups' look (four times a second): a living Oni of a group, his archetype.
void Offer(uintptr_t person, int32_t archetype, uint64_t nowMs);

// The game's thread, after the look: Jin (CHero) and his place (cm). At most one Oni uses an
// ability a call; logs each use, and a summary every 10 s while any Oni has one.
void Tick(uintptr_t jin, const float jinAt[3], uint64_t nowMs);

// A load: every Oni forgotten.
void Clear();

}  // namespace tsv::oniabilities
