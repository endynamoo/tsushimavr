#pragma once

// resolution.txt in the game (render/HeadsetResolution.h, docs/HEADSET-RESOLUTION.md):
// EXPERIMENTAL. The game's DXGI swapchain made, and resized, at a size shaped like the
// headset's eye; and tsushimavr_headset.txt, the headset's eyes for the next start and for the
// launcher.

#include <cstdint>
#include <string>

#include "render/HeadsetResolution.h"

namespace tsv::headsetres {

// From Probe's start, before the game makes its swapchain. Reads resolution.txt (once: the
// swapchain is made once) and tsushimavr_headset.txt. Safe mode leaves it off.
void Init(const std::wstring& dir, bool safeMode);

// Whether resolution.txt asks for a size at all (the swapchain hooks and the game's
// resolution watch are only put in then).
bool Active();

// The swapchain hooks: the game asks for w x h (0 is "the window's size", `windowed` false is
// exclusive fullscreen, where a size of the mod's own is refused). True when the size was
// changed. Logs each change.
bool Override(uint32_t* width, uint32_t* height, bool windowed, const char* where);

// A resize the mod changed: true while the game keeps asking (it would loop), so the mod
// gives up and lets the game's size through (logged once).
bool GaveUp();

// From HeadTracking: the runtime's recommended eye size and the system's name, as soon as
// OpenXR has them (before the game's swapchain, as on 2026-12-09's log).
void SetEyeSize(uint32_t width, uint32_t height, const char* system, const char* runtime);

// From HeadTracking: the eyes' tangents (left, right, up, down; left and down negative) the
// first time the views are located. Writes tsushimavr_headset.txt, and logs how much of each
// eye's pixels the game's image brings, now and with each resolution.txt word.
void SetEyeFov(const float left[4], const float right[4]);

// The game's own resolution (GoTFix's "resolution" place, read only): its render size and the
// output it draws into the swapchain (from its top left), logged when they change.
void GameResolution(uint32_t renderW, uint32_t renderH, uint32_t outputW, uint32_t outputH);

// The game's display update (GhostOfTsushima.exe v1053.9.1110, behind byte checks; only with
// resolution.txt): its output, the output's shape and its render size made the size the mod
// gives the swapchain, so the game draws the whole swapchain (bout 246). `base`/`size`: the
// game's image. Logs each site, and each size given.
void InstallDisplayHooks(uint8_t* base, size_t size);

// The safety net, from the present thread (lock free): the part of a `width` x `height`
// backbuffer the game draws (render/HeadsetResolution.h DrawnPart). The whole backbuffer
// without resolution.txt, or while the game's output is not known. Logs a WARNING once for
// each new part.
Drawn DrawnIn(uint32_t width, uint32_t height);

// From the camera hook: the shape (view+0x67C) of the view the mod gives the headset's frustum.
// Logged when it changes, against the swapchain's shape (they should match: docs, step 2).
void NoteCameraAspect(float aspect);

}  // namespace tsv::headsetres
