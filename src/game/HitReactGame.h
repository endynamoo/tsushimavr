#pragma once

#include <cstdint>
#include <string>

#include "game/HitReact.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// hit_react.txt (HitReact.h, docs/HIT-REACTIONS.md stage 1): the game's side. A landed punch to a
// living enemy's head (RealHit PunchMeet) maps his head block by Jin's joint names, checks it and
// takes one of 4 slots keyed by his pose job's output ([person+0x278]+0x40). The pose hook
// (+0xB2E6AC, after ragdoll::OnPoseJob) then reads his head block every job, steps the reaction on
// the world's clock and, with `on`, writes the turned block back into his model pose. The camera
// update checks that the write shows in his palette (once, before trusting `on`: a write that does
// not show turns `on` into `probe` until the game restarts), frees finished slots and logs. No
// file: probe (logs only).
namespace tsv::hitreact {

void Install(uintptr_t base);
void Remove();
// From the control thread: hit_react.txt's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);
Settings Current();

// RealHit, on the game's thread: a landed punch to `person`'s head. `atCm` where the fist met
// him (world), `fistCmS` its velocity, `height` above his feet; `archetype` his archetype's name
// and `rank` 0 normal, 1 elite, 2 boss (EliteBoss.h), for his stiffness. Logs whether it is taken.
void NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float fistCmS[3], float height,
               bool killed, const char* archetype, int rank);
// The camera update (the game's thread): the write check, finished slots, the log.
void Step(uintptr_t jin);
// The pose hook, for every job but Jin's and a known horse's (any worker thread): one atomic load
// unless a punched head's job.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

// Stage 2 (HitReactBodyGame.cpp) shares the switch and the demotion: a write of either stage that
// does not show makes `on` act as `probe` for both until the game restarts.
bool Demoted();
void Demote();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3).
feature::Feature& TableRow();

}  // namespace tsv::hitreact
