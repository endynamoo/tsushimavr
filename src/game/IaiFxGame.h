#pragma once

#include <cstdint>

#include "render/BoltMath.h"

namespace tsv::iai {
struct Settings;  // game/Iai.h
}

// The Iai Flash's own look and sound in the game (IaiFx.h, IaiSynth.h; iai.txt's `fx`, `sound`,
// `fx_strength`, `sound_volume`). Its own clock (the performance counter, in ms): GetTickCount64's
// 16 ms steps would lose half the blade's path at 90 Hz.
namespace tsv::iaifx {

// iai.txt read (iai::SetSettings, each time).
void Configure(const iai::Settings& s);

// The pose job, each image (iai::Drive), before the draw is decided: the katana's blade read for
// the arc.
void ReadBlade();

// A flash decided (iai::Drive): `draw` its number, `side` the drawing hand (0 left, 1 right),
// `empty` nobody to strike (the glint only). The draw's ring, the arc, the edge pulse; one line.
void Flash(int draw, int side, bool empty);

// The dash begins (RealHit.cpp IaiDashStart, the camera update): from the onryō's feet to his.
void DashLine(const float from[3], const float to[3]);

// The cut landed (RealHit.cpp, the camera update): where the blade met him, the draw's motion
// there (null or still: across the line from `from`, the onryō's feet), the drawing hand, a kill,
// and what it was (for the log). The cut's shing, the slash and the glint, a pulse in that hand.
void Struck(const float at[3], const float move[3], const float from[3], int side, bool killed, const char* what);

// The bolt scene's builder (CameraProbe.cpp), once a stereo pair, after Ikazuchi's: the flash's
// pieces added while there is room. `camera` the pair's (the glint faces it).
void AddToScene(const float* camera, bolt::Scene* scene);

// The edge pulse now (the comfort vignette's sting ring, xr/HeadTracking.cpp VignetteShape): its
// alpha (0: none), colour and ring (degrees from straight ahead). Any thread.
float EdgePulse(float tint[3], float* innerDeg, float* outerDeg);

// Whether the vignette's pipeline is wanted for the edge pulse (iai.txt's `fx` on).
bool EdgeWanted();

}  // namespace tsv::iaifx
