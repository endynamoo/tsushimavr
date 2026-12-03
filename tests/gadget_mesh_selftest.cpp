// Offline checks for the torso gadgets' meshes (render/GadgetMeshData.h, render/GadgetMesh.h):
// the shapes, where they land in an image, and a draw on the software device.
//   build\bin\gadget_mesh_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/GadgetMesh.h"
#include "render/GadgetMeshData.h"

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

// Looking along +X, left +Y, up +Z, from the origin (rows forward, left, up, position).
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

void TestShapes() {
    std::vector<gadgetmesh::Vertex> v;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&v, r);
    Check("shapes: built", !v.empty());
    uint32_t next = 0;
    for (int s = 0; s < gadgetmesh::kShapes; ++s) {
        Check("shapes: each has triangles", r[s].count >= 30 && r[s].count % 3 == 0);
        Check("shapes: one after another", r[s].first == next);
        next = r[s].first + r[s].count;
    }
    Check("shapes: all used", next == v.size());
    bool finite = true, unit = true, colours = true;
    float lowest[gadgetmesh::kShapes], highest[gadgetmesh::kShapes], widest[gadgetmesh::kShapes];
    for (int s = 0; s < gadgetmesh::kShapes; ++s) {
        lowest[s] = 1e9f;
        highest[s] = -1e9f;
        widest[s] = 0.0f;
        for (uint32_t i = r[s].first; i < r[s].first + r[s].count; ++i) {
            const gadgetmesh::Vertex& x = v[i];
            for (int k = 0; k < 3; ++k) {
                finite = finite && std::isfinite(x.p[k]) && std::isfinite(x.n[k]);
                colours = colours && x.c[k] >= 0.0f && x.c[k] <= 1.0f;
            }
            const float n = std::sqrt(x.n[0] * x.n[0] + x.n[1] * x.n[1] + x.n[2] * x.n[2]);
            unit = unit && std::fabs(n - 1.0f) < 0.02f;
            lowest[s] = std::fmin(lowest[s], x.p[2]);
            highest[s] = std::fmax(highest[s], x.p[2]);
            widest[s] = std::fmax(widest[s], std::hypot(x.p[0], x.p[1]));
        }
    }
    Check("shapes: finite", finite);
    Check("shapes: unit normals", unit);
    Check("shapes: colours", colours);
    // Sizes in cm: a gourd about 23 tall and 10 wide, the waist at 0; a kunai about 24 long,
    // its blade above; bombs about 6.6 across.
    Check("gourd: size", highest[gadgetmesh::kGourd] - lowest[gadgetmesh::kGourd] > 20.0f &&
                             highest[gadgetmesh::kGourd] - lowest[gadgetmesh::kGourd] < 26.0f &&
                             widest[gadgetmesh::kGourd] > 4.5f && widest[gadgetmesh::kGourd] < 6.0f);
    Check("gourd: the big bulb below the waist", lowest[gadgetmesh::kGourd] < -10.0f &&
                                                     highest[gadgetmesh::kGourd] < 12.0f);
    Check("kunai: blade up, ring down", highest[gadgetmesh::kKunai] > 16.0f &&
                                             lowest[gadgetmesh::kKunai] < -6.0f);
    Check("bombs: size", widest[gadgetmesh::kSticky] > 3.0f && widest[gadgetmesh::kSticky] < 3.6f &&
                             widest[gadgetmesh::kSmoke] > 3.0f && widest[gadgetmesh::kSmoke] < 3.6f);
    // Outward normals on the gourd: at the widest ring they point away from the axis.
    bool outward = true;
    for (uint32_t i = r[gadgetmesh::kGourd].first;
         i < r[gadgetmesh::kGourd].first + r[gadgetmesh::kGourd].count; ++i) {
        const gadgetmesh::Vertex& x = v[i];
        if (std::fabs(x.p[2] + 6.6f) < 1.1f) {
            outward = outward && (x.n[0] * x.p[0] + x.n[1] * x.p[1]) > 0.0f;
        }
    }
    Check("gourd: normals outward", outward);
}

