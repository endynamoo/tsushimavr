// Offline checks for the game's depth (docs/GAME-DEPTH-PLAN.md): the projection's math
// (render/GameDepth.h), the copy of a depth plane of the game's own format into an R32 texture
// (render/GameDepthCopy.h), and the gadget meshes hidden behind it (shaders/gadget_mesh.hlsl,
// both kinds of shader), on the software device.
//   build\bin\game_depth_selftest.exe
// With TSV_D3D12_DEBUG set (and the Graphics Tools installed), the D3D12 debug layer checks the
// copies' formats and barriers too.

#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "game/CameraMath.h"
#include "render/GadgetMesh.h"
#include "render/GadgetMeshData.h"
#include "render/GameDepth.h"
#include "render/GameDepthCopy.h"
#include "render/SceneLight.h"
#include "render/ShaderSet.h"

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

bool Near(float a, float b, float relative) {
    return std::fabs(a - b) <= relative * std::fmax(std::fabs(a), std::fabs(b));
}

// ---------------------------------------------------------------- math

// The game's projection as View::RebuildProjection (+0x8083A0) builds it, row vectors:
// clip = (x, y, z, 1) * M with z the distance along the view.
void GameClip(float x, float y, float z, float tanH, float tanV, float n, float f, float clip[4]) {
    const float m[4][4] = {{1.0f / tanH, 0, 0, 0},
                           {0, 1.0f / tanV, 0, 0},
                           {0, 0, -n / (f - n), 1.0f},
                           {0, 0, n * f / (f - n), 0}};
    const float p[4] = {x, y, z, 1.0f};
    for (int c = 0; c < 4; ++c) {
        clip[c] = p[0] * m[0][c] + p[1] * m[1][c] + p[2] * m[2][c] + p[3] * m[3][c];
    }
}

void TestProjection() {
    using namespace gamedepth;
    Check("reverse-Z: the near plane is 1", Near(DeviceDepth(kGameNearCm), 1.0f, 1e-6f));
    Check("reverse-Z: the far plane is 0", std::fabs(DeviceDepth(kGameFarCm)) < 1e-6f);
    Check("reverse-Z: nearer is more", DeviceDepth(30.0f) > DeviceDepth(60.0f) &&
                                           DeviceDepth(60.0f) > DeviceDepth(1000.0f));
    // The matrix the game builds gives the same depth, and w is the distance.
    bool same = true, w = true;
    for (float z : {10.0f, 25.0f, 40.0f, 333.0f, 5000.0f, 2.0e6f}) {
        float clip[4];
        GameClip(3.0f, -2.0f, z, 1.2f, 0.9f, kGameNearCm, kGameFarCm, clip);
        same = same && Near(clip[2] / clip[3], DeviceDepth(z), 1e-5f);
        w = w && clip[3] == z;
    }
    Check("projection: z / w is DeviceDepth", same);
    Check("projection: w is the distance along the view", w);
    // Back to cm, both ways the code has it.
    const Params on = MakeParams(true);
    bool back = true, shader = true;
    for (float z : {10.0f, 12.5f, 40.0f, 100.0f, 1000.0f, 1.0e5f}) {
        const float d = DeviceDepth(z);
        back = back && Near(LinearCm(d), z, 1e-4f);
        shader = shader && Near(ShaderCm(d, on), z, 1e-4f);
    }
    Check("linear: LinearCm undoes DeviceDepth", back);
    Check("linear: the shader's form is the same", shader);
    Check("linear: the sky (0) is the far plane", Near(ShaderCm(0.0f, on), kGameFarCm, 1e-5f));
}

void TestKeep() {
    using namespace gamedepth;
    const Params on = MakeParams(true, 3.0f);
    Check("keep: a wall in front hides", Keep(40.0f, DeviceDepth(30.0f), on) == 0.0f);
    Check("keep: a wall behind shows", Keep(40.0f, DeviceDepth(60.0f), on) == 1.0f);
    Check("keep: within the bias shows", Keep(40.0f, DeviceDepth(38.0f), on) == 1.0f);
    Check("keep: past the bias hides", Keep(40.0f, DeviceDepth(36.5f), on) == 0.0f);
    Check("keep: the sky shows", Keep(40.0f, 0.0f, on) == 1.0f);
    const Params off = MakeParams(false);
    Check("keep: off shows in front of a wall", Keep(40.0f, DeviceDepth(11.0f), off) == 1.0f);
    Check("keep: off shows on the near plane", Keep(500.0f, 1.0f, off) == 1.0f);
    Check("keep: off's w", off.w == kOff);
}

