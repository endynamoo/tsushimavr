#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// tutorials.txt, the game side (Tutorials.h has the words, the trainers and the pick): the
// game's tutorial pop-ups (its trainers) asked complete before they show, `off` by default.
namespace tsv::tutorials {

// tutorials.txt in `dir` (the game folder), live, and the gate (the mod's save folder, safe
// mode). Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: a pass over the task graph every Tutorials.h kPassEveryMs, on the
// game's thread.
void NoteImage();

// One pass now, past the timer and the stamp's hold: the spirit start calls it after its
// read-back, under the black, so no tutorial card shows when the view comes back. Game thread.
void PassNow();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// tutorials.txt's read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::tutorials
