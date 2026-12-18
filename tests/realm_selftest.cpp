// Offline checks that Kanashibari's Shura realm really draws (src/render/Realm.cpp,
// shaders/realm.hlsl) on Windows' software device: the world inked, the bound enemy red, the
// onryō's own forearm dimmed, the crows drawn, the image's alpha kept; with the game's depth (the
// mark cut to his own pixels) and without (the whole mark red); in an sRGB and a plain target.
// The math (src/render/RealmMath.h) is checked in kanashibari_selftest.
//
//   build\bin\realm_selftest.exe      (REALM_DUMP=<file.ppm>: the image, to look at)

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game/Sumigakure.h"
#include "render/GameDepth.h"
#include "render/Realm.h"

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

constexpr UINT kWidth = 256;
constexpr UINT kHeight = 256;
constexpr float kGrey = 0.5f;
constexpr float kBodyCm = 300.0f;

// A camera at the origin looking along +X, +Y on its left, +Z up, 1.6 m up.
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 160, 1};

realm::Scene Scene(bool crows) {
    realm::Scene sc;
    sc.strength = 1.0f;
    sc.time = 1.0f;
    sc.look.edge = 0.0f;  // the ink even, to measure
    realm::Body b;
    const float j[realm::kJoints][3] = {
        {kBodyCm, 0, 100}, {kBodyCm, 0, 155}, {kBodyCm, 0, 170},
        {kBodyCm, 18, 150}, {kBodyCm, 22, 122}, {kBodyCm, 24, 98},
        {kBodyCm, -18, 150}, {kBodyCm, -22, 122}, {kBodyCm, -24, 98},
        {kBodyCm, 10, 95}, {kBodyCm, 11, 52}, {kBodyCm, 12, 10},
        {kBodyCm, -10, 95}, {kBodyCm, -11, 52}, {kBodyCm, -12, 10}};
    std::memcpy(b.joint, j, sizeof(j));
    for (bool& k : b.known) k = true;
    sc.capCount = realm::BodyCaps(b, 0, sc.cap);
    sc.bodyWeight[0] = 1.0f;
    // The onryō's forearm, low on the right, 40 to 60 cm ahead.
    realm::Cap& own = sc.cap[sc.capCount++];
    const float a[3] = {40, -30, 110}, c[3] = {60, -25, 115};
    std::memcpy(own.a, a, sizeof(a));
    std::memcpy(own.b, c, sizeof(c));
    own.r = 6.0f;
    own.body = realm::kDimBody;
    sc.bodyWeight[realm::kDimBody] = 1.0f;
    if (crows) {
        // One crow 6 m ahead and up on the left, nothing else.
        realm::Particle& p = sc.particle[sc.particleCount++];
        p.at[0] = 600.0f;
        p.at[1] = 150.0f;
        p.at[2] = 400.0f;
        p.dir[1] = 1.0f;
        p.size = 60.0f;
        p.kind = realm::Kind::Crow;
        p.flap = 0.0f;
        p.alpha = 1.0f;
    }
    return sc;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = 0;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    return b;
}

