// Offline checks for Chi-Homura's own fire: where the tongues go (src/render/FlameMath.h), and
// that they really draw (src/render/Flame.cpp, shaders/flame.hlsl, on Windows' software device).
//
//   build\bin\flame_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "render/FxDepth.h"
#include "render/GameDepth.h"
#include "render/Flame.h"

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

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// A camera at the origin that looks along +X, with +Y on its left and +Z up.
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

bool Near(float a, float b, float within) { return std::fabs(a - b) <= within; }

void TestBlade() {
    const float guard[3] = {50.0f, 0.0f, 0.0f}, tip[3] = {50.0f, -80.0f, 0.0f};
    flame::Tongue t[flame::kBladeMost];
    const int n = flame::BladeTongues(guard, tip, flame::kBladeDefault, 1.0f, t);
    Check("blade: as many as asked", n == flame::kBladeDefault);
    Check("blade: the first by the guard, the last by the tip",
          Near(t[0].at[1], -80.0f * 0.5f / n, 0.01f) && Near(t[n - 1].at[1], -80.0f + 80.0f * 0.5f / n, 0.01f));
    bool along = true, sized = true, seeds = true;
    for (int i = 0; i < n; ++i) {
        along = along && Near(t[i].at[0], 50.0f, 1e-4f) && Near(t[i].at[2], 0.0f, 1e-4f);
        if (i > 0) along = along && t[i].at[1] < t[i - 1].at[1];
        sized = sized && t[i].radius > 2.0f && t[i].radius < 5.0f && t[i].height > 12.0f &&
                t[i].height < 30.0f && t[i].bright > 0.8f && t[i].bright <= 1.0f;
        for (int j = 0; j < i; ++j) seeds = seeds && !Near(t[i].seed, t[j].seed, 0.01f);
    }
    Check("blade: on the blade's line, guard to tip", along);
    Check("blade: a few cm wide, a hand high", sized);
    Check("blade: each its own flicker", seeds);
    Check("blade: the middle biggest", t[n / 2].height > t[0].height && t[n / 2].height > t[n - 1].height);
    Check("blade: at most kBladeMost", flame::BladeTongues(guard, tip, 99, 1.0f, t) == flame::kBladeMost);
    Check("blade: at least one", flame::BladeTongues(guard, tip, 0, 1.0f, t) == 1);
    flame::Tongue big[flame::kBladeMost];
    flame::BladeTongues(guard, tip, 4, 2.0f, big);
    flame::BladeTongues(guard, tip, 4, 1.0f, t);
    Check("blade: `fx size` scales them", Near(big[1].height, 2.0f * t[1].height, 1e-3f) &&
                                              Near(big[1].radius, 2.0f * t[1].radius, 1e-3f));
    flame::BladeTongues(guard, tip, 4, 100.0f, big);
    Check("blade: the size kept in range", Near(big[1].height, flame::kSizeMost * t[1].height, 1e-3f));
    const float bad[3] = {kNan, 0.0f, 0.0f};
    Check("blade: none from an unreadable blade", flame::BladeTongues(bad, tip, 4, 1.0f, t) == 0);
}

void TestAura() {
    const float feet[3] = {10.0f, 20.0f, 30.0f};
    flame::Tongue t[flame::kAuraMost];
    const int n = flame::AuraTongues(feet, flame::kAuraDefault, 1.0f, 0.3f, t);
    Check("aura: as many as asked", n == flame::kAuraDefault);
    bool ring = true;
    for (int i = 0; i < n; ++i) {
        const float d = std::hypot(t[i].at[0] - feet[0], t[i].at[1] - feet[1]);
        ring = ring && Near(d, flame::kAuraRing, 0.01f) && Near(t[i].at[2], feet[2] + flame::kAuraUp, 0.01f);
    }
    Check("aura: a ring round his feet", ring);
    Check("aura: none asked, none", flame::AuraTongues(feet, 0, 1.0f, 0.0f, t) == 0);
    Check("aura: at most kAuraMost", flame::AuraTongues(feet, 50, 1.0f, 0.0f, t) == flame::kAuraMost);
}

