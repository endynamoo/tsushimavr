#pragma once

// LOD flicker (LodFlicker.h, docs/LOD-FLICKER.md): the probe of the game's range and occlusion
// verdicts (lod_probe=) and the lazy LOD origin (lod_hold=). Only with native stereo `on`.

#include <cstdint>
#include <string>

#include <safetyhook.hpp>

namespace tsv::syncstereo::lodflicker {

// The places are checked with LodFlicker.h's CheckPlaces before Hook.
void Hook(uintptr_t base, bool found);
void Unhook();
void Apply(bool there, const std::string& text);  // native_stereo.txt, logged when it changes
void Log10s();
// The proxy walk's culling position, in xmm6 at +0x7857A1 (StereoGeometryGame.cpp's fade hook
// calls this first): lod_hold= gives the held origin there, and the probe counts the sway.
void OnWalkOrigin(SafetyHookContext& ctx);

}  // namespace tsv::syncstereo::lodflicker
