#include "xr/UiWindowLayer.h"

#include <cmath>
#include <initializer_list>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "render/ShaderSet.h"
#include "xr/LayerStall.h"
#include "xr/XrCapture.h"

namespace tsv::xr::uiwindowlayer {
namespace uw = tsv::uiwindow;
namespace {

ID3D12Device* g_device = nullptr;
XrSession g_session = XR_NULL_HANDLE;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;
std::wstring g_dir;

// The switch.
bool g_enabled = false;
bool g_checked = false;
uint64_t g_lastCheck = 0;
std::string g_text;
uw::Settings g_settings;

// What it is showing.
uw::Mode g_mode = uw::Mode::Hidden;
bool g_modeLogged = false;
int g_switchesInSecond = 0;
uint64_t g_secondStart = 0;
bool g_flickerLogged = false;

// Made the first time it is shown.
bool g_pipelineTried = false;
bool g_pipelineMade = false;
ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
ID3D12DescriptorHeap* g_srvHeap = nullptr;  // t0 and t1, written each frame
UINT g_srvSize = 0;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
uw::Extent g_extent;  // the image's part of the swapchain
std::vector<XrSwapchainImageD3D12KHR> g_images;
ID3D12DescriptorHeap* g_rtvHeap = nullptr;
UINT g_rtvSize = 0;
bool g_acquired = false;
uint32_t g_chainFailures = 0;

// The last Record.
bool g_drawn = false;
uw::Mode g_drawnMode = uw::Mode::Hidden;
float g_aspect = 9.0f / 16.0f;  // the image's height over its width
uitex::Rect g_strip = uitex::kNoRect;  // the subtitles' band drawn on the strip
uint32_t g_stripW = 0, g_stripH = 0;
uint64_t g_gameFrame = 0;
uint64_t g_number = 0;
bool g_stubDrawn = false;
bool g_decode = false;

// Where (the HUD band; a menu is where the screen is).
hud::Anchor g_hudAnchor;
hud::Anchor g_subtitleAnchor;
uw::RecenterWatch g_recenter;
bool g_hudShownLast = false;
LARGE_INTEGER g_last{};
uint64_t g_lastStatus = 0;
uint64_t g_shownFrames = 0;

template <typename T>
void SafeRelease(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

bool IsSrgb(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
           f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
}

void ReadSwitch(bool force) {
    const uint64_t now = GetTickCount64();
    if (!force && g_checked && now - g_lastCheck < 1000) return;
    g_lastCheck = now;
    bool there = false;
    const std::string text = switches::SwitchText(g_dir, L"ui_window.txt", &there);
    if (g_checked && there == g_enabled && text == g_text) return;
    g_checked = true;
    g_enabled = there;
    g_text = text;
    g_settings = uw::Parse(text);
    if (!there) {
        Log("ui window: the window is not used (no ui_window.txt): the UI stays on the floating screen "
            "and the HUD's quads");
        return;
    }
    const uw::Settings& s = g_settings;
    Log("ui window: the window's numbers (ui_window.txt): stub=%d menus=%s hud=%d subtitles=%d; hud band "
        "%.0f deg, %.0f deg below hud.txt's tilt, hole %.2f; subtitles %.2f m, %.0f deg for the image, "
        "%.0f deg low, follow %.0f deg; opacity %.2f",
        s.stub ? 1 : 0, s.menus ? "window" : "screen", s.hud ? 1 : 0, s.subtitles ? 1 : 0, s.hudWidth,
        s.hudDrop, s.hudHole, s.subtitleDistance, s.subtitleSize, s.subtitleDrop, s.subtitleFollow,
        s.opacity);
}

bool MakePipeline() {
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 2;  // t0 black, t1 white
    range.BaseShaderRegister = 0;
    D3D12_ROOT_PARAMETER parameter[2]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable.NumDescriptorRanges = 1;
    parameter[0].DescriptorTable.pDescriptorRanges = &range;
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants.ShaderRegister = 0;
    parameter[1].Constants.Num32BitValues = 20;
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;  // the window is a little smaller than the UI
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
    ID3DBlob* error = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error);
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           IID_PPV_ARGS(&g_root));
    }
    SafeRelease(error);
    SafeRelease(signature);
    if (FAILED(hr)) {
        Log("ui window: root signature failed (0x%08X)", static_cast<unsigned>(hr));
        return false;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = g_format;
    pso.SampleDesc = {1, 0};
    shaders::Kind kind = shaders::Kind::Dxil;
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(g_device, pso, "ui_window", &g_pso, &kind, &step);
    if (FAILED(hr)) {
        Log("ui window: %s failed (0x%08X)", step, static_cast<unsigned>(hr));
        return false;
    }
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = 2;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(hr = g_device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&g_srvHeap)))) {
        Log("ui window: SRV heap failed (0x%08X)", static_cast<unsigned>(hr));
        return false;
    }
    g_srvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    Log("ui window: pipeline ready (shaders %s)", shaders::KindName(kind));
    return true;
}

