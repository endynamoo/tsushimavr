#pragma once

// Native stereo by rendering twice per tick, in the game (SyncStereo.h, docs/NATIVE-STEREO.md
// part B). Off unless native_stereo.txt has `probe` or `on` when the game starts.

#include <cstdint>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo {

// From the camera's start (CameraProbe.cpp), on the thread that installs the camera hooks.
// Reads native_stereo.txt; with a word in it, checks every place by its bytes, logs each one
// found or not, and hooks only what was found.
void Install(uintptr_t base, const std::wstring& dir);

// The switch's mode now (Off when it was not there at start, or nothing was found).
Mode CurrentMode();

}  // namespace tsv::syncstereo
