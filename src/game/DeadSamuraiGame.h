#pragma once

#include <cstdint>
#include <string>

#include "render/FlameMath.h"
#include "render/GadgetMeshData.h"

namespace tsv::feature {
struct BodyCtx;
}  // namespace tsv::feature

// The dead samurai and the weapons beside it at the spirit start, the game's side (spirit_creator.txt
// `body`, `weapons`; the rules in DeadSamurai.h, docs/SPIRIT-CREATOR.md stage B). Driven by the
// spirit creator's moment (SpiritCreatorGame.cpp): the place is found when the moment asks for the
// Samurai page (the play view up), the blades are laid when it ends. Nothing in the game's memory is
// written here: the body is the mod's own draw, and the blades go through the draw machines' own
// Dropped state (CameraProbe.cpp DriveDraw and DriveTanto, which read Jin's joints fresh each image).
namespace tsv::deadsamurai {

inline constexpr int kKatana = 0, kTanto = 1;

// The control thread (SpiritCreatorGame.cpp, each pass): the words. A body asked loads the pose's
// mesh from the install once (a worker at the lowest priority) and hands it to the painter. `ragdoll`:
// Jin's model falls onto the ground there (FallenRagdoll.h), else it is laid out. `test`
// (spirit_creator.txt `test`): the body is laid again beside the samurai at every respawn
// (DeadSamurai.h OnRespawn); without it a respawn clears it (the body is the spirit start's alone).
void Configure(const std::wstring& dir, bool body, int pose, bool weapons, int distanceCm, bool ragdoll,
               bool test);
// The moment asks for the page: the place is wanted now (if `body` or `weapons`). `test`: the moment is
// spirit_creator.txt `test`'s (once per mod start, on any save), not a new game's spirit start (logged).
void MomentAsked(bool test);
// The moment ended (Rise, the menu closed, or given up): the blades are asked for (if `weapons`).
void MomentEnded(const char* how);
// The title came back, or the switch went off: everything is cleared (the body no longer drawn).
void Reset(const char* why);
// The control thread, each pass: an ask too old is given up (logged), the 10 s census.
void Tick();

// The game's thread (the spirit creator's row, OnBody at AfterGaze): Jin's feet and the gaze while
// a place is wanted (reads only).
void OnBody(const feature::BodyCtx& c);

// The camera update (CameraProbe.cpp, after the dropped items' rays): a place is wanted, or the ground
// around the chosen place (the ragdoll's).
bool WantsGround();
// The same thread: the rays for it (groundray::CastSolid), `ignore` the game's own for Jin.
void FindGround(uintptr_t ignore);

// The overlays (CameraProbe.cpp ProjectOverlays): the body to draw in an image drawn with `camera`
// (rows forward, left, up, the eye; world, cm) and its half-angle tangents, or false: not laid, beyond
// kMostShownCm, or out of that image's view (DeadSamurai.h BodySight; counted for the census).
bool Placed(const float camera[16], float tanH, float tanV, gadgetmesh::Placed* out);

// The draw machines (CameraProbe.cpp): a blade to lay, once, with its starting place (16 floats, the
// world's); then NoteLaid says how it went.
bool TakeLay(int which, float place[16]);

// The overlays (CameraProbe.cpp, the spirit fire's scene): the wake rising from the body after Rise
// (stage C: DeadSamurai.h WakeTongues), added to `scene` (its spirit ramp set when it was empty). False:
// nothing added.
bool AddToScene(uint64_t now, flame::Scene* scene);
void NoteLaid(int which, bool ok, const char* why);

}  // namespace tsv::deadsamurai
