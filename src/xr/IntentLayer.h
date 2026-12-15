#pragma once

// The intent layer's one log (xr/Intents.h Tracker), for every thread: the pad's (HeadTracking.cpp
// PollActions opens intents from OpenXR actions), the pose job's (the crouch's decision), the
// game's (crouch_direct's answer, the asks by key). Each intent ends in one line:
//   intent #7 Crouch: from <the OpenXR action>; route <steps>; result TOOK: <detail> (62 ms)
// and every 10 s `intents: in 10 s: ...` (with the raw OpenXR presses of the same window).

#include <cstdint>

#include "xr/Intents.h"

namespace tsv::xr::intentlayer {

// Opens `intent` from `source` (logged when it ends).
void Begin(intents::Intent intent, const char* source);
// Opens `intent` only if none is open (a press the mod makes for the player's own body, say).
void BeginIfNone(intents::Intent intent, const char* source);
bool IsOpen(intents::Intent intent);
void Step(intents::Intent intent, const char* step);
// Ends it with its one line; nothing if none is open.
void End(intents::Intent intent, intents::Result result, const char* detail);
// The pad's thread, each poll: ends intents open too long; with `raw` (every 10 s: the window's
// raw OpenXR presses, xr/Intents.h RawEdges::Window) also the summary of the same window.
void Tick(uint64_t nowMs, const char* raw);

// vr_input.txt (read every 2 s by HeadTracking.cpp): `intents`, `input_edges`, `crouch_putaway`.
void SetSettings(const intents::Settings& s);
intents::Settings Current();

}  // namespace tsv::xr::intentlayer
