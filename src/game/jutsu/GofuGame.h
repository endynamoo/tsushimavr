#pragma once

#include <cstdint>
#include <string>

#include "game/jutsu/Gofu.h"
#include "render/FlameMath.h"
#include "render/PaperMath.h"
#include "render/SparkMath.h"

// Gofu, the ward: the game's side (Gofu.h has the rules and the design). It registers itself with the
// jutsu's gate (JutsuArts.h; its row is Jutsu.h's kSpellTable). The cast (the XR thread) raises it; the
// damage step's guard (JinBuffsGame.h SetLethalGuard, first in the chain: before Genjutsu's death swap
// and the lock break; the game's thread) takes the blows that land; the art's gameStep runs its time,
// its feel and Kaeshi's stagger; the overlays' projection (CameraProbe.cpp ProjectOverlays, the render
// thread) draws it.
namespace tsv::gofu {

// The XR thread, once a frame (HeadTracking.cpp ReadJutsu): gofu.txt, read again once a second.
void ReadSettings(const std::wstring& dir);
// Any thread: how many hits the ward has taken (the peripheral cues' white flash, one per hit).
uint32_t WardedCount();
// Any thread: III Kekkai's stub: arrows are to be turned away now (ArrowDeflect.h is to ask it).
bool TurnsArrows();

// The render thread, once an image (CameraProbe.cpp ProjectOverlays): the talismans round the chest
// under `camera` (rows forward, left, up, position): as paper (render/Paper.h), or as lights (gofu.txt
// `look lights`, and while the paper's painter is not made); and the newest burn's sparks. False:
// nothing.
bool WardPapers(uint64_t now, const float camera[16], paper::Scene* out);
bool WardScene(uint64_t now, const float camera[16], flame::Scene* out);
bool WardBurst(uint64_t now, const float camera[16], sparks::Burst* out, float* age);

}  // namespace tsv::gofu
