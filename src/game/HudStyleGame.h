#pragma once

// hud_style.txt's game side (game/HudStyle.h): the getters of the game's HUD Style and Projectile
// Indicator hooked the first time a word asks for them; the scripts get the mod's value.

#include <string>

namespace tsv::hudstyle {

// The control thread, each poll: hud_style.txt read, the hooks installed when first wanted, and
// the counts' line every 10 s while the mod answers.
void ReadSettings(const std::wstring& dir);

}  // namespace tsv::hudstyle
