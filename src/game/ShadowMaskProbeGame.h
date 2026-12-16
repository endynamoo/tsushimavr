#pragma once

// The sun's shadow mask probe (game/ShadowMaskProbe.h): game_fg.txt `mask_probe=1`. Read-only.
// Nothing is hooked until the word is first seen; then one mid hook in the mask pass.
namespace tsv::maskprobe {

// Any thread (game fg's switch reader): the word as last read. Installs the hook at the first `on`.
void SetWanted(bool on);
// The 10 s line (game fg's 10 s report, the game's present thread); nothing while the word is off.
void Log10s();

}  // namespace tsv::maskprobe
