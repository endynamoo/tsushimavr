#pragma once

#include <d3d12.h>

#include "render/NativeStereo.h"
#include "render/ShaderSet.h"

// Draws one eye from the game's middle view and its depth (shaders/stereo_reproject.hlsl,
// render/NativeStereo.h, docs/NATIVE-STEREO.md). Used by the headset's thread only when
// native_stereo.txt is there; tests/stereo_reproject_selftest.cpp draws with it on the software
// device.
namespace tsv::stereoreproject {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;
    ~Painter() { Stop(); }

    // `format`: the eye targets'.
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
    bool Ready() const { return pso_ != nullptr; }

    // Tests: one kind of shader only.
    void OnlyShaders(shaders::Kind kind) {
        onlyKind_ = kind;
        onlyOne_ = true;
    }

    // Makes the views of a source image (any 4-channel colour format a shader reads) and its
    // depth (R32_TYPELESS or R32_FLOAT, from gamedepth::DepthCopy). Once per headset frame; the
    // GPU must be done with the previous frame's draws (the headset's thread waits for them).
    bool Bind(ID3D12Resource* colour, ID3D12Resource* depth);

    // Draws the eye into `target` (`width` x `height`, a render target) over its whole area: what
    // no cell covers is left as it was, so clear the target first. Sets the viewport, scissor,
    // root signature, heap and pipeline; the caller sets its own again after.
    void Draw(ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width,
              uint32_t height, const nativestereo::Constants& constants);

    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);
    bool Depth(uint32_t width, uint32_t height);

    ID3D12Device* device_ = nullptr;
    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    ID3D12DescriptorHeap* srvHeap_ = nullptr;  // colour, depth
    UINT srvSize_ = 0;
    bool bound_ = false;
    ID3D12Resource* depth_ = nullptr;  // the warp's own depth test
    ID3D12DescriptorHeap* dsvHeap_ = nullptr;
    uint32_t depthWidth_ = 0, depthHeight_ = 0;
    shaders::Kind onlyKind_ = shaders::Kind::Dxil;
    bool onlyOne_ = false;
};

// The headset's painter (one, on its thread).
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
bool Ready();
bool Bind(ID3D12Resource* colour, ID3D12Resource* depth);
void Draw(ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width,
          uint32_t height, const nativestereo::Constants& constants);

}  // namespace tsv::stereoreproject
