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

#include "xr/VrUi.h"

// R7 of the VR UI rework (vr_ui.txt `wrist`, docs/VR-UI-REWORK.md): health and Resolve on the
// back of the left wrist. A quad of its own (xr/Wrist.h draws its picture on the CPU), copied into
// its swapchain when the values change; shown while the wrist is glanced at
// (xr/VrUi.h Glanced). The XR thread only.
namespace tsv::xr::wristlayer {

// After the session (with the HUD's layer): keeps what it needs; the swapchain is made the first
// time the wrist has something to show. Not in safe mode.
void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format);

// Each frame in play, before its quad is asked: the values (`on`: vr_ui.txt's wrist is on); the
// picture is drawn and copied when they changed (at most 5 times a second).
void Update(bool on, const vrui::Vitals& vitals);

// The quad for this frame at `pose`, if there is a picture. False: nothing to show.
bool Layer(XrSpace space, const vrui::WristPose& pose, XrCompositionLayerQuad* quad);

void Destroy();

}  // namespace tsv::xr::wristlayer
