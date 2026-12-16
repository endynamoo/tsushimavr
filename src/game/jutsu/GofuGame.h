#pragma once

#include <cstdint>
#include <string>

#include "game/jutsu/Gofu.h"
#include "render/FlameMath.h"
#include "render/SparkMath.h"

// Gofu, the ward: the game's side (Gofu.h has the rules and the design). The cast (the jutsu's Ask
// through the arts' stub, the XR thread) raises it; the damage step's guard (JinBuffsGame.h
// SetLethalGuard, first in the chain: before Genjutsu's death swap; the game's thread) takes the
// hits; the camera update (jutsu::GameStep) runs its time, its feel and Kaeshi's stagger; the
// overlays' projection (CameraProbe.cpp ProjectOverlays, the render thread) draws it.
namespace tsv::gofu {

// Any thread: the ward takes the next damage step (up, or a hit it took still running). HitLog asks
// it before the damage's thud (the ward's own knock instead).
bool Absorbing();
// Any thread: the onryō's hit request by `attacker` (HitLog: the hit path on the onryō): Kaeshi's
// striker.
void NoteAttacker(uintptr_t attacker);
// Any thread: how many hits the ward has taken (the peripheral cues' white flash, one per hit).
uint32_t WardedCount();
// Any thread: III Kekkai's stub: arrows are to be turned away now (ArrowDeflect.h is to ask it).
bool TurnsArrows();

// The render thread, once an image (CameraProbe.cpp ProjectOverlays): the talismans round the chest
// under `camera` (rows forward, left, up, position), and the newest burn's sparks. False: nothing.
bool WardScene(uint64_t now, const float camera[16], flame::Scene* out);
bool WardBurst(uint64_t now, const float camera[16], sparks::Burst* out, float* age);

}  // namespace tsv::gofu
