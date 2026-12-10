#pragma once

#include <cstdint>
#include <string>

// Oni groups, the game's side (oni.txt; the rules in OniGroups.h, the spawn path in
// SpawnSystem.h). Off with no file; the mod ships it on (core/ShippedDefaults.h).
namespace tsv::onigroups {

// The control thread: whether oni.txt is there, and its text; logs what changed.
void SetSettings(bool exists, const std::string& text);

// The game's thread, each camera update (enemies::HordeTick, after the spawn system's tick):
// the player's eye (world, cm) and where the head looks (radians), whether Jin is played.
// Four times a second: the groups' notes, a new group when one is due, a batch of Oni for the
// groups still filling.
void Tick(const float eye[3], float yaw, bool playing);

}  // namespace tsv::onigroups
