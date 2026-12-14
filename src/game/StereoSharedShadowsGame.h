#pragma once

// Native stereo, shadow work the two renders share (StereoSharedShadows.h, docs/NATIVE-STEREO.md
// "B13-shared-shadows"), in the game. Called only by SyncStereoGame.cpp at call sites marked
// "ns-shared-shadows", after native_stereo.txt's places were found.

#include <cstdint>
#include <string>

#include "game/StereoSharedShadows.h"

namespace tsv::syncstereo::sharedshadows {

// Install: the places checked in the exe's bytes (CheckPlaces), then the hooks of the parts found.
void Hook(uintptr_t base, const Places& places);
void Unhook();

// Each poll of native_stereo.txt (twice a second).
void Apply(bool there, const std::string& text);

// Game thread: the second render's calls begin / end.
void BeforeSecond();
void AfterSecond();

// The 10 s line, only while a word is on.
void Log10s();

}  // namespace tsv::syncstereo::sharedshadows
