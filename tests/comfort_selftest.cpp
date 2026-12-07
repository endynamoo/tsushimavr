// Offline checks for the comfort options (src/xr/Comfort.h): turn_mode.txt and snap turn's
// flick, the snap's fade, comfort_vignette.txt and the vignette's amount and shape; and the
// vignette drawn on the software device (render/Vignette.cpp, shaders/vignette.hlsl), as DXIL
// and as DXBC.
//
//   build\bin\comfort_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "render/ShaderSet.h"
#include "render/Vignette.h"
#include "xr/Comfort.h"

using namespace tsv::comfort;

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

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

void TestTurnMode() {
    Check("turn: no file is smooth", !ParseTurnMode(false, "snap 45").snap);
    Check("turn: smooth", !ParseTurnMode(true, "smooth\n").snap && ParseTurnMode(true, "smooth").known);
    Check("turn: an empty file is smooth", !ParseTurnMode(true, "").snap);
    const TurnMode snap = ParseTurnMode(true, "snap 30\r\n");
    Check("turn: snap 30", snap.snap && snap.degrees == 30.0f && !snap.fade && snap.known);
    const TurnMode bare = ParseTurnMode(true, "SNAP");
    Check("turn: snap alone is 45 degrees", bare.snap && bare.degrees == kSnapDefault);
    const TurnMode fade = ParseTurnMode(true, "snap 60 fade");
    Check("turn: snap with a fade", fade.snap && fade.degrees == 60.0f && fade.fade);
    const TurnMode fadeFirst = ParseTurnMode(true, "snap fade 90");
    Check("turn: the words in any order", fadeFirst.snap && fadeFirst.degrees == 90.0f && fadeFirst.fade);
    Check("turn: a bare number is a snap", ParseTurnMode(true, "22.5").snap &&
                                               ParseTurnMode(true, "22.5").degrees == 22.5f);
    Check("turn: 0 is smooth", !ParseTurnMode(true, "0").snap);
    Check("turn: too small is the smallest", ParseTurnMode(true, "snap 2").degrees == kSnapLowest);
    Check("turn: too big is the biggest", ParseTurnMode(true, "snap 500").degrees == kSnapHighest);
    Check("turn: a negative step is its size", ParseTurnMode(true, "snap -30").degrees == 30.0f);
    const TurnMode odd = ParseTurnMode(true, "teleport");
    Check("turn: anything else is smooth, and said", !odd.snap && !odd.known);
    Check("turn: same", Same(ParseTurnMode(true, "snap 45"), ParseTurnMode(true, "snap")) &&
                            !Same(snap, fade));
    // The game's heading: counter-clockwise from above is positive, so right is negative.
    Check("turn: right is clockwise", Near(SnapRadians(1, 45.0f), -0.785398f));
    Check("turn: left is counter-clockwise", Near(SnapRadians(-1, 90.0f), 1.570796f));
}

// A stick moved through `path` at 90 updates a second; the snaps it made.
struct Stick {
    SnapTurn snap;
    uint64_t now = 1000000;
    int right = 0, left = 0;
    void Hold(float x, float y, int ms) {
        for (int t = 0; t < ms; t += 11) {
            const int d = snap.Update(x, y, now);
            right += d > 0 ? 1 : 0;
            left += d < 0 ? 1 : 0;
            now += 11;
        }
    }
};

