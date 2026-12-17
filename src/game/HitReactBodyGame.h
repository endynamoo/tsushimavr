#pragma once

#include <cstdint>

#include "game/BoneGive.h"
#include "game/DismemberGame.h"  // Blow

// hit_react.txt, the give (BoneGive.h, docs/HIT-REACTIONS.md): the game's side. A landed blade hit
// (RealHit ToDismember), a punch, a kick or a shield's bash (BodyKick, HeadKick), or a blow his guard
// stopped (Meet) takes one of 4 body slots, keyed by his pose job's output ([person+0x278]+0x40). His
// bones are the ragdoll's 17 roles, by the names of Jin's joints (RagdollDrive.h MapByHash); who owns
// each joint comes from the blocks of Jin's names, else from their order and their places. The pose
// hook (+0xB2E6AC, before the head's turn) reads his pose every job, steps the push on the world clock
// and, with `on`, writes it back. Its own write check (the joint that moves the most) demotes `on` to
// `probe` for both stages when the write does not show.
namespace tsv::hitreact::body {

void Install(uintptr_t base);
void Remove();

// RealHit, on the game's thread. Each logs whether it is taken, and returns it. `rank` 0 normal,
// 1 elite, 2 boss (EliteBoss.h), for his weight.
bool NoteBlow(const dismember::Blow& b, int rank);
// A landed punch, kick or bash, wherever on him.
bool NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float cmS[3], float height, bool killed,
               const char* archetype, int rank, const char* via = "a punch");
// His guard stopped a blade at `atCm` (his shield, or his weapon): the arm that holds it gives.
bool NoteGuarded(uintptr_t jin, uintptr_t person, const float atCm[3], const float cmS[3], float power,
                 const char* archetype, int rank, bool shield);
// The camera update: the write check, finished slots, the log.
void Step(uintptr_t jin);
// The pose hook, for every job but Jin's and a known horse's (any worker thread), before the
// head's: one atomic load unless a struck body's job.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

}  // namespace tsv::hitreact::body
