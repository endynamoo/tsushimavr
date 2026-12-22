#pragma once

// xr_capture.txt's drawing (xr/XrCapture.cpp, docs/XR-CAPTURE.md): the pipeline of
// shaders/xr_capture.hlsl, and one layer's draw. Apart from the capture's OpenXR and threads so the
// software device can draw it in xr_capture_draw_selftest.

#include <d3d12.h>

#include "render/ShaderSet.h"
#include "xr/XrCaptureMath.h"

namespace tsv::xrcapturedraw {

// The recording's image: sRGB BGRA (sampled and blended in linear, stored as ffmpeg's bgra).
constexpr DXGI_FORMAT kTargetFormat = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;

struct Pipeline {
    ID3D12RootSignature* root = nullptr;
    ID3D12PipelineState* pso = nullptr;
    shaders::Kind kind = shaders::Kind::Dxil;
};

// Root: the 32 constants (b0), one SRV table (t0), a linear clamp sampler (s0). Blend: premultiplied
// over (ONE, INV_SRC_ALPHA). `step` and the result say what failed. `only` (the selftest's): that
// kind of shader alone.
HRESULT Create(ID3D12Device* device, DXGI_FORMAT target, Pipeline* out, const char** step,
               const shaders::Kind* only = nullptr);
void Release(Pipeline* p);

// One layer over the target already bound (its viewport set): a full-screen triangle.
void Draw(ID3D12GraphicsCommandList* list, const Pipeline& p, const xr::xrcap::Constants& constants,
          D3D12_GPU_DESCRIPTOR_HANDLE texture);

}  // namespace tsv::xrcapturedraw
