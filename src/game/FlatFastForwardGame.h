#pragma once

#include <string>

// The cutscene fast-forward in flat mode (flat_ff.txt; the logic in game/FlatFastForward.h).
// Probe.cpp's flat branch calls Start; nothing else of the mod is started.
namespace tsv::flatff {

// flat_ff.txt in `dir` (the game folder): if it is on (and not safe mode), a thread of its own
// checks the build, hooks View::SetPose and runs the fast-forward from the pad and the keyboard.
// Returns whether it started.
bool Start(const std::wstring& dir, bool safeMode);

}  // namespace tsv::flatff
