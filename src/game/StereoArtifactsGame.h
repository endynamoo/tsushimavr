#pragma once

// Native stereo, the per-tick state the two renders share (StereoArtifacts.h, docs/NATIVE-STEREO.md
// B13), in the game. Called only by SyncStereoGame.cpp at a few call sites marked "B13", after
// native_stereo.txt's places were found: without native_stereo.txt nothing here is hooked or used.

#include <cstdint>
#include <string>

#include "game/StereoArtifacts.h"

namespace tsv::syncstereo::artifacts {

// Install (SyncStereoGame.cpp): the places checked in the exe's bytes (CheckPlaces), then the
// hooks of the parts found. Unhook undoes them.
void Hook(uintptr_t base, const Places& places);
void Unhook();

// Each poll of native_stereo.txt (twice a second): this workstream's words.
void Apply(bool there, const std::string& text);

// Game thread, the second render: just before its calls (the frame counter of its tick).
void BeforeSecond(uint32_t counter);
// ... and just after them.
void AfterSecond(uint32_t counter);

// Game thread, the second render: the particles' camera function (+0x74F2F0) to run in place of
// the particle step with particle_camera=1, else 0.
uintptr_t ParticleCameraFn();

// fix/ns-soft-shadows: FSR per eye runs (each eye its own temporal history) or not
// (SyncStereoGame.cpp SetPerEyeUpscale): noise_hold=shadows|all hold only while it does not.
void SetPerEyeTemporal(bool on);

// The 10 s line (with B11's), only while a word is on.
void Log10s();

}  // namespace tsv::syncstereo::artifacts
