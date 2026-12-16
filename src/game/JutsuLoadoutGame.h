#pragma once

#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/JutsuLoadout.h"

// The jutsu loadout, the game's side (JutsuLoadout.h has the rules): jutsu_loadout.txt, the records
// beside the player's saves, and the gate jutsu::Ask asks. Its page is the VR menu's Skills page
// (SkillTreeGame.cpp, 2026-12-16: the skill tree took the Jutsu page's place), through the calls
// below.
namespace tsv::jutsu::loadout {

// The XR thread, every frame (it keeps its own once-a-second pace): jutsu_loadout.txt and the
// records (read when the game reads a save slot, written when it writes one, current.jutsu after
// each change). `dir`: the game folder, ending in '\'.
void Tick(const std::wstring& dir);

// The XR thread: the hand-sign table now (kept for its callers; the Skills page keeps its own).
void SetHandSigns(const handsigns::Config& config);

// --- The Skills page's calls (any thread; logged here) -------------------------------------------

struct Snap {
    Loadout loadout;
    Settings settings;  // its slots with the skill tree's
};
Snap Snapshot();
// Equipped from the page (`by`: who, for the log). The caller checks it is learned.
Change EquipSpell(Spell spell, const char* by);
Change TakeOffSpell(Spell spell, const char* by);
// Every one of `spells` that is equipped taken off (no longer learned: a respec, a save read).
// How many.
int TakeOffAll(const std::vector<Spell>& spells, const char* why);
// Slots past jutsu_loadout.txt's (the tree's Kuji), from the next Tick (which takes off what no
// longer fits, last first).
void SetExtraSlots(int extra);

// jutsu::Ask (the XR thread), before the costs: may `spell` be cast? Refused is logged here; the
// caller refuses (the soft buzz). Discover: Found after the cast went.
Gate Ask(Spell spell);

// A secret jutsu's first cast went: it is found (logged, a banner, current.jutsu written).
void Found(Spell spell);

}  // namespace tsv::jutsu::loadout