void TestSnap() {
    {
        Stick s;
        s.Hold(0.0f, 0.0f, 100);
        s.Hold(1.0f, 0.0f, 600);
        Check("snap: a flick right is one snap, however long it is held", s.right == 1 && s.left == 0);
        s.Hold(0.0f, 0.0f, 100);
        s.Hold(-0.9f, 0.1f, 100);
        Check("snap: then one left", s.right == 1 && s.left == 1);
    }
    {
        Stick s;
        s.Hold(1.0f, 0.0f, 300);
        Check("snap: a stick held at the start does not snap", s.right == 0);
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(1.0f, 0.0f, 50);
        Check("snap: it snaps once it came back", s.right == 1);
    }
    {
        Stick s;
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(0.6f, 0.0f, 300);
        Check("snap: a push within the dead zone is none", s.right == 0);
        s.Hold(0.75f, 0.9f, 300);
        Check("snap: a push more forward than sideways is none", s.right == 0);
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(0.8f, -0.5f, 50);
        Check("snap: a sideways push a little back is one", s.right == 1);
    }
    {
        // Two quick flicks: the second is within the cooldown.
        Stick s;
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(1.0f, 0.0f, 50);
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(1.0f, 0.0f, 40);
        Check("snap: not twice within the cooldown", s.right == 1);
        s.Hold(1.0f, 0.0f, 200);
        Check("snap: but once the cooldown is over, while still pushed", s.right == 2);
        s.Hold(0.0f, 0.0f, 50);
        s.Hold(-1.0f, 0.0f, 300);
        Check("snap: and a flick the other way after it", s.left == 1);
    }
    {
        // A stick that hovers about the press line does not fire again until it is back in
        // the middle.
        Stick s;
        s.Hold(0.0f, 0.0f, 50);
        for (int i = 0; i < 20; ++i) {
            s.Hold(0.72f, 0.0f, 33);
            s.Hold(0.6f, 0.0f, 33);
        }
        Check("snap: hovering at the press line is one", s.right == 1);
        s.snap.Reset();
        s.Hold(1.0f, 0.0f, 300);
        Check("snap: after a reset, held is none", s.right == 1);
    }
    Check("fade: none before or long after", SnapFade(-5.0f) == 0.0f && SnapFade(kFadeEndMs) == 0.0f &&
                                                 SnapFade(1000.0f) == 0.0f);
    Check("fade: dark quickly", SnapFade(0.0f) == 0.0f && Near(SnapFade(kFadeInMs * 0.5f), 0.5f) &&
                                    SnapFade(kFadeInMs) == 1.0f);
    Check("fade: held while the turned view comes", SnapFade(kFadeHoldMs - 1.0f) == 1.0f);
    Check("fade: then back", Near(SnapFade((kFadeHoldMs + kFadeEndMs) * 0.5f), 0.5f));
    float last = 2.0f;
    bool down = true;
    for (float ms = kFadeHoldMs; ms <= kFadeEndMs; ms += 5.0f) {
        down = down && SnapFade(ms) <= last;
        last = SnapFade(ms);
    }
    Check("fade: it only lightens after the hold", down);
    Check("fade: over before the next snap may come", kFadeEndMs <= static_cast<float>(SnapTurn::kCooldownMs));
}