void TestSettings() {
    using namespace gamedepth;
    Check("settings: no file, off", !ParseSettings(false, "5").on);
    const Settings plain = ParseSettings(true, "");
    Check("settings: an empty file, on with the defaults",
          plain.on && plain.biasCm == kDefaultBiasCm && plain.nearCm == kGameNearCm &&
              plain.farCm == kGameFarCm);
    Check("settings: a bias", ParseSettings(true, "5\n").biasCm == 5.0f);
    const Settings all = ParseSettings(true, "1.5 12 1e6");
    Check("settings: near and far", all.biasCm == 1.5f && all.nearCm == 12.0f && all.farCm == 1.0e6f);
    Check("settings: a negative bias is refused", ParseSettings(true, "-4").biasCm == kDefaultBiasCm);
    Check("settings: far not past near is refused",
          ParseSettings(true, "2 10 50").farCm == kGameFarCm);
    Check("settings: words are ignored", ParseSettings(true, "on please").biasCm == kDefaultBiasCm);
    Check("settings: params off when off", ParamsFor(ParseSettings(false, "")).w == kOff);
    Check("settings: params on", ParamsFor(ParseSettings(true, "2")).w == 2.0f);

    // game_depth.txt as a whole: the numbers' line and the keys, in any order.
    const FileSettings none = ParseFile(false, "depth_state=0x20\n5");
    Check("file: not there, off with the measured state",
          !none.depth.on && none.state == kMeasuredState && !none.byBuffer);
    const FileSettings empty = ParseFile(true, "");
    Check("file: empty, on with the measured state (0x40)",
          empty.depth.on && empty.state == 0x40 && empty.depth.biasCm == kDefaultBiasCm);
    const FileSettings mixed =
        ParseFile(true, "# the gadgets behind walls\r\ndepth_state = 0x60\r\n  2.5 12 1e6\r\ncopy=buffer\r\n");
    Check("file: keys and numbers", mixed.state == 0x60 && mixed.byBuffer &&
                                        mixed.depth.biasCm == 2.5f && mixed.depth.nearCm == 12.0f);
    Check("file: state 0 is refused", ParseFile(true, "depth_state=0").state == kMeasuredState);
    Check("file: words are not a state", ParseFile(true, "depth_state=read").state == kMeasuredState);
    Check("file: the first numbers win", ParseFile(true, "4\n6").depth.biasCm == 4.0f);
}

// fix/gadget-render's words, the size rule and the game's light.
void TestGadgetRenderWords() {
    using namespace gamedepth;
    const FileSettings none = ParseFile(true, "");
    Check("words: scaled, occluders auto and the game's light by default",
          none.scaled && !none.keepOccluders && none.gameLight);
    const FileSettings off = ParseFile(true, "3\nscaled=0\noccluders=keep\nlight=above\n");
    Check("words: scaled=0 occluders=keep light=above",
          !off.scaled && off.keepOccluders && !off.gameLight && off.depth.biasCm == 3.0f);
    Check("words: light=0 is above", !ParseFile(true, "light 0").gameLight);
    Check("words: light=game", ParseFile(true, "light=game").gameLight);
    Check("words: scaled off", !ParseFile(true, "scaled off").scaled);
    Check("words: not there keeps the defaults", ParseFile(false, "scaled=0").scaled);
    // The owner's run of 2026-12-14: FSR quality, 1792x1920 under 2688x2880.
    Check("size: the same size fits", DepthFitsImage(2688, 2880, 2688, 2880, false));
    Check("size: FSR quality (1/1.5) fits when scaled", DepthFitsImage(1792, 1920, 2688, 2880, true));
    Check("size: 1976x2112 under 2960x3168 fits when scaled",
          DepthFitsImage(1976, 2112, 2960, 3168, true));
    Check("size: FSR performance (1/2) fits", DepthFitsImage(1344, 1440, 2688, 2880, true));
    Check("size: FSR ultra performance (1/3) fits", DepthFitsImage(896, 960, 2688, 2880, true));
    Check("size: the render size does not fit with scaled=0",
          !DepthFitsImage(1792, 1920, 2688, 2880, false));
    Check("size: another shape does not fit", !DepthFitsImage(2560, 1440, 2688, 2880, true));
    Check("size: larger does not fit", !DepthFitsImage(3000, 3214, 2688, 2880, true));
    Check("size: a quarter across does not fit", !DepthFitsImage(672, 720, 2688, 2880, true));
    Check("size: none does not fit", !DepthFitsImage(0, 0, 2688, 2880, true));
    float t[3] = {};
    const float up[3] = {0.3f, 0.4f, 0.866f};
    Check("light: toward a light above is kept",
          scenelight::Toward(up, t) && Near(t[0], 0.3f, 1e-3f) && Near(t[2], 0.866f, 1e-3f));
    const float down[3] = {-0.6f, 0.0f, -0.8f};
    Check("light: a vector along the rays is turned toward the light",
          scenelight::Toward(down, t) && Near(t[0], 0.6f, 1e-4f) && Near(t[2], 0.8f, 1e-4f));
    const float half[3] = {0.0f, 0.5f, 0.0f};
    Check("light: a blend is made unit length",
          scenelight::Toward(half, t) && Near(t[1], 1.0f, 1e-6f));
    const float tiny[3] = {0.0f, 0.01f, 0.0f};
    Check("light: too short is refused", !scenelight::Toward(tiny, t));
    const float nan[3] = {std::nanf(""), 0.0f, 1.0f};
    Check("light: not finite is refused", !scenelight::Toward(nan, t));
    // The shape's light is the game's, in the shape's space.
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gadgetmesh::Placed placed;
    placed.shape = gadgetmesh::kGourd;
    placed.origin[0] = 40.0f;
    gadgetmesh::Instance in;
    const float sun[3] = {0.0f, 1.0f, 0.0f};
    Check("light: Project takes the game's light",
          gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in, sun) &&
              Near(in.light[1], 1.0f, 1e-6f) && std::fabs(in.light[2]) < 1e-6f);
    Check("light: without it, from above and a little from the eye",
          gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in) && in.light[2] > 0.7f &&
              in.light[0] < 0.0f);
}

