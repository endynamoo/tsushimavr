#pragma once

// hud_hide.txt's game side (game/HudHide.h): the named HUD screens closed with the game's own Hide
// on every image they are shown, and the limits on the mod's held RT and RB (PadInjectGame.cpp
// Submit applies them).

#include <cstdint>
#include <string>

namespace tsv::hudhide {

// The control thread: hud_hide.txt read (each poll; logged at the first read and on a change).
void ReadSettings(const std::wstring& dir);

// The game's thread, every image (CutsceneSkipGame.cpp NoteImage): the named screens hidden.
void OnGameThread(uint64_t now);

// The limits now (0: none), for PadInjectGame.cpp Submit.
uint32_t HoldRtMs();
uint32_t HoldRbMs();

// PadInjectGame.cpp Submit, each step: what the mod's pad held and the guard did (for the
// openings' lines), and a cut's line and counts.
void NotePad(uint64_t now, uint64_t rtSince, bool rtCut, uint64_t rbSince, bool rbCut, bool lt,
             bool rtCutNow, bool rbCutNow);

}  // namespace tsv::hudhide
