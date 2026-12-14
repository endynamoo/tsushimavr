// vr-ui-capture: offline checks for the UI capture (src/render/UiCaptureRules.h; the D3D12 side
// in src/render/UiCapture.cpp).
//
// 1. The rules: ui_window.txt, the matte against the game's two UI blends (the trace of
//    2026-12-10: SRC_ALPHA/INV_SRC_ALPHA and ONE/INV_SRC_ALPHA), the ring, one capture a tick with
//    native stereo, the clean view, scale 2.
// 2. The method on the software device (WARP): a "game" UI pass (a two-colour scene, a UI
//    depth-stencil cleared depth only, draws with both blends, a draw hidden by the depth test, a
//    stencil mask and a draw through it) with each draw drawn again, as UiCapture.cpp does, into a
//    target cleared to black and one cleared to white, each with its own depth-stencil. Read back:
//    the unmatted UI over the image from before the pass must give the game's image after it, and
//    what the depth test or the stencil hid in the game's image must be clear in the UI.
//
//   build\bin\ui_capture_selftest.exe

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/UiCaptureRules.h"

using namespace tsv::uicapture;
using Microsoft::WRL::ComPtr;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// ---------------------------------------------------------------- the rules

void TestConfig() {
    int unknown = -1;
    Config c = ParseConfig(false, "", &unknown);
    Check("config: no file is off", !c.on && c.scale == 1 && c.menusInWindow && unknown == 0);
    c = ParseConfig(true, "", &unknown);
    Check("config: an empty file is on, scale 1, menus in the window", c.on && c.scale == 1 && c.menusInWindow);
    c = ParseConfig(true, "scale=2\r\nmenus=screen\n", &unknown);
    Check("config: scale=2 and menus=screen", c.on && c.scale == 2 && !c.menusInWindow && unknown == 0);
    c = ParseConfig(true, "# a note\non\nscale=3\nfoo\n", &unknown);
    Check("config: scale=3 and foo are not known (scale stays 1)", c.scale == 1 && unknown == 2);
    c = ParseConfig(true, "  scale=2  \n", &unknown);
    Check("config: spaces around a word", c.scale == 2 && unknown == 0);
}

