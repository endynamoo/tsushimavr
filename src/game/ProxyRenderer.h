#pragma once

#include <d3d12.h>
#include <cstdint>
#include <string>

namespace tsv::proxyrender {

// Polls proxy_body.txt / proxy_render.txt beside the game exe. Missing files
// mean off; a file containing 0/off/false/no means off. Cached for 1 s.
bool Enabled(const std::wstring& exeDir);

// Uploads the parsed proxy rest mesh into a dynamic vertex buffer and creates
// the proxy root signature/PSO. Returns false and leaves rendering disabled on
// any failure. Independent of MeshRenderer's OBJ pipeline.
bool Initialize(ID3D12Device* device, DXGI_FORMAT rtvFormat, const std::wstring& exeDir);

// Draws the rest pose in world space for one eye. worldAnchor is the body origin
// (feet) in metres; nullptr places the body 1.5 m ahead and 1.6 m below the eye,
// facing the viewer. The PSO has depth disabled and cull none (debug overlay).
void Draw(ID3D12GraphicsCommandList* list, const float cameraPosition[3],
          const float cameraOrientation[4], float tanLeft, float tanRight,
          float tanDown, float tanUp, uint32_t width, uint32_t height,
          const float worldAnchor[3] = nullptr);

void Stop();

}  // namespace tsv::proxyrender
