#pragma once

#include <string>

namespace tsv::enemy {

// Opt-in read-only enemy/actor hunt. Watches <module dir>\enemy_scan.txt; when
// the file appears it is consumed and one bounded heap pass looks for actor
// objects near the last eye pose (game cm, Z-up). An actor is recognised by the
// build-pinned health pair (max float at +0x1970, current float at +0x1974,
// confirmed in the SetMaxHealth/SetCurrentHealth functions at module+0x69F700 /
// +0x69F4D0) and located via its bone palette (+0x278, or +0x38 -> rig+0x278).
// Candidates, health-offset guesses and a 750 ms stability recheck go to
// enemy_scan_<tick>.txt next to the DLL and to the log. Nothing is ever written
// to game memory; without the flag file the probe only polls for the file.
void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::enemy
