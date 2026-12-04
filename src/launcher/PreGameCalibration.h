#pragma once

#include <windows.h>

#include <string>

// The calibration before the game (docs/AUTO-CALIBRATION.md, "Before the game"): when Play is
// pressed, the launcher opens an OpenXR session of its own, shows the calibration panel
// (game/CalibrationPrompt.h) as a quad layer, takes the T-pose with the mod's own math
// (game/AutoCalibrate.h) and writes the same files (game/CalibrationWrite.h); then it ends its
// session, and the game starts. B, or 20 s without a T, skips it. With no headset, no runtime,
// or any OpenXR error, it returns at once: it never keeps the game from starting.
//
// Kept out of Launcher.cpp, which only calls BeforeGame on its way to Steam.
namespace tsv::pregame {

// Blocks until the step ends (the owner's window stays painted, and is disabled meanwhile).
// `gameDir` ends with a backslash; `runtimeJson` is the OpenXR runtime the launcher picked
// (empty: Windows' active one). Nothing happens in flat mode, in safe mode, or with
// no_calibration_prompt.txt. Its log: tsushimavr_pregame.log in the game folder.
// After an answer (done or skipped) the launcher's session stays, showing only black, so that
// the game can start behind it: HandOver ends it.
void BeforeGame(HWND owner, const std::wstring& gameDir, const std::wstring& runtimeJson,
                bool flat, bool safeMode);

// Call after Steam was asked to start the game (`gameStarted`), or was not (false). Blocks,
// painting `owner`, until the game has the headset: the mod showed its first image, or the
// game's session took the focus or stopped ours, or (a one-app runtime, or handover_early.txt)
// the mod is about to make its session; at most 90 s (prompt::HandOver). Then the launcher's
// session ends. Nothing if BeforeGame left no session.
void HandOver(HWND owner, bool gameStarted);

}  // namespace tsv::pregame
