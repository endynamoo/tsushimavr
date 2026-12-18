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

// The same over a `width` x `height` viewport at (0, 0) with the scissor cut to where the glow can
// light anything (glow::BoxOf), then the scissor put back to the whole width x height: a mark or a
// marker costs its own pixels, not a pass over the whole eye. Nothing drawn (and the scissor left
// alone) when it lights nothing in the image. The XR thread; a line once a minute says what it cost.
void DrawBoxed(ID3D12GraphicsCommandList* list, const glow::Glow& glow, uint32_t width, uint32_t height);

// Whether Initialize made the pipeline. On the thread of Initialize and Draw.
bool Ready();

void Stop();

}  // namespace tsv::highlight
