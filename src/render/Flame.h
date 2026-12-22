#pragma once

#include <d3d12.h>

#include "render/FlameMath.h"
#include "render/FxDepth.h"

// Draws the mod's fire (FlameMath.h: Chi-Homura's, Onibi's, the Spirit school's) over an image. It
// has its own pipeline and adds light; with the game's depth for the image (render/FxDepth.h) it is
// hidden behind the game's nearer surfaces, softly, and lights the surfaces round it. In the headset,
// over the world and under the HUD; in the window for recordings (window_sparks.txt).
namespace tsv::flame {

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

    // The render target, viewport and scissor have to be set already; `width` and `height` the
    // render target's (where the depth is read). Changes the root signature, the pipeline, the
    // descriptor heap and the topology.
    void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width = 0, uint32_t height = 0,
              const fxdepth::Input* depth = nullptr);

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    fxdepth::Views views_;
};

// The headset's own.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width = 0, uint32_t height = 0,
          const fxdepth::Input* depth = nullptr);
void Stop();

// Whether the headset's pipeline was made (any thread).
bool Ready();

}  // namespace tsv::flame
