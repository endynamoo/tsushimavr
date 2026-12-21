#include "render/Paper.h"

#include <atomic>
#include <cstring>

#include "render/ShaderSet.h"

namespace tsv::paper {
namespace {

constexpr DXGI_FORMAT kGameDepthView = DXGI_FORMAT_R32_FLOAT;
constexpr UINT kDepthViews = 8;        // a ring: a view per draw, the GPU may still read the last ones
constexpr float kOffDepth = 1.0e29f;   // GameDepth.h kOff (1e30) and over: not to be used
constexpr float kHandBiasCm = 2.0f;    // a hand this far in front of a sheet hides it
constexpr UINT kVertices = 26;         // paper.hlsl VSMain: 12 rows

// shaders/paper.hlsl Constants.
struct Constants {
    float at[4][4];
    float look[4];
    float info[4];
    float depth[4];
    float target[4];
    float view[4];  // the image's tan of its half-width and half-height (the sheet's shading)
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 36);

Painter g_headset;
std::atomic<bool> g_ready{false};
uint8_t g_mark[kMark * kMark] = {};
std::atomic<bool> g_marked{false};

bool Srgb(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
           f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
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

bool Painter::Initialize(ID3D12Device* device, DXGI_FORMAT format, const uint8_t* mark, Error* error) {
    Stop();
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    device_ = device;
    power_ = Srgb(format) ? 2.2f : 1.0f;
    marked_ = mark != nullptr;

    // The letter: a small buffer the GPU reads where the CPU wrote it.
    D3D12_HEAP_PROPERTIES upload{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = kMark * kMark;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &buffer,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&letter_));
    if (FAILED(hr)) {
        return Fail(error, "the letter's buffer", hr);
    }
    void* bytes = nullptr;
    const D3D12_RANGE none{0, 0};
    hr = letter_->Map(0, &none, &bytes);
    if (FAILED(hr) || !bytes) {
        return Fail(error, "the letter's bytes", hr);
    }
    if (mark) {
        std::memcpy(bytes, mark, kMark * kMark);
    } else {
        std::memset(bytes, 0, kMark * kMark);
    }
    letter_->Unmap(0, nullptr);

    // The game's depth's views: a null one first (it reads 0), then the ring.
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1 + kDepthViews;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
    if (FAILED(hr)) {
        return Fail(error, "depth views", hr);
    }
    srvSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_SHADER_RESOURCE_VIEW_DESC nullView{};
    nullView.Format = kGameDepthView;
    nullView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    nullView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    nullView.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(nullptr, &nullView, srvHeap_->GetCPUDescriptorHandleForHeapStart());

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 1;
    D3D12_ROOT_PARAMETER parameters[3] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kValues;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[1].Descriptor.ShaderRegister = 0;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[2].DescriptorTable.NumDescriptorRanges = 1;
    parameters[2].DescriptorTable.pDescriptorRanges = &range;
    parameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 3;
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
    // The paper covers the world (its colour already times its cover); its light is added. The
    // image's own alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(device, pso, "paper", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

int Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
                  const DepthInput* depth) {
    if (!list || !pso_ || !srvHeap_ || !letter_ || !(shown.strength > 0.0f) || width == 0 || height == 0) {
        return 0;
    }
    list->SetGraphicsRootSignature(root_);
    list->SetPipelineState(pso_);
    ID3D12DescriptorHeap* heaps[] = {srvHeap_};
    list->SetDescriptorHeaps(1, heaps);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    list->SetGraphicsRootShaderResourceView(1, letter_->GetGPUVirtualAddress());

    // The game's depth in the next view of the ring (the null view without it).
    D3D12_GPU_DESCRIPTOR_HANDLE table = srvHeap_->GetGPUDescriptorHandleForHeapStart();
    const bool useDepth = depth && depth->texture && depth->params[3] < kOffDepth &&
                          depth->texture->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    if (useDepth) {
        const UINT index = 1 + (srvNext_++ % kDepthViews);
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = kGameDepthView;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += static_cast<SIZE_T>(index) * srvSize_;
        device_->CreateShaderResourceView(depth->texture, &view, slot);
        table.ptr += static_cast<UINT64>(index) * srvSize_;
    }
    list->SetGraphicsRootDescriptorTable(2, table);

    Constants c{};
    c.info[0] = shown.time;
    c.info[1] = power_;
    c.info[2] = shown.bright;
    c.info[3] = marked_ ? 1.0f : 0.0f;
    if (useDepth) {
        for (int k = 0; k < 3; ++k) c.depth[k] = depth->params[k];
        c.depth[3] = kHandBiasCm;
        c.target[2] = depth->movedX;
        c.target[3] = depth->movedY;
    } else {
        c.depth[0] = c.depth[2] = 1.0f;
        c.depth[3] = 1.0e30f;
    }
    c.view[0] = shown.tanH;
    c.view[1] = shown.tanV;
    c.target[0] = 1.0f / static_cast<float>(width);
    c.target[1] = 1.0f / static_cast<float>(height);
    const int count = shown.count < 0 ? 0 : shown.count > kSheets ? kSheets : shown.count;
    for (int i = 0; i < count; ++i) {
        std::memcpy(c.at, shown.item[i].at, sizeof(c.at));
        std::memcpy(c.look, shown.item[i].look, sizeof(c.look));
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(kVertices, 1, 0, 0);
    }
    return count;
}

void Painter::Stop() {
    const auto drop = [](auto*& p) {
        if (p) {
            p->Release();
            p = nullptr;
        }
    };
    drop(pso_);
    drop(root_);
    drop(letter_);
    drop(srvHeap_);
    device_ = nullptr;
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, const uint8_t* mark, Error* error) {
    if (mark) {
        std::memcpy(g_mark, mark, sizeof(g_mark));
    }
    g_marked.store(mark != nullptr, std::memory_order_release);
    const bool made = g_headset.Initialize(device, format, mark, error);
    g_ready.store(made, std::memory_order_release);
    return made;
}

int Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
         const DepthInput* depth) {
    return g_headset.Draw(list, shown, width, height, depth);
}

void Stop() {
    g_ready.store(false, std::memory_order_release);
    g_headset.Stop();
}

bool Ready() { return g_ready.load(std::memory_order_acquire); }

const uint8_t* Mark() { return g_marked.load(std::memory_order_acquire) ? g_mark : nullptr; }

}  // namespace tsv::paper
