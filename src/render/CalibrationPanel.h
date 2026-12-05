#pragma once

#include <d3d12.h>

// Draws the calibration prompt's panel (game/CalibrationPrompt.h) over an eye's image: a
// world-fixed quad whose corners come in clip space, its text and T-pose figure from
// render/CalibrationPromptImage.h, and the hold's progress bar. Its own pipeline
// (shaders/calibration_panel.hlsl), made with the other overlays after the headset shows the
// game (no_calibration_panel_pipeline.txt leaves it out); no depth, on top of everything.
namespace tsv::calpanel {

struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// The pipeline for render targets of `format`, and the mask in a buffer the shader reads.
// Call it and Draw on one thread.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);

// `corners`: top left, top right, bottom left, bottom right, clip space (x, y, z, w).
// `alpha` 0 to 1, `done` the "Done" half, `progress` the bar. The render target, viewport and
// scissor have to be set already. Changes the root signature, the pipeline and the topology.
void Draw(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha, bool done,
          float progress);

bool Ready();
void Stop();

}  // namespace tsv::calpanel