void TestTexelsAndPlan() {
    using namespace gamedepth;
    int x = 0, y = 0;
    // A 2688 x 2880 eye over a 2560 x 1440 depth: the middle is the middle.
    Texel(1344.0f, 1440.0f, 1.0f / 2688.0f, 1.0f / 2880.0f, 2560, 1440, &x, &y);
    Check("texel: the middle", x == 1280 && y == 720);
    Texel(-5.0f, 99999.0f, 1.0f / 2688.0f, 1.0f / 2880.0f, 2560, 1440, &x, &y);
    Check("texel: clamped", x == 0 && y == 1439);
    Check("plan: the game's D32_FLOAT_S8X24_UINT", PlanCopy(kD32FloatS8).ok &&
                                                       PlanCopy(kD32FloatS8).subresource == 0 &&
                                                       PlanCopy(kD32FloatS8).textureFormat == kR32Typeless &&
                                                       PlanCopy(kD32FloatS8).viewFormat == kR32Float);
    Check("plan: D32_FLOAT", PlanCopy(kD32Float).ok);
    Check("plan: D24 is not (its plane is not R32)", !PlanCopy(45).ok);
    Check("plan: D16 is not", !PlanCopy(55).ok);
}

// feat/gadget-shading (docs/GADGET-RENDER-PLAN.md section 7): the words, the soft depth test,
// and where a shape's light is read, for both eyes of native stereo.
void TestGadgetShading() {
    using namespace gamedepth;
    const FileSettings none = ParseFile(true, "");
    Check("shading words: soft edge, fade 2 cm and the left eye's light by default",
          none.softEdge && none.fadeCm == kDefaultFadeCm && none.stereoLightLeft);
    const FileSettings set = ParseFile(true, "3\nedge=hard\nfade=5\nstereo_light=own\n");
    Check("shading words: edge=hard fade=5 stereo_light=own",
          !set.softEdge && set.fadeCm == 5.0f && !set.stereoLightLeft && set.depth.biasCm == 3.0f);
    Check("shading words: edge 0 is hard", !ParseFile(true, "edge 0").softEdge);
    Check("shading words: edge=soft", ParseFile(true, "edge=soft").softEdge);
    Check("shading words: a fade out of range is refused",
          ParseFile(true, "fade=100").fadeCm == kDefaultFadeCm &&
              ParseFile(true, "fade=0").fadeCm == kDefaultFadeCm &&
              ParseFile(true, "fade=much").fadeCm == kDefaultFadeCm);
    Check("shading words: stereo_light=left", ParseFile(true, "stereo_light=left").stereoLightLeft);

    // The soft test: half at the bias, all of it in front, none far behind.
    const Params on = MakeParams(true, 3.0f);
    Check("soft: at the bias, half", Near(KeepFade(40.0f, DeviceDepth(37.0f), on, 2.0f), 0.5f, 1e-3f));
    Check("soft: within the bias by more than half the fade, whole",
          KeepFade(40.0f, DeviceDepth(39.0f), on, 2.0f) == 1.0f);
    Check("soft: behind by more than the bias and half the fade, none",
          KeepFade(40.0f, DeviceDepth(35.5f), on, 2.0f) == 0.0f);
    Check("soft: a wall far in front hides", KeepFade(40.0f, DeviceDepth(30.0f), on, 2.0f) == 0.0f);
    Check("soft: the sky shows", KeepFade(40.0f, 0.0f, on, 2.0f) == 1.0f);
    Check("soft: off shows in front of a wall",
          KeepFade(40.0f, DeviceDepth(11.0f), MakeParams(false), 2.0f) == 1.0f);
    // Between the texels: a silhouette (his arm at 30 cm on the left, the ground at 200 on the
    // right) is a share by the place, not a step.
    const float arm = DeviceDepth(30.0f), ground = DeviceDepth(200.0f);
    Check("soft: on the arm's texels, hidden", SoftKeep(40.0f, arm, arm, arm, arm, 0.3f, 0.7f, on, 2.0f) == 0.0f);
    Check("soft: half way to the ground's, half",
          Near(SoftKeep(40.0f, arm, ground, arm, ground, 0.5f, 0.2f, on, 2.0f), 0.5f, 1e-5f));
    Check("soft: a quarter of the way, a quarter",
          Near(SoftKeep(40.0f, arm, ground, arm, ground, 0.25f, 0.9f, on, 2.0f), 0.25f, 1e-5f));
    Check("soft: on the ground's texels, whole",
          SoftKeep(40.0f, ground, ground, ground, ground, 0.0f, 0.0f, on, 2.0f) == 1.0f);
    Check("soft: a fade of 0 is a step", KeepFade(40.0f, DeviceDepth(37.1f), on, 0.0f) == 1.0f &&
                                             KeepFade(40.0f, DeviceDepth(36.9f), on, 0.0f) == 0.0f);

    // Where a shape's light is read: its origin in the image, 0..1 across and down.
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float uv[2] = {};
    const float ahead[3] = {40.0f, 0.0f, 0.0f};
    Check("spot: straight ahead is the middle",
          gadgetmesh::ImageSpot(ahead, kCamera, 1.0f, 1.0f, uv) && uv[0] == 0.5f && uv[1] == 0.5f);
    const float leftUp[3] = {40.0f, 20.0f, 10.0f};
    Check("spot: to the left and up is left of and above the middle",
          gadgetmesh::ImageSpot(leftUp, kCamera, 1.0f, 1.0f, uv) && Near(uv[0], 0.25f, 1e-5f) &&
              Near(uv[1], 0.375f, 1e-5f));
    const float outside[3] = {40.0f, -400.0f, 0.0f};
    Check("spot: out of the image is clamped",
          gadgetmesh::ImageSpot(outside, kCamera, 1.0f, 1.0f, uv) && uv[0] == 1.0f);
    const float behind[3] = {-10.0f, 0.0f, 0.0f};
    Check("spot: behind the eye has none (the middle)",
          !gadgetmesh::ImageSpot(behind, kCamera, 1.0f, 1.0f, uv) && uv[0] == 0.5f);

    // Native stereo's two eyes, 6.4 cm apart, and a kunai 40 cm ahead: each eye's own place
    // (its depth is right: the images' disparity), and both read the light at the left one's.
    float leftEye[16], rightEye[16];
    cameramath::EyeView(kCamera, 0, 0.032f, leftEye);
    cameramath::EyeView(kCamera, 1, 0.032f, rightEye);
    gadgetmesh::Placed kunai;
    kunai.shape = gadgetmesh::kKunai;
    kunai.origin[0] = 40.0f;
    gadgetmesh::Instance l, r, rOwn;
    const bool projected =
        gadgetmesh::Project(kunai, leftEye, 1.0f, 1.0f, 1.0f, &l) &&
        gadgetmesh::Project(kunai, rightEye, 1.0f, 1.0f, 1.0f, &r, nullptr, leftEye) &&
        gadgetmesh::Project(kunai, rightEye, 1.0f, 1.0f, 1.0f, &rOwn);
    Check("stereo: both eyes projected", projected);
    // The left eye is 3.2 cm to the kunai's left, so it is right of that image's middle:
    // x = 3.2 / 40, u = 0.5 + 0.04; the right eye's mirrored.
    Check("stereo: the left eye's place", Near(l.spot[0], 0.54f, 1e-4f));
    Check("stereo: the right eye's own place, mirrored", Near(r.spot[0], 0.46f, 1e-4f));
    Check("stereo: the two places differ by the disparity (0.08 of the image)",
          Near(l.spot[0] - r.spot[0], 0.08f, 1e-3f));
    Check("stereo: the right eye reads its light where the left one does",
          r.spot[2] == l.spot[0] && r.spot[3] == l.spot[1]);
    Check("stereo: without a light camera, its own place",
          rOwn.spot[2] == rOwn.spot[0] && rOwn.spot[3] == rOwn.spot[1]);
    Check("stereo: the clip rows differ by the eye (not the left eye's copied)",
          r.row[0][3] != l.row[0][3] && r.row[3][3] == l.row[3][3]);
    Check("stereo: the same light in both eyes",
          r.light[0] == l.light[0] && r.light[1] == l.light[1] && r.light[2] == l.light[2] &&
              r.tint[0] == l.tint[0]);
}

