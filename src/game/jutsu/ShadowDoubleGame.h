#pragma once

#include <cstdint>
#include <string>

#include "game/jutsu/ShadowDouble.h"
#include "render/FlameMath.h"

// Bunshin, the shadow double: the game's side (ShadowDouble.h has the rule and ghost_host.txt's words).
// It registers itself with the jutsu's gate as `ghost_host` (JutsuArts.h; its row is Jutsu.h's
// kSpellTable). The cast (the XR thread) calls the double and pays; RealHit tells it of each strike of
// the player's that lands (the camera update); the art's gameStep (the camera update) aims each echo,
// makes its hit and ends it; the overlays' projection (CameraProbe.cpp, the render thread) draws it with
// Tsukumo's spirit fire, one scene for both eyes of a pair.
namespace tsv::shadowdouble {

// ghost_host.txt's text, whenever it changes (RealHit's switch reads, AfterKageKubi).
void SetSettings(bool exists, const std::string& text);

// The camera update (RealHit.cpp Meet, PunchMeet): a real hit of the player's blade (`fist` false) or
// fist landed on the person `target`, in that weapon's swing `swing`.
void NoteStrike(uintptr_t target, bool fist, uint32_t swing);

// The render thread, once a pair (CameraProbe.cpp ProjectOverlays): the double and its echoes' flashes
// added to `scene` (Tsukumo's spirit fire; its colours set when it had none). False: nothing added.
bool AddToScene(uint64_t now, flame::Scene* scene);

}  // namespace tsv::shadowdouble
