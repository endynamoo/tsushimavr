#pragma once

#include <d3d12.h>

#include "render/SparkMath.h"

// Draws the sparks of a block over an image. It has its own pipeline, adds light, and does
// not use depth. In the headset, and for recordings also in the game's window
// (window_sparks.txt, see FrameCapture.cpp).
namespace tsv::sparks {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// For one device, format and thread. Two of them do not share anything.
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipeline for render targets of `format`.
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

    // The render target, viewport and scissor have to be set already. Changes the root
    // signature, the pipeline and the topology.
    void Draw(ID3D12GraphicsCommandList* list, const Shown& shown) const;

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
};

// The headset's own.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown);
void Stop();

}  // namespace tsv::sparks
