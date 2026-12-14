#pragma once

#include <string>

#include "game/HandSigns.h"
#include "game/JutsuLoadout.h"

// The jutsu loadout, the game's side (JutsuLoadout.h has the rules): jutsu_loadout.txt, the VR
// menu's Jutsu page, the records beside the player's saves, and the gate jutsu::Ask asks.
namespace tsv::jutsu::loadout {

// The XR thread, every frame (it keeps its own once-a-second pace): jutsu_loadout.txt, the Jutsu
// page (added once), and the records (read when the game reads a save slot, written when it writes
// one, current.jutsu after each change). `dir`: the game folder, ending in '\'.
void Tick(const std::wstring& dir);

// The XR thread: the hand-sign table now (the page's two-hand signs).
void SetHandSigns(const handsigns::Config& config);

// jutsu::Ask (the XR thread), before the costs: may `spell` be cast? Refused is logged here; the
// caller refuses (the soft buzz). Discover: Found after the cast went.
Gate Ask(Spell spell);

// A secret jutsu's first cast went: it is found (logged, a banner, current.jutsu written).
void Found(Spell spell);

}  // namespace tsv::jutsu::loadout
