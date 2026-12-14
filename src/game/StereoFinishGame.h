#pragma once

// Native stereo, the last open items (StereoFinish.h, docs/NATIVE-STEREO.md B12-D), in the game.
// Called only by SyncStereoGame.cpp at a few call sites marked "B12-D", after native_stereo.txt's
// places were found: without native_stereo.txt nothing here is hooked or used.

#include <cstdint>
#include <string>

#include "game/StereoFinish.h"

namespace tsv::syncstereo::finish {

// Install (SyncStereoGame.cpp): the places checked in the exe's bytes (CheckPlaces), then the
// hooks of the parts found. Unhook undoes them.
void Hook(uintptr_t base, const Places& places);
void Unhook();

// Each poll of native_stereo.txt (twice a second): this workstream's words.
void Apply(bool there, const std::string& text);

// Game thread, the second render: just before its calls (the eye's offset d, right - left, when
// the right eye is folded in), and just after them.
void BeforeSecond(bool folded, const float d[3]);
void AfterSecond();

// The fog pass (its thread): fog_history=1's right-eye textures are swapped in for the pass
// running on this thread now (fix/ns-right-fsr-missing: our cut is kept from its history weight).
bool FogOwnNow();

// The 10 s line (with B11's), only while a word is on.
void Log10s();

}  // namespace tsv::syncstereo::finish