void DestroySwapchain() {
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        g_swapchain = XR_NULL_HANDLE;
    }
    g_images.clear();
    SafeRelease(g_rtvHeap);
    g_extent = {};
}

// A swapchain for an image of `want` (plus the subtitles' strip below it).
bool MakeSwapchain(const uw::Extent& want) {
    const uint32_t height = want.height + uw::kStripHeight;
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = want.width;
    info.height = height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain);
    if (XR_FAILED(result)) {
        Log("ui window: swapchain %ux%u failed (%d)", want.width, height, static_cast<int>(result));
        g_swapchain = XR_NULL_HANDLE;
        return false;
    }
    layerstall::Chains().Create(layerstall::Chain::UiWindow);
    uint32_t count = 0;
    result = xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()));
    }
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = count;
    if (XR_FAILED(result) || !count || FAILED(g_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_rtvHeap)))) {
        Log("ui window: swapchain images or their views failed (%d)", static_cast<int>(result));
        DestroySwapchain();
        return false;
    }
    g_rtvSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (const XrSwapchainImageD3D12KHR& image : g_images) {
        D3D12_RENDER_TARGET_VIEW_DESC desc{};
        desc.Format = g_format;
        desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        g_device->CreateRenderTargetView(image.texture, &desc, rtv);
        rtv.ptr += g_rtvSize;
    }
    g_extent = want;
    Log("ui window: swapchain %ux%u (the UI image %ux%u at its own shape, the subtitles' strip %ux%u) "
        "format=%d%s images=%u",
        want.width, height, want.width, want.height, want.width, uw::kStripHeight, static_cast<int>(g_format),
        IsSrgb(g_format) ? " (sRGB: the UI's colours are decoded)" : "", count);
    return true;
}

// The pipeline the first time it is shown (one at a time, in play: render/ShaderSet.h), and a
// swapchain for the image's shape (made again when the UI's size changes).
bool Ready(const uw::Extent& want) {
    if (!g_device || g_session == XR_NULL_HANDLE || g_format == DXGI_FORMAT_UNKNOWN) return false;
    if (!g_pipelineTried) {
        g_pipelineTried = true;
        g_pipelineMade = MakePipeline();
        if (!g_pipelineMade) {
            Log("ui window: NOT available (see above): the UI stays on the floating screen and the HUD's "
                "quads");
        }
    }
    if (!g_pipelineMade) return false;
    if (g_swapchain != XR_NULL_HANDLE && uw::Serves(g_extent, want)) return true;
    if (g_swapchain != XR_NULL_HANDLE) {
        Log("ui window: the UI's size changed (%ux%u -> %ux%u): a new swapchain", g_extent.width, g_extent.height,
            want.width, want.height);
        DestroySwapchain();
    }
    if (g_chainFailures >= 3) return false;  // logged each time; then left alone
    if (!MakeSwapchain(want)) {
        ++g_chainFailures;
        return false;
    }
    return true;
}

void WriteSrv(int at, ID3D12Resource* resource, DXGI_FORMAT format) {
    D3D12_CPU_DESCRIPTOR_HANDLE handle = g_srvHeap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(at) * g_srvSize;
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = resource && format != DXGI_FORMAT_UNKNOWN ? format : DXGI_FORMAT_R8G8B8A8_UNORM;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    g_device->CreateShaderResourceView(resource, &view, handle);  // null: a null view, reads 0
}