// The meshes' clip w is the distance along the view, as the game's is (both in cm).
void TestMeshW() {
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gadgetmesh::Placed placed;
    placed.shape = gadgetmesh::kGourd;
    placed.origin[0] = 40.0f;
    placed.origin[1] = 5.0f;
    placed.origin[2] = 3.0f;
    gadgetmesh::Instance in;
    Check("mesh w: projected", gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
    Check("mesh w: the origin's w is its distance along the view", in.row[3][3] == 40.0f);
    Check("mesh w: w grows along the view only",
          in.row[3][0] == 1.0f && in.row[3][1] == 0.0f && in.row[3][2] == 0.0f);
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
constexpr UINT kScaledSize = 128;  // the game's render size under its upscaler, in the test
constexpr float kBlue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
constexpr float kWallLeftCm = 30.0f;   // in front of a mesh at 40 cm
constexpr float kWallRightCm = 60.0f;  // behind it

struct Bench {
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* dsvHeap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* gameDepth = nullptr;  // as the game's: D32_FLOAT_S8X24_UINT, DEPTH_WRITE
    // The same at the game's render size under its upscaler (half the target's each way).
    ID3D12Resource* scaledDepth = nullptr;
    ID3D12DescriptorHeap* scaledDsvHeap = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceValue = 0;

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
        D3D12_DESCRIPTOR_HEAP_DESC dsvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
        D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC image{};
        image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        image.Width = kSize;
        image.Height = kSize;
        image.DepthOrArraySize = 1;
        image.MipLevels = 1;
        image.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        image.SampleDesc = {1, 0};
        image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE clear{DXGI_FORMAT_R8G8B8A8_UNORM, {0.0f, 0.0f, 1.0f, 1.0f}};
        D3D12_RESOURCE_DESC depth = image;
        depth.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        depth.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        // The game clears its main depth to 0 (reverse-Z); the walls are cleared to other
        // values on purpose (DebugLayerClean lets that warning pass).
        D3D12_CLEAR_VALUE depthClear{};
        depthClear.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        depthClear.DepthStencil.Depth = 0.0f;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = static_cast<UINT64>(kSize) * 4 * kSize;
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc = {1, 0};
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
            FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                  IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator,
                                             nullptr, IID_PPV_ARGS(&list))) ||
            FAILED(list->Close()) ||
            FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
            FAILED(device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&dsvHeap))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                                   IID_PPV_ARGS(&target))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &depth,
                                                   D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
                                                   IID_PPV_ARGS(&gameDepth))) ||
            FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&readback))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
            std::printf("FAIL could not set up the test\n");
            return false;
        }
        device->CreateRenderTargetView(target, nullptr, rtvHeap->GetCPUDescriptorHandleForHeapStart());
        device->CreateDepthStencilView(gameDepth, nullptr, dsvHeap->GetCPUDescriptorHandleForHeapStart());
        D3D12_RESOURCE_DESC scaled = depth;
        scaled.Width = kScaledSize;
        scaled.Height = kScaledSize;
        if (FAILED(device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&scaledDsvHeap))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &scaled,
                                                   D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
                                                   IID_PPV_ARGS(&scaledDepth)))) {
            std::printf("FAIL could not make the render-size depth\n");
            return false;
        }
        device->CreateDepthStencilView(scaledDepth, nullptr,
                                       scaledDsvHeap->GetCPUDescriptorHandleForHeapStart());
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

    // The game's depth as a wall: 30 cm on the left half, 60 cm on the right; its stencil 7.
    void ClearWalls() {
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_RECT left{0, 0, LONG(kSize / 2), LONG(kSize)};
        const D3D12_RECT right{LONG(kSize / 2), 0, LONG(kSize), LONG(kSize)};
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                    gamedepth::DeviceDepth(kWallLeftCm), 7, 1, &left);
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                    gamedepth::DeviceDepth(kWallRightCm), 7, 1, &right);
    }

    // The same walls in the render-size depth (its own texels, half as many each way).
    void ClearScaledWalls() {
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = scaledDsvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_RECT left{0, 0, LONG(kScaledSize / 2), LONG(kScaledSize)};
        const D3D12_RECT right{LONG(kScaledSize / 2), 0, LONG(kScaledSize), LONG(kScaledSize)};
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                    gamedepth::DeviceDepth(kWallLeftCm), 7, 1, &left);
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                    gamedepth::DeviceDepth(kWallRightCm), 7, 1, &right);
    }

    // Reads 4-byte texels of `texture` (in `state`) back, rows packed.
    bool Read(ID3D12Resource* texture, D3D12_RESOURCE_STATES state, std::vector<uint32_t>* out) {
        if (!Begin()) return false;
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = texture;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = state;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        list->ResourceBarrier(1, &barrier);
        const D3D12_RESOURCE_DESC desc = texture->GetDesc();
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = readback;
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Footprint = {desc.Format, kSize, kSize, 1, kSize * 4};
        from.pResource = texture;
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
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
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) {
            return true;
        }
        int bad = 0;
        for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
            SIZE_T size = 0;
            info->GetMessage(i, nullptr, &size);
            std::vector<uint8_t> bytes(size);
            D3D12_MESSAGE* message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
            if (SUCCEEDED(info->GetMessage(i, message, &size)) &&
                message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING &&
                message->ID != D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE) {
                ++bad;
                std::printf("  d3d12: %s\n", message->pDescription);
            }
        }
        info->ClearStoredMessages();
        info->Release();
        return bad == 0;
    }
};

