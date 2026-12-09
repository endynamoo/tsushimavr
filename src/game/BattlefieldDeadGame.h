#pragma once

#include <string>

// Battlefield dead's read-only probe (battlefield.txt with `probe`; off with no file; the pure part
// is BattlefieldDead.h, docs/BATTLEFIELD-DEAD.md). It runs on a thread of its own, in VR and in
// the flat run (flat_mode.txt), and only reads: the dead pools, and the objects near Jin with
// their prefabs, written to battlefield_probe_N.log. Every piece of the game's code it relies on
// is found first (logged); with one missing it stays off.
namespace tsv::battlefield {

// Once, at the mod's start (flat or VR): unless safe mode, starts the probe's thread, which reads
// battlefield.txt twice a second and does nothing while the file is absent or says no `probe`.
void StartThread(const std::wstring& dir, bool safeMode);

}  // namespace tsv::battlefield
