// xr_capture.txt's composite drawn on the software device (WARP): shaders/xr_capture.hlsl through
// src/render/XrCaptureDraw.cpp, against src/xr/XrCaptureMath.h on the CPU. A projection view the
// camera's own comes out pixel for pixel; a quad and a cylinder land where the CPU says and the right
// way round (left, right, top); the three blends; nothing outside a layer.
//
//   build\bin\xr_capture_draw_selftest.exe

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "render/XrCaptureDraw.h"
#include "xr/XrCaptureMath.h"

using namespace tsv;
using namespace tsv::xr::xrcap;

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

constexpr UINT kSize = 64;      // the recording's image (and the eye image: 1:1)
constexpr UINT kPattern = 32;   // the layer image: red left, blue right, green over its top quarter

struct Texture {
    UINT width, height;
    std::vector<uint8_t> rgba;  // R8G8B8A8 sRGB bytes
};

Texture EyeImage() {
    Texture t{kSize, kSize, std::vector<uint8_t>(kSize * kSize * 4)};
    for (UINT y = 0; y < kSize; ++y) {
        for (UINT x = 0; x < kSize; ++x) {
            uint8_t* p = &t.rgba[(y * kSize + x) * 4];
            p[0] = static_cast<uint8_t>(x * 4);
            p[1] = static_cast<uint8_t>(y * 4);
            p[2] = 128;
            p[3] = 255;
        }
    }
    return t;
}

// 0 red, 1 blue, 2 green.
int PatternAt(int tx, int ty) { return ty < static_cast<int>(kPattern / 4) ? 2 : tx < static_cast<int>(kPattern / 2) ? 0 : 1; }

Texture PatternImage() {
    Texture t{kPattern, kPattern, std::vector<uint8_t>(kPattern * kPattern * 4)};
    for (UINT y = 0; y < kPattern; ++y) {
        for (UINT x = 0; x < kPattern; ++x) {
            uint8_t* p = &t.rgba[(y * kPattern + x) * 4];
            const int c = PatternAt(static_cast<int>(x), static_cast<int>(y));
            p[0] = c == 0 ? 255 : 0;
            p[1] = c == 2 ? 255 : 0;
            p[2] = c == 1 ? 255 : 0;
            p[3] = 255;
        }
    }
    return t;
}

// White at half alpha: premultiplied (linear 0.5 -> sRGB 188) and not (255).
Texture HalfImage(bool premultiplied) {
    Texture t{4, 4, std::vector<uint8_t>(4 * 4 * 4)};
    for (size_t i = 0; i < t.rgba.size(); i += 4) {
        const uint8_t v = premultiplied ? 188 : 255;
        t.rgba[i] = t.rgba[i + 1] = t.rgba[i + 2] = v;
        t.rgba[i + 3] = 128;
    }
    return t;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    return b;
}

struct Gpu {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceValue = 0;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    UINT srvStep = 0;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    std::vector<ID3D12Resource*> keep;  // uploads and textures (the process ends soon)
    xrcapturedraw::Pipeline pipe;
};

bool Run(Gpu& g) {
    bool ok = SUCCEEDED(g.list->Close());
    ID3D12CommandList* lists[] = {g.list};
    g.queue->ExecuteCommandLists(1, lists);
    ok = ok && SUCCEEDED(g.queue->Signal(g.fence, ++g.fenceValue));
    ok = ok && SUCCEEDED(g.fence->SetEventOnCompletion(g.fenceValue, nullptr));  // waits
    ok = ok && SUCCEEDED(g.device->GetDeviceRemovedReason());
    ok = ok && SUCCEEDED(g.allocator->Reset()) && SUCCEEDED(g.list->Reset(g.allocator, nullptr));
    return ok;
}