void TestFronts() {
    const float I = 0.4f, D = 0.6f;
    // Up the blade.
    Check("ignite: nothing before it lit", flame::FrontAt(0.5f, -1.0f, -1.0f, I, D).strength == 0.0f &&
                                               flame::FrontAt(0.5f, kNan, -1.0f, I, D).strength == 0.0f);
    Check("ignite: no woof: at first only the guard", flame::FrontAt(0.0f, 0.05f, -1.0f, I, D).strength > 0.0f &&
                                                          flame::FrontAt(0.5f, 0.05f, -1.0f, I, D).strength == 0.0f &&
                                                          flame::FrontAt(1.0f, 0.05f, -1.0f, I, D).strength == 0.0f);
    Check("ignite: halfway, the guard's half lit and the tip not",
          flame::FrontAt(0.2f, 0.2f, -1.0f, I, D).strength == 1.0f &&
              flame::FrontAt(0.9f, 0.2f, -1.0f, I, D).strength == 0.0f);
    bool rises = true;
    for (int k = 1; k <= 40; ++k) {
        const float t = 0.01f * k;
        rises = rises && flame::FrontAt(0.6f, t, -1.0f, I, D).strength >=
                             flame::FrontAt(0.6f, t - 0.01f, -1.0f, I, D).strength;
    }
    Check("ignite: a tongue only grows while the front passes", rises);
    Check("ignite: all lit once it is up", flame::FrontAt(1.0f, I * 1.01f, -1.0f, I, D).strength == 1.0f &&
                                               flame::FrontAt(0.0f, 5.0f, -1.0f, I, D).strength == 1.0f);
    float most = 1.0f;
    for (int k = 0; k <= 40; ++k) most = std::fmax(most, flame::FrontAt(0.5f, 0.01f * k, -1.0f, I, D).lead);
    Check("ignite: a brighter leading edge", most > 2.0f && most <= 1.0f + flame::kLead + 1e-4f);
    Check("ignite: no lead once lit", flame::FrontAt(0.5f, 3.0f, -1.0f, I, D).lead == 1.0f);
    Check("ignite 0: at once", flame::FrontAt(1.0f, 0.0f, -1.0f, 0.0f, D).strength == 1.0f);
    // Down the blade.
    Check("die: at first the tip goes, the guard stays",
          flame::FrontAt(1.0f, 5.0f, 0.15f, I, D).strength < 1.0f &&
              flame::FrontAt(0.0f, 5.0f, 0.15f, I, D).strength == 1.0f);
    Check("die: at the end all gone", flame::FrontAt(0.0f, 5.0f, D, I, D).strength == 0.0f &&
                                          flame::FrontAt(1.0f, 5.0f, D, I, D).strength == 0.0f);
    bool falls = true;
    for (int k = 1; k <= 60; ++k) {
        const float t = 0.01f * k;
        falls = falls && flame::FrontAt(0.4f, 5.0f, t, I, D).strength <=
                             flame::FrontAt(0.4f, 5.0f, t - 0.01f, I, D).strength;
    }
    Check("die: a tongue only shrinks", falls);
    const flame::Front tipDead = flame::FrontAt(1.0f, 5.0f, 0.3f, I, D);
    Check("die: the dead tip's embers stay a moment", tipDead.strength == 0.0f && tipDead.ember > 0.0f);
    Check("die: then they are gone", flame::FrontAt(1.0f, 5.0f, D + flame::kEmbersS + 0.01f, I, D).ember == 0.0f);
    Check("die: no embers where it never lit", flame::FrontAt(1.0f, 0.05f, 0.3f, I, D).ember == 0.0f);
    Check("showing: until the embers are out", flame::Showing(-1.0f, D) && flame::Showing(D + 0.1f, D) &&
                                                   !flame::Showing(D + flame::kEmbersS + 0.01f, D));
    Check("core: up with the front, down at the end",
          Near(flame::CoreReach(0.2f, -1.0f, I, D), 0.5f, 1e-4f) && flame::CoreReach(9.0f, -1.0f, I, D) == 1.0f &&
              Near(flame::CoreReach(9.0f, 0.3f, I, D), 0.5f, 1e-4f) && flame::CoreReach(9.0f, D, I, D) == 0.0f);
    // On a scene.
    flame::Scene scene;
    const float guard[3] = {100.0f, 0.0f, 0.0f}, tip[3] = {100.0f, -80.0f, 0.0f};
    scene.count = flame::BladeTongues(guard, tip, 8, 1.0f, scene.tongue);
    const float full = scene.tongue[7].height;
    float since[flame::kTongues];
    for (float& v : since) v = 0.2f;
    flame::ApplyFronts(&scene, since, -1.0f, I, D);
    Check("apply: the guard's tongues lit, the tip's not yet",
          scene.tongue[0].bright > 0.0f && scene.tongue[7].bright == 0.0f && scene.tongue[7].height < full);
    Check("time: wraps", flame::ShaderTime(600000) == 0.0f && Near(flame::ShaderTime(601500), 1.5f, 1e-4f));
}

