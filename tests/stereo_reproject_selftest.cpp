// Offline checks for native stereo by depth reprojection (docs/NATIVE-STEREO.md): the switch's
// text and the warp's math (render/NativeStereo.h), and both eyes drawn from a middle view and its
// depth by shaders/stereo_reproject.hlsl (render/StereoReproject.h), with both kinds of shader, on
// the software device.
//   build\bin\stereo_reproject_selftest.exe          (TSV_D3D12_DEBUG=1: with the debug layer)
//
// The scene: a far wall (500 cm, green, a white stripe at x 40..43) and a near red square
// (50 cm, x and y 96..159) in a 256 x 256 middle view with tanH = 1. Half the eye distance is
// 3.2 cm, so the square moves 3.2 / 50 * 128 = 8.2 px sideways in each eye, toward the right in
// the left eye, and the wall 0.8 px.

#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/GameDepth.h"
#include "render/NativeStereo.h"
#include "render/ShaderSet.h"
#include "render/StereoReproject.h"

using namespace tsv;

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

bool Near(float a, float b, float tolerance) {
    return std::fabs(a - b) <= tolerance;
}

// ---------------------------------------------------------------- the switch and the math

void TestParse() {
    using namespace nativestereo;
    const Settings none = Parse(false, "depth_state=0x80");
    Check("parse: no file, off", !none.there && !none.stateKnown);
    const Settings empty = Parse(true, "");
    Check("parse: an empty file is there, with no depth state", empty.there && !empty.stateKnown);
    Check("parse: the defaults", empty.grid == kDefaultGrid && empty.edge == kDefaultEdge &&
                                     empty.ipdScale == 1.0f && !empty.showHoles && !empty.copyByBuffer);
    const Settings all = Parse(true,
                               "# from the barrier trace\r\n"
                               "depth_state = 0xD0\r\n"
                               "grid 1\n"
                               "edge=0.25  # wider\n"
                               "IPD_SCALE=0.5\n"
                               "show_holes=1\n"
                               "copy=buffer");
    Check("parse: hex state", all.stateKnown && all.depthState == 0xD0);
    Check("parse: grid with a space", all.grid == 1);
    Check("parse: edge with a comment", Near(all.edge, 0.25f, 1e-6f));
    Check("parse: keys in capitals", Near(all.ipdScale, 0.5f, 1e-6f));
    Check("parse: show_holes", all.showHoles);
    Check("parse: copy by buffer", all.copyByBuffer);
    Check("parse: decimal state", Parse(true, "depth_state=32").depthState == 32);
    Check("parse: COMMON (0) refused", !Parse(true, "depth_state=0").stateKnown);
    Check("parse: words refused", !Parse(true, "depth_state=read").stateKnown);
    const Settings bad = Parse(true, "grid=9\nedge=0\nipd_scale=-1\n");
    Check("parse: out of range keeps the defaults",
          bad.grid == kDefaultGrid && bad.edge == kDefaultEdge && bad.ipdScale == 1.0f);
    Check("parse: the last line without an end", Parse(true, "grid=4").grid == 4);
}