bool Setup(Gpu& g) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.device)))) {
        std::printf("FAIL no software device\n");
        return false;
    }
    const char* step = "";
    const HRESULT hr = xrcapturedraw::Create(g.device, xrcapturedraw::kTargetFormat, &g.pipe, &step);
    if (FAILED(hr)) {
        std::printf("FAIL the pipeline: %s (0x%08X)\n", step, static_cast<unsigned>(hr));
        return false;
    }
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 8, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kSize;
    image.Height = kSize;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = xrcapturedraw::kTargetFormat;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{xrcapturedraw::kTargetFormat, {0.0f, 0.0f, 0.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kSize) * 4 * kSize;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(g.device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&g.queue))) ||
        FAILED(g.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g.allocator))) ||
        FAILED(g.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g.allocator, nullptr, IID_PPV_ARGS(&g.list))) ||
        FAILED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g.fence))) ||
        FAILED(g.device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&g.srvHeap))) ||
        FAILED(g.device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&g.rtvHeap))) ||
        FAILED(g.device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                                 &clear, IID_PPV_ARGS(&g.target))) ||
        FAILED(g.device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr, IID_PPV_ARGS(&g.readback)))) {
        std::printf("FAIL could not set up the test\n");
        return false;
    }
    g.srvStep = g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    g.device->CreateRenderTargetView(g.target, nullptr, g.rtvHeap->GetCPUDescriptorHandleForHeapStart());
    return true;
}

