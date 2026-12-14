#pragma once

// Native stereo by rendering twice per tick, in the game (SyncStereo.h, docs/NATIVE-STEREO.md
// part B). Off unless native_stereo.txt has `probe` or `on` when the game starts.

#include <cstdint>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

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

// For the debug panel (xr/DebugPanelLayer.cpp), any thread: the mode, whether the second render
// runs, and why not when it stopped (broken: off for the run) or paused (and for how long).
struct Status {
    Mode mode = Mode::Off;
    bool eyes = false;      // eyes=1: each tick a whole pair
    bool planOk = false;    // every call of the second render was found
    bool broken = false;
    bool paused = false;
    uint32_t pauseLeftS = 0;
    char why[160] = "";
    uint64_t secondRenders = 0;  // run since start (a pair each with eyes=1)
};
Status CurrentStatus();

// True while the second render's calls run (game thread). The camera hook leaves the main
// view's pose as the first render had it then, and counts the call (NoteSecondRenderPose).
// The game's anti-aliasing at start (render/UpscaleGame.cpp, once): `temporal` when it or the
// upscaler keeps a history (SMAA T2x, TAA, DLAA, FSR, XeAA, an upscaler). The game has one
// history for both eyes, so eye_history=1 is not used then, and ticks without a pair are warned
// about every 10 s (the eyes then go through that history one after the other).
void SetGameAa(bool temporal, const char* name);

bool InSecondRender();
// The name of the second render's call running now (any thread; "" when none): the hang
// watch's line names it (B13).
const char* SecondRenderStep();
// fix/ns-hang-jobs: the hang guard (the hang watch's thread, StereoHistory.h HangGuardStep).
// HangFallBack: no second render starts again this run (AER from when the hung one returns),
// told in the log and the debug panel. HangBailOut: it never returned: falls back, writes
// native_stereo_failed.txt for the next start and closes the game, the player told. Once each.
void HangFallBack(uint64_t ms, const char* step);
void HangBailOut(uint64_t ms, const char* step);
void NoteSecondRenderPose();

// FSR per eye (upscale.txt `fsr per_eye`, render/UpscaleGame.cpp, docs/UPSCALE.md). `on` while
// the right eye's own FSR context (the twin) exists: each eye's previous camera is then banked
// (as eye_history=1) even with the game's temporal AA, since each eye's FSR history is that
// eye's own last image and its motion vectors must point there.
void SetPerEyeUpscale(bool on);

// For the per-eye routing (upscale::EyeRouter), any thread: the right-eye second renders
// started so far (counted just before each starts), and whether each eye's last temporal update
// had its own previous camera (its bank).
struct UpscaleMarks {
    uint64_t rightRenders = 0;
    bool ownPrev[2] = {false, false};
    bool rightOwnCut = false;  // ns-pairs-drop: the newest right render's cut is ours only
};
UpscaleMarks Marks();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::syncstereo
