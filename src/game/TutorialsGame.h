#pragma once

#include <string>

// tutorials.txt, the game side (Tutorials.h has the words, the trainers and the pick): the
// game's tutorial pop-ups (its trainers) asked complete before they show, `off` by default.
namespace tsv::tutorials {

// tutorials.txt in `dir` (the game folder), live, and the gate (the mod's save folder, safe
// mode). Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: a pass over the task graph every Tutorials.h kPassEveryMs, on the
// game's thread.
void NoteImage();

}  // namespace tsv::tutorials
