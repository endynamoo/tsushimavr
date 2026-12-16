#pragma once

#include <cstdint>

namespace tsv::focus {

// Makes the game believe its own window is the foreground/active window even
// when the desktop focus is elsewhere. The game pauses itself on focus loss;
// these hooks keep rendering and input alive while another app is in front.
// (Start/Stop: the user32 query hooks, not used since 2026-11-27.)
void Start();
void Stop();

// Each game image in VR: the window procedure's guard (platform/FocusKeep.h: the game never
// reads a loss of its window's activation, so a runtime's menu or another app taking the
// desktop's foreground opens no pause and no map), Windows' power throttling opted out once
// (KeepPace), and the desktop's foreground watched (its own thread, every change logged).
void Tick();

// The desktop's foreground as last seen: a count of its changes, the game's own window or not,
// and the app's exe name.
struct Foreground {
    uint32_t changes = 0;
    bool game = true;
    char exe[64] = "?";
};
Foreground CurrentForeground();

// The losses of the game's window activation (WM_NCACTIVATE with FALSE) kept from the game.
uint32_t DeactivationsKept();

}  // namespace tsv::focus
