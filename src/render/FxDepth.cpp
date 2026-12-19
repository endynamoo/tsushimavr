#include "render/FxDepth.h"

namespace tsv::fxdepth {
namespace {

constexpr DXGI_FORMAT kView = DXGI_FORMAT_R32_FLOAT;  // the game's depth copy, read as a float

}  // namespace

HRESULT MakeRoot(ID3D12Device* device, UINT constants, ID3D12RootSignature** out) {
    *out = nullptr;
    if (!device || constants == 0 || constants > 63) return E_INVALIDARG;
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    D3D12_ROOT_PARAMETER parameters[2] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = constants;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.NumParameters = 2;
    desc.pParameters = parameters;
    desc.NumStaticSamplers = 1;
    desc.pStaticSamplers = &sampler;
    ID3DBlob* blob = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr);
    if (FAILED(hr)) return hr;
    hr = device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(out));
    blob->Release();
    return hr;
}

void LightBlend(D3D12_RENDER_TARGET_BLEND_DESC* blend) {
    *blend = D3D12_RENDER_TARGET_BLEND_DESC{};
    blend->BlendEnable = TRUE;
    blend->SrcBlend = D3D12_BLEND_ONE;
    blend->DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend->BlendOp = D3D12_BLEND_OP_ADD;
    blend->SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend->DestBlendAlpha = D3D12_BLEND_ONE;
    blend->BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend->LogicOp = D3D12_LOGIC_OP_NOOP;
    blend->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
}

HRESULT Views::Create(ID3D12Device* device) {
    Stop();
    if (!device) return E_INVALIDARG;
    D3D12_DESCRIPTOR_HEAP_DESC desc{};
    desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    desc.NumDescriptors = 1 + kRing;
    desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    const HRESULT hr = device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap_));
    if (FAILED(hr)) return hr;
    device_ = device;
    size_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    // The first: a null view (it reads 0, the sky's depth).
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = kView;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(nullptr, &view, heap_->GetCPUDescriptorHandleForHeapStart());
    return S_OK;
}

bool Views::Bind(ID3D12GraphicsCommandList* list, UINT rootIndex, const Input* in) {
    if (!heap_ || !list) return false;
    ID3D12DescriptorHeap* heaps[] = {heap_};
    list->SetDescriptorHeaps(1, heaps);
    D3D12_GPU_DESCRIPTOR_HANDLE table = heap_->GetGPUDescriptorHandleForHeapStart();
    const bool use = in && in->texture && in->params[3] < 1.0e29f &&
                     in->texture->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    if (use) {
        const UINT index = 1 + (next_++ % kRing);
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = kView;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = heap_->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += static_cast<SIZE_T>(index) * size_;
        device_->CreateShaderResourceView(in->texture, &view, slot);
        table.ptr += static_cast<UINT64>(index) * size_;
    }
    list->SetGraphicsRootDescriptorTable(rootIndex, table);
    return use;
}

void Views::Stop() {
    if (heap_) {
        heap_->Release();
        heap_ = nullptr;
    }
    device_ = nullptr;
    next_ = 0;
}

}  // namespace tsv::fxdepth
