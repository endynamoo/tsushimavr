#include "xr/HudLayer.h"

#include <d3dcompiler.h>

#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "common/Log.h"
#include "xr/HudLayout.h"

namespace tsv::xr::hudlayer {
namespace {

std::wstring g_dir;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D12KHR> g_images;
uint32_t g_width = 0;
uint32_t g_height = 0;
ID3D12Device* g_device = nullptr;
ID3D12DescriptorHeap* g_rtvHeap = nullptr;
UINT g_rtvSize = 0;
ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
bool g_ready = false;

bool g_acquired = false;  // an image is held until Release()
bool g_drawn = false;     // ... and was drawn this frame

hud::Settings g_settings;
hud::Anchor g_anchor;
LARGE_INTEGER g_lastLayer{};

const char* kShader = R"(
cbuffer Hud : register(b0) {
    float band;
    float opacity;
    float key;
    float pad;
};
Texture2D<float4> source : register(t0);
SamplerState linearSampler : register(s0);

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut output;
    output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

// HudLayout.h BandAlpha, then the key. Premultiplied: the runtime blends with the alpha.
float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float feather = band * 0.25;
    float a = 1.0 - smoothstep(band - feather, band, edge);
    float3 color = source.Sample(linearSampler, uv).rgb;
    if (key > 0.0) {
        float bright = max(color.r, max(color.g, color.b));
        a *= smoothstep(key, min(key + 0.1, 1.0), bright);
    }
    a *= opacity;
    return float4(color * a, a);
}
)";

bool CreatePipeline(DXGI_FORMAT format) {
    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    ID3DBlob* error = nullptr;
    HRESULT hr = D3DCompile(kShader, std::strlen(kShader), "hud", nullptr, nullptr, "VSMain",
                            "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &error);
    if (SUCCEEDED(hr)) {
        if (error) error->Release();
        error = nullptr;
        hr = D3DCompile(kShader, std::strlen(kShader), "hud", nullptr, nullptr, "PSMain",
                        "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, &error);
    }
    if (FAILED(hr)) {
        Log("hud: shader compile failed: %s",
            error ? static_cast<const char*>(error->GetBufferPointer()) : "?");
        if (error) error->Release();
        if (vs) vs->Release();
        return false;
    }
    if (error) error->Release();

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    D3D12_ROOT_PARAMETER parameter[2]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable.NumDescriptorRanges = 1;
    parameter[0].DescriptorTable.pDescriptorRanges = &range;
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants.ShaderRegister = 0;
    parameter[1].Constants.Num32BitValues = 4;
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameter;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    ID3DBlob* signature = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     &error);
    if (FAILED(hr) || FAILED(hr = g_device->CreateRootSignature(
                                 0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                 IID_PPV_ARGS(&g_root)))) {
        Log("hud: root signature failed (0x%08X)", static_cast<unsigned>(hr));
        if (error) error->Release();
        if (signature) signature->Release();
        vs->Release();
        ps->Release();
        return false;
    }
    signature->Release();

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    hr = g_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&g_pso));
    vs->Release();
    ps->Release();
    if (FAILED(hr)) {
        Log("hud: PSO failed (0x%08X)", static_cast<unsigned>(hr));
        return false;
    }
    return true;
}

void ReadSettings() {
    std::ifstream file(g_dir + L"hud.txt", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    g_settings = hud::Parse(text);
    Log("hud: settings distance=%.2f m size=%.0f deg band=%.2f opacity=%.2f key=%.2f "
        "reanchor=%.1f s threshold=%.0f deg smooth=%.2f s tilt=%.0f deg follow_pitch=%d",
        g_settings.distance, g_settings.size, g_settings.band, g_settings.opacity,
        g_settings.key, g_settings.reanchor, g_settings.threshold, g_settings.smooth,
        g_settings.tilt, g_settings.followPitch ? 1 : 0);
}

}  // namespace

bool Create(ID3D12Device* device, XrSession session, DXGI_FORMAT format, uint32_t eyeWidth,
            uint32_t eyeHeight, const std::wstring& dir) {
    if (g_ready || !device || session == XR_NULL_HANDLE || !eyeWidth || !eyeHeight) {
        return g_ready;
    }
    g_dir = dir;
    g_device = device;
    // The edges are what is read, at about the eye image's own sharpness: a quad of 46
    // degrees shows a whole image of ~100 at about half its size.
    g_width = eyeWidth > 1600 ? 1600 : eyeWidth;
    g_height = static_cast<uint32_t>(static_cast<double>(g_width) * eyeHeight / eyeWidth);
    if (!CreatePipeline(format)) {
        return false;
    }
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = static_cast<int64_t>(format);
    info.sampleCount = 1;
    info.width = g_width;
    info.height = g_height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xrCreateSwapchain(session, &info, &g_swapchain);
    if (XR_FAILED(result)) {
        Log("hud: swapchain failed (%d)", static_cast<int>(result));
        g_swapchain = XR_NULL_HANDLE;
        return false;
    }
    uint32_t count = 0;
    result = xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(
            g_swapchain, count, &count,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()));
    }
    if (XR_FAILED(result) || !count) {
        Log("hud: swapchain images failed (%d)", static_cast<int>(result));
        Destroy();
        return false;
    }
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = count;
    if (FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_rtvHeap)))) {
        Log("hud: RTV heap failed");
        Destroy();
        return false;
    }
    g_rtvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (const XrSwapchainImageD3D12KHR& image : g_images) {
        D3D12_RENDER_TARGET_VIEW_DESC desc{};
        desc.Format = format;
        desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(image.texture, &desc, rtv);
        rtv.ptr += g_rtvSize;
    }
    g_ready = true;
    Log("hud: layer ready %ux%u format=%d images=%u (on with hud.txt)", g_width, g_height,
        static_cast<int>(format), count);
    return true;
}

