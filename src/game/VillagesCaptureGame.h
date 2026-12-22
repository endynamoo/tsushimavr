#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The capture for the village editor, the game side (villages_capture.txt, a developer switch,
// shipped off; the file's format in VillagesCapture.h, docs/VILLAGES.md). While on, the game's map
// locations are read on the game's thread every 15 s of play (they can only be read there:
// OccupationGame.h) and handed over; the control thread, the one VillagesGame.cpp reads its file on,
// adds them to <the player's save folder>\TsushimaVR Territory\villages_capture.txt. Nothing here
// writes game memory.
namespace tsv::villages::capture {

// Control thread, twice a second (the feature table's row): the switch and the file.
void ReadSwitch(const std::wstring& dir);

// The game's thread, every image: the locations, and a "here" that waits.
void NoteImage(bool gameplay, bool menu);

// Both stick clicks together (xr/StickChord.h, the debug panel's own chord): with the switch on, the
// place where the player stands and faces is logged as a "here" spot. XR thread; only counts.
void NoteChord();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::villages::capture
