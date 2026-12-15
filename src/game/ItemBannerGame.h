#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// New items without a stop, the game side (item_banner.txt; ItemBanner.h says what and why).
// The banner is drawn by xr/DebugPanelLayer.cpp (ShowBanner), lower left.
namespace tsv::itembanner {

// item_banner.txt in `dir` (the game folder), live. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Whether item_banner.txt is on: the game's item stops and cards are answered quickly, with no A
// (PromptStopGame.cpp, GameMenuGame.cpp). Any thread.
bool On();

// A script's time stop in play taken away (PromptStopGame.cpp). Game thread.
void NoteStop(int dilation);

// A card screen came up (GameMenuGame.cpp): RewardCelebration and ToolUnlockFullscreen give
// their banner now. Game thread.
void NoteScreen(int screen);

// The HUD's card this frame (xr/HudLayer.cpp): true to keep it off the headset (it came with a
// new item). XR thread.
bool KeepCardOff(bool cardOn);

// A banner for a named item (a later equipment system). Any thread. equip-loot: `prefix` the
// lead-in ("New: " when the mod's loot enters the inventory; "Got: " by default).
void Show(const std::string& name, const char* prefix = "Got: ");

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::itembanner