bool Wanted() {
    static uint64_t lastCheck = 0;
    static bool on = false;
    static FILETIME lastWrite{};
    const uint64_t now = GetTickCount64();
    if (now - lastCheck < 1000) {
        return on && g_ready;
    }
    lastCheck = now;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there =
        GetFileAttributesExW((g_dir + L"hud.txt").c_str(), GetFileExInfoStandard, &data) != 0;
    if (there != on) {
        on = there;
        Log("hud: %s", on ? "ON (hud.txt)" : "OFF");
        g_anchor = hud::Anchor{};
    }
    if (on && CompareFileTime(&data.ftLastWriteTime, &lastWrite) != 0) {
        lastWrite = data.ftLastWriteTime;
        ReadSettings();
    }
    return on && g_ready;
}

bool Record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap,
            D3D12_GPU_DESCRIPTOR_HANDLE source) {
    g_drawn = false;
    if (!g_ready || !list || !heap || g_acquired) {
        return false;
    }
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult result = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("hud: acquire failed (%d)", static_cast<int>(result));
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    result = xrWaitSwapchainImage(g_swapchain, &wait);
    if (XR_FAILED(result)) {
        // An image whose wait failed is not released (as for the eyes).
        static uint32_t failures = 0;
        if (++failures <= 3) Log("hud: wait failed (%d)", static_cast<int>(result));
        return false;
    }
    g_acquired = true;
    // Acquired in RENDER_TARGET (XR_KHR_D3D12_enable), released in it: no transition.
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += static_cast<SIZE_T>(index) * g_rtvSize;
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    list->ClearRenderTargetView(rtv, clear, 0, nullptr);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(g_width),
                            static_cast<float>(g_height), 0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(g_width), static_cast<LONG>(g_height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRootSignature(g_root);
    ID3D12DescriptorHeap* heaps[] = {heap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootDescriptorTable(0, source);
    const float constants[4] = {g_settings.band, g_settings.opacity, g_settings.key, 0.0f};
    list->SetGraphicsRoot32BitConstants(1, 4, constants, 0);
    list->SetPipelineState(g_pso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    g_drawn = true;
    return true;
}

void Release() {
    if (!g_acquired) {
        return;
    }
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_swapchain, &release);
    g_acquired = false;
}

bool Layer(XrSpace space, const float head[3], const float headOrientation[4],
           float imageTanH, float imageTanV, XrCompositionLayerQuad* quad) {
    if (!g_drawn || !quad) {
        return false;
    }
    g_drawn = false;  // one frame's drawing, one quad
    LARGE_INTEGER frequency{};
    LARGE_INTEGER now{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    float dt = 0.0f;
    if (g_lastLayer.QuadPart != 0) {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - g_lastLayer.QuadPart) /
                                static_cast<double>(frequency.QuadPart));
    }
    g_lastLayer = now;
    float yaw = 0.0f;
    float pitch = 0.0f;
    hud::YawPitch(headOrientation, &yaw, &pitch);
    const bool firstPlace = !g_anchor.placed;
    if (g_anchor.Update(g_settings, yaw, pitch, dt) || firstPlace) {
        Log("hud: anchor %s (%d) head yaw=%.0f pitch=%.0f deg", firstPlace ? "placed" : "gliding",
            g_anchor.glides, yaw / hud::kDeg, pitch / hud::kDeg);
    }
    const hud::Quad placed = hud::Place(g_settings, g_anchor, head, imageTanH, imageTanV);
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad->space = space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_swapchain;
    quad->subImage.imageRect.offset = {0, 0};
    quad->subImage.imageRect.extent = {static_cast<int32_t>(g_width),
                                       static_cast<int32_t>(g_height)};
    quad->subImage.imageArrayIndex = 0;
    quad->pose.position = {placed.position[0], placed.position[1], placed.position[2]};
    quad->pose.orientation = {placed.orientation[0], placed.orientation[1],
                              placed.orientation[2], placed.orientation[3]};
    quad->size = {placed.width, placed.height};
    return true;
}

void Destroy() {
    g_ready = false;
    g_drawn = false;
    g_acquired = false;
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        g_swapchain = XR_NULL_HANDLE;
    }
    g_images.clear();
    if (g_pso) {
        g_pso->Release();
        g_pso = nullptr;
    }
    if (g_root) {
        g_root->Release();
        g_root = nullptr;
    }
    if (g_rtvHeap) {
        g_rtvHeap->Release();
        g_rtvHeap = nullptr;
    }
}

}  // namespace tsv::xr::hudlayer
