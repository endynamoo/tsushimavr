#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>

// The HUD split: copies of the game's UI target from just before and just after its UI pass,
// so that the HUD's quads in the headset show only what the UI drew (xr/HudLayout.h
// MaskPixel), not the scene behind it. The owner, bout 126 (2026-12-03): "the camera it hooks
// should filter out anything not a HUD element".
//
// How (HudSplitRules.h says why these rules): read-only hooks on the game's command lists see
// the UI pass's depth being cleared and then bound with a target of the backbuffer's size
// (the game's own image, which it copies into the backbuffer only later: bout 128). Before the
// first draw after that binding the target is copied into a texture of the mod's own, and at
// the end of the pass (a barrier that moves the target out of its state, or the list's Close)
// into another one: barriers to COPY_SOURCE and back around each copy, in the game's list.
// Nothing the game draws or reads is changed. At present, render/FrameCapture.cpp copies the
// pair into the capture slot next to the image itself.
//
// On with the floating UI: no_floating_ui.txt or no_hud_split.txt in the game folder when the
// game starts leaves the hooks out (the HUD then uses the key, as before). Not in safe mode.
namespace tsv::hudsplit {

// Before the game's device is made (Probe.cpp, with drawtrace::Init).
void Init(const std::wstring& dir);
bool Enabled();
// On and not turned off by a fault: the HUD then shows only the pair, or nothing
// (HudSplitRules.h Choose); otherwise the key.
bool Working();

// The device's view creation, and each command list vtable (from Probe.cpp's own hooks).
void HookDevice(ID3D12Device* device);
void HookList(IUnknown* list);

// Present thread (FrameCapture.cpp Submit), each image: the backbuffer it presents.
void NoteBackbuffer(ID3D12Resource* backbuffer);

// The UI target from before and from after the UI pass of one game frame.
struct Pair {
    ID3D12Resource* before = nullptr;
    ID3D12Resource* after = nullptr;
    uint64_t beforeFrame = 0;  // probe::FrameIndex() when each copy was recorded (the log)
    uint64_t afterFrame = 0;
    uint64_t number = 0;  // the ring entry both came from
    explicit operator bool() const { return before && after; }
};

// The pair for the image about to be presented (presentFrame as probe::FrameIndex() at this
// present), or an empty one. Both rest in COMMON; the caller's list may copy from them (as
// COPY_SOURCE) and must leave them in COMMON. Their format is the UI target's, which need not
// be the backbuffer's; their size is the backbuffer's.
Pair Find(ID3D12Resource* backbuffer, uint64_t presentFrame);

// The headset's world without the UI (HudSplitRules.h CleanWorld): on unless
// no_clean_world.txt was in the game folder at start. NoteWorld counts, each image, whether
// the eyes got the image from before the UI pass, for the log.
bool WorldWithoutUi();
void NoteWorld(bool clean);

// The hit tint guard (render/HudTint.h, render/FrameCapture.cpp): on with the split unless
// no_hud_tint_guard.txt was in the game folder at start. NoteTint counts, each image, whether its
// HUD had a tint kept out, for the log's line.
bool TintGuard();
void NoteTint(bool keptOut);

// hud_trace.txt (HudSplitRules.h, read at start): from the virtual pad as L3 goes down
// (ViGEmGamepad.cpp). Writes the UI passes from 3 s before the press to 5 s after it to
// hud_trace_<n>.log, from a thread of its own. Nothing without the file.
void OnTraceButton();

// Each image, from the present thread: what the hooks saw, once a second in the log, with the
// pairing of that image's copies.
void LogSecond(const Pair& pair, uint64_t presentFrame);

}  // namespace tsv::hudsplit
