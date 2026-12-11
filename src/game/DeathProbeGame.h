#pragma once

#include <cstdint>
#include <string>

#include "game/DeathProbe.h"
#include "game/DismemberGame.h"  // Blow

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// death_probe.txt and death_anims.txt (DeathProbe.h, docs/RAGDOLL.md): the game's side.
namespace tsv::deathprobe {

// base: the game's image; dir: the game folder (death_trace.csv). Checks DROP_GADGET's bytes
// and hooks its start (log only). The pose hook is CameraProbe's (+0xB2E6AC, ModelPoseDone).
void Install(uintptr_t base, const std::wstring& dir);
void Remove();
// From the control thread: each file's state and text (a change is logged).
void SetFile(bool exists, const std::string& text);       // death_probe.txt
void SetAnimsFile(bool exists, const std::string& text);  // death_anims.txt
Config Current();
Anims CurrentAnims();

// RealHit, on the game's thread: a real hit that landed (as given to dismember), and the
// blade's speed there (cm/s, uncapped).
void NoteHit(const dismember::Blow& blow, float bladeSpeed);
// RealHit, on the game's thread, for the mod's own killing hit before it is made: with
// death_anims.txt on, `speed` and `out` (the hit's) from the blade's uncapped motion `raw`,
// and `*tag` (the hit's defend tag, added with the mod's amounts kept) Jin's attack's.
void ShapeKill(uintptr_t target, uintptr_t weapon, const float raw[3], float speed[4],
               float out[4], uint64_t* tag);

// The camera update (the game's thread): watch the enemies near Jin and trace deaths.
void Step(uintptr_t jin);
// The pose hook, for every skeleton job but Jin's and a known horse's (any worker thread):
// cheap unless a traced corpse's job.
void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::deathprobe