// Uploads `t` as an sRGB texture with its SRV at `slot`, ready to sample.
bool Upload(Gpu& g, const Texture& t, UINT slot) {
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = t.width;
    desc.Height = t.height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;  // as the capture's copies: typeless, read as sRGB
    desc.SampleDesc = {1, 0};
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 total = 0;
    g.device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &total);
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = total;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* texture = nullptr;
    ID3D12Resource* upload = nullptr;
    if (FAILED(g.device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                 IID_PPV_ARGS(&texture))) ||
        FAILED(g.device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                 nullptr, IID_PPV_ARGS(&upload)))) {
        return false;
    }
    g.keep.push_back(texture);
    g.keep.push_back(upload);
    uint8_t* mapped = nullptr;
    if (FAILED(upload->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) return false;
    for (UINT y = 0; y < t.height; ++y) {
        std::memcpy(mapped + footprint.Offset + static_cast<size_t>(y) * footprint.Footprint.RowPitch,
                    &t.rgba[static_cast<size_t>(y) * t.width * 4], static_cast<size_t>(t.width) * 4);
    }
    upload->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = texture;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.pResource = upload;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint = footprint;
    g.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    const D3D12_RESOURCE_BARRIER read =
        Transition(texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    g.list->ResourceBarrier(1, &read);
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE at = g.srvHeap->GetCPUDescriptorHandleForHeapStart();
    at.ptr += static_cast<SIZE_T>(slot) * g.srvStep;
    g.device->CreateShaderResourceView(texture, &srv, at);
    return Run(g);
}

struct Layer {
    Constants c;
    UINT slot;
};

// Draws the layers over black and reads the image back (BGRA sRGB bytes).
bool Draw(Gpu& g, const std::vector<Layer>& layers, std::vector<uint8_t>* out) {
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = g.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const D3D12_VIEWPORT viewport{0, 0, static_cast<float>(kSize), static_cast<float>(kSize), 0, 1};
    const D3D12_RECT scissor{0, 0, static_cast<LONG>(kSize), static_cast<LONG>(kSize)};
    g.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    g.list->ClearRenderTargetView(rtv, black, 0, nullptr);
    g.list->RSSetViewports(1, &viewport);
    g.list->RSSetScissorRects(1, &scissor);
    ID3D12DescriptorHeap* heaps[] = {g.srvHeap};
    g.list->SetDescriptorHeaps(1, heaps);
    for (const Layer& l : layers) {
        D3D12_GPU_DESCRIPTOR_HANDLE table = g.srvHeap->GetGPUDescriptorHandleForHeapStart();
        table.ptr += static_cast<UINT64>(l.slot) * g.srvStep;
        xrcapturedraw::Draw(g.list, g.pipe, l.c, table);
    }
    D3D12_RESOURCE_BARRIER toCopy = Transition(g.target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    g.list->ResourceBarrier(1, &toCopy);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = g.readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {xrcapturedraw::kTargetFormat, kSize, kSize, 1, kSize * 4};
    from.pResource = g.target;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    g.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    D3D12_RESOURCE_BARRIER back = Transition(g.target, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    g.list->ResourceBarrier(1, &back);
    if (!Run(g)) return false;
    void* data = nullptr;
    if (FAILED(g.readback->Map(0, nullptr, &data))) return false;
    out->assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + kSize * kSize * 4);
    g.readback->Unmap(0, nullptr);
    return true;
}

void Fill4(float out[4], float a, float b, float c, float d) {
    out[0] = a;
    out[1] = b;
    out[2] = c;
    out[3] = d;
}

const CameraMap kCamera = MapCamera(Rect{0, 0, static_cast<float>(kSize), static_cast<float>(kSize)}, kSize, kSize,
                                    -1.0f, 1.0f, 1.0f, -1.0f);

Constants Base(Kind kind, Alpha alpha, UINT texW, UINT texH) {
    Constants c{};
    Fill4(c.cam, kCamera.a0, kCamera.a1, kCamera.b0, kCamera.b1);
    Fill4(c.kind, static_cast<float>(kind), static_cast<float>(alpha), 0, 0);
    Fill4(c.rect, 0, 0, 1, 1);
    Fill4(c.texel, 1.0f / texW, 1.0f / texH, 0, 0);
    return c;
}

// The output pixel's colour as 0 red, 1 blue, 2 green, 3 black, -1 other. (BGRA bytes.)
int ColourAt(const std::vector<uint8_t>& img, int x, int y) {
    const uint8_t* p = &img[(static_cast<size_t>(y) * kSize + x) * 4];
    const int b = p[0], gr = p[1], r = p[2];
    if (r > 230 && gr < 25 && b < 25) return 0;
    if (b > 230 && r < 25 && gr < 25) return 1;
    if (gr > 230 && r < 25 && b < 25) return 2;
    if (r < 10 && gr < 10 && b < 10) return 3;
    return -1;
}

// Every pixel whose CPU uv lands well inside one of the pattern's blocks (or well off the layer)
// matches the CPU's colour.
void CompareLayer(const char* name, const std::vector<uint8_t>& img,
                  bool (*uvAt)(Vec3 d, float uv[2])) {
    int compared = 0, wrong = 0, onLayer = 0;
    for (int y = 0; y < static_cast<int>(kSize); ++y) {
        for (int x = 0; x < static_cast<int>(kSize); ++x) {
            const Vec3 d = CameraRay(kCamera, (x + 0.5f) / kSize, (y + 0.5f) / kSize);
            float uv[2];
            int expected = 3;
            if (uvAt(d, uv)) {
                const float tx = uv[0] * kPattern, ty = uv[1] * kPattern;
                // Away from the blocks' edges and the layer's edge by 1.5 texels (the 4 taps).
                const auto clear = [](float v, float edge) { return std::fabs(v - edge) > 1.5f; };
                if (!clear(tx, 0) || !clear(tx, kPattern / 2.0f) || !clear(tx, static_cast<float>(kPattern)) ||
                    !clear(ty, 0) || !clear(ty, kPattern / 4.0f) || !clear(ty, static_cast<float>(kPattern))) {
                    continue;
                }
                expected = PatternAt(static_cast<int>(tx), static_cast<int>(ty));
                ++onLayer;
            } else {
                // Off the layer: not next to it either (its edge's taps).
                bool nearby = false;
                for (int dy = -2; dy <= 2 && !nearby; ++dy) {
                    for (int dx = -2; dx <= 2 && !nearby; ++dx) {
                        float other[2];
                        nearby = uvAt(CameraRay(kCamera, (x + dx + 0.5f) / kSize, (y + dy + 0.5f) / kSize), other);
                    }
                }
                if (nearby) continue;
            }
            ++compared;
            if (ColourAt(img, x, y) != expected) {
                if (++wrong <= 5) {
                    const uint8_t* p = &img[(static_cast<size_t>(y) * kSize + x) * 4];
                    std::printf("  %s: (%d,%d) wanted %d, got rgb %d %d %d\n", name, x, y, expected, p[2], p[1], p[0]);
                }
            }
        }
    }
    if (wrong && std::getenv("XRCAP_MAP")) {
        for (int y = 0; y < static_cast<int>(kSize); y += 2) {
            std::string row;
            for (int x = 0; x < static_cast<int>(kSize); ++x) row += "RBG.?"[ColourAt(img, x, y) < 0 ? 4 : ColourAt(img, x, y)];
            std::printf("  %s\n", row.c_str());
        }
    }
    char line[160];
    std::snprintf(line, sizeof(line), "%s: %d pixels as the CPU says (%d on the layer)", name, compared, onLayer);
    Check(line, wrong == 0 && compared > 1000 && onLayer > 300);
}

// The quad: 2 x 2 m, 2 m ahead (tangents -0.5..0.5), turned 20 degrees about y.
Vec3 g_qc, g_qx, g_qy, g_qz;
bool QuadAt(Vec3 d, float uv[2]) { return QuadUv(d, g_qc, g_qx, g_qy, g_qz, 2.0f, 2.0f, uv); }
// The cylinder: radius 2 round the camera, 90 degrees wide, aspect 2.
constexpr float kAngle = 3.14159265f * 0.5f;
constexpr float kRadius = 2.0f;
constexpr float kHeight = kRadius * kAngle / 2.0f;
Vec3 g_cc, g_cx, g_cy, g_cz;
bool CylinderAt(Vec3 d, float uv[2]) { return CylinderUv(d, g_cc, g_cx, g_cy, g_cz, kRadius, kAngle, kHeight, uv); }

void TestProjection(Gpu& g) {
    Constants c = Base(Kind::Projection, Alpha::Opaque, kSize, kSize);
    Fill4(c.centre, -1.0f, 1.0f, 1.0f, -1.0f);
    Fill4(c.ax, 1, 0, 0, 0);
    Fill4(c.ay, 0, 1, 0, 0);
    Fill4(c.az, 0, 0, 1, 0);
    std::vector<uint8_t> img;
    Check("projection: drawn", Draw(g, {{c, 0}}, &img));
    if (img.empty()) return;
    int worst = 0;
    for (UINT y = 0; y < kSize; ++y) {
        for (UINT x = 0; x < kSize; ++x) {
            const uint8_t* p = &img[(y * kSize + x) * 4];
            worst = std::max({worst, std::abs(p[2] - static_cast<int>(x * 4)), std::abs(p[1] - static_cast<int>(y * 4)),
                              std::abs(p[0] - 128)});
        }
    }
    char line[120];
    std::snprintf(line, sizeof(line), "projection: the camera's own view comes out 1:1 (worst %d of 255)", worst);
    Check(line, worst <= 3);
    // A view turned so the camera looks 0.25 (tangent) to the left in it: the image moves right.
    const float yaw = std::atan(0.25f);
    const Quat toView{0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)};
    const Vec3 rx = Rotate(toView, {1, 0, 0}), ry = Rotate(toView, {0, 1, 0}), rz = Rotate(toView, {0, 0, 1});
    Fill4(c.ax, rx.x, ry.x, rz.x, 0);
    Fill4(c.ay, rx.y, ry.y, rz.y, 0);
    Fill4(c.az, rx.z, ry.z, rz.z, 0);
    Check("projection: a turned view drawn", Draw(g, {{c, 0}}, &img));
    float uv[2];
    const Vec3 mid = Rotate(toView, CameraRay(kCamera, 0.5f, 0.5f));
    const bool in = ProjectionUv(mid, -1, 1, 1, -1, uv);
    const int wantX = static_cast<int>(uv[0] * kSize);
    const int got = img[(32 * kSize + 32) * 4 + 2];
    Check("projection: turned, the middle samples where the CPU says", in && std::abs(got - wantX * 4) <= 6);
}

void TestQuad(Gpu& g) {
    const float yaw = 20.0f * 3.14159265f / 180.0f;
    LayerFrame(Pose{}, Pose{{0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)}, {0.0f, 0.0f, -2.0f}}, &g_qc, &g_qx,
               &g_qy, &g_qz);
    Constants c = Base(Kind::Quad, Alpha::Premultiplied, kPattern, kPattern);
    Fill4(c.centre, g_qc.x, g_qc.y, g_qc.z, 0);
    Fill4(c.ax, g_qx.x, g_qx.y, g_qx.z, 1.0f);
    Fill4(c.ay, g_qy.x, g_qy.y, g_qy.z, 1.0f);
    Fill4(c.az, g_qz.x, g_qz.y, g_qz.z, 0);
    std::vector<uint8_t> img;
    Check("quad: drawn", Draw(g, {{c, 1}}, &img));
    if (!img.empty()) CompareLayer("quad", img, QuadAt);
    // Its left is red, its right blue, its top green (not mirrored or upside down).
    Check("quad: red on the left", !img.empty() && ColourAt(img, 22, 40) == 0);
    Check("quad: blue on the right", !img.empty() && ColourAt(img, 42, 40) == 1);
    Check("quad: green at the top", !img.empty() && ColourAt(img, 32, 20) == 2);
}

