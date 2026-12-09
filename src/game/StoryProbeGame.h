#pragma once

#include <string>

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

}  // namespace tsv::storyprobe
