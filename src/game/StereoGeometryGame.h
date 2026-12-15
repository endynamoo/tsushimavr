#pragma once

// Native stereo, workstream B (StereoGeometry.h, docs/NATIVE-STEREO.md B12-B): the right eye's
// geometry and the per-eye projection, in the game. Called only by SyncStereoGame.cpp (after
// native_stereo.txt's places were found) and by the headset's frame loop; without
// native_stereo.txt nothing here is hooked or used.

#include <cstdint>
#include <string>

#include "game/StereoGeometry.h"

namespace tsv::syncstereo::geometry {

// Install (SyncStereoGame.cpp): whether the sky query's places are as written, checked in the
// exe file's bytes (`found`), then its hook made. Unhook undoes it.
void HookSky(uintptr_t base, bool found);
void HookOcclusion(uintptr_t base, bool found);  // occlusion_own=
void HookFades(uintptr_t base, bool found);      // fade_keep=
void HookLod(uintptr_t base, bool found);        // lod_eye=, lod_scale= (B12-F)
void HookFarLod(uintptr_t base, bool found);     // lod_at=, the scale readers (far flicker)
void Unhook();

// history_cut= (B11) wrote the camera's cut before this render (0 the left eye, 1 the right):
// fade_keep=1 hides it from the object fades.
void NoteOwnCut(int phase);

// Each poll of native_stereo.txt (twice a second): this workstream's words.
void Apply(bool there, const std::string& text);

// The second render: on with the eye's offset d (right - left, cm) when the right eye is folded
// in, off after it.
void SetRight(bool folded, const float d[3]);

// SetViewProj's hook (slot 43 on the main camera): with eye_frustum=1 and a pair this tick,
// the VP (slot 43's product) made the eye's own off-axis one in place. eye 0 the left (the
// first render), 1 the right.
bool FrustumWanted();
void EyeFrustum(uintptr_t camera, int eye, float vp[16]);

// The headset's frame loop: the tangents an image of a pair is shown with when it was drawn
// with its eye's own frustum (eye_frustum=1); false: the image's symmetric tanH/tanV as before.
bool ShownEyeFrustum(int eye, float imageTanH, float imageTanV, float out[4]);

// B13-profile (StereoProfile.h): the LOD scale used when native_stereo.txt has no lod_scale=
// (stereo_profile.txt's `lod`; 1 with the profile off). Any thread.
void SetProfileLodScale(float scale);

// The 10 s line (with B11's).
void Log10s();

}  // namespace tsv::syncstereo::geometry
