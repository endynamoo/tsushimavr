#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/StoryProbe.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The story stamp's read-only probe (story.txt with `probe`; off with no file; the pure part is
// StoryProbe.h, docs/STORY-STAMP.md). Every task's state once a second in every world, its
// changes with where Jin stood, and whole snapshots of each new graph. Nothing is ever written
// to the game; every piece of its code is found first (logged), and with one missing it is off.
namespace tsv::storyprobe {

// Once, at the mod's start: in safe mode the probe stays off.
void Start(bool safeMode);

// The file, live; also writes what the game's thread handed over (story_probe_N.log and
// story_tasks_N.csv in `dir`). Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: the pass, once a second, on the game's thread.
void NoteImage();

// The probe's reads of the task graph, for the story stamp (StoryStampGame.cpp). The game's
// thread only. Each finds the game's code first (logged once); false / 0 when it is missing,
// the graph is not up, or a pointer does not look right.
bool GraphFound();
// Not in safe mode (the reads below may be used; the world look's gate, WorldLookGame.cpp).
bool ReadsAllowed();
// Every word's task: its id, slot and both states (TaskState), indexed by word.
bool ReadGraph(std::vector<TaskState>* out);
// A slot's mission id (up the nodes to the first of type 0); 0 for none.
uint64_t MissionOfSlot(int16_t slot);
// The title world is loaded (the graph is then the last save's).
bool InTitleWorld();
// Jin's place now (world cm); false with no Jin.
bool JinPlace(float out[3]);
// Whether Jin rides ([Jin + 0xAE8], AnimalKind.h kMount: the horse he rides, or 0): 1 riding
// (`*horse` the horse), 0 on foot, -1 unread (no Jin, or the field not a heap pointer).
int JinRiding(uintptr_t* horse);
// The runtime task at `word`, checked: its id is `id` and its own word (+8) is `word`.
uintptr_t RuntimeTask(uint32_t word, uint64_t id);
// The node at `slot`, checked: a mission node (type 0) with id `id`.
uintptr_t MissionNode(int16_t slot, uint64_t id);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// story.txt's probe: its read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::storyprobe
