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

// One set of meshes and a pipeline, for render targets of one format: the headset's (the free
// functions below) and the window's for recordings (render/FrameCapture.cpp).
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipeline and the meshes' vertex buffer for render targets of `format`. Call
    // it and Draw on one thread. `directory` (the game's, may be empty): its
    // assets/gadget_models.bin replaces the shapes it has with the game's own models.
    // `fromGame`: how many it replaced.
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                    const wchar_t* directory = nullptr, int* fromGame = nullptr);
    bool Ready() const { return pso_ != nullptr; }

    // The viewport and scissor have to be set already; `target` (width x height) is the
    // render target, set again afterwards without depth. The meshes have a depth buffer of
    // their own (cleared here), so a part behind another is hidden; the image is under them
    // all. Changes the root signature, the pipeline, the topology and the vertex buffer.
    void Draw(ID3D12GraphicsCommandList* list, const Shown& shown,
              D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width, uint32_t height);

    // The GPU must not be using it.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);
    bool Depth(uint32_t width, uint32_t height);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    ID3D12Resource* vertices_ = nullptr;
    D3D12_VERTEX_BUFFER_VIEW view_{};
    Range ranges_[kShapes];
    ID3D12Device* device_ = nullptr;
    ID3D12Resource* depth_ = nullptr;
    ID3D12DescriptorHeap* dsvHeap_ = nullptr;
    uint32_t depthWidth_ = 0, depthHeight_ = 0;
};

// The headset's painter.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                const wchar_t* directory = nullptr, int* fromGame = nullptr);
bool Ready();
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
          uint32_t width, uint32_t height);
void Stop();

}  // namespace tsv::gadgetmesh
