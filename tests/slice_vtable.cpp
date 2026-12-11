// Part of slice_selftest: the device and pipeline-library slots the slice probe hooks
// (src/render/Slice.h slot::), checked against the Windows SDK's own C vtables.

#define CINTERFACE
#define COBJMACROS
#include <d3d12.h>

#include <cstddef>

#include "render/Slice.h"

namespace tsv::slice {

#define TSV_SLOT(vtbl, method) (offsetof(vtbl, method) / sizeof(void*))

static_assert(TSV_SLOT(ID3D12DeviceVtbl, CreateGraphicsPipelineState) ==
              slot::kCreateGraphicsPipelineState);
static_assert(TSV_SLOT(ID3D12DeviceVtbl, CreateRootSignature) == slot::kCreateRootSignature);
static_assert(TSV_SLOT(ID3D12Device1Vtbl, CreatePipelineLibrary) == slot::kCreatePipelineLibrary);
static_assert(TSV_SLOT(ID3D12Device2Vtbl, CreatePipelineState) == slot::kCreatePipelineState);
static_assert(TSV_SLOT(ID3D12PipelineLibraryVtbl, LoadGraphicsPipeline) ==
              slot::kLoadGraphicsPipeline);
static_assert(TSV_SLOT(ID3D12PipelineLibrary1Vtbl, LoadPipeline) == slot::kLoadPipeline);
// The older methods keep their slots in the newer interfaces' vtables.
static_assert(TSV_SLOT(ID3D12Device2Vtbl, CreateRootSignature) == slot::kCreateRootSignature);
static_assert(TSV_SLOT(ID3D12Device2Vtbl, CreatePipelineLibrary) == slot::kCreatePipelineLibrary);
static_assert(D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS == kFlagDenyGs);
static_assert(D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED == kFlagHeapIndexed);
static_assert(D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE == 0 &&
              D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS == 1 && D3D12_ROOT_PARAMETER_TYPE_CBV == 2 &&
              D3D12_ROOT_PARAMETER_TYPE_SRV == 3 && D3D12_ROOT_PARAMETER_TYPE_UAV == 4);
static_assert(D3D_ROOT_SIGNATURE_VERSION_1_0 == 1 && D3D_ROOT_SIGNATURE_VERSION_1_1 == 2);
static_assert(D3D_NAME_POSITION == 1 && D3D_NAME_CLIP_DISTANCE == 2);

int VtableChecks() {
    return 1;  // all of the above are compile-time checks
}

}  // namespace tsv::slice
