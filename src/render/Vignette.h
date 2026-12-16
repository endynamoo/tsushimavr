#pragma once

#include <d3d12.h>

#include "xr/Comfort.h"

// The comfort vignette (comfort_vignette.txt, snap_fade.txt; docs/COMFORT.md): black with
// alpha over the game's image in the headset, darker toward the edges (shaders/vignette.hlsl).
// The combat sting (docs/COMBAT-ENTRY-FX.md) draws through it too. Its own pipeline, made
// lazily with the other overlays (HeadTracking.cpp MakePipelines); no_vignette_pipeline.txt
// keeps it from being made.
namespace tsv::vignette {

// The root constants the shader takes: the frustum, the shape, the sting and its tint, then the
// peripheral cues (xr/PeripheralCues.h): their ring, the low band, four lobes of 8 and the insets.
// The root signature allows 64.
inline constexpr unsigned kConstants = 60;

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The tangents of the image's edges from straight ahead, as XrFovf's angles give them:
// tan(angleLeft) and tan(angleDown) are below 0.
struct Frustum {
    float left = -1.0f;
    float right = 1.0f;
    float up = 1.0f;
    float down = -1.0f;
};

// Creates the pipeline for render targets of `format`.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
bool Ready();

// The render target, viewport and scissor have to be set already. Changes the root
// signature, the pipeline and the topology. Draws nothing when `shape.draw` is false or the
// pipeline is not made.
void Draw(ID3D12GraphicsCommandList* list, const Frustum& frustum, const comfort::Shape& shape);

// The GPU must not be using it.
void Stop();

}  // namespace tsv::vignette
