#pragma once
// Native stereo's frame rate in the game (StereoPerf.h, docs/NATIVE-STEREO.md B13-perf). Called
// only by SyncStereoGame.cpp, at a few places marked `B13`, and only when native stereo was
// installed at start with `on` and its calls found: without native_stereo.txt nothing here runs.

#include <cstdint>
#include <string>

#include "game/StereoPerf.h"

namespace tsv::stereoperf {

// At start, once the second render's calls were found: the present timer (probe::
// SetPresentTimer) and the GPU's fence on the present queue (made at the first present).
void Install(uintptr_t base);

// native_stereo.txt's text, each time it is read (twice a second): shadow_all=, perf_log=.
void OnWords(bool there, const std::string& text);

// shadow_all=1 (any thread).
bool ShadowAll();
// Whether `view` (a cascade's +0xA0) is one of frame view's four shadow views.
bool IsShadowView(uintptr_t view);

// Game thread. The clock (QueryPerformanceCounter) now.
int64_t Now();
// The frame end's hook began (every tick).
void FrameEndEntry(int64_t now);
// The calling thread's CPU cycles so far, when this second render's steps are to be read for busy
// and waiting (one render in kBusyEvery); 0 otherwise.
uint64_t StepCycles();
// The second render's calls add their times here (the calls at 0.., the tail's at kTailFirst..).
inline constexpr int kTailFirst = 88;
StepClock* Steps();
// A second render ran: its hook began at `entry`, our own work before its calls at `ours0`, its
// calls from `calls0` to `calls1`, and all of it ended at `end`.
void SecondRan(int64_t entry, int64_t ours0, int64_t calls0, int64_t calls1, int64_t end);
// The 10 s line (`sync stereo: B13 10 s:`), after the second render's own; the steps by name.
void Log10s(const char* const* callNames, int callCount, const char* const* tailNames,
            int tailCount);

}  // namespace tsv::stereoperf
