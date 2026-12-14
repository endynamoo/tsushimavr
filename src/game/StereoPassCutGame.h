#pragma once

// Native stereo, our camera cut narrowed to chosen passes (StereoPassCut.h, docs/NATIVE-STEREO.md
// B13-cut), in the game. Called only by SyncStereoGame.cpp at a few call sites marked "B13-cut",
// after native_stereo.txt's places were found: without native_stereo.txt nothing here is hooked.

#include <cstdint>
#include <string>

#include "game/StereoPassCut.h"

namespace tsv::syncstereo::passcut {

// The readers whose bytes are as written (bit i: kSites[i]).
template <typename Fetch>
uint64_t CheckSites(Fetch&& fetch) {
    uint64_t found = 0;
    for (int i = 0; i < kSiteCount; ++i) {
        if (SiteFound(kSites[i], fetch)) found |= 1ull << i;
    }
    return found;
}

// Install: a hook on each reader found. Unhook undoes them.
void Hook(uintptr_t base, uint64_t found);
void Unhook();

// Each poll of native_stereo.txt (twice a second): cut_pass=.
void Apply(bool there, const std::string& text);

// Game thread: which render runs now (0 the left eye's or a single render, 1 the right eye's
// second render), set just before the second render and back just after it.
void Render(int phase);

// Game thread: history_cut= has just written the camera's cut for this render (`phase` as
// Render's), the camera's word having been `gameWord` before (a cut of the game's own when not 0:
// then nothing is hidden), in the tick `counter`.
void NoteOwnCut(int phase, int32_t gameWord, uint32_t counter);

// Game thread, the second render, after its own targets were swapped in: the histories that
// are the right eye's own in this render (StereoPassCut.h OwnHistories; the fog's is read live
// in the fog pass, `fogOwnNow`). Their readers never see our cut. Cleared by Render(0).
void OwnHistoriesNow(const OwnHistories& own);

// The fog pass (any thread): whether the right eye's own fog textures are in for the pass that
// runs on this thread now (StereoFinishGame.cpp sets it). Set once by SyncStereoGame.cpp.
void SetFogOwnQuery(bool (*fogOwnNow)());

// The 10 s line, while our cuts were written or the word is not `all`.
void Log10s();

}  // namespace tsv::syncstereo::passcut