void TestRamps() {
    Check("ramps: seven", flame::kRampCount == 7);
    Check("ramps: the owner's default is black-red",
          std::strcmp(flame::kRamps[flame::kRampDefault].name, "black-red") == 0 &&
              flame::kRamps[flame::kRampDefault].dark > 0.5f && flame::kRamps[flame::kRampDefault].rim > 0.5f);
    Check("ramps: crimson is today's", flame::RampIndex("crimson") == flame::kRampCrimson &&
                                           flame::kRamps[flame::kRampCrimson].dark == 0.0f);
    Check("ramps: by name", flame::RampIndex("blue") == 1 && flame::RampIndex("violet") == 2 &&
                                flame::RampIndex("white-gold") == 3 && flame::RampIndex("whitegold") == 3 &&
                                flame::RampIndex("green") == 4 && flame::RampIndex("black-red") == 5 &&
                                flame::RampIndex("blackred") == 5 && flame::RampIndex("spirit") == 6);
    Check("ramps: no such", flame::RampIndex("pink") == -1 && flame::RampIndex(nullptr) == -1 &&
                                flame::RampIndex("") == -1 && flame::RampIndex("black-") == -1);
    // The hot middle of black-red is near black, its edge red.
    const flame::Ramp& br = flame::kRamps[5];
    float hot[3];
    for (int k = 0; k < 3; ++k) hot[k] = br.color[0][k] + br.color[1][k] + br.color[2][k];
    Check("black-red: a dark heart, a red edge", hot[0] < 0.1f && hot[1] < 0.1f && br.color[2][0] > 0.9f &&
                                                     br.color[2][1] < 0.1f);
    float own[3][3];
    const float rgb[3] = {0.2f, 0.4f, 1.0f};
    flame::RampFrom(rgb, own);
    Check("ramp from one colour: it at the edge", own[2][0] == 0.2f && own[2][2] == 1.0f && own[0][0] > 0.3f);
}

flame::Scene Ahead() {
    flame::Scene scene;
    scene.strength = 1.0f;
    const float guard[3] = {100.0f, 10.0f, -20.0f}, tip[3] = {100.0f, -40.0f, -20.0f};
    scene.count = flame::BladeTongues(guard, tip, 6, 1.0f, scene.tongue);
    scene.core = true;
    std::memcpy(scene.coreFrom, guard, sizeof(guard));
    std::memcpy(scene.coreTo, tip, sizeof(tip));
    scene.coreRadius = flame::kCoreRadius;
    return scene;
}

