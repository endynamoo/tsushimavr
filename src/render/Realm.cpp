#include "render/Realm.h"
#include "render/ShaderSet.h"

#include <atomic>
#include <cmath>
#include <cstring>

namespace tsv::realm {
namespace {

Painter g_headset;
std::atomic<bool> g_ready{false};

constexpr DXGI_FORMAT kStencilFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
constexpr DXGI_FORMAT kGameDepthView = DXGI_FORMAT_R32_FLOAT;
constexpr UINT kDepthViews = 8;  // a ring: a view per draw, the GPU may still read the last ones
constexpr float kOffDepth = 1.0e29f;  // GameDepth.h kOff (1e30) and over: not to be used
constexpr float kRedPush = 2.0f;      // the enemies' red: the image's own pushed this far to it
constexpr float kGlowLight = 0.12f;   // and this much of the red added
// With the game's depth the marks are drawn wider (the depth cuts them to his own pixels: his
// weapon, his helmet's crest and his cloak are in it too).
constexpr float kWiderWithDepth = 1.45f;

// The root constants (shaders/realm.hlsl's cbuffer).
struct Constants {
    float info[4];   // mode, the aspect, the strength, the time
    float shape[4];
    float look[4];
    float red[4];
    float ink[4];
    float depth[4];
    float extra[4];
    float grade[4];  // the ink's red-grey tint
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 32);

enum Mode : int { kMark = 0, kInk = 1, kBody = 2, kDim = 3, kSprite = 4, kGlow = 5 };

template <class T>
void Release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

bool Srgb(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
           f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB || f == DXGI_FORMAT_BC1_UNORM_SRGB;
}

// A body's box on the image, its capsules `wider` times as wide.
bool Box(const Shown& s, int body, float wider, float out[4]) {
    out[0] = out[1] = 1.0e9f;
    out[2] = out[3] = -1.0e9f;
    bool any = false;
    const int caps = s.capCount < 0 ? 0 : s.capCount > kMostCaps ? kMostCaps : s.capCount;
    for (int i = 0; i < caps; ++i) {
        const float r = s.capLook[i][0] * wider;
        if (!(s.capLook[i][0] > 0.0f) || static_cast<int>(s.capLook[i][1]) != body) continue;
        for (int e = 0; e < 2; ++e) {
            const float x = s.cap[i][e * 2], y = s.cap[i][e * 2 + 1];
            if (!std::isfinite(x + y + r)) continue;
            out[0] = std::fmin(out[0], x - r);
            out[1] = std::fmin(out[1], y - r);
            out[2] = std::fmax(out[2], x + r);
            out[3] = std::fmax(out[3], y + r);
            any = true;
        }
    }
    return any && out[0] < out[2] && out[1] < out[3];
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
    power_ = Srgb(format) ? 2.2f : 1.0f;
    // The game's depth's views: a null one first (it reads 0), then the ring.
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1 + kDepthViews;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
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
    range.BaseShaderRegister = 0;
    D3D12_ROOT_PARAMETER parameters[2] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kValues;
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
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.DSVFormat = kStencilFormat;
    pso.SampleDesc = {1, 0};
    D3D12_DEPTH_STENCIL_DESC& ds = pso.DepthStencilState;
    ds.DepthEnable = FALSE;
    ds.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    ds.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    ds.StencilEnable = TRUE;
    ds.StencilReadMask = 0xFF;
    ds.StencilWriteMask = 0xFF;
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;

    // 0: the marks: each capsule writes its number (the reference), no colour.
    const D3D12_DEPTH_STENCILOP_DESC replace{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                             D3D12_STENCIL_OP_REPLACE, D3D12_COMPARISON_FUNC_ALWAYS};
    ds.FrontFace = ds.BackFace = replace;
    blend.BlendEnable = FALSE;
    blend.RenderTargetWriteMask = 0;
    const char* step = "mark pipeline";
    hr = shaders::CreatePipeline(device, pso, "realm", &mark_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    // 1 to 3: where the stencil is the reference, out = target0 + image * target1. The image's own
    // alpha stays.
    const D3D12_DEPTH_STENCILOP_DESC equal{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                           D3D12_COMPARISON_FUNC_EQUAL};
    ds.FrontFace = ds.BackFace = equal;
    ds.StencilWriteMask = 0;
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_SRC1_COLOR;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    step = "blend pipeline";
    hr = shaders::CreatePipeline(device, pso, "realm", &blend_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    // 2: an enemy's red, out = image * (target0 + target1): a gain of up to 2.
    blend.SrcBlend = D3D12_BLEND_DEST_COLOR;
    blend.DestBlend = D3D12_BLEND_SRC1_COLOR;
    step = "red pipeline";
    hr = shaders::CreatePipeline(device, pso, "realm", &boost_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    // 4: the sprites, premultiplied, where no mark is (they are behind the bound).
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    step = "sprite pipeline";
    hr = shaders::CreatePipeline(device, pso, "realm", &sprite_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

// The stencil for targets of this size, made (again) when the size changes.
bool Painter::Stencil(uint32_t width, uint32_t height) {
    if (stencil_ && stencilWidth_ == width && stencilHeight_ == height) {
        return true;
    }
    Release(stencil_);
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
    desc.Format = kStencilFormat;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kStencilFormat;
    clear.DepthStencil.Depth = 1.0f;
    clear.DepthStencil.Stencil = 0;
    if (FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                                &clear, IID_PPV_ARGS(&stencil_)))) {
        stencil_ = nullptr;
        return false;
    }
    device_->CreateDepthStencilView(stencil_, nullptr, dsvHeap_->GetCPUDescriptorHandleForHeapStart());
    stencilWidth_ = width;
    stencilHeight_ = height;
    return true;
}

Drawn Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
                    uint32_t width, uint32_t height, const DepthInput* depth) {
    Drawn drawn;
    if (!list || !mark_ || !blend_ || !boost_ || !sprite_ || !srvHeap_ || !(shown.strength > 0.0f) ||
        !(shown.aspect > 0.01f) || !Stencil(width, height)) {
        return drawn;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
    list->OMSetRenderTargets(1, &target, FALSE, &dsv);
    list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
    list->SetGraphicsRootSignature(root_);
    ID3D12DescriptorHeap* heaps[] = {srvHeap_};
    list->SetDescriptorHeaps(1, heaps);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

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
    list->SetGraphicsRootDescriptorTable(1, table);
    drawn.depth = useDepth;

    Constants c{};
    c.info[1] = shown.aspect;
    c.info[2] = shown.strength;
    c.info[3] = shown.time;
    std::memcpy(c.red, shown.red, sizeof(shown.red));
    c.red[3] = kGlowLight;
    c.ink[0] = shown.dark;
    c.ink[1] = shown.edge;
    c.ink[2] = shown.dim;
    c.ink[3] = useDepth ? 1.0f : 0.0f;
    if (useDepth) {
        std::memcpy(c.depth, depth->params, sizeof(c.depth));
    } else {
        c.depth[0] = 1.0f;
        c.depth[2] = 1.0f;
    }
    c.extra[0] = power_;
    c.extra[1] = kRedPush;
    c.extra[2] = shown.inkEdge;
    drawn.ink = shown.ink;
    std::memcpy(c.grade, shown.grade, sizeof(shown.grade));
    const float wider = useDepth ? kWiderWithDepth : 1.0f;

    // 1. The marks: the enemies' capsules, then the onryō's own (over them where they meet).
    list->SetPipelineState(mark_);
    const int caps = shown.capCount < 0 ? 0 : shown.capCount > kMostCaps ? kMostCaps : shown.capCount;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < caps; ++i) {
            const int body = static_cast<int>(shown.capLook[i][1]);
            if (!(shown.capLook[i][0] > 0.0f) || body < 0 || body > kMostBodies) continue;
            if ((body == kDimBody) != (pass == 1)) continue;
            if (!(shown.bodyRange[body][2] > 0.0f)) continue;
            c.info[0] = static_cast<float>(kMark);
            std::memcpy(c.shape, shown.cap[i], sizeof(c.shape));
            c.look[0] = shown.capLook[i][0] * (body == kDimBody ? 1.0f : wider);
            c.look[1] = c.look[2] = c.look[3] = 0.0f;
            list->OMSetStencilRef(static_cast<UINT>(body + 1));
            list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
            list->DrawInstanced(12, 1, 0, 0);
            ++drawn.marks;
        }
    }
    // 2. The ink, where no mark is.
    list->SetPipelineState(blend_);
    list->OMSetStencilRef(0);
    c.info[0] = static_cast<float>(kInk);
    std::memset(c.shape, 0, sizeof(c.shape));
    std::memset(c.look, 0, sizeof(c.look));
    if (shown.dark > 0.0f || shown.edge > 0.0f) {
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(3, 1, 0, 0);
    }
    // 3. Each mark: red (an enemy) or dimmed (the onryō's own) where the depth is its own.
    for (int body = 0; body <= kMostBodies; ++body) {
        const float* range = shown.bodyRange[body];
        if (!(range[2] > 0.0f)) continue;
        float box[4];
        if (!Box(shown, body, body == kDimBody ? 1.0f : wider, box)) continue;
        std::memcpy(c.shape, box, sizeof(c.shape));
        c.look[0] = range[0];
        c.look[1] = range[1];
        c.look[2] = range[2];
        c.look[3] = 0.0f;
        list->OMSetStencilRef(static_cast<UINT>(body + 1));
        if (body == kDimBody) {
            c.info[0] = static_cast<float>(kDim);
            list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
            list->DrawInstanced(4, 1, 0, 0);
            ++drawn.dims;
            continue;
        }
        // His red (a gain), then its glow added.
        list->SetPipelineState(boost_);
        c.info[0] = static_cast<float>(kBody);
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(4, 1, 0, 0);
        list->SetPipelineState(blend_);
        c.info[0] = static_cast<float>(kGlow);
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(4, 1, 0, 0);
        ++drawn.bodies;
    }
    // 4. The crows, the leaves and the smoke, where no mark is.
    list->SetPipelineState(sprite_);
    list->OMSetStencilRef(0);
    const int sprites = shown.particleCount < 0                ? 0
                        : shown.particleCount > kMostParticles ? kMostParticles
                                                               : shown.particleCount;
    for (int i = 0; i < sprites; ++i) {
        if (!(shown.particleLook[i][2] > 0.0f) || !(shown.particle[i][2] > 0.0f)) continue;
        c.info[0] = static_cast<float>(kSprite);
        std::memcpy(c.shape, shown.particle[i], sizeof(c.shape));
        std::memcpy(c.look, shown.particleLook[i], sizeof(c.look));
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(4, 1, 0, 0);
        ++drawn.sprites;
    }
    // 5. The black sun with its red corona, where no mark is (over the sky only: the shader).
    if (shown.sun[3] > 0.0f && shown.sun[2] > 0.0f) {
        c.info[0] = static_cast<float>(kSprite);
        c.shape[0] = shown.sun[0];
        c.shape[1] = shown.sun[1];
        c.shape[2] = shown.sun[2] * kSunQuad;
        c.shape[3] = 0.0f;
        c.look[0] = 3.0f;  // the sun
        c.look[1] = 0.0f;
        c.look[2] = shown.strength;
        c.look[3] = 0.0f;
        list->SetGraphicsRoot32BitConstants(0, kValues, &c, 0);
        list->DrawInstanced(4, 1, 0, 0);
        drawn.sun = true;
    }
    list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    return drawn;
}

void Painter::Stop() {
    Release(sprite_);
    Release(boost_);
    Release(blend_);
    Release(mark_);
    Release(root_);
    Release(stencil_);
    Release(dsvHeap_);
    Release(srvHeap_);
    stencilWidth_ = stencilHeight_ = 0;
    device_ = nullptr;
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    const bool made = g_headset.Initialize(device, format, error);
    g_ready.store(made, std::memory_order_relaxed);
    return made;
}

Drawn Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width,
           uint32_t height, const DepthInput* depth) {
    return g_headset.Draw(list, shown, target, width, height, depth);
}

void Stop() {
    g_ready.store(false, std::memory_order_relaxed);
    g_headset.Stop();
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

}  // namespace tsv::realm
