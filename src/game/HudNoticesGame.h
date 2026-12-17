#pragma once

#include <cstdint>

#include "game/HudNotices.h"

// The game side of HudNotices.h: a mid hook just before the HUD's only message insert (+0x6E5FE4,
// in ENQUEUE +0x6E5EF0), made on the first read of items.txt (ItemGrantsGame.cpp). The place is
// checked byte for byte; on another build nothing is hooked, and that is logged.
namespace tsv::hudnotice {

// Installs the hook (once) and sets what is stamped. Control thread.
void Apply(Mode mode, const Kinds& kinds);

// Whether the insert is hooked.
bool Hooked();

// The last HUD message the game tried to show: its kind (-1 none yet), its tick and whether it was
// stamped. Any thread.
struct Last {
    int kind = -1;
    uint64_t tick = 0;
    bool stamped = false;
};
Last LastSeen();

// Stamped so far, and the tick of the last one (0 none). Any thread.
unsigned StampedSoFar();
uint64_t LastStampTick();

// The name of a place entered again is on the screen now (any thread; HudNotices.h RegionKind).
bool RegionNameUp();

}  // namespace tsv::hudnotice
