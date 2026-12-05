#pragma once

#include <d3d12.h>

// Draws the cutscene skip's ring (game/CutsceneSkip.h, docs/CUTSCENE-SKIP.md) over an eye's
// image: a quad whose corners come in clip space, with the ring that fills as A is held and
// the label "Skipping cutscene" (render/SkipRingImage.h). The same pipeline dims the whole
// image while the skip runs. Its own pipeline (shaders/skip_ring.hlsl), made with the other
// overlays after the headset shows the game (no_skip_ring_pipeline.txt leaves it out); no
// depth, on top of everything.
namespace tsv::skipring {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The pipeline for render targets of `format`, and the label in a buffer the shader reads.
// Call it and Draw on one thread.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

// `corners`: top left, top right, bottom left, bottom right, clip space (x, y, z, w).
// `alpha` 0 to 1, `fill` the ring 0 to 1, `skipping` once the skip runs. The render target,
// viewport and scissor have to be set already. Changes the root signature, the pipeline and
// the topology.
void Draw(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha, float fill,
          bool skipping);

// The whole image darkened by `alpha` (0 to 1) of 70%.
void Dim(ID3D12GraphicsCommandList* list, float alpha);

bool Ready();
void Stop();

}  // namespace tsv::skipring
