// Offline checks for Gofu's paper talismans: where a sheet goes (src/render/PaperMath.h) and that it
// really draws (src/render/Paper.cpp, shaders/paper.hlsl, on Windows' software device): the paper, its
// letter the right way round, the burn, the game's depth hiding it, an image's alpha kept.
//
//   build\bin\paper_selftest.exe        PAPER_DUMP=<file.ppm>: the two eyes' pictures, to look at

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "game/jutsu/Gofu.h"
#include "render/GameDepth.h"
#include "render/Paper.h"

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

constexpr UINT kWidth = 1024, kHeight = 1024;
// Looks along +X, +Y on its left, +Z up.
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// The letter from the system's fonts, as the mod's own source draws it (debug/WideGlyphs.cpp).
bool Letter(uint8_t* mark) {
    HDC dc = CreateCompatibleDC(nullptr);
    bool ok = false;
    for (const wchar_t* name : {L"Yu Mincho", L"Yu Gothic", L"Meiryo", L"MS Gothic"}) {
        HFONT font = CreateFontW(-120, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
        HGDIOBJ old = SelectObject(dc, font);
        wchar_t wc = 0x8B77;
        WORD index = 0xFFFF;
        MAT2 m = {};
        m.eM11.value = m.eM22.value = 1;
        GLYPHMETRICS gm = {};
        if (GetGlyphIndicesW(dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF) {
            const DWORD size = GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
            if (size != GDI_ERROR && size > 0) {
                std::vector<uint8_t> grey(size), alpha;
                GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &gm, size, grey.data(), &m);
                const int w = static_cast<int>(gm.gmBlackBoxX), h = static_cast<int>(gm.gmBlackBoxY), pitch = (w + 3) & ~3;
                alpha.resize(static_cast<size_t>(w) * h);
                for (int y = 0; y < h; ++y) {
                    for (int x = 0; x < w; ++x) alpha[y * w + x] = static_cast<uint8_t>(std::min(255, grey[y * pitch + x] * 4));
                }
                ok = paper::FitMark(alpha.data(), w, h, mark);
            }
        }
        SelectObject(dc, old);
        DeleteObject(font);
        if (ok) break;
    }
    DeleteDC(dc);
    return ok;
}

struct Rig {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12Fence* fence = nullptr;
    uint64_t value = 0;
};
Rig g_rig;

bool Start() {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    return SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
           SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) &&
           SUCCEEDED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_rig.device))) &&
           SUCCEEDED(g_rig.device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&g_rig.queue))) &&
           SUCCEEDED(g_rig.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_rig.fence)));
}

// Over a plain dark image; `nearCm` > 0: the game's depth, a wall that far off.
bool Render(const paper::Shown& shown, const uint8_t* mark, DXGI_FORMAT format, float wallCm, std::vector<uint8_t>* out) {
    ID3D12Device* device = g_rig.device;
    paper::Painter painter;
    paper::Error error;
    if (!painter.Initialize(device, format, mark, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return false;
    }
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Resource* wall = nullptr;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2};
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
    D3D12_RESOURCE_DESC depthImage = image;
    depthImage.Width = depthImage.Height = 64;
    depthImage.Format = DXGI_FORMAT_R32_FLOAT;
    const float dark[4] = {0.05f, 0.07f, 0.10f, 1.0f};
    const float far01 = wallCm > 0.0f ? gamedepth::DeviceDepth(wallCm) : 0.0f;
    const float depthColor[4] = {far01, 0, 0, 0};
    D3D12_CLEAR_VALUE clear{format, {dark[0], dark[1], dark[2], dark[3]}};
    D3D12_CLEAR_VALUE clearDepth{DXGI_FORMAT_R32_FLOAT, {far01, 0, 0, 0}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &depthImage,
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, &clearDepth, IID_PPV_ARGS(&wall))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    D3D12_CPU_DESCRIPTOR_HANDLE wallRtv = rtv;
    wallRtv.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    device->CreateRenderTargetView(target, nullptr, rtv);
    device->CreateRenderTargetView(wall, nullptr, wallRtv);
    list->ClearRenderTargetView(wallRtv, depthColor, 0, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = wall;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    list->ResourceBarrier(1, &barrier);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, dark, 0, nullptr);
    paper::DepthInput depth;
    depth.texture = wall;
    const gamedepth::Params p = gamedepth::MakeParams(true);
    depth.params[0] = p.x, depth.params[1] = p.y, depth.params[2] = p.z, depth.params[3] = p.w;
    painter.Draw(list, shown, kWidth, kHeight, wallCm > 0.0f ? &depth : nullptr);
    barrier.Transition.pResource = target;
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
    g_rig.queue->ExecuteCommandLists(1, lists);
    ok = ok && SUCCEEDED(g_rig.queue->Signal(g_rig.fence, ++g_rig.value)) &&
         SUCCEEDED(g_rig.fence->SetEventOnCompletion(g_rig.value, nullptr)) && SUCCEEDED(device->GetDeviceRemovedReason());
    void* data = nullptr;
    ok = ok && SUCCEEDED(readback->Map(0, nullptr, &data));
    if (ok) {
        out->resize(static_cast<size_t>(kWidth) * 4 * kHeight);
        std::memcpy(out->data(), data, out->size());
        readback->Unmap(0, nullptr);
    } else {
        std::printf("FAIL draw: the device did not finish\n");
    }
    for (IUnknown* u : std::initializer_list<IUnknown*>{list, allocator, heap, target, readback, wall}) u->Release();
    painter.Stop();
    return ok;
}