void TestCylinder(Gpu& g) {
    LayerFrame(Pose{}, Pose{}, &g_cc, &g_cx, &g_cy, &g_cz);
    Constants c = Base(Kind::Cylinder, Alpha::Premultiplied, kPattern, kPattern);
    Fill4(c.centre, g_cc.x, g_cc.y, g_cc.z, kRadius);
    Fill4(c.ax, g_cx.x, g_cx.y, g_cx.z, kAngle);
    Fill4(c.ay, g_cy.x, g_cy.y, g_cy.z, kHeight);
    Fill4(c.az, g_cz.x, g_cz.y, g_cz.z, 0);
    std::vector<uint8_t> img;
    Check("cylinder: drawn", Draw(g, {{c, 1}}, &img));
    if (!img.empty()) CompareLayer("cylinder", img, CylinderAt);
    Check("cylinder: nothing above it", !img.empty() && ColourAt(img, 28, 4) == 3);
}

void TestBlend(Gpu& g) {
    // A quad over the whole view (10 m wide, 1 m ahead) of white at half alpha, over black.
    Constants c = Base(Kind::Quad, Alpha::Premultiplied, 4, 4);
    Fill4(c.centre, 0, 0, -1, 0);
    Fill4(c.ax, 1, 0, 0, 5.0f);
    Fill4(c.ay, 0, 1, 0, 5.0f);
    Fill4(c.az, 0, 0, 1, 0);
    std::vector<uint8_t> img;
    const auto mid = [&]() { return img.empty() ? -1 : static_cast<int>(img[(32 * kSize + 32) * 4 + 2]); };
    Draw(g, {{c, 2}}, &img);
    Check("blend: premultiplied half white over black is linear 0.5 (sRGB 188)", std::abs(mid() - 188) <= 2);
    Fill4(c.kind, static_cast<float>(Kind::Quad), static_cast<float>(Alpha::Unpremultiplied), 0, 0);
    Draw(g, {{c, 3}}, &img);
    Check("blend: unpremultiplied white at half alpha the same", std::abs(mid() - 188) <= 2);
    Fill4(c.kind, static_cast<float>(Kind::Quad), static_cast<float>(Alpha::Opaque), 0, 0);
    Draw(g, {{c, 3}}, &img);
    Check("blend: opaque ignores the alpha", mid() >= 253);
    // Layers in order: the pattern quad over the half white.
    Constants over = Base(Kind::Quad, Alpha::Premultiplied, kPattern, kPattern);
    Fill4(over.centre, 0, 0, -2, 0);
    Fill4(over.ax, 1, 0, 0, 1.0f);
    Fill4(over.ay, 0, 1, 0, 1.0f);
    Fill4(over.az, 0, 0, 1, 0);
    Fill4(c.kind, static_cast<float>(Kind::Quad), static_cast<float>(Alpha::Premultiplied), 0, 0);
    Draw(g, {{c, 2}, {over, 1}}, &img);
    Check("blend: the later layer on top", !img.empty() && ColourAt(img, 22, 40) == 0);
    Check("blend: the earlier one around it", !img.empty() && std::abs(img[(4 * kSize + 4) * 4 + 2] - 188) <= 2);
}

}  // namespace

