#pragma once

#include <cstdint>

#include "game/GroupWatch.h"

// The group watch's game side (GroupWatch.h): one group at a time, the last one asked for. The hooks are the
// ones the mod has: the systemic spawn's (OniGroupsGame.cpp), the roster's start, answers and end
// (MoreEnemies.cpp). Each call is one relaxed read while nothing is watched.
namespace tsv::groupwatch {

// SpawnZonesGame.cpp: the group asked for goes into the draw the game just made, at `at`.
void Expect(int encounter, const float at[3]);
// OniGroupsGame.cpp, round the game's instantiate (one thread, one spawn at a time).
void SpawnBefore(const float at[3]);
void SpawnAfter(uintptr_t root, uintptr_t instance);
// MoreEnemies.cpp, any thread the game runs them on.
void RosterStart(uintptr_t roster);
void RosterEnd(uintptr_t roster);
void MayAnswer(uintptr_t roster, uint64_t kind, Said said);

// What became of it, logged with `tag` (the game's thread): one line, and with `each` a line for every
// roster and the first people of it (who they are, and what the game says of them to `jin`). Nothing while
// no group was placed.
void Say(const char* tag, uintptr_t jin, bool each);
// No group is watched any more.
void Drop();

}  // namespace tsv::groupwatch