void TestMath() {
    using namespace nativestereo;
    Check("offset: the left eye is to the left", Near(EyeOffsetCm(0, 0.032f, 1.0f), -3.2f, 1e-5f));
    Check("offset: the right eye", Near(EyeOffsetCm(1, 0.032f, 1.0f), 3.2f, 1e-5f));
    Check("offset: scaled", Near(EyeOffsetCm(1, 0.032f, 0.5f), 1.6f, 1e-5f));
    // A near point moves toward the right in the left eye.
    Check("shift: left eye, near, to the right", ShiftNdc(-3.2f, 1.0f, 50.0f) > 0.06f);
    Check("shift: far is small", std::fabs(ShiftNdc(3.2f, 1.0f, 5000.0f)) < 0.001f);
    // From the geometry: a point at (X, z) seen from an eye at offset e: (X - e) / (z tanH).
    const float tanH = 0.8f, z = 120.0f, x = 0.3f, e = 3.1f;
    const float worldX = x * tanH * z;
    Check("shift: the geometry", Near(x + ShiftNdc(e, tanH, z), (worldX - e) / (z * tanH), 1e-6f));
    Check("cells: 256 by 1", Cells(256, 1) == 255);
    Check("cells: 256 by 2", Cells(256, 2) == 128);
    Check("cells: 2560 by 2", Cells(2560, 2) == 1280);
    Check("cells: tiny", Cells(1, 2) == 1);
    bool corners = true;
    const uint32_t wantX[6] = {0, 1, 0, 0, 1, 1}, wantY[6] = {0, 0, 1, 1, 0, 1};
    for (uint32_t c = 0; c < 6; ++c) corners = corners && CornerX(c) == wantX[c] && CornerY(c) == wantY[c];
    Check("corners: two triangles", corners);
    Settings s;
    const Constants k = MakeConstants(0, 0.032f, 1.0f, 2560, 1440, s);
    Check("constants: shift", Near(k.shift, 3.2f, 1e-5f));
    Check("constants: cells", k.cellsX == 1280.0f && k.cellsY == 720.0f);
    Check("constants: vertices", VertexCount(k) == 1280u * 720u * 6u);
    Check("constants: linear depth as GameDepth",
          Near(LinearCm(k, gamedepth::DeviceDepth(77.0f)), 77.0f, 1e-3f));
    // view_near.txt's 16.5 cm (ViewNear.h): the depth is read with the view's own near plane.
    const Constants k165 = MakeConstants(0, 0.032f, 1.0f, 2560, 1440, s, NearCmOr(16.5f));
    Check("constants: the view's near plane",
          Near(LinearCm(k165, gamedepth::DeviceDepth(77.0f, 16.5f)), 77.0f, 1e-2f));
    Check("near: unknown is the game's 10 cm", NearCmOr(0.0f) == gamedepth::kGameNearCm);
    Check("near: the view's", NearCmOr(16.5f) == 16.5f);
    // The world UI at 2 m: the left eye's copy moves right, the right eye's left, equally.
    const float uiLeft = FixedDepthShiftPx(0, 0.032f, 1.0f, 1.0f, 2000.0f);
    const float uiRight = FixedDepthShiftPx(1, 0.032f, 1.0f, 1.0f, 2000.0f);
    Check("ui: left eye to the right", Near(uiLeft, 3.2f / 200.0f * 1000.0f, 1e-3f));
    Check("ui: right eye mirrored", Near(uiRight, -uiLeft, 1e-5f));
    Check("ui: no eye distance, no move", FixedDepthShiftPx(1, 0.0f, 1.0f, 1.0f, 2000.0f) == 0.0f);
    // A flat cell moves by shift / z; an edge cell goes behind, in its far corner's colour.
    const float dNear = gamedepth::DeviceDepth(50.0f), dFar = gamedepth::DeviceDepth(500.0f);
    Corner flat[4] = {{0.5f, 0.5f, dNear}, {0.51f, 0.5f, dNear}, {0.5f, 0.51f, dNear}, {0.51f, 0.51f, dNear}};
    WarpedVertex w = Warp(k, flat, 1);
    Check("warp: flat cell, no hole", w.hole == 0.0f);
    Check("warp: flat cell moves by shift / z", Near(w.x, 0.51f * 2 - 1 + 3.2f / 50.0f, 1e-4f));
    Check("warp: y is the image's", Near(w.y, 0.0f, 1e-6f));
    Check("warp: its own colour", w.u == 0.51f && w.v == 0.5f);
    Corner edge[4] = {{0.5f, 0.5f, dFar}, {0.51f, 0.5f, dNear}, {0.5f, 0.51f, dFar}, {0.51f, 0.51f, dNear}};
    w = Warp(k, edge, 1);
    Check("warp: edge cell is a hole", w.hole == 1.0f);
    Check("warp: edge cell at the far depth", Near(w.depth, dFar, 1e-6f));
    // Of two equally far corners the later one (0,1), as step() in the shader picks.
    Check("warp: edge cell in a far corner's colour", w.u == 0.5f && w.v == 0.51f);
    Check("warp: edge cell keeps its own place", Near(w.x, 0.51f * 2 - 1 + 3.2f / 50.0f, 1e-4f));
    Corner sky[4] = {{0.5f, 0.5f, 0.0f}, {0.51f, 0.5f, 0.0f}, {0.5f, 0.51f, 0.0f}, {0.51f, 0.51f, 0.0f}};
    w = Warp(k, sky, 0);
    Check("warp: the sky does not move", Near(w.x, 0.0f, 1e-5f) && w.hole == 0.0f);
}

