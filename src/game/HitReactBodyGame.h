#pragma once

#include <cstdint>

#include "game/DismemberGame.h"  // Blow
#include "game/HitReactBody.h"

// hit_react.txt, stage 2 (HitReactBody.h, docs/HIT-REACTIONS.md): the game's side of the body's
// reactions. A landed blade hit (RealHit ToDismember) or a body punch (RealHit PunchMeet) on a
// living person maps his spine and shoulders by Jin's joint names, checks them and takes one of 4
// body slots keyed by his pose job's output ([person+0x278]+0x40). The pose hook (+0xB2E6AC,
// before the head's turn) reads his upper body every job, steps the reaction on the world clock
// and, with `on`, writes it back. Its own write check (the arm tip) demotes `on` to `probe` for
// both stages when the write does not show. `off | probe | on` is stage 1's.
//
// DEPENDENCY (2026-12-11): the enemy's joints are found by Jin's names (BodyRigOf, the same rule
// as stage 1's head block). Live, stage 1's name check rejected every enemy; the fix on
// fix/hit-react-rig gives a correct per-enemy lookup, and BodyRigOf is the one place to swap in.
namespace tsv::hitreact::body {

void Install(uintptr_t base);
void Remove();

// RealHit ToDismember, the camera update: a blade hit that landed (dismember::Blow). `rank` 0
// normal, 1 elite, 2 boss (EliteBoss.h), for his stiffness. Logs whether it is taken.
void NoteBlow(const dismember::Blow& b, int rank);
// RealHit PunchMeet: a landed punch to his body (not the head: stage 1 has that).
void NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float fistCmS[3], float height,
               bool killed, const char* archetype, int rank);
// The camera update: the write check, finished slots, the log.
void Step(uintptr_t jin);
// The pose hook, for every job but Jin's and a known horse's (any worker thread), before the
// head's: one atomic load unless a struck body's job.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

}  // namespace tsv::hitreact::body
