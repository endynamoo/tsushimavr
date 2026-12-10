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

// The own rosters (OniGroups.h "Where a group starts"). From enemies::Install, once the roster
// start's hooks are made: checks the systemic pools' spawn code and hooks it around its instantiate.
void Install(bool rosterHooksReady);
void Remove();

// The roster start's hook (MoreEnemies.cpp, its first instruction, under spawnsys::Lock()): a
// roster of the systemic pools that starts while a group is due may be made an Oni group.
void AtRosterStart(uintptr_t roster);
// The roster start's MaySpawn answer for entry `index` (`entry`, the game's own) of `roster`: if the
// roster is an Oni group's, true, with `out` the entry to make instead (its kind an Oni kind) and
// `may` the spawn manager's answer for it (false: no member, `out` 0).
bool EntryAtStart(uintptr_t roster, int index, uintptr_t entry, uintptr_t* out, bool* may);
// The roster end's hook: the group's roster is gone.
void AtRosterEnd(uintptr_t roster);
// Whether `roster` is an Oni group's own (the bigger groups and the hosts leave it alone).
bool OwnsRoster(uintptr_t roster);

}  // namespace tsv::onigroups