// One sheet 60 cm ahead, its face to the eye.
paper::Scene Ahead(float burn = 0.0f) {
    paper::Scene s;
    s.count = 1;
    paper::Sheet& p = s.sheet[0];
    p.center[0] = 60.0f;
    const float face[3] = {-1, 0, 0};
    paper::Frame(face, &p);
    p.bend = 0.0f;
    p.burn = burn;
    p.seed = 0.31f;
    s.bright = 0.85f;
    return s;
}

struct Seen {
    int paper = 0, ink = 0, red = 0, alphaWrong = 0;
    int top = 4096, bottom = -1, left = 4096, right = -1;
};
Seen Look(const std::vector<uint8_t>& image) {
    Seen s;
    for (int y = 0; y < static_cast<int>(kHeight); ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const uint8_t* p = &image[(static_cast<size_t>(y) * kWidth + x) * 4];
            s.alphaWrong += p[3] != 255;
            if (p[0] > 130 && p[1] > 120 && p[2] > 90) {
                ++s.paper;
                s.top = std::min(s.top, y), s.bottom = std::max(s.bottom, y);
                s.left = std::min(s.left, x), s.right = std::max(s.right, x);
            }
            s.red += p[0] > 110 && p[1] < 70 && p[2] < 60;
        }
    }
    for (int y = s.top; y <= s.bottom; ++y) {
        for (int x = s.left; x <= s.right; ++x) {
            const uint8_t* p = &image[(static_cast<size_t>(y) * kWidth + x) * 4];
            s.ink += p[0] < 60 && p[1] < 60 && p[2] < 60;
        }
    }
    return s;
}

void TestMath() {
    paper::Sheet s;
    const float face[3] = {0, -3, 0};  // toward a reader who looks along +Y
    paper::Frame(face, &s);
    Check("frame: right, up and out as the reader has them",
          std::fabs(s.right[0] - 1) < 1e-5f && std::fabs(s.up[2] - 1) < 1e-5f && std::fabs(s.out[1] + 1) < 1e-5f);
    paper::Shown shown;
    Check("project: one ahead", paper::Project(Ahead(), 1.0f, kCamera, 1.0f, 1.0f, &shown) && shown.count == 1);
    const paper::Item& m = shown.item[0];
    // Its right edge at half its width over its distance, to the right (+X) of the image.
    Check("project: its size and side", std::fabs((m.at[0][0] + m.at[1][0]) / (m.at[0][2] + m.at[1][2]) - 3.75f / 60.0f) < 1e-5f &&
                                            std::fabs((m.at[0][1] + m.at[2][1]) / m.at[0][2] - 9.5f / 60.0f) < 1e-5f);
    paper::Scene behind = Ahead();
    behind.sheet[0].center[0] = -60.0f;
    Check("project: none behind the eye", !paper::Project(behind, 1.0f, kCamera, 1.0f, 1.0f, &shown) && shown.strength == 0.0f);
    paper::Scene two = Ahead();
    two.count = 2;
    two.sheet[1] = two.sheet[0];
    two.sheet[1].center[0] = 90.0f;
    paper::Project(two, 1.0f, kCamera, 1.0f, 1.0f, &shown);
    Check("project: the farthest first", shown.count == 2 && shown.item[0].at[0][2] > shown.item[1].at[0][2]);
}

