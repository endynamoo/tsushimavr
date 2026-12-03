#pragma once

#include <d3d12.h>

#include "render/GadgetMeshData.h"

// Draws the torso gadgets' meshes (render/GadgetMeshData.h) over an image, like the scabbard's
// highlight: its own pipeline, no depth (a face turned away is see-through), on top of the
// game's image. Shaders: shaders/gadget_mesh.hlsl.
namespace tsv::gadgetmesh {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// Creates the pipeline and the meshes' vertex buffer for render targets of `format`. Call it
// and Draw on one thread. `directory` (the game's, may be empty): its assets\gadget_models.bin
// replaces the shapes it has with the game's own models. `fromGame`: how many it replaced.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                const wchar_t* directory = nullptr, int* fromGame = nullptr);
bool Ready();

// The render target, viewport and scissor have to be set already. Changes the root signature,
// the pipeline, the topology and the vertex buffer.
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown);

void Stop();

}  // namespace tsv::gadgetmesh