void TestVignette() {
    Check("strength: no file is off", ParseVignette(false, "high") == Strength::Off);
    Check("strength: words", ParseVignette(true, "low\n") == Strength::Low &&
                                 ParseVignette(true, "Medium") == Strength::Medium &&
                                 ParseVignette(true, "HIGH\r\n") == Strength::High &&
                                 ParseVignette(true, "off") == Strength::Off);
    Check("strength: numbers", ParseVignette(true, "0") == Strength::Off && ParseVignette(true, "1") == Strength::Low &&
                                   ParseVignette(true, "2") == Strength::Medium &&
                                   ParseVignette(true, "3") == Strength::High);
    Check("strength: an empty file is medium", ParseVignette(true, "") == Strength::Medium);
    Check("strength: anything else is off", ParseVignette(true, "lots") == Strength::Off);
    Check("strength: names", std::strcmp(StrengthName(Strength::High), "high") == 0 &&
                                 std::strcmp(StrengthName(Strength::Off), "off") == 0);

    Check("motion: a small push is none", StickMotion(0.15f) == 0.0f && TurnMotion(0.1f) == 0.0f);
    Check("motion: a full push is full", StickMotion(1.0f) == 1.0f && TurnMotion(-1.0f) == 1.0f);
    Check("motion: in between, in proportion",
          StickMotion(0.55f) > 0.4f && StickMotion(0.55f) < 0.6f && Near(TurnMotion(0.45f), 0.5f));
    Check("motion: a standing horse is none, a gallop full", RideMotion(0.0f) == 0.0f && RideMotion(1500.0f) == 1.0f);

    // The amount closes quickly and opens slowly.
    VignetteAmount amount;
    const float dt = 1.0f / 90.0f;
    int frames = 0;
    while (amount.Update({1.0f, 0.0f}, dt) < 0.9f && frames < 1000) ++frames;
    Check("amount: closes within about 0.2 s", frames * dt < 0.22f);
    frames = 0;
    while (amount.Update({0.0f, 0.0f}, dt) > 0.1f && frames < 1000) ++frames;
    Check("amount: opens more slowly", frames * dt > 0.6f && frames * dt < 1.2f);
    for (int i = 0; i < 400; ++i) amount.Update({0.0f, 0.0f}, dt);
    Check("amount: and is 0 at rest", amount.amount() == 0.0f);
    for (int i = 0; i < 200; ++i) amount.Update({0.3f, 0.6f}, dt);
    Check("amount: the larger of moving and turning", Near(amount.amount(), 0.6f, 0.01f));
    const float before = amount.amount();
    Check("amount: no time is no change", amount.Update({1.0f, 1.0f}, 0.0f) == before &&
                                              amount.Update({1.0f, 1.0f}, NAN) == before);
    amount.Reset();
    Check("amount: reset", amount.amount() == 0.0f);

    // The shape: nothing at rest, narrower with the strength, and dark outside.
    const Shape rest = ShapeFor(Strength::High, 0.0f, 0.0f);
    Check("shape: nothing to draw at rest", !rest.draw);
    Check("shape: nothing when off, however it moves", !ShapeFor(Strength::Off, 1.0f, 0.0f).draw);
    Check("shape: the fade alone is drawn", ShapeFor(Strength::Off, 0.0f, 0.5f).draw);
    const Shape low = ShapeFor(Strength::Low, 1.0f, 0.0f);
    const Shape medium = ShapeFor(Strength::Medium, 1.0f, 0.0f);
    const Shape high = ShapeFor(Strength::High, 1.0f, 0.0f);
    Check("shape: drawn when moving", low.draw && medium.draw && high.draw);
    Check("shape: stronger is narrower", low.innerTan > medium.innerTan && medium.innerTan > high.innerTan &&
                                             low.outerTan > medium.outerTan && medium.outerTan > high.outerTan);
    Check("shape: an edge before the dark", low.innerTan < low.outerTan && high.innerTan < high.outerTan);
    const Shape half = ShapeFor(Strength::Medium, 0.5f, 0.0f);
    Check("shape: half the amount is in between", half.innerTan > medium.innerTan && half.innerTan < rest.innerTan);
    // A headset's view reaches about 50 degrees to the side: at rest none of it is dark, and
    // at full the middle is clear and the edge dark.
    const float side = std::tan(50.0f * 0.0174532925f);
    const float corner = std::tan(60.0f * 0.0174532925f);
    Check("shape: at rest the view is clear to its corners", DarknessAt(ShapeFor(Strength::High, 0.0f, 0.0f), corner, 0.0f) == 0.0f);
    Check("shape: straight ahead is always clear", DarknessAt(high, 0.0f, 0.0f) == 0.0f &&
                                                       DarknessAt(low, 0.0f, 0.0f) == 0.0f);
    Check("shape: high darkens the side", DarknessAt(high, side, 0.0f) > 0.95f);
    Check("shape: medium darkens it partly", DarknessAt(medium, side, 0.0f) > 0.3f && DarknessAt(medium, side, 0.0f) < 1.0f);
    Check("shape: low only a little at the side", DarknessAt(low, side, 0.0f) > 0.0f && DarknessAt(low, side, 0.0f) < 0.3f);
    Check("shape: round, not by the image's shape",
          Near(DarknessAt(medium, side, 0.0f), DarknessAt(medium, 0.0f, side)) &&
              Near(DarknessAt(medium, side * 0.7071f, side * 0.7071f), DarknessAt(medium, side, 0.0f), 1e-3f));
    const Shape fading = ShapeFor(Strength::Low, 0.0f, 1.0f);
    Check("shape: the fade darkens the middle too", DarknessAt(fading, 0.0f, 0.0f) == 1.0f);
}

constexpr UINT kWidth = 128, kHeight = 128;

