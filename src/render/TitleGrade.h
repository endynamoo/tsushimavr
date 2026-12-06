#pragma once

#include <d3d12.h>

#include "game/TitleBackground.h"

// The title menu's background in the Legends red (title_background.txt; game/TitleBackground.h,
// docs/MAIN-MENU.md "The Legends background"): the game's image drawn again over the headset's
// eye, through shaders/title_grade.hlsl, while the title world is loaded. Its own pipeline,
// made right after the blit (HeadTracking.cpp MakePipelines) when the grade is wanted;
// no_title_grade_pipeline.txt keeps it from being made (the title is then the game's).
namespace tsv::titlegrade {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// Creates the pipeline for render targets of `format`.
bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
bool Ready();

// The render target, viewport and scissor have to be set already, and the shader-visible
// heap that holds `image` (the game's image, a texture SRV) bound with SetDescriptorHeaps.
// Changes the root signature, the pipeline and the topology. Draws nothing when the
// pipeline is not made.
void Draw(ID3D12GraphicsCommandList* list, D3D12_GPU_DESCRIPTOR_HANDLE image,
          const titlebg::GradeConstants& constants);

// The GPU must not be using it.
void Stop();

}  // namespace tsv::titlegrade
