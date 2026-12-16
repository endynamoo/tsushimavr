#pragma once

#include <cstdint>

#include "game/jutsu/Hitodama.h"
#include "render/FlameMath.h"

// Hitodama, the soul flame: the game's side (Hitodama.h has the rules and the design). The cast
// (the jutsu's Ask through the arts' stub, the XR thread) plans the heal (refused at full health:
// nothing spent); the camera update (jutsu::GameStep, the game's thread) writes the onryō's health
// over its time (+0x1974, as Genjutsu's heal; never past the most +0x1970), and III's slow mend; the
// overlays' projection (CameraProbe.cpp ProjectOverlays, the render thread) draws the soul flames.
namespace tsv::hitodama {

// Any thread (RealHit's Ki for a kill: once per enemy): `person` was slain; II counts the slain near
// the onryō (their places, read here).
void NoteSlain(uintptr_t person);

// The render thread, once an image (CameraProbe.cpp ProjectOverlays): the soul flames into the chest
// under `camera` (rows forward, left, up, position). False: nothing to draw.
bool SoulScene(uint64_t now, const float camera[16], flame::Scene* out);

}  // namespace tsv::hitodama
