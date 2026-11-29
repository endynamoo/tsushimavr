#pragma once

#include <string>

namespace tsv::audio {

// Watches what the game tells Wwise about its main listener (game
// object 0) and where each sound is relative to it, and logs a summary once a
// second. Read-only. It visits every sound on each listener update, so it is
// installed only when audio_probe.txt exists in `dir` at startup. Distances are in
// metres. Pinned build only.
void Start(const std::wstring& dir);
void Stop();

}  // namespace tsv::audio
