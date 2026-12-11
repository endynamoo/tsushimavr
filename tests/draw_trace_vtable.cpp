// Part of draw_trace_selftest: the trace's vtable slots and the state, layout and format numbers
// it names (src/platform/DrawTraceFormat.h, src/render/GameDepth.h), checked against the
// Windows SDK's own headers. Built as C interfaces, so the SDK's vtable structs exist and
// offsetof gives each method's slot.

#define CINTERFACE
#define COBJMACROS
#include <d3d12.h>
#include <dxgiformat.h>

#include <cstddef>

#include "platform/DrawTraceFormat.h"
#include "render/GameDepth.h"

namespace tsv::drawtrace {

#define TSV_SLOT(vtbl, method) (offsetof(vtbl, method) / sizeof(void*))

static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, Close) == slot::kClose);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, Reset) == slot::kReset);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, DrawInstanced) == slot::kDrawInstanced);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, DrawIndexedInstanced) ==
              slot::kDrawIndexedInstanced);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, CopyTextureRegion) ==
              slot::kCopyTextureRegion);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, CopyResource) == slot::kCopyResource);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, RSSetViewports) == slot::kRSSetViewports);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetPipelineState) ==
              slot::kSetPipelineState);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, ResourceBarrier) == slot::kResourceBarrier);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, ExecuteBundle) == slot::kExecuteBundle);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRootSignature) ==
              slot::kSetGraphicsRootSignature);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRootDescriptorTable) ==
              slot::kSetGraphicsRootDescriptorTable);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRoot32BitConstant) ==
              slot::kSetGraphicsRoot32BitConstant);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRoot32BitConstants) ==
              slot::kSetGraphicsRoot32BitConstants);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRootConstantBufferView) ==
              slot::kSetGraphicsRootConstantBufferView);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRootShaderResourceView) ==
              slot::kSetGraphicsRootShaderResourceView);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetGraphicsRootUnorderedAccessView) ==
              slot::kSetGraphicsRootUnorderedAccessView);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, IASetIndexBuffer) ==
              slot::kIASetIndexBuffer);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, OMSetRenderTargets) ==
              slot::kOMSetRenderTargets);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, ClearDepthStencilView) ==
              slot::kClearDepthStencilView);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, DiscardResource) == slot::kDiscardResource);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, SetMarker) == slot::kSetMarker);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, BeginEvent) == slot::kBeginEvent);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, EndEvent) == slot::kEndEvent);
static_assert(TSV_SLOT(ID3D12GraphicsCommandListVtbl, ExecuteIndirect) == slot::kExecuteIndirect);
static_assert(TSV_SLOT(ID3D12GraphicsCommandList7Vtbl, Barrier) == slot::kBarrier7);
// The older methods keep their slots in the newest list's vtable.
static_assert(TSV_SLOT(ID3D12GraphicsCommandList7Vtbl, ResourceBarrier) == slot::kResourceBarrier);

static_assert(D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES == kAllSubresources);
static_assert(D3D12_RESOURCE_STATE_DEPTH_WRITE == 0x10 && D3D12_RESOURCE_STATE_DEPTH_READ == 0x20);
static_assert(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE == 0x80);
static_assert(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE == 0x40);
static_assert(D3D12_RESOURCE_STATE_COPY_SOURCE == 0x800 && D3D12_RESOURCE_STATE_COPY_DEST == 0x400);
static_assert(D3D12_RESOURCE_STATE_GENERIC_READ == 0xAC3);
static_assert(D3D12_RESOURCE_BARRIER_TYPE_TRANSITION == 0 && D3D12_RESOURCE_BARRIER_TYPE_ALIASING == 1 &&
              D3D12_RESOURCE_BARRIER_TYPE_UAV == 2);
static_assert(D3D12_RESOURCE_BARRIER_FLAG_BEGIN_ONLY == 1 && D3D12_RESOURCE_BARRIER_FLAG_END_ONLY == 2);
static_assert(D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE == 4 &&
              D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_READ == 5 &&
              D3D12_BARRIER_LAYOUT_SHADER_RESOURCE == 6 && D3D12_BARRIER_LAYOUT_COPY_SOURCE == 7 &&
              D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON == 18 &&
              D3D12_BARRIER_LAYOUT_COMPUTE_QUEUE_COPY_DEST == 29);

static_assert(DXGI_FORMAT_R32G8X24_TYPELESS == 19 && DXGI_FORMAT_D32_FLOAT_S8X24_UINT == 20 &&
              DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS == 21);
static_assert(DXGI_FORMAT_R32_TYPELESS == 39 && DXGI_FORMAT_D32_FLOAT == 40 &&
              DXGI_FORMAT_R32_FLOAT == 41);
static_assert(gamedepth::kR32Typeless == DXGI_FORMAT_R32_TYPELESS &&
              gamedepth::kR32Float == DXGI_FORMAT_R32_FLOAT &&
              gamedepth::kD32Float == DXGI_FORMAT_D32_FLOAT &&
              gamedepth::kD32FloatS8 == DXGI_FORMAT_D32_FLOAT_S8X24_UINT &&
              gamedepth::kR32G8X24Typeless == DXGI_FORMAT_R32G8X24_TYPELESS &&
              gamedepth::kR32FloatX8X24 == DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS);

int VtableChecks() {
    return 1;  // all of the above are compile-time checks
}

}  // namespace tsv::drawtrace