float AsFloat(uint32_t bits) {
    float f = 0.0f;
    std::memcpy(&f, &bits, 4);
    return f;
}

// The copy of the depth plane, both ways, twice each (the second copy finds its texture in
// PIXEL_SHADER_RESOURCE): every texel the game's depth value, bit for bit.
void TestCopy(Bench& bench) {
    const struct {
        gamedepth::CopyWay way;
        const char* name;
    } ways[] = {{gamedepth::CopyWay::Direct, "direct"}, {gamedepth::CopyWay::Buffer, "via a buffer"}};
    const float left = gamedepth::DeviceDepth(kWallLeftCm);
    const float right = gamedepth::DeviceDepth(kWallRightCm);
    uint32_t leftBits = 0, rightBits = 0;
    std::memcpy(&leftBits, &left, 4);
    std::memcpy(&rightBits, &right, 4);
    for (const auto& w : ways) {
        gamedepth::DepthCopy copy;
        for (int round = 0; round < 2; ++round) {
            char name[96];
            std::snprintf(name, sizeof(name), "copy (%s, round %d): recorded", w.name, round + 1);
            bool recorded = bench.Begin();
            if (recorded) {
                bench.ClearWalls();
                recorded = copy.Record(bench.device, bench.list, bench.gameDepth,
                                       D3D12_RESOURCE_STATE_DEPTH_WRITE, w.way);
                recorded = bench.Finish() && recorded;
            }
            Check(name, recorded);
            std::vector<uint32_t> texels;
            std::snprintf(name, sizeof(name), "copy (%s, round %d): read back", w.name, round + 1);
            const bool read = recorded && bench.Read(copy.Texture(),
                                                     D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &texels);
            Check(name, read);
            if (!read) continue;
            int wrong = 0;
            for (UINT y = 0; y < kSize; ++y) {
                for (UINT x = 0; x < kSize; ++x) {
                    wrong += texels[y * kSize + x] != (x < kSize / 2 ? leftBits : rightBits);
                }
            }
            std::snprintf(name, sizeof(name), "copy (%s, round %d): every texel the game's depth",
                          w.name, round + 1);
            if (wrong) {
                std::printf("  %s: %d texels wrong; (10,10)=%g (200,10)=%g\n", w.name, wrong,
                            AsFloat(texels[10 * kSize + 10]), AsFloat(texels[10 * kSize + 200]));
            }
            Check(name, wrong == 0);
            std::snprintf(name, sizeof(name), "copy (%s, round %d): back in cm", w.name, round + 1);
            Check(name, Near(gamedepth::LinearCm(AsFloat(texels[10 * kSize + 10])), kWallLeftCm, 1e-4f) &&
                            Near(gamedepth::LinearCm(AsFloat(texels[10 * kSize + 200])), kWallRightCm,
                                 1e-4f));
        }
        Check("copy: the texture's size", copy.Width() == kSize && copy.Height() == kSize);
        copy.Stop();
    }
    // Not a depth plane it can copy: nothing recorded.
    gamedepth::DepthCopy copy;
    if (bench.Begin()) {
        Check("copy: a colour target is refused",
              !copy.Record(bench.device, bench.list, bench.target, D3D12_RESOURCE_STATE_RENDER_TARGET));
        bench.Finish();
    }
}

