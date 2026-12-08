#pragma once

#include <string>

// The fortress loop's first slice, the game side (fortress.txt; the rules in Fortress.h, the
// player's page docs/FORTRESS.md, the research and the design in
// build/housekeeping/captures/FORTRESS-SYSTEMS-2026-12-08.md). A dev switch, off without its
// file; with `probe` (or an empty file) it only reads and logs.
namespace tsv::fortress {

// fortress.txt in `dir` (the game folder), live; writes the game thread's lines to the log.
// Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (as occupation::NoteImage has them): the readings, the events
// and the counter-attack's waves run here, on the game's thread.
void NoteImage(bool gameplay, bool menu);

}  // namespace tsv::fortress
