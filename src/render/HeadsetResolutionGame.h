#pragma once

// resolution.txt in the game (render/HeadsetResolution.h, docs/HEADSET-RESOLUTION.md):
// EXPERIMENTAL. The game's DXGI swapchain made, and resized, at a size shaped like the
// headset's eye; and tsushimavr_headset.txt, the headset's eyes for the next start and for the
// launcher.

#include <cstdint>
#include <string>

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

// The game's own resolution (GoTFix's "resolution" place, read only): logged when it changes.
void GameResolution(uint32_t width, uint32_t height);

}  // namespace tsv::headsetres
