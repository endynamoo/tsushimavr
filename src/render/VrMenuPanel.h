#pragma once

#include <d3d12.h>

// Draws the VR menu's panel (game/VrMenu.h, docs/VR-MENU.md) over an eye's image: a
// world-fixed quad whose corners come in clip space, one page of render/VrMenuImage.h (the
// motion controls guide's tabs, or "Settings (coming)"), and the chosen tab lit. Its own
// pipeline (shaders/vr_menu.hlsl), made on the XR thread the first time the menu opens, not
// at the start (no_vr_menu_pipeline.txt leaves it out); no depth, on top of everything.
namespace tsv::vrmenupanel {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The pipeline for render targets of `format`, and the pages in a buffer the shader reads.
// Call it and Draw on one thread.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

// `corners`: top left, top right, bottom left, bottom right, clip space (x, y, z, w).
// `alpha` 0 to 1, `page` the tab (0 to vrmenuimage::kPages - 1). The render target, viewport
// and scissor have to be set already. Changes the root signature, the pipeline and the
// topology.
void Draw(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha, int page);

bool Ready();
void Stop();

}  // namespace tsv::vrmenupanel
