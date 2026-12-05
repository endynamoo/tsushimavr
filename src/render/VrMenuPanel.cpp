#include "render/VrMenuPanel.h"

#include <cstring>
#include <vector>

#include "game/VrMenu.h"
#include "render/VrMenuImage.h"
#include "render/ShaderSet.h"

namespace tsv::vrmenupanel {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
ID3D12Resource* g_mask = nullptr;  // upload heap: written once, read by the pixel shader

struct Constants {
    float corner[4][4];
    float info[4];    // alpha, page, page height (px), 1 for a pointer's ray
    float tab[4];     // the chosen tab's box: u0, u1, v0, v1
    float lit0[4];    // the left hand's pointed-at box (off the panel when none)
    float lit1[4];    // the right hand's
    float dots[4];    // the left hand's dot u, v, the right hand's u, v (off the panel: none)
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 36);

void Box(const vrmenu::TabBox& box, bool on, float out[4]) {
    out[0] = on ? box.u0 : -2.0f;
    out[1] = on ? box.u1 : -2.0f;
    out[2] = on ? box.v0 : -2.0f;
    out[3] = on ? box.v1 : -2.0f;
}

void Set(ID3D12GraphicsCommandList* list, const Constants& constants) {
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
    list->SetGraphicsRootShaderResourceView(1, g_mask->GetGPUVirtualAddress());
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    list->DrawInstanced(4, 1, 0, 0);
}
constexpr UINT64 kMaskBytes =
    static_cast<UINT64>(vrmenuimage::kWidth) * static_cast<UINT64>(vrmenuimage::kHeight);
static_assert(vrmenuimage::kWidth == 1024, "the shader reads a mask 1024 wide");

bool Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

}  // namespace

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    Stop();
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    std::vector<uint8_t> pixels(static_cast<size_t>(kMaskBytes));
    if (!vrmenuimage::Decode(pixels.data())) {
        return Fail(error, "image", E_FAIL);
    }

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = kMaskBytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&g_mask));
    if (FAILED(hr)) {
        return Fail(error, "mask buffer", hr);
    }
    void* mapped = nullptr;
    const D3D12_RANGE none{0, 0};
    hr = g_mask->Map(0, &none, &mapped);
    if (FAILED(hr) || !mapped) {
        return Fail(error, "mask map", FAILED(hr) ? hr : E_FAIL);
    }
    std::memcpy(mapped, pixels.data(), pixels.size());
    g_mask->Unmap(0, nullptr);

    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kValues;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[1].Descriptor.ShaderRegister = 0;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    ID3DBlob* signature = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     nullptr);
    if (FAILED(hr)) {
        return Fail(error, "root signature description", hr);
    }
    hr = device->CreateRootSignature(0, signature->GetBufferPointer(),
                                     signature->GetBufferSize(), IID_PPV_ARGS(&g_root));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    // Over the image, see-through by its alpha. The image's own alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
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
    hr = shaders::CreatePipeline(device, pso, "vr_menu", &g_pso, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

void Draw(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha, int page,
          const Pointers& pointers) {
    if (!list || !g_pso || !g_mask || !(alpha > 0.0f)) {
        return;
    }
    if (page < 0 || page >= vrmenuimage::kPages) {
        page = 0;
    }
    Constants constants{};
    std::memcpy(constants.corner, corners, sizeof(constants.corner));
    constants.info[0] = alpha;
    constants.info[1] = static_cast<float>(page);
    constants.info[2] = static_cast<float>(vrmenuimage::kPageHeight);
    const vrmenu::TabBox box =
        vrmenu::TabUv(vrmenuimage::kTabLeft[page], vrmenuimage::kTabRight[page],
                      vrmenuimage::kTabTop, vrmenuimage::kTabBottom, vrmenuimage::kWidth,
                      vrmenuimage::kPageHeight);
    constants.tab[0] = box.u0;
    constants.tab[1] = box.u1;
    constants.tab[2] = box.v0;
    constants.tab[3] = box.v1;
    Box(pointers.box[0], pointers.lit[0], constants.lit0);
    Box(pointers.box[1], pointers.lit[1], constants.lit1);
    constants.dots[0] = pointers.dot[0] ? pointers.u[0] : -2.0f;
    constants.dots[1] = pointers.dot[0] ? pointers.v[0] : -2.0f;
    constants.dots[2] = pointers.dot[1] ? pointers.u[1] : -2.0f;
    constants.dots[3] = pointers.dot[1] ? pointers.v[1] : -2.0f;
    Set(list, constants);
}

// The strip is read as "page" kBannerTop / kBannerHeight of kBannerHeight rows (the shader
// starts a page at page * rows), so it has to start a whole number of strips down.
static_assert(vrmenuimage::kBannerTop % vrmenuimage::kBannerHeight == 0, "the strip's rows");
static_assert(vrmenuimage::kBannerHeight == static_cast<int>(vrmenu::kBannerRows) &&
                  vrmenuimage::kPageHeight == static_cast<int>(vrmenu::kPageRows),
              "the strip's shape (game/VrMenu.h BannerOf)");

void DrawBanner(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha,
                const Pointers& pointers) {
    if (!list || !g_pso || !g_mask || !(alpha > 0.0f)) {
        return;
    }
    Constants constants{};
    std::memcpy(constants.corner, corners, sizeof(constants.corner));
    constants.info[0] = alpha;
    constants.info[1] = static_cast<float>(vrmenuimage::kBannerTop / vrmenuimage::kBannerHeight);
    constants.info[2] = static_cast<float>(vrmenuimage::kBannerHeight);
    Box(vrmenu::TabBox(), false, constants.tab);
    Box(pointers.box[0], pointers.lit[0], constants.lit0);
    Box(pointers.box[1], pointers.lit[1], constants.lit1);
    constants.dots[0] = pointers.dot[0] ? pointers.u[0] : -2.0f;
    constants.dots[1] = pointers.dot[0] ? pointers.v[0] : -2.0f;
    constants.dots[2] = pointers.dot[1] ? pointers.u[1] : -2.0f;
    constants.dots[3] = pointers.dot[1] ? pointers.v[1] : -2.0f;
    Set(list, constants);
}

void DrawRay(ID3D12GraphicsCommandList* list, const float corners[4][4], float alpha) {
    if (!list || !g_pso || !g_mask || !(alpha > 0.0f)) {
        return;
    }
    Constants constants{};
    std::memcpy(constants.corner, corners, sizeof(constants.corner));
    constants.info[0] = alpha;
    constants.info[2] = static_cast<float>(vrmenuimage::kPageHeight);
    constants.info[3] = 1.0f;
    Box(vrmenu::TabBox(), false, constants.tab);
    Box(vrmenu::TabBox(), false, constants.lit0);
    Box(vrmenu::TabBox(), false, constants.lit1);
    constants.dots[0] = constants.dots[1] = constants.dots[2] = constants.dots[3] = -2.0f;
    Set(list, constants);
}

vrmenu::Layout MakeLayout() {
    static_assert(vrmenuimage::kPages == vrmenu::kTabs, "a page per tab");
    vrmenu::Layout layout = vrmenu::MakeLayout(
        vrmenuimage::kTabLeft, vrmenuimage::kTabRight, vrmenuimage::kTabTop,
        vrmenuimage::kTabBottom, vrmenuimage::kCloseLeft, vrmenuimage::kCloseRight,
        vrmenuimage::kCloseTop, vrmenuimage::kCloseBottom, vrmenuimage::kWidth,
        vrmenuimage::kPageHeight);
    layout.dontShow = vrmenu::TabUv(vrmenuimage::kDontLeft, vrmenuimage::kDontRight,
                                    vrmenuimage::kDontTop, vrmenuimage::kDontBottom,
                                    vrmenuimage::kWidth, vrmenuimage::kBannerHeight);
    return layout;
}

bool Ready() { return g_pso != nullptr; }

void Stop() {
    if (g_pso) {
        g_pso->Release();
        g_pso = nullptr;
    }
    if (g_root) {
        g_root->Release();
        g_root = nullptr;
    }
    if (g_mask) {
        g_mask->Release();
        g_mask = nullptr;
    }
}

}  // namespace tsv::vrmenupanel
