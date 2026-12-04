#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>

// The HUD split: a copy of the game's image from just before its UI pass, so that the HUD's
// quads in the headset show only what the UI drew (xr/HudLayout.h MaskPixel), not the scene
// behind it. The owner, bout 126 (2026-12-03): "the camera it hooks should filter out
// anything not a HUD element".
//
// How (HudSplitRules.h says why these rules): read-only hooks on the game's command lists see
// the UI pass's depth being cleared and then bound with a backbuffer; before the first draw
// after that binding, the backbuffer is copied into a texture of the mod's own (a barrier to
// COPY_SOURCE and back to RENDER_TARGET around the copy, in the game's list). Nothing the game
// draws or reads is changed. At present, render/FrameCapture.cpp copies that texture into the
// capture slot next to the image itself.
//
// On with the floating UI: no_floating_ui.txt or no_hud_split.txt in the game folder when the
// game starts leaves the hooks out (the HUD then uses the key, as before). Not in safe mode.
namespace tsv::hudsplit {

// Before the game's device is made (Probe.cpp, with drawtrace::Init).
void Init(const std::wstring& dir);
bool Enabled();

// The device's view creation, and each command list vtable (from Probe.cpp's own hooks).
void HookDevice(ID3D12Device* device);
void HookList(IUnknown* list);

// Present thread (FrameCapture.cpp Submit), each image: the backbuffer it presents.
void NoteBackbuffer(ID3D12Resource* backbuffer);

// The copy from before the UI pass for the image about to be presented (presentFrame as
// probe::FrameIndex() at this present), or null. It rests in COMMON; the caller's list may
// copy from it (as COPY_SOURCE) and must leave it in COMMON.
ID3D12Resource* Find(ID3D12Resource* backbuffer, uint64_t presentFrame);

// Once a second at most, from the present thread: what the hooks saw, for the log.
void LogSecond(bool found);

}  // namespace tsv::hudsplit
