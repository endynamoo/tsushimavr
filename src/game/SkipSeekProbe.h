#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// A development probe for a true cutscene skip (a jump, not the fast-forward of
// CutsceneSkipGame.cpp). Switch: skip_seek.txt in the game folder (a dev switch, off with no
// file). docs/CUTSCENE-SKIP.md, "The cutscene's timeline", has what it looks for and why.
//
// While the in-engine cutscene camera (the View::SetPose call that returns to +0xA33664) owns
// the main view, once a second it logs:
// - the camera's owner object (the caller's rsi, also View +0x730) and the animated object
//   whose bone is the camera (the caller's [rbp - 0x10]), with their vtables;
// - every float and int32 field of those objects (and two objects they point to) that moved
//   like a clock over the last second, with its rate against real time and the game clock;
// - the audio-timed subtitle entries (+0x181A820), each with its voice line's position.
// Read only: it writes nothing to the game.
namespace tsv::skipseek {

// skip_seek.txt in `dir` (the game folder), live. Control thread.
void ReadSwitch(const std::wstring& dir);

// From the View::SetPose mid hook, game thread: `site` is the call's return offset, `rbx`,
// `rsi` and `rbp` the caller's registers at the call, `view` the main view.
void OnScriptedPose(uint32_t site, uintptr_t rbx, uintptr_t rsi, uintptr_t rbp, uintptr_t view);

// A true skip: jump the playing cutscene to its end. Not found yet (no seek or end method of
// the cutscene's player is known): logs that and returns false, so the fast-forward runs.
bool TrySeekToEnd();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// skip_seek.txt's read (OnScriptedPose stays in the hub: it runs before the camera's kind is known).
feature::Feature& TableRow();

}  // namespace tsv::skipseek