// Draws with the game's blends over black and over white, the matte, and the composite over any
// background must be the game's own result.
void TestMatte() {
    struct Draw {
        bool premultiplied;
        float c[3];
        float a;
    };
    const Draw draws[] = {
        {false, {1.0f, 1.0f, 1.0f}, 1.0f},    // opaque white text
        {false, {0.9f, 0.2f, 0.1f}, 0.5f},    // half see-through red
        {true, {0.1f, 0.1f, 0.1f}, 0.6f},     // a dark premultiplied box (subtitles' backing)
        {false, {0.0f, 0.0f, 0.0f}, 0.75f},   // black, mostly opaque (the mask dropped these)
        {true, {0.0f, 0.0f, 0.0f}, 0.0f},     // nothing
    };
    const float backgrounds[][3] = {{0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, {0.3f, 0.6f, 0.9f},
                                    {0.8f, 0.1f, 0.4f}};
    // One, two and all of them stacked.
    for (int n = 1; n <= 5; ++n) {
        float black[3] = {0, 0, 0}, white[3] = {1, 1, 1};
        for (int k = 0; k < n; ++k) {
            const Draw& d = draws[k];
            for (int i = 0; i < 3; ++i) {
                black[i] = d.premultiplied ? BlendPremultiplied(d.c[i] * d.a, d.a, black[i])
                                           : BlendStraight(d.c[i], d.a, black[i]);
                white[i] = d.premultiplied ? BlendPremultiplied(d.c[i] * d.a, d.a, white[i])
                                           : BlendStraight(d.c[i], d.a, white[i]);
            }
        }
        float ui[4];
        Unmatte(black, white, ui);
        for (const auto& bg : backgrounds) {
            float game[3] = {bg[0], bg[1], bg[2]};
            for (int k = 0; k < n; ++k) {
                const Draw& d = draws[k];
                for (int i = 0; i < 3; ++i) {
                    game[i] = d.premultiplied ? BlendPremultiplied(d.c[i] * d.a, d.a, game[i])
                                              : BlendStraight(d.c[i], d.a, game[i]);
                }
            }
            bool ok = true;
            for (int i = 0; i < 3; ++i) ok = ok && Near(ui[i] + bg[i] * (1.0f - ui[3]), game[i], 1e-4f);
            char name[96];
            std::snprintf(name, sizeof name, "matte: %d draws over (%.1f %.1f %.1f)", n, bg[0], bg[1], bg[2]);
            Check(name, ok);
        }
    }
    float ui[4];
    const float none[3] = {0, 0, 0}, full[3] = {1, 1, 1};
    Unmatte(none, full, ui);
    Check("matte: nothing drawn is clear", ui[3] == 0.0f && ui[0] == 0.0f);
    const float opaqueBlack[3] = {0, 0, 0};
    Unmatte(opaqueBlack, opaqueBlack, ui);
    Check("matte: opaque black UI is kept (alpha 1)", ui[3] == 1.0f && ui[0] == 0.0f);
    const float bad[3] = {0.9f, 0.9f, 0.9f}, badWhite[3] = {1.0f, 1.0f, 1.0f};
    Unmatte(bad, badWhite, ui);
    Check("matte: colour never above alpha", ui[0] <= ui[3] + 1e-6f);
}

void TestRing() {
    Entry ring[kRing];
    Check("ring: the first pass takes an entry", ChooseRecord(ring, kRing) >= 0);
    for (int i = 0; i < kRing; ++i) ring[i].number = 10 + i;
    ring[0].held = true;
    ring[1].recording = true;
    Check("ring: never a held entry nor one being drawn; the oldest of the rest",
          ChooseRecord(ring, kRing) == 2);
    ring[2].held = ring[3].recording = true;
    Check("ring: none free", ChooseRecord(ring, kRing) == -1);

    Entry r[kRing];
    r[0] = Entry{};
    r[0].number = 5; r[0].frame = 100; r[0].done = true;
    r[1].number = 6; r[1].frame = 101; r[1].done = true;
    r[2].number = 7; r[2].frame = 102; r[2].recording = true;
    Check("present: the newest finished before the image", PickForPresent(r, kRing, 102) == 1);
    Check("present: not one of the image's own frame or later", PickForPresent(r, kRing, 101) == 0);
    Check("present: none too old", PickForPresent(r, kRing, 101 + kRing) == -1);

    Check("one a tick: native pairs leave the right eye out", !PublishThisImage(true, 7, 1));
    Check("one a tick: native pairs keep the left eye", PublishThisImage(true, 7, 0));
    Check("one a tick: AER publishes both eyes", PublishThisImage(false, 7, 1));
    Check("one a tick: mono", PublishThisImage(true, 0, 1));

    Entry a[kRing];
    a[0].number = 3; a[0].done = a[0].published = true; a[0].fence = 5;
    a[1].number = 4; a[1].done = a[1].published = true; a[1].fence = 6;
    a[2].number = 5; a[2].done = true;  // not published
    Check("acquire: the newest the GPU finished", ChooseAcquire(a, kRing, -1, 6) == 1);
    Check("acquire: not one whose fence has not passed", ChooseAcquire(a, kRing, -1, 5) == 0);
    Check("acquire: nothing yet", ChooseAcquire(a, kRing, -1, 4) == -1);
    a[1].held = true;
    Check("acquire: the held one again when nothing newer", ChooseAcquire(a, kRing, 1, 6) == 1);
    a[3].number = 9; a[3].done = a[3].published = true; a[3].fence = 7;
    Check("acquire: a newer one replaces the held one", ChooseAcquire(a, kRing, 1, 7) == 3);
    a[3].recording = true;
    Check("acquire: not one being drawn again", ChooseAcquire(a, kRing, 1, 7) == 1);
}

void TestViews() {
    Check("clean: the head's view, as today", CleanView(true, false, true, false));
    Check("clean: a menu without the window keeps its UI", !CleanView(false, false, true, true));
    Check("clean: a menu with the window and a capture", CleanView(false, true, true, true));
    Check("clean: a menu with the window but no capture keeps its UI", !CleanView(false, true, true, false));
    Check("clean: menus=screen keeps the menu on the screen", !CleanView(false, true, false, true));

    const Viewport v = ScaleViewport(Viewport{0, 0, 2560, 1440, 0, 1}, 2);
    Check("scale: viewport doubled, depth range kept", v.w == 5120 && v.h == 2880 && v.maxDepth == 1);
    const Rect r = ScaleRect(Rect{10, 20, 300, 400}, 2);
    Check("scale: scissor doubled", r.left == 20 && r.top == 40 && r.right == 600 && r.bottom == 800);
    Check("double: one target at scale 1", MayDouble(1, 1, false, false));
    Check("double: not with two targets", !MayDouble(2, 1, true, true));
    Check("double: scale 2 needs the viewport and scissor", !MayDouble(1, 2, true, false) && MayDouble(1, 2, true, true));
}

// ---------------------------------------------------------------- the software device

const char kShader[] = R"(
cbuffer C : register(b0) { float4 rect; float4 colour; float depth; float3 pad; };
float4 VS(uint id : SV_VertexID) : SV_Position {
    uint k = id % 6;  // two triangles
    float2 c[6] = { float2(0,0), float2(1,0), float2(0,1), float2(0,1), float2(1,0), float2(1,1) };
    float2 p = lerp(rect.xy, rect.zw, c[k]);
    return float4(p.x * 2 - 1, 1 - p.y * 2, depth, 1);
}
float4 PS() : SV_Target { return colour; }
)";

