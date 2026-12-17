#pragma once

#include <d3d12.h>

#include <cstdint>

#include "render/PaperMath.h"

// Draws Gofu's paper talismans (PaperMath.h has what and why; shaders/paper.hlsl) over an image, with
// its own pipeline, far to near, hidden by the game's surfaces in front of them where the game's
// depth is known: in the headset over each eye's image (real or made), under the HUD, and in the
// window for recordings (window_sparks.txt), as the fire is.
namespace tsv::paper {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The game's depth of the image drawn over (game_depth.txt; render/GameDepth.h Params), or none.
struct DepthInput {
    ID3D12Resource* texture = nullptr;
    float params[4] = {};  // x, y, z; w (the caller's bias) only says whether it may be used (kOff)
    float movedX = 0.0f;   // a made frame: read it this many target pixels back
    float movedY = 0.0f;
};

// For one device, format and thread. Two of them do not share anything.
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipeline for render targets of `format` (an sRGB one blends in linear light).
    // `mark`: the letter, kMark x kMark (PaperMath.h FitMark), copied; nullptr: none (the paper with
    // its lines and seal).
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, const uint8_t* mark, Error* error);

    // Over the render target, viewport and scissor set already (`width` x `height` the target's).
    // Changes the root signature, the pipeline, the descriptor heaps and the topology. Returns how
    // many sheets.
    int Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
             const DepthInput* depth);

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);

    ID3D12Device* device_ = nullptr;
    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    ID3D12Resource* letter_ = nullptr;
    ID3D12DescriptorHeap* srvHeap_ = nullptr;
    UINT srvSize_ = 0;
    uint32_t srvNext_ = 0;
    float power_ = 1.0f;
    bool marked_ = false;
};

// The headset's own.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, const uint8_t* mark, Error* error);
int Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height, const DepthInput* depth);
void Stop();

// Whether the headset's pipeline was made (any thread): else Gofu shows its lights.
bool Ready();

// The letter the headset's was made with, for the window's painter; nullptr: none.
const uint8_t* Mark();

}  // namespace tsv::paper