void TestModels() {
    std::vector<gadgetmesh::Vertex> built;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&built, r);
    Check("models: the worn kunai is the kunai until loaded",
          r[gadgetmesh::kKunaiWorn].count == r[gadgetmesh::kKunai].count);
    // A file with a gourd of one triangle and an unknown shape 9.
    std::vector<uint8_t> file;
    const auto put32 = [&](uint32_t v) {
        for (int k = 0; k < 4; ++k) file.push_back(static_cast<uint8_t>(v >> (8 * k)));
    };
    const auto putf = [&](float f) {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        put32(v);
    };
    file.insert(file.end(), {'T', 'G', 'M', 'S'});
    put32(1);
    put32(2);
    put32(gadgetmesh::kGourd);
    put32(3);
    for (int v = 0; v < 3; ++v) {
        const float row[9] = {float(v), 0, 0, 0, 0, 1, 2.0f, 0.5f, 0.5f};
        for (float f : row) putf(f);
    }
    put32(9);
    put32(3);
    for (int v = 0; v < 27; ++v) putf(0.0f);
    std::vector<gadgetmesh::Vertex> models[gadgetmesh::kShapes];
    bool got[gadgetmesh::kShapes];
    Check("models: parsed", gadgetmesh::ParseModels(file.data(), file.size(), models, got));
    Check("models: the gourd only", got[gadgetmesh::kGourd] && !got[gadgetmesh::kKunai] &&
                                        models[gadgetmesh::kGourd].size() == 3);
    Check("models: colours kept within 0..1", models[gadgetmesh::kGourd][0].c[0] == 1.0f);
    std::vector<gadgetmesh::Vertex> all;
    gadgetmesh::Range rr[gadgetmesh::kShapes];
    gadgetmesh::Compose(built, r, models, got, &all, rr);
    Check("models: the gourd replaced", rr[gadgetmesh::kGourd].count == 3);
    Check("models: the rest kept", rr[gadgetmesh::kKunai].count == r[gadgetmesh::kKunai].count &&
                                       rr[gadgetmesh::kSmoke].count == r[gadgetmesh::kSmoke].count);
    Check("models: one after another", rr[gadgetmesh::kKunai].first == 3);
    // Not one: wrong magic, short, a count of vertices not a multiple of 3.
    std::vector<uint8_t> bad = file;
    bad[0] = 'X';
    Check("models: wrong magic", !gadgetmesh::ParseModels(bad.data(), bad.size(), models, got));
    Check("models: short", !gadgetmesh::ParseModels(file.data(), 40, models, got));
    bad = file;
    bad[16] = 4;  // the gourd's count: 4
    Check("models: not triangles", !gadgetmesh::ParseModels(bad.data(), bad.size(), models, got));
}

