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

#include <cstdint>

// The VR main menu's panel and lasers as quad layers (built as xr/DebugPanelLayer.cpp is): the
// panel's pixels drawn on the CPU (game/VrMainMenuPanel.h) and copied into its swapchain after
// xrEndFrame when they changed; each laser a thin quad of one colour (a small swapchain written
// once). No pipeline: nothing is compiled. XR thread only.
namespace tsv::xr::menupanellayer {

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format);

// Makes the swapchains (once; false when they cannot be made: the caller lifts the menu).
bool Make();
// The canvas' byte order for the swapchain (B, G, R, A when true).
bool Bgra();

// After xrEndFrame: `pixels` (width x height, premultiplied) into the panel's swapchain.
// False when it was not sent (the last copy still running): again next frame.
bool Upload(const uint32_t* pixels, int width, int height);

// The quads for this frame (false: no image yet).
bool PanelQuad(XrSpace space, const float position[3], const float orientation[4], const float size[2],
               XrCompositionLayerQuad* quad);
bool LaserQuad(XrSpace space, const float position[3], const float orientation[4], const float size[2],
               XrCompositionLayerQuad* quad);

void Destroy();

}  // namespace tsv::xr::menupanellayer
