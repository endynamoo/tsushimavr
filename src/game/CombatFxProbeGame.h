#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// combat_fx_probe.txt, the game's side (the pure part and why: CombatFxProbe.h). Development,
// read only, off with no file and in safe mode. Nothing is ever written to the game.
//
// The threads: the control thread reads the file (ReadSwitch); the game's thread takes a record
// each image (NoteImage); the pad's thread gives L3 (OnL3); a thread of the probe's own, made
// the first time the file is there, looks through memory and writes the files.
namespace tsv::combatfxprobe {

// The control thread, once a second: the file, live.
void ReadSwitch(const std::wstring& dir);

// The game's thread, every image of the main view: one record (the time scale, the fight flag,
// the census, the fader, the floats followed), and the fight flag's rise starts a window.
void NoteImage(bool gameplay);

// The pad's thread: L3 was pressed (a window, and a look for the floats that rose).
void OnL3();

void Remove();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): combat_fx_probe.txt's read, every image, and its removal.
feature::Feature& TableRow();

}  // namespace tsv::combatfxprobe
