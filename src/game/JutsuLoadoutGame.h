#pragma once

#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/JutsuLoadout.h"

// The jutsu loadout, the game's side (JutsuLoadout.h has the rules): jutsu_loadout.txt, the records
// beside the player's saves, and the gate jutsu::Ask asks. The skill tree's Skills page
// (SkillTreeGame.cpp) took the Jutsu page's place on the VR menu: it changes the loadout through
// Set below, and shows the old page (OldPage) while the tree is off.
namespace tsv::jutsu::loadout {

// The XR thread, every frame (it keeps its own once-a-second pace): jutsu_loadout.txt and
// the records (read when the game reads a save slot, written when it writes one, current.jutsu
// after each change; the skill tree's record of that save goes with them, SkillTreeGame.h
// OnSlotRead, OnSlotWrite). `dir`: the game folder, ending in '\'.
void Tick(const std::wstring& dir);

// The XR thread: the hand-sign table now (the page's two-hand signs).
void SetHandSigns(const handsigns::Config& config);

// The Jutsu page as it was before the skill tree: the list, one jutsu, Equip and Unequip. The VR
// menu's calls (InGameMenuGame.h PageFn, RowFn).
ingamemenu::PageContent OldPage();
bool OldPageRow(const std::string& id, std::string* status);

// --- The skill tree's calls (SkillTreeGame.cpp; never with its own lock held) ---------------------

struct Snap {
    Loadout loadout;
    PageIn in;  // the settings (slots with the tree's), the costs and signs now (`loadout` not set)
};
Snap Snapshot();

// `spell` equipped or taken off, logged with who asked (`by`). The caller checks it is learned.
Change Set(Spell spell, bool on, const char* by);

// `in` equipped in the slot of `out`, which is taken off (every slot full), logged with who asked.
Change Replace(Spell out, Spell in, const char* by);

// The tree changed (learned, a respec, its switch): `extra` slots past jutsu_loadout.txt's (Kuji),
// and the jutsu it no longer has learned, which are taken off.
void FollowTree(int extra, const std::vector<Spell>& notLearned, const char* why);

// jutsu::Ask (the XR thread), before the costs: may `spell` be cast? Refused is logged here; the
// caller refuses (the soft buzz, and `says` in the player's view). Discover: Found after the cast went.
Gate Ask(Spell spell, const char** says = nullptr);

// A secret jutsu's first cast went: it is found (logged, a banner, current.jutsu written).
void Found(Spell spell);

// --- The player's own signs (JutsuSigns.h, docs/JUTSU-SIGNS.md) -----------------------------------

// The XR thread, when hand_signs.txt is read: its table (`shipped`: one the mod shipped,
// JutsuArts.h IsShippedTable). A player's own spell lines seed the book of the save in play, once.
void SetSignFile(const handsigns::Config& file, bool shipped);

// What the tables are made of now: the book, the equipped arts (slot order), jutsu_loadout.txt.
struct SignsSnap {
    signs::Book book;
    std::vector<Spell> equipped;
    bool on = true;
    bool played = false;  // a save's loadout is in play (not only the first run's)
};
SignsSnap SignsNow();

// A chain made while recording (the XR thread): checked (JutsuSigns.h Record), kept, logged and the
// record written. `say`: the words for the banner.
signs::Took Recorded(Spell spell, signs::Way way, const std::string& made, std::string* say);

// The Skills page's Reset: both of the art's chains back to the defaults (then settled).
void ResetSigns(Spell spell);

}  // namespace tsv::jutsu::loadout
