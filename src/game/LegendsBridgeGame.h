#pragma once

// The Legends bridge's probe, the game's side (docs/LEGENDS-BRIDGE.md; the rules and the patterns
// in LegendsBridge.h). Find-only: it reads the game's pack requests, its pack table, the mode byte
// and the factory slots, and logs them. It never writes the game or calls its code.
// oni.txt's development word `bridge_probe` turns it on (OniGroups.h).

#include <cstdint>

namespace tsv::legendsbridge {

// At start: the game's code found by its bytes (logged found / NOT found, piece by piece).
void Install(uintptr_t base);

// The game's thread, from the Oni groups' tick while the samurai is played: `on` is oni.txt's
// `bridge_probe`. Logs every 10 s while on, and once when it goes.
void Tick(bool on, uint64_t nowMs);

}  // namespace tsv::legendsbridge
