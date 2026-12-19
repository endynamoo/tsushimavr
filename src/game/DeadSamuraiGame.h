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
// Jin's model falls onto the ground there (FallenRagdoll.h), else it is laid out.
void Configure(const std::wstring& dir, bool body, int pose, bool weapons, int distanceCm, bool ragdoll);
// The moment asks for the page: the place is wanted now (if `body` or `weapons`).
void MomentAsked();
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

// The overlays (CameraProbe.cpp ProjectOverlays): the body to draw for an eye at `eye` (world, cm),
// or false.
bool Placed(const float eye[3], gadgetmesh::Placed* out);

// The draw machines (CameraProbe.cpp): a blade to lay, once, with its starting place (16 floats, the
// world's); then NoteLaid says how it went.
bool TakeLay(int which, float place[16]);

// The overlays (CameraProbe.cpp, the spirit fire's scene): the wake rising from the body after Rise
// (stage C: DeadSamurai.h WakeTongues), added to `scene` (its spirit ramp set when it was empty). False:
// nothing added.
bool AddToScene(uint64_t now, flame::Scene* scene);
void NoteLaid(int which, bool ok, const char* why);

}  // namespace tsv::deadsamurai
