#pragma once

#include <cstdint>

#include "game/TrainingYard.h"

// The training yard's lessons on the game side (TrainingYard.h has the pure coach): the notes from
// the mod's sites, the coach's strip in the headset, the in-game menu's Training yard page, and
// the one-time first-run hint.
namespace tsv::training {

// A skill done, from its site (any thread; one line next to the site's own log line). Counted
// only while the yard runs; `dummy`: it was done on one of the yard's dummies.
void Note(Skill skill, bool dummy = false);

// The game's thread, each camera update (practiceyard::Tick): the notes into the coach, the strip,
// the page (added the first time), the first-run hint.
void GameTick(bool running, bool playing);

// The yard just started (the game's thread): the strip starts with the current lesson.
void YardStarted();

// The current lesson wants the sparring partner (block and parry, spar) / the far post (the bow).
// Any thread.
bool WantsSparring();
bool WantsFarPost();

}  // namespace tsv::training
