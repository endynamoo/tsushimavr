#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The skip probe's game side (skip_probe.txt in the game folder, a dev switch, off with no
// file; the pure part and what it watches in SkipProbe.h, the design in docs/CUTSCENE-SKIP.md,
// "The skip probe"). Logging only: it hooks the script VM's two native-call functions and the
// script's member lookup, and writes nothing to the game.
namespace tsv::skipprobe {

// skip_probe.txt in `dir`, live; the first time it is there the hooks go in (and stay, idle
// without the file). Also writes the reports of the windows that ended. Control thread.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: a scripted camera, the gameplay camera, the menu camera (as
// cutsceneskip::NoteImage has them). Opens and closes the windows. Game thread.
void NoteImage(bool scripted, bool gameplay, bool menu);

// The mod's held A fired (its fast-forward starts). XR thread.
void NoteHoldA();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// skip_probe.txt's read (its NoteImage runs inside cutsceneskip's).
feature::Feature& TableRow();

}  // namespace tsv::skipprobe
