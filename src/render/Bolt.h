#pragma once

#include <d3d12.h>

#include "render/BoltMath.h"

// Draws Ikazuchi's lightning (BoltMath.h) over an image. It has its own pipeline, adds light, and
// does not use depth (as the sparks and the fire): in the headset, over the world and under the HUD.
namespace tsv::bolt {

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
    // signature, the pipeline and the topology. Returns the draws made (for the log).
    int Draw(ID3D12GraphicsCommandList* list, const Shown& shown) const;

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
};

// The headset's own.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
int Draw(ID3D12GraphicsCommandList* list, const Shown& shown);
void Stop();

// Whether the headset's pipeline was made (any thread).
bool Ready();

}  // namespace tsv::bolt