// ---------------------------------------------------------------- the software device

bool g_debugLayer = false;

void EnableDebugLayer() {
    ID3D12Debug* debug = nullptr;
    if (GetEnvironmentVariableA("TSV_D3D12_DEBUG", nullptr, 0) > 0 &&
        SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
        debug->EnableDebugLayer();
        debug->Release();
        g_debugLayer = true;
        std::printf("d3d12 debug layer on\n");
    }
}

constexpr UINT kSize = 256;
constexpr float kWallCm = 500.0f;
constexpr float kSquareCm = 50.0f;
constexpr UINT kSquareFrom = 96, kSquareTo = 160;  // [from, to)
constexpr UINT kStripeFrom = 40, kStripeTo = 44;
constexpr uint32_t kGreen = 0xFF00C800;  // RGBA bytes 00 C8 00 FF
constexpr uint32_t kRed = 0xFF0000FF;
constexpr uint32_t kWhite = 0xFFFFFFFF;

struct Bench {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* colour = nullptr;  // the middle view
    ID3D12Resource* depth = nullptr;   // its depth, as gamedepth::DepthCopy leaves it
    ID3D12Resource* upload = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceValue = 0;

    static D3D12_RESOURCE_DESC Texture(DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = kSize;
        d.Height = kSize;
        d.DepthOrArraySize = 1;
        d.MipLevels = 1;
        d.Format = format;
        d.SampleDesc = {1, 0};
        d.Flags = flags;
        return d;
    }