void TestProject() {
    gadgetmesh::Placed placed;
    placed.shape = gadgetmesh::kGourd;
    placed.origin[0] = 60.0f;  // 60 cm ahead
    gadgetmesh::Instance in;
    Check("project: ahead", gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
    // The origin: (x, y) / w = (0, 0), z / w within 0..1.
    const float w = in.row[3][3];
    Check("project: in the middle", std::fabs(in.row[0][3] / w) < 1e-4f &&
                                        std::fabs(in.row[1][3] / w) < 1e-4f && w > 59.0f);
    Check("project: depth inside", in.row[2][3] / w > 0.0f && in.row[2][3] / w < 1.0f);
    // A point 10 cm to its left is to the image's left (x < 0), 10 cm up is up (y > 0).
    const float p[4] = {0.0f, 10.0f, 10.0f, 1.0f};
    float clip[4];
    for (int r = 0; r < 4; ++r) {
        clip[r] = in.row[r][0] * p[0] + in.row[r][1] * p[1] + in.row[r][2] * p[2] + in.row[r][3];
    }
    Check("project: left is left", clip[0] / clip[3] < -0.1f);
    Check("project: up is up", clip[1] / clip[3] > 0.1f);
    Check("project: the eye is behind it", in.eye[0] < -59.0f);
    placed.shape = -1;
    Check("project: no shape", !gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
    placed.shape = gadgetmesh::kKunai;
    placed.origin[0] = std::nanf("");
    Check("project: unreadable", !gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
}

constexpr UINT kWidth = 256, kHeight = 256;

bool Render(const gadgetmesh::Shown& shown, std::vector<uint8_t>* out) {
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
    gadgetmesh::Error error;
    if (!gadgetmesh::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step,
                    static_cast<unsigned>(error.result));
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
    const float blue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    D3D12_CLEAR_VALUE clear{format, {0.0f, 0.0f, 1.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                              IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                         IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                               IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&readback))) ||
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
    list->ClearRenderTargetView(rtv, blue, 0, nullptr);
    gadgetmesh::Draw(list, shown, rtv, kWidth, kHeight);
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
    ok = ok && SUCCEEDED(fence->SetEventOnCompletion(1, nullptr));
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
    gadgetmesh::Stop();
    return ok;
}

void TestDraw() {
    // A gourd 40 cm ahead, upright, and a sticky bomb up and to the left of it.
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Placed bomb;
    bomb.shape = gadgetmesh::kSticky;
    bomb.origin[0] = 40.0f;
    bomb.origin[1] = 20.0f;
    bomb.origin[2] = 20.0f;
    Check("draw: gourd placed",
          gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]));
    Check("draw: bomb placed",
          gadgetmesh::Project(bomb, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]));
    std::vector<uint8_t> image;
    if (!Render(shown, &image)) {
        Check("draw: rendered", false);
        return;
    }
    const auto at = [&](int x, int y, int k) { return image[(y * kWidth + x) * 4 + k]; };
    // The middle is the gourd's waist (the red cord), a little below it its tan body.
    const int cx = kWidth / 2, cy = kHeight / 2;
    Check("draw: the middle is drawn", !(at(cx, cy, 2) > 240 && at(cx, cy, 0) < 15));
    const int by = cy + 22;  // 7 cm below the waist at 40 cm: about 22 pixels
    Check("draw: the body is warm (more red than blue)", at(cx, by, 0) > at(cx, by, 2));
    // The corners are untouched.
    Check("draw: corners untouched", at(2, 2, 2) > 240 && at(2, 2, 0) < 15 &&
                                         at(kWidth - 3, kHeight - 3, 2) > 240);
    // The bomb: up and to the left (image x < middle, y < middle), dark.
    const int bx = cx - static_cast<int>(0.5f * kWidth * 20.0f / 40.0f);
    const int bomby = cy - static_cast<int>(0.5f * kHeight * 20.0f / 40.0f);
    Check("draw: the bomb is up and left, and dark",
          at(bx, bomby, 2) < 200 && at(bx, bomby, 0) < 120);
    int changed = 0;
    for (UINT i = 0; i < kWidth * kHeight; ++i) {
        changed += !(image[i * 4 + 2] > 240 && image[i * 4] < 15);
    }
    std::printf("draw: %d pixels changed\n", changed);
    Check("draw: a fair part of the image", changed > 1500 && changed < 30000);
}

void TestDepth() {
    // A dark bomb straight behind the gourd's lower bulb, drawn after it: the gourd stays in
    // front (the meshes' own depth).
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Placed bomb;
    bomb.shape = gadgetmesh::kSticky;
    bomb.origin[0] = 52.0f;
    bomb.origin[2] = -7.0f * 52.0f / 40.0f;  // on the same line from the eye as (40, 0, -7)
    gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    gadgetmesh::Project(bomb, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    std::vector<uint8_t> image;
    if (!Render(shown, &image)) {
        Check("depth: rendered", false);
        return;
    }
    const int x = kWidth / 2, y = kHeight / 2 + 22;
    const uint8_t* p = &image[(y * kWidth + x) * 4];
    std::printf("depth: the pixel there is %d %d %d\n", p[0], p[1], p[2]);
    Check("depth: the gourd in front of the bomb behind it", p[0] > p[2] + 20);
}

}  // namespace

int main() {
    TestShapes();
    TestModels();
    TestProject();
    TestDraw();
    TestDepth();
    std::printf("gadget_mesh_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