constexpr UINT kSize = 64;
constexpr DXGI_FORMAT kColour = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT kDepth = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;

struct Gpu {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    uint64_t value = 0;
};

ComPtr<ID3D12Resource> Texture(ID3D12Device* d, DXGI_FORMAT f, bool depth, D3D12_RESOURCE_STATES state) {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = kSize;
    desc.Height = kSize;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = f;
    desc.SampleDesc = {1, 0};
    desc.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> r;
    d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&r));
    return r;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{};
    x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition.pResource = r;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    x.Transition.StateBefore = a;
    x.Transition.StateAfter = b;
    return x;
}

enum Blend { kStraight, kPremultiplied, kStencilWrite };

ComPtr<ID3D12PipelineState> Pipeline(ID3D12Device* d, ID3D12RootSignature* root, ID3DBlob* vs, ID3DBlob* ps,
                                     Blend blend, bool stencilTest) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = root;
    desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    D3D12_RENDER_TARGET_BLEND_DESC& rt = desc.BlendState.RenderTarget[0];
    rt.BlendEnable = blend != kStencilWrite;
    rt.SrcBlend = blend == kPremultiplied ? D3D12_BLEND_ONE : D3D12_BLEND_SRC_ALPHA;
    rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = D3D12_BLEND_OP_ADD;
    rt.SrcBlendAlpha = rt.SrcBlend;
    rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    rt.LogicOp = D3D12_LOGIC_OP_NOOP;
    rt.RenderTargetWriteMask = blend == kStencilWrite ? 0 : D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.SampleMask = 0xFFFFFFFFu;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    D3D12_DEPTH_STENCIL_DESC& ds = desc.DepthStencilState;
    ds.DepthEnable = blend != kStencilWrite;
    ds.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    ds.StencilEnable = blend == kStencilWrite || stencilTest;
    ds.StencilReadMask = 0xFF;
    ds.StencilWriteMask = 0xFF;
    const D3D12_DEPTH_STENCILOP_DESC write{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                          D3D12_STENCIL_OP_REPLACE, D3D12_COMPARISON_FUNC_ALWAYS};
    const D3D12_DEPTH_STENCILOP_DESC test{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                         D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_EQUAL};
    ds.FrontFace = ds.BackFace = blend == kStencilWrite ? write : test;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = kColour;
    desc.DSVFormat = kDepth;
    desc.SampleDesc = {1, 0};
    ComPtr<ID3D12PipelineState> pso;
    d->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
    return pso;
}

struct Readback {
    ComPtr<ID3D12Resource> buffer;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
};

