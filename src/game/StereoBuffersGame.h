#pragma once
// Native stereo's own buffers and banked values in the game (StereoBuffers.h, docs/NATIVE-STEREO.md
// B12-A). Called only by SyncStereoGame.cpp, at a few marked places, and only when native stereo
// was installed at start (native_stereo.txt with `probe` or `on`): without it nothing here runs.

#include <cstdint>
#include <string>

#include "game/StereoBuffers.h"

namespace tsv::stereobuf {

// At start, after the places were checked in the exe (CheckPlaces): makes the hook at the
// scheduler's begin (kResetSite) when its part was found. Logs what was found.
void Prepare(uintptr_t base, const Places& places);

// native_stereo.txt's text, each time it is read (twice a second): the three words.
void OnWords(bool there, const std::string& text);

// Game thread, the second render: just before its calls, and just after them.
void BeforeSecond();
void AfterSecond();

// Game thread, at the start of the frame end's hook (every tick): puts the game's streams and
// buffers back after the last tick's second render, and logs every 10 s.
void AtFrameEnd(uint64_t now);

}  // namespace tsv::stereobuf