void TestProject() {
    flame::Shown shown;
    const flame::Scene scene = Ahead();
    Check("project: ahead is shown", flame::Project(scene, 3.0f, kCamera, 1.0f, 1.0f, &shown));
    Check("project: the time and intensity kept", shown.time == 3.0f && shown.intensity == 1.0f);
    bool up = true, right = true;
    for (int i = 0; i < scene.count; ++i) {
        up = up && shown.tongue[i][3] > shown.tongue[i][1] && Near(shown.tongue[i][0], shown.tongue[i][2], 1e-4f);
        right = right && shown.look[i][1] > 0.0f && shown.look[i][0] > 0.0f;
    }
    Check("project: each tongue rises up the image", up);
    Check("project: each tongue shown", right);
    // The blade runs to the camera's right (-Y): its tip on the right of the image.
    Check("project: the tip on the right", shown.tongue[scene.count - 1][0] > shown.tongue[0][0]);
    Check("project: the blade's glow", shown.coreLook[1] > 0.0f && shown.coreLook[0] > 0.0f);
    Check("project: nothing after the tongues", shown.look[scene.count][1] == 0.0f);
    flame::Scene behind = scene;
    for (int i = 0; i < behind.count; ++i) behind.tongue[i].at[0] = -100.0f;
    behind.coreFrom[0] = behind.coreTo[0] = -100.0f;
    Check("project: behind is not", !flame::Project(behind, 0.0f, kCamera, 1.0f, 1.0f, &shown) &&
                                        shown.strength == 0.0f);
    flame::Scene off = scene;
    off.strength = 0.0f;
    Check("project: not burning, nothing", !flame::Project(off, 0.0f, kCamera, 1.0f, 1.0f, &shown));
    off = scene;
    off.intensity = 0.0f;
    Check("project: intensity 0, nothing", !flame::Project(off, 0.0f, kCamera, 1.0f, 1.0f, &shown));
    float box[4];
    flame::Project(scene, 0.0f, kCamera, 1.0f, 1.0f, &shown);
    Check("box: round the first draw", flame::Box(shown, 0, flame::kEach, true, box) && box[0] < box[2] &&
                                           box[1] < box[3] && box[0] >= -1.0f && box[2] <= 1.0f);
    Check("box: an empty draw is none", !flame::Box(shown, flame::kTongues - flame::kEach, flame::kEach, false, box));
}

void TestPair() {
    flame::ForPair pair;
    flame::Scene a = Ahead(), b = Ahead();
    b.strength = 0.5f;
    pair.Update(7, a, 1.0f);
    pair.Update(7, b, 1.2f);
    Check("pair: the second eye keeps the first's scene and time", pair.time() == 1.0f && pair.scene().strength == 1.0f);
    pair.Update(8, b, 1.2f);
    Check("pair: the next pair takes the new", pair.time() == 1.2f && pair.scene().strength == 0.5f);
    pair.Update(0, a, 2.0f);
    Check("pair: no pair, always new", pair.time() == 2.0f);
}

bool g_white = false;  // TestDarkCore: a bright sky behind

constexpr UINT kWidth = 256, kHeight = 256;

// Draws on the software device, over a plain blue image, and reads the result back.
// `depth` (optional): the game's depth at each pixel (reverse-Z), kWidth x kHeight.
bool Render(DXGI_FORMAT format, const flame::Shown& shown, std::vector<uint8_t>* out,
            const std::vector<float>* depth = nullptr) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    flame::Error error;
    if (!flame::Initialize(device, format, &error)) {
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
    const bool black = std::getenv("FLAME_DUMP") != nullptr;  // to look at it, not to test
    const float sky = g_white ? 1.0f : 0.0f;
    const float blue[4] = {sky, sky, black && !g_white ? 0.0f : 1.0f, 1.0f};
    D3D12_CLEAR_VALUE clear{format, {blue[0], blue[1], blue[2], 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;  // 1024 bytes a row is aligned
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
    if (depth) {
        D3D12_RESOURCE_DESC texture = image;
        texture.Format = DXGI_FORMAT_R32_FLOAT;
        texture.Flags = D3D12_RESOURCE_FLAG_NONE;
        D3D12_HEAP_PROPERTIES up{D3D12_HEAP_TYPE_UPLOAD};
        ID3D12Resource *scene = nullptr, *upload = nullptr;
        void* to = nullptr;
        if (FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &texture, D3D12_RESOURCE_STATE_COPY_DEST,
                                                   nullptr, IID_PPV_ARGS(&scene))) ||
            FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                   nullptr, IID_PPV_ARGS(&upload))) ||
            FAILED(upload->Map(0, nullptr, &to))) {
            std::printf("FAIL draw: could not make the depth\n");
            return false;
        }
        std::memcpy(to, depth->data(), static_cast<size_t>(kWidth) * kHeight * 4);  // 1024 bytes a row, aligned
        upload->Unmap(0, nullptr);
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = scene;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = upload;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_R32_FLOAT, kWidth, kHeight, 1, kWidth * 4};
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        D3D12_RESOURCE_BARRIER read{};
        read.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        read.Transition = {scene, 0, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        list->ResourceBarrier(1, &read);
        const gamedepth::Params params = gamedepth::MakeParams(true);
        const fxdepth::Input input{scene, {params.x, params.y, params.z, params.w}};
        flame::Draw(list, shown, kWidth, kHeight, &input);
    } else {
        flame::Draw(list, shown);
    }
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = target;
    barrier.Transition.Subresource = 0;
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
    flame::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}


