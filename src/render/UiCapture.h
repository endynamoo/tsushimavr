#pragma once

// vr-ui-capture: the game's UI alone, into textures of the mod's own, for the VR window
// (render/UiWindowShared.h is what the window reads; render/UiCaptureRules.h says how and why).
//
// It runs only with ui_window.txt in the game folder at start (not shipped until seen in the
// headset); without the file nothing here runs and the HUD split works as before. It rides on the
// HUD split's hooks (render/HudSplit.cpp calls the On... functions below from its command list
// hooks), so no_hud_split.txt or no_floating_ui.txt leave it out as well.

#include <d3d12.h>

#include <cstdint>
#include <string>

namespace tsv::capture {
struct RenderedView;
}

namespace tsv::uicapture {

// Before the game's device is made (Probe.cpp, after hudsplit::Init). splitOn: the HUD split is.
void Init(const std::wstring& dir, bool splitOn);
// ui_window.txt was there at start and the split is on (the hooks are in), not turned off by a
// fault.
bool Working();
// fix/ui-window-handoff: the capture is off for the rest of the session (the window hides; the
// eyes and the floating screen get today's images), with the reason in one log line. From the
// present thread when the capture's copy of an image failed (render/CaptureRecovery.h).
void StandDown(const char* why);
// The extra command list slots the capture needs hooked (the viewports and scissors, at scale 2).
bool WantsViewportHooks();

// True while the capture records its own commands into a game list on this thread: the HUD
// split's hooks then only pass the call on.
bool Inside();

using List = ID3D12GraphicsCommandList;

// From the HUD split's hooks, on the thread recording `list`, after the game's own call:
// - a binding of the UI target with the UI depth (UiPassBind): the game's views are copied;
void OnUiBind(List* list, ID3D12Resource* target, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs,
              const D3D12_CPU_DESCRIPTOR_HANDLE* dsv);
// - any other binding on that list: its draws are not the UI's (until the UI target is bound again);
void OnOtherBind(List* list);
// - a clear of the UI depth (UiDepthClear), repeated on the mod's own depth-stencils;
void OnUiDepthClear(List* list, D3D12_CLEAR_FLAGS flags, float depth, uint8_t stencil);
// - each draw: drawn again into the mod's two targets while the UI target is bound;
void AfterDraw(List* list, UINT a, UINT b, UINT c, INT d, UINT e, bool indexed);
void AfterIndirect(List* list, ID3D12CommandSignature* signature, UINT maxCount,
                   ID3D12Resource* arguments, UINT64 argumentOffset, ID3D12Resource* countBuffer,
                   UINT64 countOffset);
// - the viewports and scissors the list sets (kept for scale 2);
void OnViewports(List* list, UINT count, const D3D12_VIEWPORT* viewports);
void OnScissors(List* list, UINT count, const D3D12_RECT* rects);
// - the end of the UI pass: a barrier on `target` (before the game's barrier), or the list's
//   Close (target null; before the game's Close). Its entry is then done.
void OnPassEnd(List* list, ID3D12Resource* target);
// - the list's Reset: an unfinished pass is dropped.
void OnReset(List* list);

// Present thread (FrameCapture.cpp Submit), each image: whether a capture is there for the image
// presented as presentFrame (for its clean world), and, after the slot's work is on the present
// queue, its publication for the window (a fence on that queue says when the GPU has drawn it).
bool HaveForPresent(uint64_t presentFrame);
bool MenusInWindow();
void Publish(ID3D12CommandQueue* presentQueue, uint64_t presentFrame,
             const capture::RenderedView& view);

}  // namespace tsv::uicapture
