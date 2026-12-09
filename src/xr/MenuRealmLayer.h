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

#include "render/MenuRealm.h"

// The realm behind the VR main menu (render/MenuRealm.h, shaders/menu_realm.hlsl): a projection
// layer of its own, one swapchain an eye, drawn where the seamless boot sent its black quad.
// The pipeline is made right after the blit (HeadTracking.cpp MakePipelines, "menu_realm";
// no_menu_realm_pipeline.txt and safe mode leave it out, and the black stays). XR thread only.
namespace tsv::xr::menurealmlayer {

// After the session: what it needs; the swapchains are made at the first Draw.
void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          uint32_t eyeWidth, uint32_t eyeHeight);

// The pipeline (MakePipelines). True when it is made.
bool MakePipeline();
bool Ready();

// Draws both eyes from `views` (located in `space`) and fills the projection layer. False when
// it is not drawn (not ready, a swapchain failed): the caller sends the black quad.
bool Draw(const XrView views[2], XrSpace space, float floorY, const menurealm::Anchor& anchor, float time,
          float glow, XrCompositionLayerProjection* layer, XrCompositionLayerProjectionView projected[2]);

void Destroy();

}  // namespace tsv::xr::menurealmlayer
