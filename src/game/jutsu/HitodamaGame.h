#pragma once

#include <cstdint>
#include <string>

#include "game/jutsu/Hitodama.h"
#include "render/FlameMath.h"

// Hitodama, the soul flame: the game's side (Hitodama.h has the rules and the design). It
// registers itself with the jutsu's gate (JutsuArts.h). The cast (the XR thread) plans the heal (refused
// at full health: nothing spent); the art's gameStep (the camera update, the game's thread) writes the
// onryō's health over its time (+0x1974, as Genjutsu's heal; never past the most +0x1970), and III's
// slow mend; the overlays' projection (CameraProbe.cpp ProjectOverlays, the render thread) draws the soul flames.
namespace tsv::hitodama {

// The XR thread, once a frame (HeadTracking.cpp ReadJutsu): hitodama.txt, read again once a second.
void ReadSettings(const std::wstring& dir);

// Any thread (RealHit's Ki for a kill: once per enemy): `person` was slain; II counts the slain near
// the onryō (their places, read here).
void NoteSlain(uintptr_t person);

// The render thread, once an image (CameraProbe.cpp ProjectOverlays): the soul flames into the chest
// under `camera` (rows forward, left, up, position). False: nothing to draw.
bool SoulScene(uint64_t now, const float camera[16], flame::Scene* out);

}  // namespace tsv::hitodama