void Draw(ID3D12GraphicsCommandList* list, const D3D12_VIEWPORT& viewport, const uitex::Rect& part,
          const uitex::Rect& hole0, const uitex::Rect& hole1, bool stub, const Source& source) {
    const D3D12_RECT scissor{static_cast<LONG>(viewport.TopLeftX), static_cast<LONG>(viewport.TopLeftY),
                             static_cast<LONG>(viewport.TopLeftX + viewport.Width),
                             static_cast<LONG>(viewport.TopLeftY + viewport.Height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    const bool matte = !stub && source.meta.matte && source.white;
    const float constants[20] = {part.u0,  part.v0,  part.u1,  part.v1,
                                 hole0.u0, hole0.v0, hole0.u1, hole0.v1,
                                 hole1.u0, hole1.v0, hole1.u1, hole1.v1,
                                 stub ? 1.0f : 0.0f,
                                 !stub && !matte && !source.meta.premultiplied ? 1.0f : 0.0f,
                                 g_settings.opacity,
                                 !stub && g_decode ? 1.0f : 0.0f,
                                 matte ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    list->SetGraphicsRoot32BitConstants(1, 20, constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
}

float Seconds() {
    LARGE_INTEGER now{}, frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    float dt = 0.0f;
    if (g_last.QuadPart != 0) {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - g_last.QuadPart) /
                                static_cast<double>(frequency.QuadPart));
    }
    g_last = now;
    return dt > 0.5f ? 0.5f : dt;
}

XrPosef Pose(const float position[3], const float orientation[4]) {
    XrPosef p{};
    p.orientation = {orientation[0], orientation[1], orientation[2], orientation[3]};
    p.position = {position[0], position[1], position[2]};
    return p;
}

XrSwapchainSubImage ImageRect() {
    XrSwapchainSubImage sub{};
    sub.swapchain = g_swapchain;
    sub.imageRect = {{0, 0}, {static_cast<int32_t>(g_extent.width), static_cast<int32_t>(g_extent.height)}};
    sub.imageArrayIndex = 0;
    return sub;
}

void StatusLine(const char* where, float degrees) {
    const uint64_t now = GetTickCount64();
    ++g_shownFrames;
    if (now - g_lastStatus < 10000) return;
    g_lastStatus = now;
    Log("ui window: showing %s (%s, image %llu of game frame %llu): %ux%u, %.0f deg, %.1f image pixels a "
        "degree; subtitles %s; %llu frames shown",
        where, g_stubDrawn ? "the test card" : "the capture", static_cast<unsigned long long>(g_number),
        static_cast<unsigned long long>(g_gameFrame), g_extent.width, g_extent.height, degrees,
        uw::PixelsPerDegree(g_extent.width, degrees), g_stripW ? "on their own strip" : "with the rest",
        static_cast<unsigned long long>(g_shownFrames));
}

}  // namespace

void Init(ID3D12Device* device, XrSession session, DXGI_FORMAT format, const std::wstring& dir) {
    g_device = device;
    g_session = session;
    g_format = format;
    g_dir = dir;
    ReadSwitch(true);
}

bool Enabled() {
    ReadSwitch(false);
    return g_enabled;
}

const uiwindow::Settings& CurrentSettings() { return g_settings; }

uiwindow::Mode Decide(const uiwindow::Inputs& given) {
    uw::Inputs in = given;
    in.enabled = Enabled();
    const char* reason = "";
    const uw::Mode mode = uw::ChooseMode(g_settings, in, &reason);
    if (mode != g_mode || !g_modeLogged) {
        const uint64_t now = GetTickCount64();
        if (now - g_secondStart >= 1000) {
            g_secondStart = now;
            g_switchesInSecond = 0;
        }
        ++g_switchesInSecond;
        if (g_switchesInSecond <= 4) {
            g_flickerLogged = false;
            if (in.enabled) {  // without the file ReadSwitch said so
                Log("ui window: %s -> %s (%s; capture %s, kind %s)", uw::ModeName(g_mode), uw::ModeName(mode),
                    reason, g_settings.stub ? "stub" : (in.meta.valid ? "there" : "none"),
                    uitex::KindName(in.meta.kind));
            }
        } else if (!g_flickerLogged) {
            g_flickerLogged = true;
            Log("ui window: flickering (%d changes in a second; now %s, %s)", g_switchesInSecond,
                uw::ModeName(mode), reason);
        }
        g_modeLogged = true;
        g_mode = mode;
    }
    return mode;
}

uiwindow::Mode CurrentMode() { return g_mode; }

bool Record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap, const Source& source) {
    g_drawn = false;
    if (g_mode == uw::Mode::Hidden || !list || g_acquired) return false;
    const bool stub = g_settings.stub;
    if (!stub && (!source.meta.valid || !source.black)) return false;
    const uw::Extent want = stub ? uw::ImageExtent(0, 0) : uw::ImageExtent(source.meta.width, source.meta.height);
    if (!Ready(want)) return false;
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult result = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("ui window: acquire failed (%d)", static_cast<int>(result));
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    result = xrWaitSwapchainImage(g_swapchain, &wait);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;  // an image whose wait failed is not released
        if (++failures <= 3) Log("ui window: wait failed (%d)", static_cast<int>(result));
        return false;
    }
    g_acquired = true;
    layerstall::Chains().Acquire(layerstall::Chain::UiWindow);

    // The capture's textures rest in COMMON: moved to a shader read here and back to COMMON after
    // the draws (render/UiWindowShared.h). The previous frame's reads are done (the XR thread waits
    // for its list), so the two views are written again here.
    WriteSrv(0, stub ? nullptr : source.black, source.format);
    WriteSrv(1, stub ? nullptr : (source.white ? source.white : source.black), source.format);
    g_decode = uw::DecodeFor(IsSrgb(g_format), IsSrgb(source.format));

    // Acquired in RENDER_TARGET (XR_KHR_D3D12_enable), released in it: no transition.
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += static_cast<SIZE_T>(index) * g_rtvSize;
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // see-through where nothing is drawn
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, clear, 0, nullptr);
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    ID3D12DescriptorHeap* heaps[] = {g_srvHeap};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootDescriptorTable(0, g_srvHeap->GetGPUDescriptorHandleForHeapStart());
    D3D12_RESOURCE_BARRIER reads[2]{};
    UINT readCount = 0;
    for (ID3D12Resource* r : {stub ? nullptr : source.black, stub ? nullptr : source.white}) {
        if (!r) continue;
        D3D12_RESOURCE_BARRIER& b = reads[readCount++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
        b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    }
    if (readCount) list->ResourceBarrier(readCount, reads);

    g_aspect = floatui::ImageAspect(stub ? want.width : source.meta.width, stub ? want.height : source.meta.height);
    g_gameFrame = source.meta.gameFrame;
    g_number = source.meta.number;
    g_stubDrawn = stub;
    g_strip = uw::SubtitleRect(g_settings, g_mode, source.meta);
    const uitex::Rect hole = uw::HudHole(g_settings, g_mode);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(g_extent.width), static_cast<float>(g_extent.height),
                            0.0f, 1.0f};
    // The image, the subtitles' band left out when it has a strip of its own (no double image).
    Draw(list, viewport, uitex::Rect{}, hole, g_strip, stub, source);
    uw::StripExtent(g_strip, g_aspect, g_extent.width, &g_stripW, &g_stripH);
    if (g_stripW && g_stripH) {
        viewport = {static_cast<float>((g_extent.width - g_stripW) / 2), static_cast<float>(g_extent.height),
                    static_cast<float>(g_stripW), static_cast<float>(g_stripH), 0.0f, 1.0f};
        Draw(list, viewport, g_strip, uitex::kNoRect, uitex::kNoRect, stub, source);
    }
    for (UINT i = 0; i < readCount; ++i) {
        reads[i].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        reads[i].Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
    }
    if (readCount) list->ResourceBarrier(readCount, reads);
    if (heap) {
        ID3D12DescriptorHeap* back[] = {heap};
        list->SetDescriptorHeaps(1, back);
    }
    xrcapture::Tap(list, g_swapchain, g_images[index].texture, g_format);  // xr_capture.txt
    g_drawn = true;
    g_drawnMode = g_mode;
    return true;
}

