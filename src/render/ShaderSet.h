#pragma once

// The mod's own shaders (shaders/*.hlsl), built with the mod to DXIL (shader model 6.0) by the
// Windows SDK's dxc, the way the game's own shaders reach the drivers. The HLSL is kept too,
// to compile to DXBC (shader model 5.0) at run time: with dxbc_shaders.txt in the game folder,
// or when a device refuses the DXIL pipeline.
//
// Why: a tester's NVIDIA driver (617.42, RTX 5070 Ti, 2026-12-03) overflowed the stack of its
// shader compiler's thread (nvgpucomp64.dll) compiling the mod's DXBC shaders, twice: just
// after the blit pipeline, and in the highlight's or the sparks'. Only the mod's shaders were
// DXBC; all of the game's are DXIL. It overflowed again on the DXIL (build 9a1418d), so the
// shaders are now straight code: no loops over dynamically indexed constants, no branches
// and no discard (see shaders/highlight.hlsl), and the mod makes its pipelines one at a
// time after the headset shows the game, not while OpenXR is set up (HeadTracking.cpp).

#include <d3d12.h>

namespace tsv::shaders {

enum class Kind { Dxil, Dxbc };
const char* KindName(Kind kind);  // "DXIL (SM 6.0)" or "DXBC (SM 5.0)"

// Whether the build has DXIL for `name` (xr_blit, xr_blit_debug, xr_panel, highlight, sparks, vignette,
// gadget_mesh, hud, title_grade).
bool HasDxil(const char* name);
// Whether `name`'s DXIL is a container with a DXIL part and a validator's hash (a device
// refuses unsigned DXIL).
bool DxilSigned(const char* name);
// dxbc_shaders.txt in the game's folder (read once).
bool PreferDxbc();

// Creates the pipeline in `desc`, whose VS and PS are set here from `name`'s VSMain and
// PSMain: DXIL first (unless PreferDxbc, or there is none), then DXBC if the device refused
// it. `used` says which one it is; `step` the step that failed ("vertex shader",
// "pixel shader" or "pipeline").
HRESULT CreatePipeline(ID3D12Device* device, D3D12_GRAPHICS_PIPELINE_STATE_DESC desc,
                       const char* name, ID3D12PipelineState** out, Kind* used = nullptr,
                       const char** step = nullptr);
// The same, with one kind only (the self-tests check both).
HRESULT CreatePipelineAs(ID3D12Device* device, D3D12_GRAPHICS_PIPELINE_STATE_DESC desc,
                         const char* name, Kind kind, ID3D12PipelineState** out,
                         const char** step = nullptr);

}  // namespace tsv::shaders
