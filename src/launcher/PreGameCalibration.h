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
void BeforeGame(HWND owner, const std::wstring& gameDir, const std::wstring& runtimeJson,
                bool flat, bool safeMode);

}  // namespace tsv::pregame
