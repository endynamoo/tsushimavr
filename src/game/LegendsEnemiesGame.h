#pragma once

// Legends enemies in single player, the game's side (docs/LEGENDS-ENEMIES.md). The rules are in
// LegendsEnemies.h. legends_enemies.txt is a development switch: off with no file.
//
// The threads: the control thread reads the file (SetSettings); the game's thread looks at the
// enemies four times a second and swaps or restores their archetype (Tick, from the camera
// update, after the horde's), and sees each hit before the game applies it (OnDamage, from
// HitLog's damage hook): a killing blow on a swapped enemy gives him his own archetype back
// first, so the game counts the kill as the story's.

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::legends {

// At start: the game's code checked by its bytes (logged ready / NOT ready).
void Install(uintptr_t base);
// At unload: forgets the swaps (writes nothing: the game is going).
void Remove();

// The control thread: whether legends_enemies.txt is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The game's thread, each camera update: Jin (0 if not known) and whether he is played (not a
// cutscene or a menu). Swaps the enemies that are due, and restores them when the file goes.
void Tick(uintptr_t jin, bool playing);

// The game's thread, at the start of the game's damage function (+0x694180(target, hit)).
void OnDamage(uintptr_t target, uintptr_t hit);

// The game's thread: the mod made its own hit of `amount` (above 0) on `target` (RealHit's
// MakeHit). Kept a moment, so that OnDamage knows what the hit should do (`hits`).
void NoteSent(uintptr_t target, float amount);

// Any thread: whether `target` is a swapped enemy now (his own `hits` make him tougher).
bool Swapped(uintptr_t target);

// The game's thread (OniGroupsGame: oni.txt's groups, AdoptRoster for the fortress): `person`
// gets his Oni archetype (the same swap, `hits` and killing-blow restore as the others) whatever
// `chance` says, once he has been in the world a second; anywhere, not only within 80 m. False
// when the swap is not ready, faulted, legends_enemies.txt is off, or 64 calls wait already.
bool CallOni(uintptr_t person);
// Whether CallOni would take calls now.
bool CallsTaken();
// How many called people were swapped this run (for the Oni groups' summary).
uint64_t CalledSwaps();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::legends