// `depthCm` > 0: the game's depth, that far on the image's left half and the sky on its right.
bool Render(DXGI_FORMAT format, const realm::Shown& shown, float depthCm, std::vector<uint8_t>* out,
            realm::Drawn* drawn) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("FAIL draw: no software device\n");
        return false;
    }
    realm::Error error;
    if (!realm::Initialize(device, format, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Resource* depth = nullptr;
    ID3D12Resource* upload = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK}, up{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kWidth;
    image.Height = kHeight;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    const float grey[4] = {kGrey, kGrey, kGrey, 1.0f};
    D3D12_CLEAR_VALUE clear{format, {kGrey, kGrey, kGrey, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_RESOURCE_DESC depthDesc = image;
    depthDesc.Format = DXGI_FORMAT_R32_FLOAT;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &depthDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&depth))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&upload))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    // The depth: reversed (render/GameDepth.h ShaderCm), `depthCm` on the left half, the sky (0) right.
    const gamedepth::Params params = gamedepth::MakeParams(true);
    const float body = depthCm > 0.0f ? (params.x / depthCm - params.z) / params.y : 0.0f;
    void* mapped = nullptr;
    if (FAILED(upload->Map(0, nullptr, &mapped))) return false;
    float* texels = static_cast<float*>(mapped);
    for (UINT y = 0; y < kHeight; ++y) {
        for (UINT x = 0; x < kWidth; ++x) texels[y * kWidth + x] = x < kWidth / 2 ? body : 0.0f;
    }
    upload->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION depthTo{}, depthFrom{};
    depthTo.pResource = depth;
    depthTo.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    depthFrom.pResource = upload;
    depthFrom.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    depthFrom.PlacedFootprint.Footprint = {DXGI_FORMAT_R32_FLOAT, kWidth, kHeight, 1, kWidth * 4};
    list->CopyTextureRegion(&depthTo, 0, 0, 0, &depthFrom, nullptr);
    const D3D12_RESOURCE_BARRIER toRead =
        Transition(depth, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    list->ResourceBarrier(1, &toRead);

    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->ClearRenderTargetView(rtv, grey, 0, nullptr);
    realm::DepthInput input;
    input.texture = depth;
    input.params[0] = params.x;
    input.params[1] = params.y;
    input.params[2] = params.z;
    input.params[3] = params.w;
    *drawn = realm::Draw(list, shown, rtv, kWidth, kHeight, depthCm > 0.0f ? &input : nullptr);
    const D3D12_RESOURCE_BARRIER toCopy =
        Transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->ResourceBarrier(1, &toCopy);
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
    realm::Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

// The pixel at image place (x, y) (X in Y's units, up +1 at the top; aspect 1).
const uint8_t* At(const std::vector<uint8_t>& image, float x, float y) {
    int px = static_cast<int>((x * 0.5f + 0.5f) * kWidth);
    int py = static_cast<int>((0.5f - y * 0.5f) * kHeight);
    px = px < 0 ? 0 : px >= static_cast<int>(kWidth) ? kWidth - 1 : px;
    py = py < 0 ? 0 : py >= static_cast<int>(kHeight) ? kHeight - 1 : py;
    return &image[(static_cast<size_t>(py) * kWidth + px) * 4];
}

void Dump(const std::vector<uint8_t>& image, const char* suffix) {
    const char* dump = std::getenv("REALM_DUMP");
    if (!dump) return;
    const std::string name = std::string(dump) + suffix + ".ppm";
    if (FILE* f = std::fopen(name.c_str(), "wb")) {
        std::fprintf(f, "P6 %u %u 255\n", kWidth, kHeight);
        for (size_t i = 0; i < image.size(); i += 4) std::fwrite(&image[i], 1, 3, f);
        std::fclose(f);
    }
}

void TestDraw(DXGI_FORMAT format, const char* name, uint8_t greyByte) {
    static realm::Scene sc = Scene(true);
    static realm::Shown shown;
    realm::Project(sc, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    char label[128];
    const bool ok = Render(format, shown, 0.0f, &image, &drawn);
    std::snprintf(label, sizeof(label), "draw %s: works on the software device", name);
    Check(label, ok);
    if (!ok) return;
    Dump(image, name);
    // The torso: 3 m ahead, 25 cm under the eye: (0, -0.25 .. -0.02).
    const uint8_t* torso = At(image, 0.0f, -0.15f);
    const uint8_t* corner = At(image, -0.9f, 0.9f);
    const uint8_t* sky = At(image, 0.5f, 0.6f);
    // The onryō's forearm: 50 cm ahead, 47 cm down, 27 cm right: (0.55, -0.94).
    const uint8_t* forearm = At(image, 0.55f, -0.93f);
    // The crow: 6 m ahead, 1.5 m left, 2.4 m up: (-0.25, 0.4).
    const uint8_t* crow = At(image, -0.25f, 0.4f);
    std::printf("  draw %s: torso %u %u %u, world %u %u %u, forearm %u %u %u, crow %u %u %u; %d marks, %d red, "
                "%d dimmed, %d sprites\n",
                name, torso[0], torso[1], torso[2], sky[0], sky[1], sky[2], forearm[0], forearm[1], forearm[2], crow[0],
                crow[1], crow[2], drawn.marks, drawn.bodies, drawn.dims, drawn.sprites);
    std::snprintf(label, sizeof(label), "draw %s: what was drawn", name);
    Check(label, drawn.marks == shown.capCount && drawn.bodies == 1 && drawn.dims == 1 && drawn.sprites == 1 &&
                     !drawn.depth);
    // 11:45 (the owner: "too black"): darkened toward red-black, still seen.
    std::snprintf(label, sizeof(label), "draw %s: the world darkened toward red, still seen", name);
    Check(label, sky[0] < greyByte * 0.65 && sky[0] > greyByte / 5 && sky[1] < sky[0] && sky[2] <= sky[1] + 1 &&
                     corner[0] <= sky[0]);
    std::snprintf(label, sizeof(label), "draw %s: the bound enemy red and bright", name);
    Check(label, torso[0] > greyByte && torso[1] < greyByte / 2 && torso[0] > 3 * torso[1]);
    std::snprintf(label, sizeof(label), "draw %s: the onryo's own dimmed, not black", name);
    Check(label, forearm[0] > sky[0] + 20 && forearm[0] < greyByte && forearm[1] > sky[1] + 20 &&
                     std::abs(int(forearm[0]) - int(forearm[1])) < 4);
    std::snprintf(label, sizeof(label), "draw %s: a red crow", name);
    Check(label, crow[0] > 80 && crow[0] > 3 * crow[1]);
    bool alpha = true;
    for (size_t i = 3; i < image.size(); i += 4) alpha = alpha && image[i] == 255;
    std::snprintf(label, sizeof(label), "draw %s: the image's alpha stays", name);
    Check(label, alpha);
}

void TestDepth() {
    // The enemy straddles the middle: the depth there is his only on the left half; the right
    // half is the sky. With the depth the mark is cut: red on the left, ink on the right.
    static realm::Scene sc = Scene(false);
    static realm::Shown shown;
    realm::Project(sc, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    const bool ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, kBodyCm, &image, &drawn);
    Check("depth: drawn", ok && drawn.depth);
    if (!ok) return;
    Dump(image, "_depth");
    const uint8_t* left = At(image, -0.03f, -0.15f);   // his torso, his depth
    const uint8_t* right = At(image, 0.03f, -0.15f);   // his torso, but the depth is the sky's
    const uint8_t* wide = At(image, -0.11f, -0.15f);   // past his torso's capsule, inside the wider mark
    std::printf("  depth: left of the middle %u %u %u, right %u %u %u, beside him %u %u %u\n", left[0], left[1],
                left[2], right[0], right[1], right[2], wide[0], wide[1], wide[2]);
    Check("depth: his own pixels red", left[0] > 128 && left[0] > 3 * left[1]);
    Check("depth: the sky behind him graded as the world", right[0] < 80 && right[1] < right[0] && right[0] > 30);
    Check("depth: the wider mark red where the depth is his", wide[0] > 128);
}

void TestWholeRealm() {
    // The camera in the realm's middle: the enemy, the onryō's forearm, every crow, leaf and wisp.
    static realm::Scene sc = Scene(false);
    const float center[3] = {0.0f, 0.0f, 0.0f};
    const float feet[1][3] = {{kBodyCm, 0.0f, 0.0f}};
    sc.particleCount = realm::Spawn(sc.look, center, feet, 1, 4.0f, 0.0f, sc.particle);
    static realm::Shown shown;
    realm::Project(sc, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    const bool ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, shown, 0.0f, &image, &drawn);
    Dump(image, "_whole");
    int red = 0;
    for (size_t i = 0; ok && i < image.size(); i += 4) red += image[i] > 60 && image[i] > 2 * image[i + 1];
    std::printf("  whole realm: %d sprites drawn, %d red pixels of %u\n", drawn.sprites, red, kWidth * kHeight);
    Check("whole realm: sprites ahead drawn", ok && drawn.sprites > 20);
    Check("whole realm: mostly black, some red", red > 1500 && red < static_cast<int>(kWidth * kHeight / 3));
}

void TestSun() {
    // The black sun ahead and up on the left: a black disc, a red ring round it.
    static realm::Scene sc = Scene(false);
    const float len = std::sqrt(1.0f + 0.09f + 0.25f);
    sc.sun[0] = 1.0f / len;
    sc.sun[1] = 0.3f / len;
    sc.sun[2] = 0.5f / len;
    sc.sunKnown = true;
    static realm::Shown shown;
    realm::Project(sc, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    const bool ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, 0.0f, &image, &drawn);
    Check("sun: drawn", ok && drawn.sun);
    if (!ok) return;
    Dump(image, "_sun");
    const float r = shown.sun[2];
    const uint8_t* middle = At(image, shown.sun[0], shown.sun[1]);
    const uint8_t* ring = At(image, shown.sun[0] + r * 1.06f, shown.sun[1]);
    const uint8_t* away = At(image, shown.sun[0] + r * 4.0f, shown.sun[1]);
    std::printf("  sun: middle %u %u %u, corona %u %u %u, beside %u %u %u\n", middle[0], middle[1], middle[2], ring[0],
                ring[1], ring[2], away[0], away[1], away[2]);
    Check("sun: a black disc", middle[0] < 8 && middle[1] < 8);
    Check("sun: a red corona", ring[0] > 120 && ring[0] > 3 * ring[1]);
    Check("sun: the sky round it as the world", away[0] > 30 && away[0] < 80);
}

// Sumigakure's ink with the same painter: a forearm across the middle 50 cm ahead (the depth its own only
// on the left half), one wisp, the edges. The world in the middle stays as it was.
void TestInk() {
    static realm::Scene sc;
    sc.strength = 1.0f;
    sc.time = 1.0f;
    sc.ink = true;
    sc.look = sumigakure::InkLook(sumigakure::Parse(true, ""));
    realm::Cap& own = sc.cap[sc.capCount++];
    const float a[3] = {50, 12, 150}, b[3] = {50, -12, 150};
    std::memcpy(own.a, a, sizeof(a));
    std::memcpy(own.b, b, sizeof(b));
    own.r = 6.0f;
    own.body = realm::kDimBody;
    sc.bodyWeight[realm::kDimBody] = 1.0f;
    realm::Particle& p = sc.particle[sc.particleCount++];
    p.at[0] = 200.0f;
    p.at[2] = 60.0f;
    p.size = 50.0f;
    p.kind = realm::Kind::Smoke;
    p.alpha = 0.6f;
    static realm::Shown shown;
    realm::Project(sc, kCamera, 1.0f, 1.0f, &shown);
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    bool ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, 50.0f, &image, &drawn);
    Check("ink: drawn", ok && drawn.ink && drawn.depth && drawn.dims == 1 && drawn.sprites == 1 && drawn.bodies == 0);
    if (!ok) return;
    Dump(image, "_ink");
    const uint8_t* arm = At(image, -0.12f, -0.2f);    // the forearm, its own depth
    const uint8_t* rim = At(image, -0.002f, -0.2f);   // its last pixel: the depth leaves it there
    const uint8_t* past = At(image, 0.12f, -0.2f);    // in its capsule, but the world's depth
    const uint8_t* world = At(image, 0.3f, 0.3f);
    const uint8_t* corner = At(image, -0.97f, 0.97f);
    const uint8_t* wisp = At(image, 0.0f, -0.5f);
    std::printf("  ink: arm %u, its rim %u, past it %u, world %u, corner %u, wisp %u %u %u\n", arm[0], rim[0], past[0],
                world[0], corner[0], wisp[0], wisp[1], wisp[2]);
    Check("ink: the hand inked, not black", arm[0] > 30 && arm[0] < 80 && arm[0] == arm[1]);
    Check("ink: its rim black", rim[0] < arm[0] / 2);
    Check("ink: the world past the hand untouched", past[0] >= 127 && past[0] <= 128);
    Check("ink: the middle of the view untouched", world[0] >= 127 && world[0] <= 128 && world[1] == world[0]);
    Check("ink: the corners bleed, not black", corner[0] < 115 && corner[0] > 60);
    Check("ink: a dark wisp", wisp[0] < 120 && wisp[0] > 20 && std::abs(int(wisp[0]) - int(wisp[2])) < 4);
    ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM, shown, 0.0f, &image, &drawn);
    const uint8_t* plain = At(image, -0.12f, -0.2f);
    Check("ink: without the game's depth no capsule shows", ok && !drawn.depth && plain[0] >= 127 && plain[0] <= 128);
}

void TestNothing() {
    realm::Shown none;
    std::vector<uint8_t> image;
    realm::Drawn drawn;
    const bool ok = Render(DXGI_FORMAT_R8G8B8A8_UNORM, none, 0.0f, &image, &drawn);
    bool same = ok;
    for (size_t i = 0; ok && i < image.size(); i += 4) same = same && image[i] >= 127 && image[i] <= 128 && image[i + 1] >= 127 && image[i + 1] <= 128;
    Check("nothing: a closed realm draws nothing", same && drawn.marks == 0 && drawn.sprites == 0);
}

}  // namespace

int main() {
    TestDraw(DXGI_FORMAT_R8G8B8A8_UNORM, "unorm", 128);
    TestDraw(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, "srgb", 188);  // 0.5 linear is 188 in sRGB
    TestDepth();
    TestWholeRealm();
    TestSun();
    TestInk();
    TestNothing();
    std::printf("realm_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