void TestDraw() {
    flame::Shown shown;
    flame::Project(Ahead(), 1.25f, kCamera, 1.0f, 1.0f, &shown);
    for (const DXGI_FORMAT format : {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        std::vector<uint8_t> image;
        const bool drawn = Render(format, shown, &image);
        Check("draw: works on the software device", drawn);
        if (!drawn) return;
        // FLAME_DUMP=<file>: the image as a PPM, to look at.
        if (const char* dump = std::getenv("FLAME_DUMP")) {
            if (FILE* f = std::fopen(dump, "wb")) {
                std::fprintf(f, "P6 %u %u 255\n", kWidth, kHeight);
                for (size_t i = 0; i < image.size(); i += 4) std::fwrite(&image[i], 1, 3, f);
                std::fclose(f);
            }
        }
        const auto pixel = [&image](int x, int y) { return &image[(y * kWidth + x) * 4]; };
        int changed = 0, wrong = 0, red = 0, above = 0, below = 0;
        for (int y = 0; y < static_cast<int>(kHeight); ++y) {
            for (int x = 0; x < static_cast<int>(kWidth); ++x) {
                const uint8_t* p = pixel(x, y);
                const bool plain = p[0] == 0 && p[1] == 0 && p[2] == 255 && p[3] == 255;
                changed += !plain;
                wrong += p[2] != 255 || p[3] != 255;
                red += p[0] > 120 && p[0] >= p[1];
                if (!plain && p[0] > 60) (y < 128 + 25 ? above : below) += 1;
            }
        }
        std::printf("  draw: %d pixels changed, %d bright red, %d above the blade's row, %d below\n",
                    changed, red, above, below);
        Check("draw: a fire, not a speck and not the whole image", changed > 600 && changed < 40000);
        Check("draw: red-gold fire", red > 200);
        // The blade is at 20 cm below the eye 1 m ahead: Y -0.2 in the image, row 153. Fire rises.
        Check("draw: it rises above the blade", above > below);
        Check("draw: light is only added, and it stays opaque", wrong == 0);
        const uint8_t* away = pixel(10, 10);
        Check("draw: nothing far from it", away[0] == 0 && away[1] == 0);
    }
}

// The blade's own glow, with the game's depth holding the steel itself (its face 0.4 cm nearer than
// the glow's line). A blade raised away from the eye used to lose the glow along its middle: the
// shader put the middle too far off, so the steel hid it (the candidate's review, 2026-12-22).
void TestSteelKeepsItsGlow() {
    struct Pose {
        const char* name;
        float guard[3], tip[3];
    };
    // Forward, left, up (cm): across the view, raised, and pointing away.
    const Pose poses[] = {{"across", {45, 20, -10}, {50, -25, -5}},
                          {"raised", {45, 10, -15}, {80, -5, 30}},
                          {"pointing away", {45, 12, -15}, {112, -5, 8}}};
    const gamedepth::Params params = gamedepth::MakeParams(true);
    for (const Pose& pose : poses) {
        flame::Scene scene = Ahead();
        scene.count = 0;  // the steel's glow alone
        std::memcpy(scene.coreFrom, pose.guard, sizeof(pose.guard));
        std::memcpy(scene.coreTo, pose.tip, sizeof(pose.tip));
        flame::Shown shown;
        const bool projected = flame::Project(scene, 1.25f, kCamera, 1.0f, 1.0f, &shown);
        Check("steel: projected", projected);
        if (!projected) continue;
        // Every pixel holds the steel as the game draws it: 1/distance straight along the image.
        const float ab[2] = {shown.core[2] - shown.core[0], shown.core[3] - shown.core[1]};
        std::vector<float> depth(static_cast<size_t>(kWidth) * kHeight);
        for (UINT y = 0; y < kHeight; ++y) {
            for (UINT x = 0; x < kWidth; ++x) {
                const float at[2] = {(x + 0.5f) / kWidth * 2.0f - 1.0f - shown.core[0],
                                     1.0f - (y + 0.5f) / kHeight * 2.0f - shown.core[1]};
                const float s = flame::Clamp((at[0] * ab[0] + at[1] * ab[1]) / (ab[0] * ab[0] + ab[1] * ab[1]), 0.0f, 1.0f);
                const float cm = 1.0f / ((1.0f - s) / pose.guard[0] + s / pose.tip[0]) - 0.4f;
                depth[y * kWidth + x] = (params.x / cm - params.z) / params.y;
            }
        }
        std::vector<uint8_t> bare, steel;
        if (!Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, &bare) || !Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, &steel, &depth)) {
            Check("steel: drawn", false);
            continue;
        }
        float least = 1.0f;
        for (const float s : {0.1f, 0.3f, 0.5f, 0.7f, 0.9f}) {
            const int x = static_cast<int>((shown.core[0] + ab[0] * s + 1.0f) * 0.5f * kWidth);
            const int y = static_cast<int>((1.0f - shown.core[1] - ab[1] * s) * 0.5f * kHeight);
            const size_t i = (static_cast<size_t>(y) * kWidth + x) * 4;
            Check("steel: glows without the depth", bare[i] > 40);
            const float kept = static_cast<float>(steel[i]) / (bare[i] > 0 ? bare[i] : 1);
            least = kept < least ? kept : least;
        }
        std::printf("  steel, %s: at least %.2f of the glow kept along the blade\n", pose.name, static_cast<double>(least));
        Check("steel: its glow shows all along the blade", least > 0.6f);
    }
}

