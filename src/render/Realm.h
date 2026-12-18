#pragma once

#include <d3d12.h>

#include <cstdint>

#include "render/RealmMath.h"

// Draws the Shura realm's look (RealmMath.h has what and why; shaders/realm.hlsl) over an image:
// the bound enemies marked in a stencil of its own, the world inked round them, their marks red
// where the game's depth is theirs, the onryō's own hands and blade dimmed, then the crows, leaves
// and smoke. In the headset over each eye's image (real or made), under the HUD; and in the window
// for recordings (window_sparks.txt), as the fire is.
namespace tsv::realm {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The game's depth of the image drawn over (game_depth.txt; render/GameDepth.h Params), or none.
struct DepthInput {
    ID3D12Resource* texture = nullptr;
    float params[4] = {};  // x, y, z, w: cm = x / (d * y + z); w kOff: not to be used
};

// What one draw did (the 10 s line).
struct Drawn {
    int marks = 0;    // capsules into the stencil
    int bodies = 0;   // enemies drawn red
    int dims = 0;     // the onryō's own, dimmed (0 or 1)
    int sprites = 0;
    bool depth = false;  // the game's depth cut the marks
    bool sun = false;    // the black sun drawn (ahead of the eye)
    bool ink = false;    // Sumigakure's ink, not Kanashibari's realm
};

// For one device, format and thread. Two of them do not share anything.
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipelines for render targets of `format` (an sRGB one blends in linear light).
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

    // Over `target` (`width` x `height`; its viewport and scissor set already). Binds its own stencil
    // and, after, `target` again without one. Changes the root signature, the pipeline, the heaps
    // and the topology. Nothing when `shown.strength` is 0 or the pipelines are not made.
    Drawn Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
               uint32_t width, uint32_t height, const DepthInput* depth);

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);
    bool Stencil(uint32_t width, uint32_t height);

    ID3D12Device* device_ = nullptr;
    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* mark_ = nullptr;
    ID3D12PipelineState* blend_ = nullptr;
    ID3D12PipelineState* boost_ = nullptr;
    ID3D12PipelineState* sprite_ = nullptr;
    ID3D12DescriptorHeap* dsvHeap_ = nullptr;
    ID3D12Resource* stencil_ = nullptr;
    uint32_t stencilWidth_ = 0, stencilHeight_ = 0;
    ID3D12DescriptorHeap* srvHeap_ = nullptr;
    UINT srvSize_ = 0;
    uint32_t srvNext_ = 0;
    float power_ = 1.0f;  // 2.2 for an sRGB target
};

// The headset's own.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
Drawn Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width,
           uint32_t height, const DepthInput* depth);
void Stop();

// Whether the headset's pipelines were made (any thread).
bool Ready();

}  // namespace tsv::realm