    static D3D12_RESOURCE_DESC Buffer(UINT64 bytes) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = bytes;
        d.Height = 1;
        d.DepthOrArraySize = 1;
        d.MipLevels = 1;
        d.SampleDesc = {1, 0};
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return d;
    }

    bool Setup() {
        IDXGIFactory4* factory = nullptr;
        IDXGIAdapter* adapter = nullptr;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
            FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
            FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
            std::printf("FAIL no software device\n");
            return false;
        }
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD},
            back{D3D12_HEAP_TYPE_READBACK};
        const D3D12_RESOURCE_DESC targetDesc =
            Texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        const D3D12_RESOURCE_DESC colourDesc = Texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_NONE);
        const D3D12_RESOURCE_DESC depthDesc = Texture(DXGI_FORMAT_R32_TYPELESS, D3D12_RESOURCE_FLAG_NONE);
        const D3D12_RESOURCE_DESC bytes = Buffer(static_cast<UINT64>(kSize) * kSize * 4);
        D3D12_CLEAR_VALUE black{DXGI_FORMAT_R8G8B8A8_UNORM, {0.0f, 0.0f, 0.0f, 1.0f}};
        if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
            FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                  IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                             IID_PPV_ARGS(&list))) ||
            FAILED(list->Close()) ||
            FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &targetDesc,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, &black,
                                                   IID_PPV_ARGS(&target))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &colourDesc,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&colour))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &depthDesc,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&depth))) ||
            FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bytes,
                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                   IID_PPV_ARGS(&upload))) ||
            FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &bytes,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&readback))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
            std::printf("FAIL could not set up the test\n");
            return false;
        }
        device->CreateRenderTargetView(target, nullptr, rtvHeap->GetCPUDescriptorHandleForHeapStart());
        return true;
    }

    bool Begin() {
        return SUCCEEDED(allocator->Reset()) && SUCCEEDED(list->Reset(allocator, nullptr));
    }

    bool Finish() {
        bool ok = SUCCEEDED(list->Close());
        ID3D12CommandList* lists[] = {list};
        queue->ExecuteCommandLists(1, lists);
        ok = ok && SUCCEEDED(queue->Signal(fence, ++fenceValue));
        ok = ok && SUCCEEDED(fence->SetEventOnCompletion(fenceValue, nullptr));
        ok = ok && SUCCEEDED(device->GetDeviceRemovedReason());
        if (g_debugLayer) {
            Check("d3d12 debug layer: no warning or error", DebugLayerClean());
        }
        return ok;
    }

    static D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES before,
                                             D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        return b;
    }

    // 4-byte texels into `texture` (in COPY_DEST, left in PIXEL_SHADER_RESOURCE).
    bool Fill(ID3D12Resource* texture, DXGI_FORMAT format, const std::vector<uint32_t>& texels) {
        void* data = nullptr;
        if (FAILED(upload->Map(0, nullptr, &data))) return false;
        std::memcpy(data, texels.data(), texels.size() * 4);
        upload->Unmap(0, nullptr);
        if (!Begin()) return false;
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = texture;
        to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        from.pResource = upload;
        from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        from.PlacedFootprint.Footprint = {format, kSize, kSize, 1, kSize * 4};
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        const D3D12_RESOURCE_BARRIER b = Transition(texture, D3D12_RESOURCE_STATE_COPY_DEST,
                                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        list->ResourceBarrier(1, &b);
        return Finish();
    }

    bool ReadTarget(std::vector<uint32_t>* out) {
        if (!Begin()) return false;
        D3D12_RESOURCE_BARRIER b = Transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                              D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = readback;
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, kSize, kSize, 1, kSize * 4};
        from.pResource = target;
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        list->ResourceBarrier(1, &b);
        if (!Finish()) return false;
        void* data = nullptr;
        if (FAILED(readback->Map(0, nullptr, &data))) return false;
        out->resize(static_cast<size_t>(kSize) * kSize);
        std::memcpy(out->data(), data, out->size() * 4);
        readback->Unmap(0, nullptr);
        return true;
    }

    bool DebugLayerClean() {
        ID3D12InfoQueue* info = nullptr;
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) return true;
        int bad = 0;
        for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
            SIZE_T size = 0;
            info->GetMessage(i, nullptr, &size);
            std::vector<uint8_t> bytes(size);
            D3D12_MESSAGE* message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
            if (SUCCEEDED(info->GetMessage(i, message, &size)) &&
                message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING) {
                ++bad;
                std::printf("  d3d12: %s\n", message->pDescription);
            }
        }
        info->ClearStoredMessages();
        info->Release();
        return bad == 0;
    }
};

bool InSquare(UINT x, UINT y) {
    return x >= kSquareFrom && x < kSquareTo && y >= kSquareFrom && y < kSquareTo;
}

bool MakeScene(Bench& bench) {
    std::vector<uint32_t> colour(static_cast<size_t>(kSize) * kSize), depth(colour.size());
    const float wall = gamedepth::DeviceDepth(kWallCm), square = gamedepth::DeviceDepth(kSquareCm);
    uint32_t wallBits = 0, squareBits = 0;
    std::memcpy(&wallBits, &wall, 4);
    std::memcpy(&squareBits, &square, 4);
    for (UINT y = 0; y < kSize; ++y) {
        for (UINT x = 0; x < kSize; ++x) {
            const bool inSquare = InSquare(x, y);
            const bool stripe = x >= kStripeFrom && x < kStripeTo;
            colour[y * kSize + x] = inSquare ? kRed : (stripe ? kWhite : kGreen);
            depth[y * kSize + x] = inSquare ? squareBits : wallBits;
        }
    }
    return bench.Fill(bench.colour, DXGI_FORMAT_R8G8B8A8_UNORM, colour) &&
           bench.Fill(bench.depth, DXGI_FORMAT_R32_FLOAT, depth);
}

