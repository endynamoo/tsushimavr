#pragma once

// Native stereo, the right eye's shadow radius probe (StereoShadowProbe.h, docs/NATIVE-STEREO.md
// "B13-right-radius"), in the game. Called only by SyncStereoGame.cpp at call sites marked
// "ns-right-radius", after native_stereo.txt's places were found: without native_stereo.txt nothing
// here is hooked. Read-only: it never writes the game's memory.

#include <cstdint>
#include <string>

#include "game/StereoShadowProbe.h"

namespace tsv::syncstereo::shadowprobe {

// Install: the draw callback's and the upload's hooks (cheap: a few calls a render). The proxy
// walk's hook (thousands of calls a render) is made only at the first shadow_probe=1.
void Hook(uintptr_t base, const Places& found);
void Unhook();

// Each poll of native_stereo.txt (twice a second): shadow_probe=.
void Apply(bool there, const std::string& text);

// Game thread: which render runs now (0 the first, 1 the second), as passcut::Render.
void Render(int phase);

// Game thread, after frame view's four cascade fits (SyncStereoGame's OnCascadeFitDone), in
// each render of a pair tick: each cascade's drawn flag; the first render also closes the tick
// before (both its renders' jobs are done by then).
void FitDone(int phase, uint32_t counter);

// The 10 s line, while the word is on.
void Log10s();

}  // namespace tsv::syncstereo::shadowprobe