int main() {
    Gpu g;
    if (!Setup(g)) return 1;
    const bool uploaded = Upload(g, EyeImage(), 0) && Upload(g, PatternImage(), 1) && Upload(g, HalfImage(true), 2) &&
                          Upload(g, HalfImage(false), 3);
    Check("textures uploaded", uploaded);
    if (uploaded) {
        std::printf("xr_capture_draw_selftest: the pipeline is %s\n", shaders::KindName(g.pipe.kind));
        TestProjection(g);
        TestQuad(g);
        TestCylinder(g);
        TestBlend(g);
        // The same with the run-time compile (dxbc_shaders.txt, or a device that refuses DXIL).
        const shaders::Kind dxbc = shaders::Kind::Dxbc;
        xrcapturedraw::Release(&g.pipe);
        const char* step = "";
        const HRESULT hr = xrcapturedraw::Create(g.device, xrcapturedraw::kTargetFormat, &g.pipe, &step, &dxbc);
        Check("DXBC: the pipeline", SUCCEEDED(hr));
        if (SUCCEEDED(hr)) {
            std::printf("xr_capture_draw_selftest: the pipeline is %s\n", shaders::KindName(g.pipe.kind));
            TestProjection(g);
            TestQuad(g);
            TestCylinder(g);
            TestBlend(g);
        }
    }
    std::printf("xr_capture_draw_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