bool IsRed(uint32_t p) {
    return (p & 0xFF) > 200 && ((p >> 8) & 0xFF) < 60 && ((p >> 16) & 0xFF) < 60;
}
bool IsBlack(uint32_t p) {
    return (p & 0xFFFFFF) == 0;
}
bool IsMagentaTint(uint32_t p) {
    return (p & 0xFF) > 150 && ((p >> 16) & 0xFF) > 150 && ((p >> 8) & 0xFF) < 120;
}
bool IsWhite(uint32_t p) {
    return (p & 0xFF) > 200 && ((p >> 8) & 0xFF) > 200 && ((p >> 16) & 0xFF) > 200;
}

// The red run on row `y`: first and last red pixel, or -1.
void RedRun(const std::vector<uint32_t>& image, UINT y, int* first, int* last) {
    *first = *last = -1;
    for (UINT x = 0; x < kSize; ++x) {
        if (IsRed(image[y * kSize + x])) {
            if (*first < 0) *first = static_cast<int>(x);
            *last = static_cast<int>(x);
        }
    }
}

bool DrawEye(Bench& bench, stereoreproject::Painter& painter, int eye,
             const nativestereo::Settings& settings, std::vector<uint32_t>* image) {
    if (!bench.Begin()) return false;
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = bench.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bench.list->ClearRenderTargetView(rtv, black, 0, nullptr);
    const nativestereo::Constants c =
        nativestereo::MakeConstants(eye, 0.032f, 1.0f, kSize, kSize, settings);
    const bool bound = painter.Bind(bench.colour, bench.depth);
    painter.Draw(bench.list, rtv, kSize, kSize, c);
    return bench.Finish() && bound && bench.ReadTarget(image);
}

