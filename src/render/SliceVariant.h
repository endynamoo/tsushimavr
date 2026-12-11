#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>
#include <vector>

#include "render/SliceCut.h"

// Mesh slicing, stage 1 (docs/MESH-SLICING.md): the D3D12 side that needs no game, so the
// software device in tests/slice_gs_selftest.cpp runs it as the game will.
//   - AppendCutConstants: a root signature blob with one more parameter, 4 root constants for
//     the GS at the end (b0 of space kCutSpace, GS visibility), the GS allowed root access. The
//     game's own parameter indices do not move.
//   - Capture: a deep copy of a graphics pipeline's description (shaders, input layout, root
//     signature held), from CreateGraphicsPipelineState's description or a pipeline stream,
//     taken when the game makes it (it is gone after the call).
//   - CompileGs: the GS for a VS output signature (SliceCut.h GsSource): fxc for a DXBC game,
//     dxcompiler.dll (when it is in the game's folder or on the search path) for DXIL.
//   - BuildVariant: the captured pipeline plus the GS, a new PSO.
// Creation-time and worker-thread code only; never called from a draw.
namespace tsv::slicevariant {

// The cut's root constants appended to a serialized root signature. False (and `why`) leaves
// the game's blob as it was. `info` is the original's (Slice.h ParseRootSignature).
bool AppendCutConstants(const void* blob, size_t size, const slice::RootSigInfo& info,
                        ID3DBlob** out, uint32_t* param, std::string* why);

struct Captured;  // owns every byte its description points to

// From a graphics description or a pipeline stream (a stream with subobjects a graphics
// description cannot hold is refused). nullptr and `*why` (a static text) when refused: no
// VS, a GS or tessellation already, stream output, not triangles, or a VS output signature the
// GS cannot take (SliceCut.h GsRefusal). The caller owns the result (Release). Raw pointers and
// static texts, so a caller may wrap the call in a structured-exception guard.
const Captured* CaptureGraphics(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, const char** why);
const Captured* CaptureStream(const D3D12_PIPELINE_STATE_STREAM_DESC& desc, const char** why);
void Release(const Captured* c);
// The captured VS's container and outputs.
const slice::ShaderInfo& VsOf(const Captured& c);
// Bytes held (for the capture's budget).
size_t BytesOf(const Captured& c);

// `dir`: where to look for dxcompiler.dll and dxil.dll first (the game's folder), and where a
// GS's HLSL is written when it cannot be compiled (slice_gs_<hash>.hlsl), for an offline build.
bool CompileGs(const slice::ShaderInfo& vs, bool linkTest, const std::wstring& dir,
               std::vector<uint8_t>* out, std::string* why);

// The captured pipeline with the GS. `why` gets the HRESULT on a failure.
bool BuildVariant(ID3D12Device* device, const Captured& c, const std::vector<uint8_t>& gs,
                  ID3D12PipelineState** out, std::string* why);

}  // namespace tsv::slicevariant
