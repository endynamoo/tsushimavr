#pragma once

// Native stereo's eyes in parallel (StereoAsync.h, docs/NATIVE-STEREO.md B13-async), in the game.
// Called only by SyncStereoGame.cpp at a few call sites marked `ns-async`, after native_stereo.txt
// with `on` was installed: without native_stereo.txt nothing here is hooked.

#include <cstdint>
#include <string>

#include "game/StereoAsync.h"

namespace tsv::syncstereo::nsasync {

struct Places {
    bool help = false;
    uint32_t marks = 0;  // bit i: kMarks[i] as written
    const char* why = "";
};

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places p;
    p.help = HelpFound(fetch, &p.why);
    for (int i = 0; i < kMarkCount; ++i) {
        if (MarkFound(kMarks[i], fetch)) p.marks |= 1u << i;
    }
    return p;
}

// Install: the hook at step 46's entry (jobs_help=, live), and the gather's marks when
// gather_log=1 is in `text` (native_stereo.txt at start). Unhook undoes them.
void Hook(uintptr_t base, const Places& found, bool there, const std::string& text);
void Unhook();

// Each poll of native_stereo.txt (twice a second): jobs_help= (gather_log= is read at start).
void Apply(bool there, const std::string& text);

// Game thread: the tick's frame end hook ran (the thread that may help).
void FrameEnd();

// The 10 s lines, while a word is on.
void Log10s();

}  // namespace tsv::syncstereo::nsasync
