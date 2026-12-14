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
// roster is a `genuine` Oni group's (the old way), true, with `out` the entry to make instead (its kind an Oni kind) and
// `may` the spawn manager's answer for it (false: no member, `out` 0).
bool EntryAtStart(uintptr_t roster, int index, uintptr_t entry, uintptr_t* out, bool* may);
// The roster end's hook: the group's roster is gone.
void AtRosterEnd(uintptr_t roster);
// Whether `roster` is an Oni group's own (the bigger groups and the hosts leave it alone).
bool OwnsRoster(uintptr_t roster);

// --- For other features (the fortress: Oni on fortified levels), the game's thread ------------
//
// The Oni go through the one spawn system: a group is a roster of the game's whose fighters get
// the Oni rules (their Oni archetype: legends::CallOni), filled through spawnsys::Spawn up to
// `size` (1..8; never more: nine times a group crashed the game once). Every group ends at a load
// (adopt again after it), when its roster ends, or when its Oni are all down.

// Makes `roster` (a hostile roster of the game's, e.g. a fortress garrison's, or one the caller
// filled through spawnsys::Spawn) an Oni group: each of its living fighters becomes Oni, and the
// mod adds members up to `size`. `who` names the caller in the log. Returns the group's id (the
// same id if it is one already), or 0 with `why` (legends_enemies.txt off, a villager or animal
// in it, no living fighter, no free slot). Not counted in oni.txt's `groups`; it works with oni.txt
// off too (legends_enemies.txt must be on: it is shipped on).
uint32_t AdoptRoster(uintptr_t roster, int size, const char* who, const char** why);
// One person (a fighter with an Oni counterpart: a brute, shield, archer or sword) gets the Oni
// rules within about a second. False if not taken (see legends::CallOni).
bool MakeOni(uintptr_t person);
// zones.txt's oni zones (SpawnZonesGame.cpp): a systemic group was just spawned at `at` (world
// cm); the first roster of it that starts within 40 m of there in the next `forMs` is made an Oni
// group (adopted, as AdoptRoster's). Needs oni.txt on (it is shipped on). Any thread.
void ZoneWants(const float at[3], uint64_t forMs);
// How many of a group's fighters are Oni and alive now; -1 if the group has ended.
int OniAlive(uint32_t group);

}  // namespace tsv::onigroups
