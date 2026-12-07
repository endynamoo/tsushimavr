#pragma once

#include <string>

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

}  // namespace tsv::occupation