// The gourd 40 cm ahead, over a wall at 30 cm on the left and 60 cm on the right: with the
// game's depth it shows on the right only; without, on both.
void TestHidden(Bench& bench) {
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kind);
        gadgetmesh::Error error;
        char name[128];
        std::snprintf(name, sizeof(name), "hidden (%s): painter", shaders::KindName(kind));
        if (!painter.InitializeWith(bench.device, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr, &error)) {
            std::printf("  %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
            Check(name, false);
            continue;
        }
        gamedepth::DepthCopy copy;
        // 0: no depth given; 1: given, off; 2: on.
        int changed[3][2] = {};
        for (int mode = 0; mode < 3; ++mode) {
            bool ok = bench.Begin();
            if (ok) {
                const D3D12_CPU_DESCRIPTOR_HANDLE rtv = bench.rtvHeap->GetCPUDescriptorHandleForHeapStart();
                bench.ClearWalls();
                ok = copy.Record(bench.device, bench.list, bench.gameDepth,
                                 D3D12_RESOURCE_STATE_DEPTH_WRITE);
                const D3D12_VIEWPORT viewport{0, 0, float(kSize), float(kSize), 0, 1};
                const D3D12_RECT scissor{0, 0, LONG(kSize), LONG(kSize)};
                bench.list->RSSetViewports(1, &viewport);
                bench.list->RSSetScissorRects(1, &scissor);
                bench.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                bench.list->ClearRenderTargetView(rtv, kBlue, 0, nullptr);
                gadgetmesh::GameDepthInput input;
                input.texture = copy.Texture();
                input.params = gamedepth::MakeParams(mode == 2, 3.0f);
                painter.Draw(bench.list, shown, rtv, kSize, kSize, nullptr,
                             mode == 0 ? nullptr : &input);
                ok = bench.Finish() && ok;
            }
            std::vector<uint32_t> image;
            ok = ok && bench.Read(bench.target, D3D12_RESOURCE_STATE_RENDER_TARGET, &image);
            std::snprintf(name, sizeof(name), "hidden (%s): drawn, mode %d", shaders::KindName(kind), mode);
            Check(name, ok);
            if (!ok) continue;
            for (UINT y = 0; y < kSize; ++y) {
                for (UINT x = 0; x < kSize; ++x) {
                    const uint32_t p = image[y * kSize + x];
                    const bool blue = (p & 0xFF) < 15 && ((p >> 16) & 0xFF) > 240;
                    changed[mode][x < kSize / 2 ? 0 : 1] += blue ? 0 : 1;
                }
            }
        }
        std::printf("  %s: changed pixels left/right: none %d/%d, off %d/%d, on %d/%d\n",
                    shaders::KindName(kind), changed[0][0], changed[0][1], changed[1][0],
                    changed[1][1], changed[2][0], changed[2][1]);
        std::snprintf(name, sizeof(name), "hidden (%s): without the game's depth, both halves",
                      shaders::KindName(kind));
        Check(name, changed[0][0] > 500 && changed[0][1] > 500);
        std::snprintf(name, sizeof(name), "hidden (%s): given but off, as without",
                      shaders::KindName(kind));
        Check(name, changed[1][0] == changed[0][0] && changed[1][1] == changed[0][1]);
        std::snprintf(name, sizeof(name), "hidden (%s): on, hidden behind the near wall",
                      shaders::KindName(kind));
        Check(name, changed[2][0] == 0);
        std::snprintf(name, sizeof(name), "hidden (%s): on, shown in front of the far wall",
                      shaders::KindName(kind));
        Check(name, changed[2][1] == changed[0][1]);
        copy.Stop();
        painter.Stop();
    }
}

// A shape's own depth bias (Placed::depthBias: the dead samurai's 2 cm, bout 407 "does not cull in
// relation to the correct geometry"): the gourd 33 cm ahead, its front 3 cm behind the near wall (30 cm,
// left half): game_depth.txt's 12 cm let it show through the wall; its own 1 cm hides it there, and in
// front of the far wall (60 cm, right half) it is whole either way.
void TestOwnBias(Bench& bench) {
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kind);
        gadgetmesh::Error error;
        char name[160];
        std::snprintf(name, sizeof(name), "own bias (%s): painter", shaders::KindName(kind));
        if (!painter.InitializeWith(bench.device, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr, &error)) {
            Check(name, false);
            continue;
        }
        gamedepth::DepthCopy copy;
        // 0: the file's bias (12 cm); 1: its own (1 cm).
        int changed[2][2] = {};
        for (int mode = 0; mode < 2; ++mode) {
            gadgetmesh::Shown shown;
            gadgetmesh::Placed gourd;
            gourd.shape = gadgetmesh::kGourd;
            gourd.origin[0] = 33.0f + 5.6f;  // the gourd's widest bulb about 5.6 cm across its front
            if (mode == 1) {
                gourd.depthBias[0] = 1.0f;
                gourd.depthBias[1] = 0.0f;
            }
            gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
            bool ok = bench.Begin();
            if (ok) {
                const D3D12_CPU_DESCRIPTOR_HANDLE rtv = bench.rtvHeap->GetCPUDescriptorHandleForHeapStart();
                bench.ClearWalls();
                ok = copy.Record(bench.device, bench.list, bench.gameDepth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
                const D3D12_VIEWPORT viewport{0, 0, float(kSize), float(kSize), 0, 1};
                const D3D12_RECT scissor{0, 0, LONG(kSize), LONG(kSize)};
                bench.list->RSSetViewports(1, &viewport);
                bench.list->RSSetScissorRects(1, &scissor);
                bench.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                bench.list->ClearRenderTargetView(rtv, kBlue, 0, nullptr);
                gadgetmesh::GameDepthInput input;
                input.texture = copy.Texture();
                input.params = gamedepth::MakeParams(true, 12.0f);
                painter.Draw(bench.list, shown, rtv, kSize, kSize, nullptr, &input);
                ok = bench.Finish() && ok;
            }
            std::vector<uint32_t> image;
            ok = ok && bench.Read(bench.target, D3D12_RESOURCE_STATE_RENDER_TARGET, &image);
            std::snprintf(name, sizeof(name), "own bias (%s): drawn, mode %d", shaders::KindName(kind), mode);
            Check(name, ok);
            if (!ok) continue;
            for (UINT y = 0; y < kSize; ++y) {
                for (UINT x = 0; x < kSize; ++x) {
                    const uint32_t p = image[y * kSize + x];
                    const bool blue = (p & 0xFF) < 15 && ((p >> 16) & 0xFF) > 240;
                    changed[mode][x < kSize / 2 ? 0 : 1] += blue ? 0 : 1;
                }
            }
        }
        std::printf("  %s: changed pixels left/right: the file's bias %d/%d, its own %d/%d\n", shaders::KindName(kind),
                    changed[0][0], changed[0][1], changed[1][0], changed[1][1]);
        std::snprintf(name, sizeof(name), "own bias (%s): the file's 12 cm shows it through the near wall",
                      shaders::KindName(kind));
        Check(name, changed[0][0] > 200);
        std::snprintf(name, sizeof(name), "own bias (%s): its own 1 cm hides it there", shaders::KindName(kind));
        Check(name, changed[1][0] == 0);
        std::snprintf(name, sizeof(name), "own bias (%s): whole in front of the far wall either way",
                      shaders::KindName(kind));
        Check(name, changed[1][1] == changed[0][1] && changed[1][1] > 200);
        copy.Stop();
        painter.Stop();
    }
}