void TestEyes(Bench& bench) {
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        const char* kn = shaders::KindName(kind);
        char name[160];
        stereoreproject::Painter painter;
        painter.OnlyShaders(kind);
        stereoreproject::Error error;
        std::snprintf(name, sizeof(name), "eyes (%s): pipeline", kn);
        if (!painter.Initialize(bench.device, DXGI_FORMAT_R8G8B8A8_UNORM, &error)) {
            std::printf("  %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
            Check(name, false);
            continue;
        }
        for (int grid = 1; grid <= 2; ++grid) {
            nativestereo::Settings s;
            s.there = true;
            s.grid = grid;
            // The middle view itself (no eye distance): the image again.
            s.ipdScale = 0.0f;
            std::vector<uint32_t> same;
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): the middle drawn", kn, grid);
            Check(name, DrawEye(bench, painter, 0, s, &same));
            if (same.size() == static_cast<size_t>(kSize) * kSize) {
                int wrong = 0;
                for (UINT y = 2; y < kSize - 2; ++y) {
                    for (UINT x = 2; x < kSize - 2; ++x) {
                        const uint32_t p = same[y * kSize + x];
                        const bool inSquare = InSquare(x, y);
                        // An edge cell takes a far corner's colour, so the square may lose
                        // up to `grid` texels along its sides (docs/NATIVE-STEREO.md).
                        const UINT band = static_cast<UINT>(grid);
                        const bool edge = (x + band >= kSquareFrom && x <= kSquareFrom + band) ||
                                          (x + band >= kSquareTo && x <= kSquareTo + band) ||
                                          (y + band >= kSquareFrom && y <= kSquareFrom + band) ||
                                          (y + band >= kSquareTo && y <= kSquareTo + band);
                        if (!edge && IsRed(p) != inSquare) ++wrong;
                        if (IsBlack(p)) ++wrong;
                    }
                }
                std::snprintf(name, sizeof(name), "eyes (%s, grid %d): no distance, the image again", kn, grid);
                if (wrong) std::printf("  %d pixels differ\n", wrong);
                Check(name, wrong == 0);
            }
            s.ipdScale = 1.0f;
            std::vector<uint32_t> left, right;
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): both drawn", kn, grid);
            Check(name, DrawEye(bench, painter, 0, s, &left) && DrawEye(bench, painter, 1, s, &right));
            if (left.size() != static_cast<size_t>(kSize) * kSize ||
                right.size() != static_cast<size_t>(kSize) * kSize) {
                continue;
            }
            int lf = 0, ll = 0, rf = 0, rl = 0;
            RedRun(left, 128, &lf, &ll);
            RedRun(right, 128, &rf, &rl);
            std::printf("  %s grid %d: red on row 128: left eye %d..%d, right eye %d..%d (middle %u..%u)\n",
                        kn, grid, lf, ll, rf, rl, kSquareFrom, kSquareTo - 1);
            // 8.2 px each way; the grid and the edge cells may take a texel or two.
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): the square moves right in the left eye", kn, grid);
            Check(name, lf >= 102 && lf <= 106 && ll >= 165 && ll <= 169);
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): and left in the right eye", kn, grid);
            Check(name, rf >= 86 && rf <= 90 && rl >= 149 && rl <= 153);
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): the same width in both", kn, grid);
            Check(name, std::abs((ll - lf) - (rl - rf)) <= 2 * grid);
            // The heights do not change.
            int top = -1, bottom = -1;
            for (UINT y = 0; y < kSize; ++y) {
                if (IsRed(left[y * kSize + 130])) {
                    if (top < 0) top = static_cast<int>(y);
                    bottom = static_cast<int>(y);
                }
            }
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): heights as in the middle", kn, grid);
            Check(name, top >= 95 && top <= 97 + grid && bottom >= 158 - grid && bottom <= 160);
            // No black inside: what the middle view did not see is filled from the background.
            int black = 0;
            for (UINT y = 4; y < kSize - 4; ++y) {
                for (UINT x = 4; x < kSize - 4; ++x) {
                    black += IsBlack(left[y * kSize + x]) + IsBlack(right[y * kSize + x]);
                }
            }
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): no holes left black", kn, grid);
            if (black) std::printf("  %d black pixels\n", black);
            Check(name, black == 0);
            // The uncovered strip (left eye, x 96..103) is the wall's green, not red.
            bool green = true;
            for (UINT x = 97; x <= 101; ++x) {
                const uint32_t p = left[128 * kSize + x];
                green = green && !IsRed(p) && ((p >> 8) & 0xFF) > 150;
            }
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): the uncovered strip is the wall", kn, grid);
            Check(name, green);
            // The far wall's stripe moves under 2 px.
            int sf = -1, sl = -1;
            for (UINT x = 0; x < 80; ++x) {
                if (IsWhite(left[60 * kSize + x])) {
                    if (sf < 0) sf = static_cast<int>(x);
                    sl = static_cast<int>(x);
                }
            }
            std::snprintf(name, sizeof(name), "eyes (%s, grid %d): the far stripe hardly moves", kn, grid);
            Check(name, sf >= 39 && sf <= 42 && sl >= 42 && sl <= 45);
            // show_holes: the filled strip is tinted.
            s.showHoles = true;
            std::vector<uint32_t> tinted;
            if (DrawEye(bench, painter, 0, s, &tinted)) {
                int magenta = 0;
                for (UINT x = 90; x <= 110; ++x) magenta += IsMagentaTint(tinted[128 * kSize + x]);
                int elsewhere = 0;
                for (UINT x = 0; x < 80; ++x) elsewhere += IsMagentaTint(tinted[30 * kSize + x]);
                std::snprintf(name, sizeof(name), "eyes (%s, grid %d): show_holes tints the strip only", kn, grid);
                if (!(magenta >= 4 && elsewhere == 0)) std::printf("  magenta %d, elsewhere %d\n", magenta, elsewhere);
                Check(name, magenta >= 4 && elsewhere == 0);
            }
        }
        // Not drawn without a depth view it can read.
        std::snprintf(name, sizeof(name), "eyes (%s): a colour texture is not a depth", kn);
        Check(name, !painter.Bind(bench.colour, bench.colour));
        painter.Stop();
    }
}

}  // namespace

int main() {
    EnableDebugLayer();
    TestParse();
    TestMath();
    Bench bench;
    if (bench.Setup() && MakeScene(bench)) {
        TestEyes(bench);
    } else {
        Check("software device and scene", false);
    }
    std::printf("stereo_reproject: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
