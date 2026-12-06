#include "render/StereoReproject.h"

namespace tsv::stereoreproject {
namespace {

constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT;
constexpr UINT kConstants = sizeof(nativestereo::Constants) / 4;

// A 4-channel view of a colour texture: a typeless one is read as UNORM.
DXGI_FORMAT ViewFormat(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default:
        return format;
    }
}

}  // namespace

bool Painter::Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

bool Painter::Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    Stop();
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    device_ = device;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 2;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
    if (FAILED(hr)) {
        return Fail(error, "views", hr);
    }
    srvSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 2;  // t0 colour, t1 depth
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_ROOT_PARAMETER parameters[2] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kConstants;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;  // depth in the VS
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* signature = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr);
    if (FAILED(hr)) {
        return Fail(error, "root signature description", hr);
    }
    hr = device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                     IID_PPV_ARGS(&root_));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root_;
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_ZERO;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ONE;
    blend.DestBlendAlpha = D3D12_BLEND_ZERO;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;  // folded cells face the other way
    pso.RasterizerState.DepthClipEnable = TRUE;
    // The game's reverse-Z: nearer is more; the mod's buffer is cleared to 0 (the sky).
    pso.DepthStencilState.DepthEnable = TRUE;
    pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
    pso.DSVFormat = kDepthFormat;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = onlyOne_ ? shaders::CreatePipelineAs(device, pso, "stereo_reproject", onlyKind_, &pso_, &step)
                  : shaders::CreatePipeline(device, pso, "stereo_reproject", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

bool Painter::Depth(uint32_t width, uint32_t height) {
    if (depth_ && depthWidth_ == width && depthHeight_ == height) {
        return true;
    }
    if (depth_) {
        depth_->Release();
        depth_ = nullptr;
    }
    if (!device_ || width == 0 || height == 0) {
        return false;
    }
    if (!dsvHeap_) {
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
        if (FAILED(device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap_)))) {
            return false;
        }
    }
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = kDepthFormat;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kDepthFormat;
    clear.DepthStencil.Depth = 0.0f;
    if (FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear,
                                                 IID_PPV_ARGS(&depth_)))) {
        depth_ = nullptr;
        return false;
    }
    device_->CreateDepthStencilView(depth_, nullptr, dsvHeap_->GetCPUDescriptorHandleForHeapStart());
    depthWidth_ = width;
    depthHeight_ = height;
    return true;
}

bool Painter::Bind(ID3D12Resource* colour, ID3D12Resource* depth) {
    bound_ = false;
    if (!pso_ || !colour || !depth) {
        return false;
    }
    const D3D12_RESOURCE_DESC colourDesc = colour->GetDesc();
    const D3D12_RESOURCE_DESC depthDesc = depth->GetDesc();
    if (depthDesc.Format != DXGI_FORMAT_R32_TYPELESS && depthDesc.Format != DXGI_FORMAT_R32_FLOAT) {
        return false;
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = ViewFormat(colourDesc.Format);
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE at = srvHeap_->GetCPUDescriptorHandleForHeapStart();
    device_->CreateShaderResourceView(colour, &view, at);
    view.Format = DXGI_FORMAT_R32_FLOAT;
    at.ptr += srvSize_;
    device_->CreateShaderResourceView(depth, &view, at);
    bound_ = true;
    return true;
}

void Painter::Draw(ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE target,
                   uint32_t width, uint32_t height, const nativestereo::Constants& constants) {
    if (!pso_ || !bound_ || !list || !Depth(width, height)) {
        return;
    }
    const uint32_t vertices = nativestereo::VertexCount(constants);
    if (vertices == 0) {
        return;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
    list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
    const D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                                  0.0f, 1.0f};
    const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &target, FALSE, &dsv);
    list->SetGraphicsRootSignature(root_);
    ID3D12DescriptorHeap* heaps[] = {srvHeap_};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRoot32BitConstants(0, kConstants, &constants, 0);
    list->SetGraphicsRootDescriptorTable(1, srvHeap_->GetGPUDescriptorHandleForHeapStart());
    list->SetPipelineState(pso_);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(vertices, 1, 0, 0);
    list->OMSetRenderTargets(1, &target, FALSE, nullptr);
}

void Painter::Stop() {
    if (pso_) pso_->Release();
    if (root_) root_->Release();
    if (srvHeap_) srvHeap_->Release();
    if (depth_) depth_->Release();
    if (dsvHeap_) dsvHeap_->Release();
    pso_ = nullptr;
    root_ = nullptr;
    srvHeap_ = nullptr;
    depth_ = nullptr;
    dsvHeap_ = nullptr;
    depthWidth_ = depthHeight_ = 0;
    bound_ = false;
    device_ = nullptr;
}

namespace {
// Deliberately leaked: D3D objects must not be released from DllMain.
Painter& Headset() {
    static Painter* painter = new Painter;
    return *painter;
}
}  // namespace

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    return Headset().Initialize(device, format, error);
}

bool Ready() {
    return Headset().Ready();
}

bool Bind(ID3D12Resource* colour, ID3D12Resource* depth) {
    return Headset().Bind(colour, depth);
}

void Draw(ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width,
          uint32_t height, const nativestereo::Constants& constants) {
    Headset().Draw(list, target, width, height, constants);
}

}  // namespace tsv::stereoreproject