// feat/gadget-shading: the soft test on the device, both kinds of shader. The gourd 40 cm ahead
// over the near wall (30 cm, left half) and the far one (60 cm, right half): soft, it is still
// hidden behind the near wall and whole in front of the far one, but for the column of texels
// where the two walls meet (a share there, an even edge).
void TestSoftEdge(Bench& bench) {
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kind);
        gadgetmesh::Error error;
        char name[160];
        std::snprintf(name, sizeof(name), "soft edge (%s): painter", shaders::KindName(kind));
        if (!painter.InitializeWith(bench.device, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr, &error)) {
            Check(name, false);
            continue;
        }
        gamedepth::DepthCopy copy;
        // 0: hard; 1: soft.
        int changed[2][2] = {};
        for (int mode = 0; mode < 2; ++mode) {
            bool ok = bench.Begin();
            if (ok) {
                const D3D12_CPU_DESCRIPTOR_HANDLE rtv = bench.rtvHeap->GetCPUDescriptorHandleForHeapStart();
                bench.ClearWalls();
                ok = copy.Record(bench.device, bench.list, bench.gameDepth,
                                 D3D12_RESOURCE_STATE_DEPTH_WRITE);
                const D3D12_VIEWPORT viewport{0, 0, float(kSize), float(kSize), 0, 1};
                const D3D12_RECT scissor{0, 0, LONG(kSize), LONG(kSize)};
                bench.list->RSSetViewports(1, &viewport);
                bench.list->RSSetScissorRects(1, &scissor);
                bench.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                bench.list->ClearRenderTargetView(rtv, kBlue, 0, nullptr);
                gadgetmesh::GameDepthInput input;
                input.texture = copy.Texture();
                input.params = gamedepth::MakeParams(true, 3.0f);
                input.softEdge = mode == 1;
                input.fadeCm = 2.0f;
                painter.Draw(bench.list, shown, rtv, kSize, kSize, nullptr, &input);
                ok = bench.Finish() && ok;
            }
            std::vector<uint32_t> image;
            ok = ok && bench.Read(bench.target, D3D12_RESOURCE_STATE_RENDER_TARGET, &image);
            std::snprintf(name, sizeof(name), "soft edge (%s): drawn, mode %d", shaders::KindName(kind), mode);
            Check(name, ok);
            if (!ok) continue;
            for (UINT y = 0; y < kSize; ++y) {
                for (UINT x = 0; x < kSize; ++x) {
                    const uint32_t p = image[y * kSize + x];
                    const bool blue = (p & 0xFF) < 15 && ((p >> 16) & 0xFF) > 240;
                    changed[mode][x < kSize / 2 ? 0 : 1] += blue ? 0 : 1;
                }
            }
        }
        std::printf("  %s: changed left/right: hard %d/%d, soft %d/%d\n", shaders::KindName(kind),
                    changed[0][0], changed[0][1], changed[1][0], changed[1][1]);
        std::snprintf(name, sizeof(name), "soft edge (%s): hidden behind the near wall but its edge",
                      shaders::KindName(kind));
        Check(name, changed[0][1] > 500 && changed[1][0] <= static_cast<int>(kSize));
        std::snprintf(name, sizeof(name), "soft edge (%s): whole in front of the far wall but its edge",
                      shaders::KindName(kind));
        Check(name, changed[1][1] >= changed[0][1] - static_cast<int>(kSize) &&
                        changed[1][1] <= changed[0][1]);
        copy.Stop();
        painter.Stop();
    }
}