void Release() {
    if (!g_acquired) return;
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_swapchain, &release);
    layerstall::Chains().Release(layerstall::Chain::UiWindow);
    g_acquired = false;
}

const XrCompositionLayerBaseHeader* MenuLayer(const XrCompositionLayerBaseHeader* screen,
                                              XrCompositionLayerQuad* quad,
                                              XrCompositionLayerCylinderKHR* cylinder) {
    if (!g_drawn || g_drawnMode != uw::Mode::Menu || !screen || !quad || !cylinder) return nullptr;
    if (screen->type == XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR) {
        *cylinder = *reinterpret_cast<const XrCompositionLayerCylinderKHR*>(screen);
        cylinder->next = nullptr;
        cylinder->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // premultiplied
        cylinder->subImage = ImageRect();
        StatusLine("a menu on the screen's cylinder", cylinder->centralAngle / uw::kDeg);
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(cylinder);
    }
    if (screen->type == XR_TYPE_COMPOSITION_LAYER_QUAD) {  // no cylinder layers: the flat screen
        *quad = *reinterpret_cast<const XrCompositionLayerQuad*>(screen);
        quad->next = nullptr;
        quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        quad->subImage = ImageRect();
        StatusLine("a menu on the screen's quad", 0.0f);
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(quad);
    }
    return nullptr;
}

