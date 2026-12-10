#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The story stamp, step A, the game side (the lists, the guard and the check are StoryStamp.h;
// docs/STORY-STAMP.md "Built"). story.txt's word `stamp` (off by default): a new game just
// started in the mod's save folder (any save.txt choice) is stamped to the shore after the bridge:
// the save folder backed up first, the prologue completed through the graph's own request, the
// cutscenes fast-forwarded meanwhile, and every request read back. VR only (the camera hook is
// the game's thread); never in safe mode, flat, the original or a carried save.
namespace tsv::storystamp {

// story.txt in `dir` (the game folder), the gate (save.txt's launch choice, the mod's folder,
// safe mode), the backup the game's thread asked for, and the lines it handed over. Control
// thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: the watch, the stamp and the check, on the game's thread.
void NoteImage();

// While the spirit start is armed and not over, or a stamp runs: the stamp holds the task
// graph's gate (TaskGraphGateGame.h), so other parts' graph requests (overrun's camps, fortress
// re-occupation, tutorials, crunch_occupy) wait or are refused. Their queue runs let the
// missions' rules complete the whole prologue at once mid-ride (bout 253: the early trigger).
// The world look's gate reads this (WorldLookGame.cpp). Any thread.
bool HoldsWorldRequests();

// The spirit start's summary ("spirit start: done ...") was logged in this world (until the
// title): the prologue is over for the world look's gate (WorldLookGame.h). Any thread.
bool SpiritStartDone();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// story.txt's stamp: its read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::storystamp
