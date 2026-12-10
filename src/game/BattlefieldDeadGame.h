#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Battlefield dead's read-only probe (battlefield.txt with `probe`; off with no file; the pure part
// is BattlefieldDead.h, docs/BATTLEFIELD-DEAD.md). It runs on a thread of its own, in VR and in
// the flat run (flat_mode.txt), and only reads: the dead pools, and the objects near Jin with
// their prefabs, written to battlefield_probe_N.log. Every piece of the game's code it relies on
// is found first (logged); with one missing it stays off.
namespace tsv::battlefield {

// Once, at the mod's start (flat or VR): unless safe mode, starts the probe's thread, which reads
// battlefield.txt four times a second and does nothing while the file is absent or says no `probe`.
// `vr`: the mod is on (not the flat run), so step A may write the dead pools (NoteImage).
void StartThread(const std::wstring& dir, bool safeMode, bool vr);

// Step A (BattlefieldDead.h), every image of the main view, the game's thread (VR only): every
// 2 s the dead pools' spacing and cap written (or put back when the file or the word goes), and
// every 10 s in play a log line per dead pool: its live count and their distances from Jin.
void NoteImage(bool gameplay, bool menu);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// every image (battlefield.txt is read by the hub until P7).
feature::Feature& TableRow();

}  // namespace tsv::battlefield
