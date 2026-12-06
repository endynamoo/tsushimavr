#pragma once

#include <string>

// Straight to the title menu (skip_splash.txt in the game folder; on with no file, "off" in it
// plays the splash again; the pure part is SplashSkip.h, the decode docs/MAIN-MENU.md
// "Straight to the title"). At start, byte-checked: a mid hook on the boot state machine's
// SetState (+0x5A2230) that sends it from BeginSound to WaitAllSound instead of SplashMovie,
// so the boot movie (Sony presents, the PlayStation Studios intro, Sucker Punch, Nixxes) is
// never made, and one on its update (+0x5A24F0) that logs each boot state with the time since
// the game started (on or off). If a check fails, no hook goes in and the boot is the game's.
namespace tsv::splashskip {

// Once, from the mod's start (before the game's first frame: the boot runs after it).
void Start(const std::wstring& dir, bool safeMode);

}  // namespace tsv::splashskip
