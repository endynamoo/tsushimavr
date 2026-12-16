#pragma once

#include <string>

#include "game/HandSigns.h"
#include "game/SkillTree.h"

// The skill tree, the game's side (SkillTree.h has the rules; docs/JUTSU-TREE.md section 4).
// WIP (2026-12-16 feature freeze): SkillTreeGame.cpp is a stub that logs Tama deeds only; the
// switch, the save, the Skills page and the words are the next step (see the hand-back).
namespace tsv::skills {

// The XR thread, every frame (its own pace): skill_tree.txt, the save and its per-slot records,
// the Skills page (added once), the Kuji slot, the Tama banners and the 10 s summary.
void Tick(const std::wstring& dir);

// The XR thread: the hand-sign table now (the page's two-hand signs).
void SetHandSigns(const handsigns::Config& config);

// A deed the mod saw (any thread): its Tama added, logged, bannered.
void Earn(Deed d, const char* what);

// A node's rank now (any thread; 0 none): for the arts' own II and III effects.
int Rank(const char* id);

// The lines the learned stealth skills add after sneak.txt's text (CameraProbe.cpp), and the
// Combat and Spirit skills after ki.txt's (HeadTracking.cpp ReadKi). Any thread.
std::string SneakWords(const std::string& sneakText);
std::string KiWords(const std::string& kiText);

}  // namespace tsv::skills
