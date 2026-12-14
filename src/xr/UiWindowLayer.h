#pragma once

#ifndef XR_USE_PLATFORM_D3D12
#define XR_USE_PLATFORM_D3D12
#endif
#ifndef XR_USE_GRAPHICS_API_D3D12
#define XR_USE_GRAPHICS_API_D3D12
#endif
#include <windows.h>
#include <d3d12.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <string>

#include "render/UiTexture.h"
#include "xr/HudLayout.h"
#include "xr/UiWindow.h"

// The VR UI window (ui_window.txt, xr/UiWindow.h says what and where): the game's UI (the
// capture's two textures, render/UiWindowShared.h) drawn once a frame into a swapchain of its own
// at the UI's own shape, premultiplied, and sent as a layer of its own: over the floating screen
// on the screen's own cylinder (a menu, the map, a load, a cutscene), or as the HUD band and the
// subtitles' strip in play. Made the first time it is shown; without ui_window.txt nothing of it
// is made. All of it runs on the headset's render thread.
namespace tsv::xr::uiwindowlayer {

// What to draw this frame: the capture's textures (black and white; white null for one
// texture), their format, and what is on them. Both null with the stub.
struct Source {
    ID3D12Resource* black = nullptr;
    ID3D12Resource* white = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    uitex::Meta meta;
};

// After the session: what it needs to make itself later.
void Init(ID3D12Device* device, XrSession session, DXGI_FORMAT format, const std::wstring& dir);

// ui_window.txt, looked at once a second (read again when it changes; logged).
bool Enabled();
const uiwindow::Settings& CurrentSettings();

// The mode for this frame, from what the XR thread knows before it records the headset's frame
// (logged when it changes, with its reason). Kept for Record and the layers.
uiwindow::Mode Decide(const uiwindow::Inputs& in);
uiwindow::Mode CurrentMode();

// While the headset's frame is recorded: the source into the window's image, for the mode Decide
// gave. The list's root signature, pipeline, viewport, scissor and render target are changed; its
// descriptor heap is set back to `heap` (the caller's). Then Release() after the list ran,
// whether or not anything was drawn.
bool Record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap, const Source& source);
void Release();

// A menu: the floating screen's layer for this frame (a quad or a cylinder, as ScreenLayer made
// it) again, with the window's image, so the UI lies exactly over its backdrop. Null when Record
// drew no menu. `quad` and `cylinder` must live until xrEndFrame.
const XrCompositionLayerBaseHeader* MenuLayer(const XrCompositionLayerBaseHeader* screen,
                                              XrCompositionLayerQuad* quad,
                                              XrCompositionLayerCylinderKHR* cylinder);

// In play: the HUD band and the subtitles' strip, if Record drew them: head is the point between
// the eyes and headOrientation the head's (x, y, z, w), both in `space`; recenters the recenter's
// count; hudSettings hud.txt's numbers (the band follows as the HUD's quads do). Fills `out` with
// up to `room` layers (in `quads`) and returns how many (0 to 2). Call it every frame (with room 0
// when not shown): the band comes back in front when it shows again.
uint32_t HudLayers(XrSpace space, const float head[3], const float headOrientation[4], uint64_t recenters,
                   const hud::Settings& hudSettings, XrCompositionLayerQuad quads[2],
                   const XrCompositionLayerBaseHeader** out, uint32_t room);

void Destroy();

}  // namespace tsv::xr::uiwindowlayer