uint32_t HudLayers(XrSpace space, const float head[3], const float headOrientation[4], uint64_t recenters,
                   const hud::Settings& hudSettings, XrCompositionLayerQuad quads[2],
                   const XrCompositionLayerBaseHeader** out, uint32_t room) {
    const float dt = Seconds();
    const bool recentered = g_recenter.Changed(recenters);
    const bool show = g_drawn && g_drawnMode == uw::Mode::Hud && head && headOrientation && quads && out && room > 0;
    // The band and the strip come back in front when they show again, and with the recenter.
    if (show && (!g_hudShownLast || recentered)) {
        if (g_hudShownLast) Log("ui window: the HUD band placed in front again by the recenter");
        g_hudAnchor = hud::Anchor{};
        g_subtitleAnchor = hud::Anchor{};
    }
    g_hudShownLast = show;
    if (!show) return 0;
    const uw::Settings& s = g_settings;
    float yaw = 0.0f, pitch = 0.0f;
    hud::YawPitch(headOrientation, &yaw, &pitch);  // as the HUD's quads take them
    if (g_hudAnchor.Update(hudSettings, yaw, pitch, dt)) {
        Log("ui window: the HUD band glides back in front (%d)", g_hudAnchor.glides);
    }
    const hud::Quad band = uw::HudQuad(s, hudSettings, g_hudAnchor, head, g_aspect);
    quads[0] = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quads[0].layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // premultiplied
    quads[0].space = space;
    quads[0].eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quads[0].subImage = ImageRect();
    quads[0].pose = Pose(band.position, band.orientation);
    quads[0].size = {band.width, band.height};
    out[0] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quads[0]);
    uint32_t n = 1;
    if (room > 1 && g_stripW && g_stripH) {
        if (g_subtitleAnchor.Update(uw::SubtitleFollow(s), yaw, 0.0f, dt)) {
            Log("ui window: the subtitles glide back in front (%d)", g_subtitleAnchor.glides);
        }
        const hud::Quad strip = uw::SubtitleQuad(s, g_subtitleAnchor, head, g_aspect, g_strip);
        quads[1] = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        quads[1].layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        quads[1].space = space;
        quads[1].eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        quads[1].subImage.swapchain = g_swapchain;
        quads[1].subImage.imageRect = {
            {static_cast<int32_t>((g_extent.width - g_stripW) / 2), static_cast<int32_t>(g_extent.height)},
            {static_cast<int32_t>(g_stripW), static_cast<int32_t>(g_stripH)}};
        quads[1].pose = Pose(strip.position, strip.orientation);
        quads[1].size = {strip.width, strip.height};
        out[1] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quads[1]);
        n = 2;
    }
    StatusLine("the HUD band", s.hudWidth);
    return n;
}

void Destroy() {
    Release();
    DestroySwapchain();
    SafeRelease(g_srvHeap);
    SafeRelease(g_pso);
    SafeRelease(g_root);
    g_pipelineTried = false;
    g_pipelineMade = false;
    g_chainFailures = 0;
    g_drawn = false;
    g_hudAnchor = hud::Anchor{};
    g_subtitleAnchor = hud::Anchor{};
    g_hudShownLast = false;
    g_recenter = uw::RecenterWatch{};
    g_last = {};
}

}  // namespace tsv::xr::uiwindowlayer
