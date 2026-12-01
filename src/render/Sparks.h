#pragma once

#include <d3d12.h>

#include "render/SparkMath.h"

// Draws the sparks of a block over an image. It has its own pipeline, adds light, and does
// not use depth. Like the highlight, it is only in the headset.
namespace tsv::sparks {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// Creates the pipeline for render targets of `format`. Call it and Draw on one thread.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

// The render target, viewport and scissor have to be set already. Changes the root
// signature, the pipeline and the topology.
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown);

void Stop();

}  // namespace tsv::sparks
