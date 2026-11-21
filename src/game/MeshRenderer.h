#pragma once

#include <d3d12.h>
#include <string>
#include <cstdint>

namespace tsv::mesh {

// Loads jin_body.obj beside the game exe and creates GPU buffers/pipeline.
// Returns false (and leaves rendering disabled) on any failure.
bool Initialize(ID3D12Device* device, DXGI_FORMAT rtvFormat, const std::wstring& directory);

// Draws the static Jin body in front of the current view.
void Draw(ID3D12GraphicsCommandList* list, const float cameraPosition[3],
          const float cameraOrientation[4], float tanLeft, float tanRight,
          float tanDown, float tanUp, uint32_t width, uint32_t height);

}  // namespace tsv::mesh
