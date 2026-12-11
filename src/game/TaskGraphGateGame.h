#pragma once

#include <cstdint>

#include "feature/Feature.h"
#include "feature/TaskGraphGate.h"

// The story task graph's gate, the game side (the decisions are feature/TaskGraphGate.h). Every
// write to the game's task graph goes through here: the story stamp, tutorials, fortress,
// overrun, and occupation's crunch_occupy. The game's thread.
namespace tsv::taskgate {

using feature::taskgraph::Writer;

// The story stamp, each image (StoryStampGame.cpp NoteImage): held while the spirit start is
// armed or runs, or a stamp runs (as HoldsWorldRequests). The hold is renewed each image and
// lapses kHoldLeaseMs after the last renewal, so a stamp that stops calling cannot hold for ever.
constexpr uint64_t kHoldLeaseMs = 60000;
void Hold(bool on);

// May `who` start a batch of writes now (the gate free, or its own)? The parts' pre-check: a
// batch that may not start stays due.
bool Allows(Writer who);

// One state request / one queue run through the gate, then the graph's own funnel
// (OccupationGame.h RequestState / RunRequests). False when the gate refused it (logged once
// per kind and hold) or the funnel did not queue or run it.
bool RequestState(Writer who, uintptr_t graphTask, int state);
bool RunRequests(Writer who);

// The gate's decision only, for occupation's own calls (OccupationGame.cpp Occupy calls the
// graph itself once admitted). Logged as above.
bool Admit(Writer who, uintptr_t graphTask, int state);
bool AdmitRun(Writer who);

// The feature table's row (src/feature/Features.cpp): its health (held, refused counts).
feature::Feature& TableRow();

}  // namespace tsv::taskgate
