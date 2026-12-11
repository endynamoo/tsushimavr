#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/Occupation.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The Big Crunch's occupation, the game side (the rules and the switches in Occupation.h, the
// research and the test steps in docs/CRUNCH-OCCUPATION-RESEARCH.md). Two dev switches, off
// without their file: occupation_dump.txt (read only) and crunch_occupy.txt (requests the
// Occupied-kind missions Available once per load). Every address is byte-checked against the
// pinned build first; if one check fails, nothing is read and nothing is written.
namespace tsv::occupation {

// Both files in `dir` (the game folder), live; also writes the dumps the game thread took to
// that folder. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (as cutsceneskip::NoteImage has them): the load watch, Ctrl+F9,
// the dumps and the requests run here, on the game's thread.
void NoteImage(bool gameplay, bool menu);

// The pad as sent to the game: L3 and R3 both held. XR thread.
void NotePad(bool leftThumb, bool rightThumb);

// L3 and R3 both held now (as NotePad last had them): systemic_dump.txt's trigger too.
bool PadHeld();

// For fortress.txt (FortressGame.cpp), the game's thread only. Every map location now, read as
// the dump reads them (no rosters). False, and nothing read, when the game's code was not
// found (the byte checks run here too, with or without the occupation switches), in the
// title world, before the task graph is ready or before the location system is up. `bad`:
// locations that did not read as this build's (LayoutLooksWrong).
bool ReadLocations(std::vector<Location>* out, int* bad);
// The world place (cm) of a scene object through the game's own +0x93C070, guarded. False if
// the game's code was not found or the place did not read.
bool PlaceOf(uintptr_t object, float out[3]);
// Jin now (the local hero, a new one each load), 0 for none.
uintptr_t JinNow();

// For fortress.txt's reoccupy and restore (FortressGame.cpp), the game's thread only. These
// change the game's task graph, which the game saves.
// The request's code (and the runtime task's) was found as expected.
bool CanRequest();
// The runtime task the state request takes for a location's task node (Occupation.h,
// NodeIndex), checked; 0 if not found as expected.
uintptr_t GraphTask(const Task& node);
// Queue one state request (0 unavailable, 1 available, 2 complete) through the graph's own
// +0x6C2520, as the tester loadout does; false when not queued (code, graph not ready, an
// exception). The game may still refuse it (RunRequests, then StateNow, tells).
bool RequestState(uintptr_t graphTask, int state);
// Run the queue now (+0x6C5B80).
bool RunRequests();
// A task's raw state now (0..4; kUnread when it did not read).
int32_t StateNow(int16_t slot);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// occupation_dump.txt and crunch_occupy.txt's read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::occupation