void TestDarkCore() {
    // Black-red over a bright sky (white): the core hides it, the rim is red.
    flame::Scene scene = Ahead();
    const flame::Ramp& br = flame::kRamps[flame::kRampDefault];
    std::memcpy(scene.color, br.color, sizeof(scene.color));
    scene.dark = br.dark;
    scene.rim = br.rim;
    flame::Shown shown;
    flame::Project(scene, 1.25f, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    g_white = true;
    const bool drawn = Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, &image);
    g_white = false;
    Check("dark core: drawn", drawn);
    if (!drawn) return;
    if (const char* dump = std::getenv("FLAME_DUMP_DARK")) {
        if (FILE* f = std::fopen(dump, "wb")) {
            std::fprintf(f, "P6 %u %u 255\n", kWidth, kHeight);
            for (size_t i = 0; i < image.size(); i += 4) std::fwrite(&image[i], 1, 3, f);
            std::fclose(f);
        }
    }
    int dark = 0, reddish = 0, alphaKept = 0;
    for (size_t i = 0; i < image.size(); i += 4) {
        const uint8_t* p = &image[i];
        dark += p[0] < 140 && p[1] < 100 && p[2] < 100;
        reddish += p[0] > 200 && p[1] < 200 && p[2] < 200;
        alphaKept += p[3] == 255;
    }
    std::printf("  dark core: %d dark pixels, %d red ones over white\n", dark, reddish);
    Check("dark core: black shows against a bright sky", dark > 50);
    Check("dark core: a red rim round it", reddish > 100);
    Check("dark core: the image's alpha stays", alphaKept == static_cast<int>(image.size() / 4));
}

}  // namespace

int main() {
    TestBlade();
    TestAura();
    TestFronts();
    TestRamps();
    TestProject();
    TestPair();
    TestDraw();
    TestSteelKeepsItsGlow();
    TestDarkCore();
    std::printf("flame: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