// Draws the vignette on the software device over a plain white image, and reads it back.
bool Render(tsv::vignette::Frustum frustum, const Shape& shape, bool dxbc, std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (dxbc) {
        // The DXBC form, as a device that refuses the DXIL gets it (render/ShaderSet.h).
        ID3D12PipelineState* pso = nullptr;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        D3D12_ROOT_PARAMETER parameter{};
        parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameter.Constants.Num32BitValues = tsv::vignette::kConstants;
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 1;
        rootDesc.pParameters = &parameter;
        ID3DBlob* blob = nullptr;
        ID3D12RootSignature* root = nullptr;
        const bool rooted = SUCCEEDED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) &&
                            SUCCEEDED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                                  IID_PPV_ARGS(&root)));
        desc.pRootSignature = root;
        desc.SampleMask = UINT_MAX;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = format;
        desc.SampleDesc = {1, 0};
        const char* step = "";
        const HRESULT hr = rooted ? tsv::shaders::CreatePipelineAs(device, desc, "vignette",
                                                                   tsv::shaders::Kind::Dxbc, &pso, &step)
                                  : E_FAIL;
        Check("draw: the DXBC form compiles and makes a pipeline", SUCCEEDED(hr) && pso);
        if (FAILED(hr)) std::printf("  DXBC: %s failed (0x%08X)\n", step, static_cast<unsigned>(hr));
        if (pso) pso->Release();
    }
    tsv::vignette::Error error;
    if (!tsv::vignette::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kWidth;
    image.Height = kHeight;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    D3D12_CLEAR_VALUE clear{format, {1.0f, 1.0f, 1.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;  // 512 bytes a row is aligned
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, white, 0, nullptr);
    tsv::vignette::Draw(list, frustum, shape);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {format, kWidth, kHeight, 1, kWidth * 4};
    from.pResource = target;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    bool ok = SUCCEEDED(list->Close());
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    ok = ok && SUCCEEDED(queue->Signal(fence, 1));
    ok = ok && SUCCEEDED(fence->SetEventOnCompletion(1, nullptr));  // waits
    ok = ok && SUCCEEDED(device->GetDeviceRemovedReason());
    void* data = nullptr;
    ok = ok && SUCCEEDED(readback->Map(0, nullptr, &data));
    if (ok) {
        out->resize(kWidth * 4 * kHeight);
        std::memcpy(out->data(), data, out->size());
        readback->Unmap(0, nullptr);
    } else {
        std::printf("FAIL draw: the device did not finish\n");
    }
    tsv::vignette::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

// The red channel at a pixel (white is 255, black 0), and its alpha.
int Red(const std::vector<uint8_t>& image, UINT x, UINT y) { return image[(y * kWidth + x) * 4]; }
int Alpha(const std::vector<uint8_t>& image, UINT x, UINT y) { return image[(y * kWidth + x) * 4 + 3]; }
int Green(const std::vector<uint8_t>& image, UINT x, UINT y) { return image[(y * kWidth + x) * 4 + 1]; }

void TestDraw() {
    // A symmetric 100 degree view (tangent 1.19 each way).
    const float t = std::tan(50.0f * 0.0174532925f);
    const tsv::vignette::Frustum square{-t, t, t, -t};
    std::vector<uint8_t> image;
    const Shape high = ShapeFor(Strength::High, 1.0f, 0.0f);
    if (!Render(square, high, true, &image)) {
        Check("draw: high", false);
        return;
    }
    const UINT mid = kWidth / 2;
    Check("draw: the middle stays clear", Red(image, mid, mid) >= 250);
    Check("draw: the sides are dark", Red(image, 0, mid) <= 15 && Red(image, kWidth - 1, mid) <= 15 &&
                                          Red(image, mid, 0) <= 15 && Red(image, mid, kHeight - 1) <= 15);
    Check("draw: the corners are dark", Red(image, 0, 0) <= 5 && Red(image, kWidth - 1, kHeight - 1) <= 5);
    Check("draw: the image's alpha stays", Alpha(image, 0, 0) == 255 && Alpha(image, mid, mid) == 255);
    Check("draw: the same on each side", std::abs(Red(image, 20, mid) - Red(image, kWidth - 21, mid)) <= 2 &&
                                             std::abs(Red(image, mid, 20) - Red(image, mid, kHeight - 21)) <= 2);
    // As the shader computes it on the CPU (DarknessAt), at a quarter of the width.
    const float u = (20.5f / kWidth) * 2.0f - 1.0f;
    const float expected = 255.0f * (1.0f - DarknessAt(high, u * t, 0.0f));
    Check("draw: the ring as DarknessAt says", std::fabs(static_cast<float>(Red(image, 20, mid)) - expected) <= 4.0f);
    if (std::fabs(static_cast<float>(Red(image, 20, mid)) - expected) > 4.0f) {
        std::printf("  at x=20: %d, expected %.1f\n", Red(image, 20, mid), expected);
    }
    // An asymmetric eye (more to the outside): the clear middle is where the eye looks, not
    // the image's middle.
    const tsv::vignette::Frustum eye{-std::tan(55.0f * 0.0174532925f), std::tan(40.0f * 0.0174532925f), t, -t};
    std::vector<uint8_t> left;
    if (Render(eye, ShapeFor(Strength::Medium, 1.0f, 0.0f), false, &left)) {
        // Straight ahead is at u where lerp(left, right, u) = 0.
        const float ahead = -eye.left / (eye.right - eye.left);
        const UINT x = static_cast<UINT>(ahead * kWidth);
        Check("draw: clear where the eye looks", Red(left, x, mid) >= 250);
        Check("draw: the ring is centred there, not in the image",
              std::abs(Red(left, x - 30, mid) - Red(left, x + 30, mid)) <= 3);
    } else {
        Check("draw: asymmetric", false);
    }
    // Nothing is drawn at rest: the image stays as it was.
    std::vector<uint8_t> rest;
    if (Render(square, ShapeFor(Strength::High, 0.0f, 0.0f), false, &rest)) {
        bool white = true;
        for (size_t i = 0; i < rest.size(); ++i) white = white && rest[i] == 255;
        Check("draw: at rest nothing changes", white);
    } else {
        Check("draw: rest", false);
    }
    // The snap's fade: all dark.
    std::vector<uint8_t> faded;
    if (Render(square, ShapeFor(Strength::Off, 0.0f, 1.0f), false, &faded)) {
        Check("draw: the fade darkens the middle", Red(faded, mid, mid) <= 1);
    } else {
        Check("draw: fade", false);
    }
    // The combat sting (CombatFx.h): the middle clear, the edges toward its dark red, as
    // DarknessAt says; drawn by the DXBC form too.
    std::vector<uint8_t> stung;
    const float tint[3] = {0.35f, 0.02f, 0.02f};
    const Shape sting = WithSting(ShapeFor(Strength::Off, 0.0f, 0.0f), 30.0f, 55.0f, 0.55f, tint);
    if (Render(square, sting, true, &stung)) {
        Check("draw: the sting leaves the middle clear", Red(stung, mid, mid) >= 250 && Green(stung, mid, mid) >= 250);
        Check("draw: the sting's edge is darker", Green(stung, 0, mid) < 200 && Red(stung, 0, mid) < 230);
        Check("draw: and red", Red(stung, 0, mid) > Green(stung, 0, mid) + 20);
        const float s = StingAt(sting, ((0.5f / kWidth) * 2.0f - 1.0f) * t, 0.0f);
        const float green = 255.0f * ((1.0f - s) + s * tint[1]);
        Check("draw: the sting as StingAt says", std::fabs(static_cast<float>(Green(stung, 0, mid)) - green) <= 4.0f);
        Check("draw: the same on each side", std::abs(Green(stung, 0, mid) - Green(stung, kWidth - 1, mid)) <= 2);
        Check("draw: the image's alpha stays", Alpha(stung, 0, mid) == 255);
    } else {
        Check("draw: sting", false);
    }
    tsv::vignette::Error error;
    Check("draw: no device is refused, and says why",
          !tsv::vignette::Initialize(nullptr, DXGI_FORMAT_R8G8B8A8_UNORM, &error) && error.step[0] != 0 &&
              FAILED(error.result) && !tsv::vignette::Ready());
    Check("draw: the build has its DXIL", tsv::shaders::HasDxil("vignette"));
}

}  // namespace

int main() {
    TestTurnMode();
    TestSnap();
    TestVignette();
    TestDraw();
    std::printf("comfort: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