void TestDraw(const uint8_t* mark) {
    paper::Shown shown;
    std::vector<uint8_t> image;
    paper::Project(Ahead(), 1.0f, kCamera, 0.5f, 0.5f, &shown);
    for (const DXGI_FORMAT format : {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        if (!Render(shown, mark, format, 0.0f, &image)) {
            Check("draw: works on the software device", false);
            return;
        }
        const Seen s = Look(image);
        std::printf("  draw (format %d): %d paper, %d ink, %d red; %d..%d x %d..%d\n", static_cast<int>(format), s.paper, s.ink,
                    s.red, s.left, s.right, s.top, s.bottom);
        // 7.5 x 19 cm at 60 cm, tan 0.5: 128 x 324 pixels, in the middle.
        Check("draw: the paper, its size and place", s.right - s.left > 115 && s.right - s.left < 140 && s.bottom - s.top > 300 &&
                                                         s.bottom - s.top < 340 && std::abs(s.left + s.right - 1024) < 10);
        Check("draw: the letter in ink, the red seal", s.ink > (mark ? 1500 : 200) && s.red > 300);
        Check("draw: the image's alpha stays", s.alphaWrong == 0);
    }
    // The letter the right way round: 護's left part (言) is narrower than its right: more ink in the right half.
    if (mark) {
        int leftInk = 0, rightInk = 0, leftMark = 0, rightMark = 0;
        for (int y = 340; y < 520; ++y) {
            for (int x = 455; x < 569; ++x) {
                const uint8_t* p = &image[(static_cast<size_t>(y) * kWidth + x) * 4];
                if (p[0] < 70) (x < 512 ? leftInk : rightInk) += 1;
            }
        }
        for (int i = 0; i < paper::kMark * paper::kMark; ++i) {
            if (mark[i] > 128) (i % paper::kMark < paper::kMark / 2 ? leftMark : rightMark) += 1;
        }
        std::printf("  the letter's ink: %d left, %d right; the font's %d, %d\n", leftInk, rightInk, leftMark, rightMark);
        Check("draw: the letter is not mirrored", (leftInk < rightInk) == (leftMark < rightMark));
    }
    const int whole = Look(image).paper;
    paper::Project(Ahead(0.5f), 1.0f, kCamera, 0.5f, 0.5f, &shown);
    Render(shown, mark, DXGI_FORMAT_R8G8B8A8_UNORM, 0.0f, &image);
    const Seen half = Look(image);
    Check("draw: half burned, from its foot up", half.paper > whole / 5 && half.paper < whole * 3 / 4 && half.top < 370 && half.bottom < 600);
    paper::Project(Ahead(), 1.0f, kCamera, 0.5f, 0.5f, &shown);
    Render(shown, mark, DXGI_FORMAT_R8G8B8A8_UNORM, 40.0f, &image);
    Check("draw: a hand 20 cm in front of it hides it", Look(image).paper == 0);
    Render(shown, mark, DXGI_FORMAT_R8G8B8A8_UNORM, 80.0f, &image);
    Check("draw: the world behind it does not", Look(image).paper > whole * 9 / 10);
}

// What a player sees: the ward of five round the chest, looking 35 degrees down, both eyes side by side.
void Dump(const uint8_t* mark, const char* path) {
    gofu::Ward w;
    w.Raise(1000, 5, 20000);
    w.OnDamage(gofu::Blow{1, 1, 1}, true, 20.0f, 150.0f, 2600, gofu::kHeavyShare, 1);  // the one in front burns
    std::vector<uint8_t> eye[2];
    const float c = std::cos(0.61f), s = std::sin(0.61f);
    float head[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 165, 1};
    paper::Scene scene;
    gofu::Papers(w, 3000, head, gofu::Look(), &scene);
    for (int i = 0; i < 2; ++i) {
        head[13] = i == 0 ? 3.2f : -3.2f;
        paper::Shown shown;
        paper::Project(scene, 1.0f, head, 0.5f, 0.5f, &shown);  // 19 px a degree, near the headset's
        if (!Render(shown, mark, DXGI_FORMAT_R8G8B8A8_UNORM, 0.0f, &eye[i])) return;
    }
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") != 0 || !f) return;
    std::fprintf(f, "P6 %u %u 255\n", kWidth * 2, kHeight);
    for (UINT y = 0; y < kHeight; ++y) {
        for (int i = 0; i < 2; ++i) {
            for (UINT x = 0; x < kWidth; ++x) std::fwrite(&eye[i][(static_cast<size_t>(y) * kWidth + x) * 4], 1, 3, f);
        }
    }
    std::fclose(f);
    std::printf("wrote %s\n", path);
}

}  // namespace

int main() {
    TestMath();
    static uint8_t mark[paper::kMark * paper::kMark];
    const bool have = Letter(mark);
    std::printf("  the letter: %s\n", have ? "from the system's fonts" : "no font has it here");
    if (Start()) {
        TestDraw(have ? mark : nullptr);
        char path[512] = {};
        size_t n = 0;
        if (getenv_s(&n, path, sizeof(path), "PAPER_DUMP") == 0 && n > 1) Dump(have ? mark : nullptr, path);
    } else {
        Check("draw: a software device", false);
    }
    std::printf("paper_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