Readback CopyOut(Gpu& g, ID3D12Resource* texture, D3D12_RESOURCE_STATES state) {
    Readback rb;
    UINT64 total = 0;
    const D3D12_RESOURCE_DESC desc = texture->GetDesc();
    g.device->GetCopyableFootprints(&desc, 0, 1, 0, &rb.footprint, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC buf{};
    buf.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buf.Width = total;
    buf.Height = 1;
    buf.DepthOrArraySize = 1;
    buf.MipLevels = 1;
    buf.SampleDesc = {1, 0};
    buf.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    g.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buf, D3D12_RESOURCE_STATE_COPY_DEST,
                                      nullptr, IID_PPV_ARGS(&rb.buffer));
    const D3D12_RESOURCE_BARRIER in = Transition(texture, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    g.list->ResourceBarrier(1, &in);
    D3D12_TEXTURE_COPY_LOCATION dst{rb.buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    dst.PlacedFootprint = rb.footprint;
    D3D12_TEXTURE_COPY_LOCATION src{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    src.SubresourceIndex = 0;
    g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    const D3D12_RESOURCE_BARRIER out = Transition(texture, D3D12_RESOURCE_STATE_COPY_SOURCE, state);
    g.list->ResourceBarrier(1, &out);
    return rb;
}

void Pixel(const Readback& rb, UINT x, UINT y, float out[4]) {
    uint8_t* data = nullptr;
    rb.buffer->Map(0, nullptr, reinterpret_cast<void**>(&data));
    const uint8_t* p = data + rb.footprint.Footprint.RowPitch * y + 4 * x;
    for (int i = 0; i < 4; ++i) out[i] = p[i] / 255.0f;
    rb.buffer->Unmap(0, nullptr);
}

void TestSoftwareDevice() {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    Gpu g;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
        FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.device)))) {
        std::printf("SKIP the software device (no WARP)\n");
        return;
    }
    D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_DIRECT};
    g.device->CreateCommandQueue(&qd, IID_PPV_ARGS(&g.queue));
    g.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g.allocator));
    g.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g.allocator.Get(), nullptr,
                                IID_PPV_ARGS(&g.list));
    g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g.fence));

    ComPtr<ID3DBlob> vs, ps, err;
    if (FAILED(D3DCompile(kShader, sizeof kShader - 1, "ui", nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vs, &err)) ||
        FAILED(D3DCompile(kShader, sizeof kShader - 1, "ui", nullptr, nullptr, "PS", "ps_5_0", 0, 0, &ps, &err))) {
        Check("software: the shader compiles", false);
        return;
    }
    D3D12_ROOT_PARAMETER param{};
    param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    param.Constants = {0, 0, 12};
    param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rsd{1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> rsBlob;
    D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &rsBlob, &err);
    ComPtr<ID3D12RootSignature> root;
    g.device->CreateRootSignature(0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(), IID_PPV_ARGS(&root));
    ComPtr<ID3D12PipelineState> straight = Pipeline(g.device.Get(), root.Get(), vs.Get(), ps.Get(), kStraight, false);
    ComPtr<ID3D12PipelineState> premult = Pipeline(g.device.Get(), root.Get(), vs.Get(), ps.Get(), kPremultiplied, false);
    ComPtr<ID3D12PipelineState> stencilWrite = Pipeline(g.device.Get(), root.Get(), vs.Get(), ps.Get(), kStencilWrite, false);
    ComPtr<ID3D12PipelineState> stencilTest = Pipeline(g.device.Get(), root.Get(), vs.Get(), ps.Get(), kStraight, true);
    Check("software: the pipelines are made", straight && premult && stencilWrite && stencilTest);
    if (!straight || !premult || !stencilWrite || !stencilTest) return;

    // The game's UI target and depth; the mod's two targets and their depths.
    ComPtr<ID3D12Resource> game = Texture(g.device.Get(), kColour, false, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ComPtr<ID3D12Resource> before = Texture(g.device.Get(), kColour, false, D3D12_RESOURCE_STATE_COPY_DEST);
    ComPtr<ID3D12Resource> black = Texture(g.device.Get(), kColour, false, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ComPtr<ID3D12Resource> white = Texture(g.device.Get(), kColour, false, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ComPtr<ID3D12Resource> gameDepth = Texture(g.device.Get(), kDepth, true, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ComPtr<ID3D12Resource> blackDepth = Texture(g.device.Get(), kDepth, true, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ComPtr<ID3D12Resource> whiteDepth = Texture(g.device.Get(), kDepth, true, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ComPtr<ID3D12DescriptorHeap> rtvHeap, dsvHeap;
    D3D12_DESCRIPTOR_HEAP_DESC rh{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3};
    D3D12_DESCRIPTOR_HEAP_DESC dh{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 3};
    g.device->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&rtvHeap));
    g.device->CreateDescriptorHeap(&dh, IID_PPV_ARGS(&dsvHeap));
    const UINT rs = g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    const UINT dsStep = g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv[3], dsv[3];
    ID3D12Resource* colours[3] = {game.Get(), black.Get(), white.Get()};
    ID3D12Resource* depths[3] = {gameDepth.Get(), blackDepth.Get(), whiteDepth.Get()};
    for (int i = 0; i < 3; ++i) {
        rtv[i] = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv[i].ptr += i * rs;
        dsv[i] = dsvHeap->GetCPUDescriptorHandleForHeapStart();
        dsv[i].ptr += i * dsStep;
        g.device->CreateRenderTargetView(colours[i], nullptr, rtv[i]);
        g.device->CreateDepthStencilView(depths[i], nullptr, dsv[i]);
    }

    // The scene: two colours, left and right; then the image from before the UI pass.
    const float left[4] = {0.2f, 0.5f, 0.8f, 1.0f};
    const float right[4] = {0.9f, 0.6f, 0.1f, 1.0f};
    const D3D12_RECT rightHalf{static_cast<LONG>(kSize / 2), 0, static_cast<LONG>(kSize), static_cast<LONG>(kSize)};
    g.list->ClearRenderTargetView(rtv[0], left, 0, nullptr);
    g.list->ClearRenderTargetView(rtv[0], right, 1, &rightHalf);
    {
        const D3D12_RESOURCE_BARRIER b = Transition(game.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        g.list->ResourceBarrier(1, &b);
        g.list->CopyResource(before.Get(), game.Get());
        const D3D12_RESOURCE_BARRIER back = Transition(game.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g.list->ResourceBarrier(1, &back);
    }
    // The UI pass: its depth cleared depth only (the game's); the mod's cleared as UiCapture's Start.
    const float zero[4] = {0, 0, 0, 0}, one[4] = {1, 1, 1, 1};
    g.list->ClearDepthStencilView(dsv[0], D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
    g.list->ClearRenderTargetView(rtv[1], zero, 0, nullptr);
    g.list->ClearRenderTargetView(rtv[2], one, 0, nullptr);
    g.list->ClearDepthStencilView(dsv[1], D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
    g.list->ClearDepthStencilView(dsv[2], D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

    g.list->SetGraphicsRootSignature(root.Get());
    g.list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const D3D12_VIEWPORT vp{0, 0, static_cast<float>(kSize), static_cast<float>(kSize), 0, 1};
    const D3D12_RECT sc{0, 0, static_cast<LONG>(kSize), static_cast<LONG>(kSize)};
    g.list->RSSetViewports(1, &vp);
    g.list->RSSetScissorRects(1, &sc);
    g.list->OMSetRenderTargets(1, &rtv[0], FALSE, &dsv[0]);

    struct UiDraw {
        ID3D12PipelineState* pso;
        float rect[4];  // 0..1, x0 y0 x1 y1
        float colour[4];
        float depth;
        UINT stencil;
    };
    // Pixels (in 64ths): the bar 8..56 x 8..16 (straight, half see-through red); a white box
    // 16..32 x 24..40 at depth 0.3 (premultiplied, opaque); a box 24..40 x 24..40 at depth 0.6
    // behind it (only 32..40 shows); a stencil mask 40..56 x 40..56 and a full-screen black wash
    // through it at 0.75; a dark subtitle backing 4..60 x 58..62 (premultiplied 0.6).
    const UiDraw draws[] = {
        {straight.Get(), {0.125f, 0.125f, 0.875f, 0.25f}, {0.9f, 0.2f, 0.1f, 0.5f}, 0.5f, 0},
        {premult.Get(), {0.25f, 0.375f, 0.5f, 0.625f}, {1.0f, 1.0f, 1.0f, 1.0f}, 0.3f, 0},
        {straight.Get(), {0.375f, 0.375f, 0.625f, 0.625f}, {0.1f, 0.9f, 0.1f, 1.0f}, 0.6f, 0},
        {stencilWrite.Get(), {0.625f, 0.625f, 0.875f, 0.875f}, {0, 0, 0, 0}, 0.5f, 1},
        {stencilTest.Get(), {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.75f}, 0.9f, 1},
        {premult.Get(), {0.0625f, 0.90625f, 0.9375f, 0.96875f}, {0.06f, 0.06f, 0.06f, 0.6f}, 0.5f, 0},
    };
    for (const UiDraw& d : draws) {
        float constants[12] = {d.rect[0], d.rect[1], d.rect[2], d.rect[3],
                               d.colour[0], d.colour[1], d.colour[2], d.colour[3], d.depth, 0, 0, 0};
        g.list->SetPipelineState(d.pso);
        g.list->OMSetStencilRef(d.stencil);
        g.list->SetGraphicsRoot32BitConstants(0, 12, constants, 0);
        g.list->DrawInstanced(6, 1, 0, 0);  // the game's own draw
        // UiCapture.cpp RunDraw: the same draw over black and over white, the game's binding back.
        g.list->OMSetRenderTargets(1, &rtv[1], FALSE, &dsv[1]);
        g.list->DrawInstanced(6, 1, 0, 0);
        g.list->OMSetRenderTargets(1, &rtv[2], FALSE, &dsv[2]);
        g.list->DrawInstanced(6, 1, 0, 0);
        g.list->OMSetRenderTargets(1, &rtv[0], FALSE, &dsv[0]);
    }
    Readback rbBefore = CopyOut(g, before.Get(), D3D12_RESOURCE_STATE_COPY_DEST);
    Readback rbAfter = CopyOut(g, game.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    Readback rbBlack = CopyOut(g, black.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    Readback rbWhite = CopyOut(g, white.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    g.list->Close();
    ID3D12CommandList* lists[] = {g.list.Get()};
    g.queue->ExecuteCommandLists(1, lists);
    g.queue->Signal(g.fence.Get(), ++g.value);
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g.fence->SetEventOnCompletion(g.value, event);
    WaitForSingleObject(event, 10000);
    CloseHandle(event);
    Check("software: the device is alive", SUCCEEDED(g.device->GetDeviceRemovedReason()));

    // Every pixel: the UI over the image from before gives the game's image after the pass.
    float worst = 0.0f;
    for (UINT y = 0; y < kSize; ++y) {
        for (UINT x = 0; x < kSize; ++x) {
            float b[4], w[4], pre[4], post[4], ui[4];
            Pixel(rbBlack, x, y, b);
            Pixel(rbWhite, x, y, w);
            Pixel(rbBefore, x, y, pre);
            Pixel(rbAfter, x, y, post);
            Unmatte(b, w, ui);
            for (int i = 0; i < 3; ++i) {
                worst = std::fmax(worst, std::fabs(ui[i] + pre[i] * (1.0f - ui[3]) - post[i]));
            }
        }
    }
    std::printf("software: the composite's worst difference from the game's image: %.4f\n", worst);
    Check("software: UI over the world before = the game's image after (within 4/255)", worst <= 4.0f / 255.0f);

    const auto alphaAt = [&](UINT x, UINT y) {
        float b[4], w[4], ui[4];
        Pixel(rbBlack, x, y, b);
        Pixel(rbWhite, x, y, w);
        Unmatte(b, w, ui);
        return ui[3];
    };
    Check("software: nothing drawn is clear", alphaAt(2, 30) < 0.01f);
    Check("software: the half see-through bar is half", Near(alphaAt(10, 12), 0.5f, 0.02f));
    Check("software: the white box is opaque", alphaAt(20, 30) > 0.99f);
    Check("software: the green box hidden by the depth test is not in the UI",
          Near(alphaAt(28, 30), 1.0f, 0.01f) && [&] {
              float b[4];
              Pixel(rbBlack, 28, 30, b);
              return b[1] > 0.95f && b[0] > 0.95f;  // white, not green
          }());
    Check("software: the green box shows beside it", alphaAt(36, 30) > 0.99f);
    Check("software: the black wash only through the stencil mask",
          Near(alphaAt(48, 48), 0.75f, 0.02f) && alphaAt(20, 48) < 0.01f);
    Check("software: the dark subtitle backing is kept (alpha 0.6)", Near(alphaAt(32, 60), 0.6f, 0.02f));
}

}  // namespace

int main() {
    TestConfig();
    TestMatte();
    TestRing();
    TestViews();
    TestSoftwareDevice();
    std::printf("ui_capture_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
