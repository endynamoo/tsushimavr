#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Overrun, the game side (overrun.txt; the rules and the words in Overrun.h). Off with no file;
// the mod ships it on (core/ShippedDefaults.h): camps (only into the mod's own save), towns'
// garrisons, the friendly pools capped and villagers refused at their roster's start.
namespace tsv::overrun {

// overrun.txt and overrun_state.txt in `dir` (the game folder), live; writes the game thread's
// lines, the 10 s summary, the camps' changes (to fortress_changes.txt, which fortress.txt
// `restore` reads) and the state. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (as occupation::NoteImage has them): the load watch, the camps,
// the pools, the villager kinds learned and the garrisons, on the game's thread.
void NoteImage(bool gameplay, bool menu);

// The game's thread, each camera update (enemies::HordeTick): the player's eye (world, cm) and
// where the head looks (radians, 0 is +X), for the garrison refill's "not in his view".
void NoteView(const float eye[3], float yaw);
// The last of those, if fresh (any thread): fortress_react.txt's "not in view" for villagers.
bool LastView(float eye[3], float* yaw);

// The roster start's spawn answer hook (MoreEnemies.cpp, any thread the game starts rosters on):
// true when a member of `kind` is to be refused: peds on, the kind learned as a villager's, and not
// one of the people of a place the onryō has freed (LiberationPeople.h). `roster`: the one starting;
// `index`: which of its people. Reads only, and only for a villager's kind.
bool RefuseStart(uint64_t kind, uintptr_t roster, int index);

// The follower probe (FollowerProbe.h, docs/MACRO-PROBES.md): while `let`, the friendly pools have
// their own caps back and no villager is refused at a roster's start, whatever overrun.txt says; then
// as overrun.txt has it. Any thread; never set but by the probe's own word.
void LetFriendlies(bool let);

// The story stamp's hook (docs/STORY-STAMP.md "Friendly NPCs out"): true while overrun.txt takes
// the friendly NPCs out (pools or peds). The stamp keeps the story's and the side tales' missions
// unavailable then; that is not done here.
bool FriendliesOut();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// overrun.txt's read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::overrun
