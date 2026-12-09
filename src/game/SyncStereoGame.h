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

// `on` with every call found and none faulted: the second render runs after each tick's frame
// end. With the same camera (no eyes=1) the camera hook must make no matched pairs (one view
// per tick); with eyes=1 each tick is a whole pair: the left eye posed as today, the right eye
// recorded by camera::RecordSecondEye() and folded in by this module.
bool OnePerTick();
bool PairsPerTick();

// `on` with the eyes, but the second render cannot run (its calls not all found), or stopped
// (a fault, an anomaly, or the crash guard): the camera alternates eyes (AER), as
// stereo_on.txt does, so the headset keeps its depth.
bool FallbackPairs();

// True while the second render's calls run (game thread). The camera hook leaves the main
// view's pose as the first render had it then, and counts the call (NoteSecondRenderPose).
bool InSecondRender();
void NoteSecondRenderPose();

}  // namespace tsv::syncstereo
