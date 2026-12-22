#pragma once

#include <string>
#include <vector>

#include "game/Classes.h"
#include "game/SkillTree.h"

// The skill tree, the game's side (SkillTree.h has the rules, SkillTreeSave.h the files;
// docs/JUTSU-TREE.md section 4): skill_tree.txt, the records, the deeds' Tama, the banner and the VR
// menu's Skills page. With skill_tree.txt off (or gone) the page is the Jutsu page as before
// (JutsuLoadoutGame.h OldPage) and every art is the player's.
//
// Locks: the loadout's is never taken with this one held (the loadout calls in here with its own
// let go).
namespace tsv::skills {

// The XR thread, every frame, BEFORE jutsu::loadout::Tick (it keeps its own pace): skill_tree.txt,
// the last state's file (read once, written after a change on a thread of its own), the Skills page
// (added once), the Tama banner. `dir`: the game folder, ending in '\'.
void Tick(const std::wstring& dir);

// What the tree gives the loadout.
struct SlotWord {
    int extraSlots = 0;                     // past jutsu_loadout.txt's (Kuji)
    std::vector<jutsu::Spell> notLearned;  // none of these may be equipped
};
// The game read, or wrote, a save slot (auto.sav ...): that save's record read or written. Called by
// jutsu::loadout::Tick, which sees the slots, so the tree and the loadout always follow the same save.
SlotWord OnSlotRead(const std::string& slot);
void OnSlotWrite(const std::string& slot);

// A deed the mod saw (any thread): its Tama added and logged.
void Earn(Deed d, const char* what);

// A kill (any thread): an assassination or a kill by `how` (SkillTree.h KillDeed), and an elite
// when `elite`.
void EarnKill(const char* how, bool elite, const char* what);

// A reward card came up (any thread): a find's Tama, unless it is a fight's own reward
// (SkillTree.h CardIsFind).
void EarnCard(const char* screen);

// A node's rank now (any thread; 0 none): for the arts' own II and III effects.
int Rank(const char* id);

// What the tree says of class `cls`'s starting jutsu on this save (Classes.h GiftNow: the Samurai
// page's Class lines). It is given by Tick, once a save. Any thread.
classes::GiftNow ClassGiftNow(classes::Class cls);

// An art may be cast: learned, or not the tree's to say. Any thread.
bool MayCast(jutsu::Spell spell);

// The lines the learned stealth skills add after sneak.txt's text (CameraProbe.cpp), and the
// Combat and Spirit skills after ki.txt's (HeadTracking.cpp ReadKi). Any thread.
std::string SneakWords(const std::string& sneakText);
std::string KiWords(const std::string& kiText);

// A chain was recorded for `spell` (JutsuSigns.h): the Skills page opens again on its Signs. Any
// thread (not with the loadout's lock held).
void ShowSigns(jutsu::Spell spell);

}  // namespace tsv::skills
