#pragma once

#include <cstdint>
#include <string>

#include "game/DismemberGame.h"  // Blow
#include "game/RagdollDrive.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// ragdoll.txt (RagdollDrive.h, docs/RAGDOLL.md phase B3): the game's side. Off without the file.
// The camera update watches the enemies near Jin; at a death (life 0 -> 3, or 2 with the mod's
// killing hit) it maps his rig by Jin's joint hashes, casts a 3x3 ground grid and hands the
// corpse's pose job to a slot. The pose hook (+0xB2E6AC) then reads his model pose every job,
// steps the XPBD ragdoll on the world's clock and, with `on`, writes the ragdoll's pose back
// into the model pose. Any doubt (no map, a bad tree, a NaN, a write that does not stick) gives
// the body back to the game's death animation, with the reason in the log.
namespace tsv::ragdoll {

void Install(uintptr_t base);
void Remove();
// From the control thread: ragdoll.txt's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);
Switch Current();

// RealHit, on the game's thread: a real hit that landed (as given to dismember).
void NoteHit(const dismember::Blow& blow);
// From the control thread: corpse_hits.txt's state and text (CorpseHit.h; a change is logged).
void SetHitsFile(bool exists, const std::string& text);
// RealHit, on the game's thread: a ray of the player's met a man the game takes no hit on (he has no
// health), at `atCm` (the world). `kind` 0 a blade (its motion is the ragdoll's track of it), 1 a
// blunt blow (a fist, a held scabbard or shield) of `velocityCmS` (null: not known). With
// corpse_hits.txt the next camera update makes it a hit on his corpse if he is dead (CorpseHit.h):
// heard, felt, pushed (a ragdoll) and bloodied (a blade), one each `gap` with the ragdoll's own touch.
void NoteDeadHit(uintptr_t person, const float atCm[3], const float* velocityCmS, int kind, const char* what);
// The camera update (the game's thread): deaths near Jin, the slots' ground and checks, the log.
// `ignore`: the game's own ground filter's (GroundRay.h).
void Step(uintptr_t jin, uintptr_t ignore);
// RealHit's head punch (HeadKnock.h Knock), on the game's thread: with ragdoll.txt `live`, a
// moment of ragdoll on the LIVING man over his own reaction (LiveRagdoll.h), then his clip again.
// `atCm` where the fist met his head, `fistCmS` its velocity. The next camera update takes it
// (its ground rays); null when it is queued, else why not.
const char* StartLive(uintptr_t person, uintptr_t jin, const float atCm[3], const float fistCmS[3]);
// The pose hook, for every job but Jin's and a known horse's (any worker thread): one atomic
// load unless a ragdoll's corpse.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);
// The game takes a person out of the world (DebugTools.cpp's hook at +0x698720), on its thread, inside the removal: when
// this returns no pose job of ours writes his palette, or will. The next Step does the rest.
void OnTakenFromWorld(uintptr_t person);
// Whether a ragdoll (a corpse's or a live one) holds the job with this output now (any thread):
// hit_react.txt steps aside for it (one writer per pose).
bool Owns(uintptr_t output);
// The camera update (the game's thread, as Step): the joint of each role (Ragdoll.h Role, -1 not
// known) in `person`'s rig, mapped by Jin's joint hashes as a corpse's is (and kept), and the rig's
// joint count. False when Jin's hashes or his rig are not read, or his rig is not mapped. `jin`
// lets Jin's hashes be learnt first. For what is stuck in him (StuckFollow.h).
bool RoleJoints(uintptr_t person, uintptr_t jin, int16_t roles[kRoles], uint32_t* joints);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::ragdoll
