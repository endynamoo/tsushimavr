#pragma once

// XeSS and DLSS per eye in the game (render/PerEyeUpscale.h, docs/UPSCALE.md "XeSS and DLSS per
// eye", docs/XESS-DLSS-RESEARCH.md). Called from upscale::Install (render/UpscaleGame.cpp).
//
// The watch replaces the game's import-table entries (never Intel's or NVIDIA's signed DLLs):
//   libxess.dll: xessD3D12CreateContext, xessD3D12Init, xessSetVelocityScale, xessD3D12Execute,
//     xessDestroyContext. Always in VR: logged (the game's XeSS context, its inits, a 10 s line
//     while it executes). With `xess per_eye` and native stereo `on`: the right eye's twin context.
//   sl.interposer.dll: slGetFeatureFunction (the game's slDLSSSetOptions and slDLSSGSetOptions go
//     through the mod's), slSetConstants, slEvaluateFeature, slFreeResources. Always in VR: DLSS-G
//     held off, and a 10 s line of the calls (constants per tick and per frame token). With
//     `dlss per_eye` and native stereo `on`: viewport 1 for the right eye.

#include <cstdint>

#include "render/Upscale.h"

namespace tsv::upscale::pereye {

// `mode` and `perEye`: upscale.txt at start; `native`: native stereo `on` at start.
void Install(uintptr_t base, Mode mode, bool perEye, bool native);

// For the debug panel and upscale::Game().
struct View {
    bool xessTwin = false;    // the right eye's XeSS context exists
    bool dlssRight = false;   // viewport 1's options are set: the right eye is routed
    bool dlssgSeen = false;   // the game's DLSS-G options came through the mod
    bool dlssgHeld = false;   // the last asked for DLSS-G and the mod sent it off (VR)
};
View Get();

}  // namespace tsv::upscale::pereye
