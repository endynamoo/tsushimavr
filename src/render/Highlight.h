#pragma once

#include <d3d12.h>

#include "render/GlowMath.h"

// Draws the scabbard's orange highlight over an image. It has its own pipeline and does
// not use depth, so it also shows through whatever is in front of the scabbard.
namespace tsv::highlight {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// Creates the pipeline for render targets of `format`. Call it and Draw on one thread.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

// The render target, viewport and scissor have to be set already. Changes the root
// signature, the pipeline and the topology.
void Draw(ID3D12GraphicsCommandList* list, const glow::Glow& glow);

// Whether Initialize made the pipeline. On the thread of Initialize and Draw.
bool Ready();

void Stop();

}  // namespace tsv::highlight
