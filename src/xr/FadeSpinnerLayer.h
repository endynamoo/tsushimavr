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
#include <string>

// The loading circle over the mod's black (xr/FadeSpinner.h says what and when): one quad layer
// fixed to the head, its atlas drawn on the CPU once and copied into every image of its
// swapchain when it is made; each frame only picks the tile and the roll. The XR thread only.
namespace tsv::xr::fadespinnerlayer {

// The XR frame's step: `black` the mod's loading black now (0..1, fade::ToBlack and the seamless
// boot's black; 0 under the menu realm). Makes the layer the first time it is needed (a few ms,
// once). Fills `quad` and returns it while the circle shows, else nullptr. `dir`: the game
// folder (no_fade_spinner.txt, looked at once a second).
const XrCompositionLayerBaseHeader* Frame(XrSession session, ID3D12Device* device,
                                          ID3D12CommandQueue* queue, DXGI_FORMAT format,
                                          const std::wstring& dir, float black,
                                          XrCompositionLayerQuad* quad);

// Before the session goes.
void Destroy();

}  // namespace tsv::xr::fadespinnerlayer