// fix/gadget-render: (1) the game's depth at its render size (half the target's each way, as
// under FSR performance) hides the gourd behind the near wall and shows it in front of the far
// one, as the full-size depth does; (2) a stand-in shape of his arm in front of the gourd hides
// it when kept, and is left out where the game's depth is used (dropOccluders).
void TestScaledAndOccluders(Bench& bench) {
    constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gadgetmesh::Shown gourdOnly;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &gourdOnly.item[gourdOnly.count++]);
    // An arm's ball 20 cm ahead, 12 cm across: over all of the gourd's middle.
    gadgetmesh::Shown withArm;
    gadgetmesh::Placed arm;
    arm.shape = gadgetmesh::kOccluderBall;
    arm.origin[0] = 20.0f;
    for (int k = 0; k < 3; ++k) {
        arm.x[k] = arm.y[k] = arm.z[k] = 0.0f;
    }
    arm.x[0] = arm.y[1] = arm.z[2] = 12.0f;
    gadgetmesh::Project(arm, kCamera, 1.0f, 1.0f, 1.0f, &withArm.item[withArm.count++]);
    withArm.item[withArm.count++] = gourdOnly.item[0];
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kind);
        gadgetmesh::Error error;
        char name[160];
        std::snprintf(name, sizeof(name), "scaled (%s): painter", shaders::KindName(kind));
        if (!painter.InitializeWith(bench.device, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr, &error)) {
            Check(name, false);
            continue;
        }
        gamedepth::DepthCopy full, scaled;
        // 0: no depth; 1: the render-size depth; 2: arm kept, full depth;
        // 3: arm dropped, full depth; 4: arm, no depth (it is always drawn then).
        int changed[5][2] = {};
        for (int mode = 0; mode < 5; ++mode) {
            bool ok = bench.Begin();
            if (ok) {
                const D3D12_CPU_DESCRIPTOR_HANDLE rtv = bench.rtvHeap->GetCPUDescriptorHandleForHeapStart();
                bench.ClearWalls();
                bench.ClearScaledWalls();
                ok = full.Record(bench.device, bench.list, bench.gameDepth,
                                 D3D12_RESOURCE_STATE_DEPTH_WRITE) &&
                     scaled.Record(bench.device, bench.list, bench.scaledDepth,
                                   D3D12_RESOURCE_STATE_DEPTH_WRITE);
                const D3D12_VIEWPORT viewport{0, 0, float(kSize), float(kSize), 0, 1};
                const D3D12_RECT scissor{0, 0, LONG(kSize), LONG(kSize)};
                bench.list->RSSetViewports(1, &viewport);
                bench.list->RSSetScissorRects(1, &scissor);
                bench.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                bench.list->ClearRenderTargetView(rtv, kBlue, 0, nullptr);
                gadgetmesh::GameDepthInput input;
                input.texture = mode == 1 ? scaled.Texture() : full.Texture();
                input.params = gamedepth::MakeParams(true, 3.0f);
                input.dropOccluders = mode != 2;
                painter.Draw(bench.list, mode >= 2 ? withArm : gourdOnly, rtv, kSize, kSize,
                             nullptr, mode == 0 || mode == 4 ? nullptr : &input);
                ok = bench.Finish() && ok;
            }
            std::vector<uint32_t> image;
            ok = ok && bench.Read(bench.target, D3D12_RESOURCE_STATE_RENDER_TARGET, &image);
            std::snprintf(name, sizeof(name), "scaled (%s): drawn, mode %d", shaders::KindName(kind), mode);
            Check(name, ok);
            if (!ok) continue;
            for (UINT y = 0; y < kSize; ++y) {
                for (UINT x = 0; x < kSize; ++x) {
                    const uint32_t p = image[y * kSize + x];
                    const bool blue = (p & 0xFF) < 15 && ((p >> 16) & 0xFF) > 240;
                    changed[mode][x < kSize / 2 ? 0 : 1] += blue ? 0 : 1;
                }
            }
        }
        std::printf("  %s: changed left/right: none %d/%d, render-size depth %d/%d, arm kept %d/%d, "
                    "arm dropped %d/%d, arm without depth %d/%d\n",
                    shaders::KindName(kind), changed[0][0], changed[0][1], changed[1][0],
                    changed[1][1], changed[2][0], changed[2][1], changed[3][0], changed[3][1],
                    changed[4][0], changed[4][1]);
        std::snprintf(name, sizeof(name), "scaled (%s): render-size depth hides behind the near wall",
                      shaders::KindName(kind));
        Check(name, changed[0][0] > 500 && changed[1][0] == 0);
        std::snprintf(name, sizeof(name), "scaled (%s): render-size depth shows in front of the far wall",
                      shaders::KindName(kind));
        Check(name, changed[1][1] == changed[0][1]);
        std::snprintf(name, sizeof(name), "occluders (%s): a kept arm hides the gourd's middle",
                      shaders::KindName(kind));
        Check(name, changed[2][1] < changed[0][1] / 2);
        std::snprintf(name, sizeof(name), "occluders (%s): dropped with the game's depth, whole again",
                      shaders::KindName(kind));
        Check(name, changed[3][1] == changed[0][1] && changed[3][0] == 0);
        std::snprintf(name, sizeof(name), "occluders (%s): without the game's depth, still drawn",
                      shaders::KindName(kind));
        Check(name, changed[4][1] < changed[0][1] / 2);
        full.Stop();
        scaled.Stop();
        painter.Stop();
    }
}

}  // namespace

int main() {
    EnableDebugLayer();
    TestProjection();
    TestKeep();
    TestSettings();
    TestTexelsAndPlan();
    TestGadgetRenderWords();
    TestMeshW();
    TestGadgetShading();
    Bench bench;
    if (bench.Setup()) {
        TestCopy(bench);
        TestHidden(bench);
        TestOwnBias(bench);
        TestScaledAndOccluders(bench);
        TestSoftEdge(bench);
    } else {
        Check("software device", false);
    }
    std::printf("game_depth: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
