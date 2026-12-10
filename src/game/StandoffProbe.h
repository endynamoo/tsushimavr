#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// standoff_probe.txt: logging only (docs/STANDOFF-PLAN.md, implementation step 1). It never
// writes game memory and never changes an input.
//   - CStandoffHelper (+0x34983C0) phase, phase start, state and the fields beside them,
//     read at 20 Hz and logged when they change, with the game clock and the camera owner
//   - Jin's action (GameMove.h kJinAction) when it changes
//   - SetState (+0x735C70): its state and its caller, from a mid-hook at its first byte,
//     installed only if standoff_probe.txt is there at start and the bytes match
//   - Y and D-pad up going down and up as the game gets them, and when SwordButtons keeps
//     the player's Y from the game
namespace tsv::standoff {

// Starts the sampling thread and the SetState hook, only if `wanted` (standoff_probe.txt
// there at start). Without it nothing is installed and nothing runs.
void Install(uintptr_t base, bool wanted);
void Remove();
// Polled from standoff_probe.txt: the probe logs while it is there (and installed).
void SetOn(bool on);
bool On();

// The owner (View::SetPose return RVA) of the main camera, each time it is posed.
void NoteCamera(uint32_t site, bool scripted);
// Y as the player asks for it, and after SwordButtons, with the sword state then.
void NoteY(bool asked, bool passed, bool stored, bool moving);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::standoff
