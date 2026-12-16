#pragma once

// Which window messages the focus guard (FocusGuard.cpp) keeps from the game's window while VR
// runs. Pure: no Windows or game code (tests/menu_hold_selftest.cpp).
//
// The game's own focus (GhostOfTsushima.exe v1053.9, static read of its window procedure
// +0x4465D0 and its message queue +0x445770): its window object is focused only while
//   +0x18  WM_ACTIVATE said active (LOWORD(wParam) != WA_INACTIVE),
//   +0x19  WM_NCACTIVATE said active (wParam != FALSE),
//   +0x1A  not minimised (HIWORD of WM_ACTIVATE's wParam),
//   +0x1B  not in a size/move loop (WM_ENTERSIZEMOVE / WM_EXITSIZEMOVE)
// (IsFocused +0x4461B0). A change runs its focus handler +0x4461F0; a loss opens the game's own
// pause (GameMenu + PauseMenu + WorldMap) and the game slows itself in the background.
// WM_KILLFOCUS and WM_ACTIVATEAPP go to DefWindowProc in the game (not read).
//
// The guard kept WM_ACTIVATE(WA_INACTIVE), WM_KILLFOCUS and WM_ACTIVATEAPP but let
// WM_NCACTIVATE(FALSE) through, so every time the desktop's foreground left the game (Virtual
// Desktop's long menu press, 2026-12-16 12:10:08, 12:10:54, 12:12:53, 12:19:24, 12:20:01,
// 12:32:34) the game paused itself with its map.

#include <cstdint>

namespace tsv::focuskeep {

inline constexpr uint32_t kActivate = 0x0006;     // WM_ACTIVATE
inline constexpr uint32_t kKillFocus = 0x0008;    // WM_KILLFOCUS
inline constexpr uint32_t kActivateApp = 0x001C;  // WM_ACTIVATEAPP
inline constexpr uint32_t kNcActivate = 0x0086;   // WM_NCACTIVATE
inline constexpr uint32_t kInactive = 0;          // WA_INACTIVE

enum class Verdict {
    Pass,      // to the game's window procedure, as it came
    Keep,      // not to the game: answered 0
    KeepPaint  // not to the game: DefWindowProc answers it (the frame's look, TRUE to go on)
};

inline Verdict Decide(uint32_t message, uint64_t wparam) {
    switch (message) {
        case kKillFocus:
        case kActivateApp:
            return Verdict::Keep;
        case kActivate:
            return (wparam & 0xFFFFu) == kInactive ? Verdict::Keep : Verdict::Pass;
        case kNcActivate:
            return wparam == 0 ? Verdict::KeepPaint : Verdict::Pass;
        default:
            return Verdict::Pass;
    }
}

// A loss of the window's activation the game would have read (its focus flags), not a
// notice it ignores: these are counted and logged.
inline bool IsDeactivation(uint32_t message, uint64_t wparam) {
    return (message == kActivate && (wparam & 0xFFFFu) == kInactive) ||
           (message == kNcActivate && wparam == 0);
}

inline const char* Name(uint32_t message) {
    switch (message) {
        case kActivate: return "WM_ACTIVATE";
        case kKillFocus: return "WM_KILLFOCUS";
        case kActivateApp: return "WM_ACTIVATEAPP";
        case kNcActivate: return "WM_NCACTIVATE";
        default: return "?";
    }
}

}  // namespace tsv::focuskeep
