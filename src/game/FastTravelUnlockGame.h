#pragma once

#include <cstdint>
#include <string>

// unlock_fast_travel.txt, the game side (the rules in FastTravelUnlock.h, the research in
// docs/FAST-TRAVEL-UNLOCK.md). A development switch, nothing without its file: every location the
// game allows fast travel to is shown discovered on the map, at runtime only (the game's task
// graph, which the save keeps, is handed the real values). Called from the occupation row
// (OccupationGame.cpp), which owns the map locations' walk.
namespace tsv::fasttravel {

// The file in `dir` (the game folder), live; backs up the save folder once and puts the hooks in
// the first time it is on; writes the game thread's lines to the log. Control thread.
void ReadSwitch(const std::wstring& dir);

// Each image of the main view, on the game's thread: the walk (every 2 s in play), the restore
// when the file goes, the 10 s line.
void NoteImage(bool gameplay, bool menu);

}  // namespace tsv::fasttravel
