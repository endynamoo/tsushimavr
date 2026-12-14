// Offline checks for the VR UI window (ui_window.txt, src/xr/UiWindow.h, src/render/UiTexture.h,
// shaders/ui_window.hlsl): the file's numbers, which window each state gets, what it replaces,
// the menu's world-locked curved placement and the recenter, the HUD band's lazy follow and its
// angles, the subtitles' strip, and the shader drawn on the software device (DXIL and DXBC):
// premultiplied alpha, the holes, the opacity and the test card.
//
//   build\bin\ui_window_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "render/ShaderSet.h"
#include "render/UiTexture.h"
#include "xr/UiWindow.h"

using namespace tsv::uiwindow;
namespace uitex = tsv::uitex;
namespace floatui = tsv::floatui;
namespace hud = tsv::hud;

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

bool Near(float a, float b, float within = 1e-3f) { return std::fabs(a - b) <= within; }

// --- The file ----------------------------------------------------------------------------

void TestParse() {
    const Settings d = Parse("");
    Check("parse: an empty file gives the defaults",
          d.menus && d.hud && d.subtitles && !d.stub && Near(d.hudWidth, 64.0f) && Near(d.opacity, 1.0f));
    const Settings s = Parse("# a comment\nstub\nhud_width = 70\nSUBTITLE_DROP: 25 ; why\nhud 0\nopacity 0.8\n"
                             "unknown 5\n");
    Check("parse: a bare stub", s.stub);
    Check("parse: the numbers", Near(s.hudWidth, 70.0f) && !s.hud && Near(s.subtitleDrop, 25.0f) && Near(s.opacity, 0.8f));
    Check("parse: stub = 0 is not the stub", !Parse("stub 0\n").stub);
    // The capture's own words (render/UiCaptureRules.h ParseConfig) are read alongside.
    const Settings b = Parse("scale=2\nmenus=screen\non\n");
    Check("parse: the capture's menus=screen", !b.menus && !b.stub && b.hud);
    Check("parse: the capture's menus=window", Parse("menus=window\n").menus);
    const Settings c = Parse("hud_width 500\nhud_hole 3\nopacity 0\nsubtitle_follow -4\n");
    Check("parse: clamped", Near(c.hudWidth, 110.0f) && Near(c.hudHole, 0.5f) && Near(c.opacity, 0.2f) &&
                                Near(c.subtitleFollow, 3.0f));
    const Settings n = Parse("hud_width nan\n");
    Check("parse: NaN ends inside the range", n.hudWidth >= 20.0f && n.hudWidth <= 110.0f);
}

// --- Which window -----------------------------------------------------------------------

uitex::Meta Real(uitex::Kind kind) {
    uitex::Meta m;
    m.valid = true;
    m.kind = kind;
    m.width = 2688;
    m.height = 2880;
    m.matte = true;
    return m;
}

void TestMode() {
    Settings s;
    Inputs in;
    const char* why = nullptr;
    Check("mode: no file, hidden", ChooseMode(s, in, &why) == Mode::Hidden && why);
    in.enabled = true;
    Check("mode: no capture and no stub, hidden", ChooseMode(s, in, nullptr) == Mode::Hidden);
    s.stub = true;
    in.play = true;
    Check("mode: the stub in play is the HUD band", ChooseMode(s, in, nullptr) == Mode::Hud);
    in.play = false;
    Check("mode: the stub out of play is on the screen", ChooseMode(s, in, nullptr) == Mode::Menu);
    in.screenFromHead = true;
    Check("mode: the screen showing the game's image with its UI: none", ChooseMode(s, in, nullptr) == Mode::Hidden);
    in.screenFromHead = false;
    in.cover = true;
    Check("mode: the mod's black hides it", ChooseMode(s, in, nullptr) == Mode::Hidden);
    in.cover = false;
    s.stub = false;
    in.meta = Real(uitex::Kind::Menu);
    Check("mode: a captured menu goes on the screen", ChooseMode(s, in, nullptr) == Mode::Menu);
    s.menus = false;
    Check("mode: menus=screen leaves it to the screen", ChooseMode(s, in, nullptr) == Mode::Hidden);
    s.menus = true;
    in.meta = Real(uitex::Kind::Hud);
    in.play = true;
    Check("mode: the captured HUD in play", ChooseMode(s, in, nullptr) == Mode::Hud);
    in.meta = Real(uitex::Kind::Menu);
    Check("mode: a menu flag in play still goes on the band (a frame's lag)", ChooseMode(s, in, nullptr) == Mode::Hud);
    in.meta = Real(uitex::Kind::Hud);
    in.inGameMenu = true;
    Check("mode: the HUD gives way to the mod's VR menu", ChooseMode(s, in, nullptr) == Mode::Hidden);
    in.inGameMenu = false;
    in.meta = Real(uitex::Kind::Unknown);
    Check("mode: an unknown kind in play is the HUD", ChooseMode(s, in, nullptr) == Mode::Hud);
    in.play = false;
    Check("mode: an unknown kind out of play is on the screen", ChooseMode(s, in, nullptr) == Mode::Menu);
    in.meta = Real(uitex::Kind::Empty);
    Check("mode: nothing drawn or stale, hidden", ChooseMode(s, in, nullptr) == Mode::Hidden);
    in.meta = Real(uitex::Kind::Hud);
    in.play = true;
    s.hud = false;
    Check("mode: hud = 0", ChooseMode(s, in, nullptr) == Mode::Hidden);
    Check("replace: the HUD band replaces the HUD quads", ReplacesHudQuads(Mode::Hud) && !ReplacesHudQuads(Mode::Menu));
    Settings e;
    Check("replace: the band with the whole UI leaves the eyes without it", EyesLeaveUi(Mode::Hud, e));
    Check("replace: the eyes keep it on the screen and when hidden",
          !EyesLeaveUi(Mode::Menu, e) && !EyesLeaveUi(Mode::Hidden, e));
    e.hudHole = 0.24f;
    Check("replace: hud_hole leaves the middle to the eyes", !EyesLeaveUi(Mode::Hud, e));
}

// --- Rects --------------------------------------------------------------------------------

void TestRects() {
    Check("rect: kNoRect is empty", uitex::Empty(uitex::kNoRect));
    Check("rect: the whole is not", !uitex::Empty(uitex::Rect{}));
    const uitex::Rect c = uitex::Clamped({-0.5f, 0.2f, 1.5f, 0.4f});
    Check("rect: clamped", Near(c.u0, 0.0f) && Near(c.u1, 1.0f) && Near(c.v0, 0.2f));
    const float nan = std::nanf("");
    Check("rect: NaN is none", uitex::Empty(uitex::Clamped({nan, nan, nan, nan})));
    Check("rect: upside down is none", uitex::Empty(uitex::Clamped({0.6f, 0.2f, 0.4f, 0.3f})));

    Settings s;
    uitex::Meta m = Real(uitex::Kind::Hud);
    Check("subtitles: none found, no strip", uitex::Empty(SubtitleRect(s, Mode::Hud, m)));
    m.hasSubtitles = true;
    m.subtitles = {0.25f, 0.85f, 0.75f, 0.95f};
    const uitex::Rect r = SubtitleRect(s, Mode::Hud, m);
    Check("subtitles: the source's band", Near(r.u0, 0.25f) && Near(r.v1, 0.95f));
    Check("subtitles: on the screen they stay with the rest", uitex::Empty(SubtitleRect(s, Mode::Menu, m)));
    s.subtitles = false;
    Check("subtitles: subtitles = 0", uitex::Empty(SubtitleRect(s, Mode::Hud, m)));
    s.subtitles = true;
    s.stub = true;
    Check("subtitles: the stub's band", Near(SubtitleRect(s, Mode::Hud, uitex::Meta{}).v0, kStubSubtitles.v0));

    Settings h;
    Check("hole: none by default (the band has the whole UI)", uitex::Empty(HudHole(h, Mode::Hud)));
    h.hudHole = 0.24f;
    const uitex::Rect hole = HudHole(h, Mode::Hud);
    Check("hole: the middle, the HUD's band share each side",
          Near(hole.u0, h.hudHole) && Near(hole.u1, 1.0f - h.hudHole) && Near(hole.v0, h.hudHole));
    Check("hole: none on the screen", uitex::Empty(HudHole(h, Mode::Menu)));
    h.hudHole = 0.0f;
    Check("hole: hud_hole 0, none", uitex::Empty(HudHole(h, Mode::Hud)));
}

// --- The window's image -------------------------------------------------------------------

void TestImage() {
    const Extent owner = ImageExtent(2688, 2880);  // resolution.txt eye on a Quest 3 (the owner's)
    Check("image: at the UI's own shape (not 16:9)",
          Near(static_cast<float>(owner.height) / owner.width, 2880.0f / 2688.0f, 0.002f));
    Check("image: within the most", owner.width <= kMaxWidth && owner.height <= kMaxHeight);
    Check("image: as wide as it may be", owner.width == static_cast<uint32_t>(kMaxHeight * 2688.0 / 2880.0 + 0.5) ||
                                             owner.width == kMaxWidth);
    const Extent wide = ImageExtent(2560, 1440);
    Check("image: 2560 x 1440 at 2048 x 1152", wide.width == 2048 && wide.height == 1152);
    const Extent little = ImageExtent(1280, 720);
    Check("image: a small UI at its own size (no blow-up)", little.width == 1280 && little.height == 720);
    const Extent none = ImageExtent(0, 0);
    Check("image: unknown, 16:9", none.width == 1920 && none.height == 1080);
    const Extent tall = ImageExtent(100, 100000);
    Check("image: a mad shape stays in bounds", tall.height <= kMaxHeight && tall.width >= kMinSide);
    Check("image: about 33 pixels a degree on a 62 degree screen",
          PixelsPerDegree(wide.width, 62.0f) > 30.0f && PixelsPerDegree(wide.width, 62.0f) < 36.0f);
    Check("serves: the same", Serves(wide, wide));
    Check("serves: a pixel off", Serves(wide, Extent{2047, 1152}));
    Check("serves: a new size needs a new swapchain", !Serves(wide, owner));
    Check("serves: nothing made serves nothing", !Serves(Extent{}, wide));

    uint32_t w = 0, hh = 0;
    StripExtent(kStubSubtitles, 9.0f / 16.0f, 2048, &w, &hh);
    const float shape = (kStubSubtitles.u1 - kStubSubtitles.u0) / ((kStubSubtitles.v1 - kStubSubtitles.v0) * 9.0f / 16.0f);
    Check("strip: inside the strip", w >= 1 && w <= 2048 && hh >= 1 && hh <= kStripHeight);
    Check("strip: the band's own shape", Near(static_cast<float>(w) / static_cast<float>(hh), shape, 0.02f * shape));
    StripExtent({0.0f, 0.9f, 1.0f, 0.91f}, 9.0f / 16.0f, 2048, &w, &hh);
    Check("strip: a thin band takes the whole width", w == 2048 && hh >= 1);
    StripExtent(uitex::kNoRect, 9.0f / 16.0f, 2048, &w, &hh);
    Check("strip: none for no band", w == 0 && hh == 0);

    Check("decode: display-coded UNORM into an sRGB swapchain", DecodeFor(true, false));
    Check("decode: not into a UNORM one", !DecodeFor(false, false));
    Check("decode: not through an sRGB view", !DecodeFor(true, true));
}

// --- Where ------------------------------------------------------------------------------

// Yaw (0 along -Z, positive left) and pitch of a direction.
void Angles(const float d[3], float* yaw, float* pitch) {
    const float h = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    *yaw = std::atan2(-d[0], -d[2]);
    *pitch = std::atan2(d[1], h);
}

void TestRecenter() {
    RecenterWatch w;
    Check("recenter: the first look is no recenter", !w.Changed(5));
    Check("recenter: the same count, none", !w.Changed(5));
    Check("recenter: a new count, once", w.Changed(6) && !w.Changed(6));

    // The menu's place is the floating screen's: world-locked where the head looked when it opened,
    // kept while the head turns, and placed in front again by the recenter (HeadTracking.cpp
    // ScreenLayer does this with ui_window.txt).
    floatui::ScreenSettings f;
    f.followAfter = 0.0f;
    floatui::Screen screen;
    const float head[3] = {0.3f, 1.6f, -0.2f};
    screen.Update(f, true, head, 40.0f * kDeg, 0.011f);
    for (int i = 0; i < 600; ++i) screen.Update(f, true, head, 140.0f * kDeg, 0.011f);
    Check("menu: world-locked while open (turned 100 deg, 6.6 s)", Near(screen.yaw, 40.0f * kDeg));
    RecenterWatch r;
    r.Changed(0);
    if (r.Changed(1) && screen.open) screen.PlaceAt(head, 140.0f * kDeg);
    Check("menu: the recenter places it in front again", Near(screen.yaw, 140.0f * kDeg));
    const floatui::Curved c = floatui::PlaceCurved(f, screen, 2880.0f / 2688.0f);
    const float degrees = c.centralAngle / kDeg;
    Check("menu: the floating screen's width is in the brief's 60 to 80 degrees", degrees >= 60.0f && degrees <= 80.0f);
}

void TestHud() {
    Settings s;
    hud::Settings h;  // hud.txt's defaults
    hud::Anchor a;
    const float head[3] = {0.0f, 1.7f, 0.0f};
    a.Update(h, 0.0f, 0.0f, 0.011f);
    const hud::Quad q = HudQuad(s, h, a, head, 9.0f / 16.0f);
    const float d[3] = {q.position[0] - head[0], q.position[1] - head[1], q.position[2] - head[2]};
    float yaw = 0.0f, pitch = 0.0f;
    Angles(d, &yaw, &pitch);
    const float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    Check("hud: hud.txt's distance", Near(dist, h.distance));
    Check("hud: low in view (hud.txt's tilt and hud_drop below)", Near(pitch, (h.tilt - s.hudDrop) * kDeg) && pitch < 0.0f);
    Check("hud: in front", Near(yaw, 0.0f));
    Check("hud: hud_width degrees across", Near(2.0f * std::atan(0.5f * q.width / h.distance), s.hudWidth * kDeg));
    Check("hud: the image's shape", Near(q.height / q.width, 9.0f / 16.0f));
    const hud::Quad tall = HudQuad(s, h, a, head, 2880.0f / 2688.0f);
    Check("hud: the owner's 0.93:1 UI keeps its shape", Near(tall.height / tall.width, 2880.0f / 2688.0f));

    // Lazy: a small look around keeps it; a big turn brings it back, slowly.
    for (int i = 0; i < 90; ++i) a.Update(h, 15.0f * kDeg, 0.0f, 0.011f);
    Check("hud: a 15 deg look keeps it", Near(a.yaw, 0.0f));
    bool glided = false;
    for (int i = 0; i < 30; ++i) glided = a.Update(h, 60.0f * kDeg, 0.0f, 0.011f) || glided;
    Check("hud: a 60 deg turn starts a glide", glided);
    Check("hud: not at once", a.yaw < 55.0f * kDeg);
    for (int i = 0; i < 600; ++i) a.Update(h, 60.0f * kDeg, 0.0f, 0.011f);
    Check("hud: then in front again", Near(a.yaw, 60.0f * kDeg, 1.5f * kDeg));

    // The subtitles: low and in the middle, whatever the head's pitch.
    const hud::Settings follow = SubtitleFollow(s);
    Check("subtitles: yaw only", !follow.followPitch && Near(follow.threshold, s.subtitleFollow));
    hud::Anchor sa;
    sa.Update(follow, 0.0f, 30.0f * kDeg, 0.011f);
    const hud::Quad sq = SubtitleQuad(s, sa, head, 9.0f / 16.0f, kStubSubtitles);
    const float sd[3] = {sq.position[0] - head[0], sq.position[1] - head[1], sq.position[2] - head[2]};
    Angles(sd, &yaw, &pitch);
    Check("subtitles: subtitle_drop below the horizon though the head looks up", Near(pitch, -s.subtitleDrop * kDeg));
    Check("subtitles: in the middle", Near(yaw, 0.0f));
    const float whole = 2.0f * s.subtitleDistance * std::tan(0.5f * s.subtitleSize * kDeg);
    Check("subtitles: at the image's scale (subtitle_size)",
          Near(sq.width, whole * (kStubSubtitles.u1 - kStubSubtitles.u0)) &&
              Near(sq.height, whole * 9.0f / 16.0f * (kStubSubtitles.v1 - kStubSubtitles.v0)));
    Check("subtitles: about the band's scale (readable as on the band)", std::fabs(s.subtitleSize - s.hudWidth) <= 10.0f);
    bool back = false;
    for (int i = 0; i < 10; ++i) back = sa.Update(follow, 20.0f * kDeg, 0.0f, 0.011f) || back;
    Check("subtitles: 20 deg brings them back (the HUD keeps its place)", back);
}

// --- The shader on the software device -----------------------------------------------------

constexpr UINT kW = 64, kH = 8;

// The UI texture: premultiplied, alpha a ramp along x; colour (alpha, alpha/2, 0).
std::vector<uint8_t> Ui() {
    std::vector<uint8_t> image(kW * kH * 4);
    for (UINT y = 0; y < kH; ++y) {
        for (UINT x = 0; x < kW; ++x) {
            uint8_t* p = &image[(y * kW + x) * 4];
            const uint8_t a = static_cast<uint8_t>(x * 4);
            p[0] = a;
            p[1] = static_cast<uint8_t>(a / 2);
            p[2] = 0;
            p[3] = a;
        }
    }
    return image;
}

// The same UI over white: white + (1 - alpha) on top of the premultiplied colour, as the capture
// draws it (render/UiWindowShared.h).
std::vector<uint8_t> UiOverWhite() {
    std::vector<uint8_t> image = Ui();
    for (size_t i = 0; i < image.size(); i += 4) {
        const int a = image[i + 3];
        for (int c = 0; c < 3; ++c) image[i + c] = static_cast<uint8_t>(std::min(255, image[i + c] + 255 - a));
        image[i + 3] = 255;
    }
    return image;
}

ID3D12RootSignature* Root(ID3D12Device* device) {
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0};
    D3D12_ROOT_PARAMETER parameter[2]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable = {1, &range};
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants = {0, 0, 20};
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC desc{2, parameter, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob* blob = nullptr;
    ID3D12RootSignature* root = nullptr;
    if (SUCCEEDED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr))) {
        device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root));
        blob->Release();
    }
    return root;
}

// Draws Ui() (t0) and UiOverWhite() (t1) through shaders/ui_window.hlsl at their own size with
// these constants; reads it back.
bool Render(tsv::shaders::Kind kind, const float constants[20], std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("  no software device\n");
        return false;
    }
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    ID3D12RootSignature* root = Root(device);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    ID3D12PipelineState* state = nullptr;
    const char* step = "";
    const HRESULT made = root ? tsv::shaders::CreatePipelineAs(device, pso, "ui_window", kind, &state, &step) : E_FAIL;
    if (FAILED(made)) {
        std::printf("  ui_window as %s: %s failed (0x%08X)\n", tsv::shaders::KindName(kind), step,
                    static_cast<unsigned>(made));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12Resource *source = nullptr, *source2 = nullptr, *upload = nullptr, *upload2 = nullptr, *target = nullptr,
                   *readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD}, back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kW;
    image.Height = kH;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    D3D12_RESOURCE_DESC rt = image;
    rt.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{format, {0.0f, 0.0f, 0.0f, 0.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kW) * 4 * kH;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
        FAILED(device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&srvHeap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&source))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&upload))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&source2))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&upload2))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &rt, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("  could not set up the test\n");
        return false;
    }
    const std::vector<uint8_t> input = Ui();
    void* mapped = nullptr;
    upload->Map(0, nullptr, &mapped);
    std::memcpy(mapped, input.data(), input.size());
    upload->Unmap(0, nullptr);
    const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{0, {format, kW, kH, 1, kW * 4}};
    D3D12_TEXTURE_COPY_LOCATION texture{}, linear{};
    texture.pResource = source;
    texture.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    linear.pResource = upload;
    linear.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    linear.PlacedFootprint = footprint;
    list->CopyTextureRegion(&texture, 0, 0, 0, &linear, nullptr);
    const std::vector<uint8_t> overWhite = UiOverWhite();
    upload2->Map(0, nullptr, &mapped);
    std::memcpy(mapped, overWhite.data(), overWhite.size());
    upload2->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION texture2 = texture, linear2 = linear;
    texture2.pResource = source2;
    linear2.pResource = upload2;
    list->CopyTextureRegion(&texture2, 0, 0, 0, &linear2, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = source;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    list->ResourceBarrier(1, &barrier);
    barrier.Transition.pResource = source2;
    list->ResourceBarrier(1, &barrier);
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE srvAt = srvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateShaderResourceView(source, &view, srvAt);
    srvAt.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    device->CreateShaderResourceView(source2, &view, srvAt);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kW, kH, 0, 1};
    const D3D12_RECT scissor{0, 0, kW, kH};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->SetGraphicsRootSignature(root);
    list->SetDescriptorHeaps(1, &srvHeap);
    list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
    list->SetPipelineState(state);
    list->SetGraphicsRoot32BitConstants(1, 20, constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    texture.pResource = target;
    linear.pResource = readback;
    list->CopyTextureRegion(&linear, 0, 0, 0, &texture, nullptr);
    list->Close();
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(fence, 1);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    fence->SetEventOnCompletion(1, done);
    WaitForSingleObject(done, 10000);
    CloseHandle(done);
    out->resize(input.size());
    readback->Map(0, nullptr, &mapped);
    std::memcpy(out->data(), mapped, out->size());
    readback->Unmap(0, nullptr);
    for (IUnknown* u : std::initializer_list<IUnknown*>{fence, readback, target, upload2, source2, upload, source, srvHeap, rtvHeap, list,
                                                        allocator, queue, state, root, device, adapter, factory}) {
        if (u) u->Release();
    }
    return true;
}

const uint8_t* Px(const std::vector<uint8_t>& image, UINT x, UINT y) { return &image[(y * kW + x) * 4]; }

// The constants: source, hole0, hole1, flags (card, straight, opacity, decode), more (matte).
struct Constants {
    float v[20] = {0, 0, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 1, 0, 0, 0, 0, 0};
};

void TestShader() {
    Check("shader: built to DXIL, signed", tsv::shaders::HasDxil("ui_window") && tsv::shaders::DxilSigned("ui_window"));
    for (tsv::shaders::Kind kind : {tsv::shaders::Kind::Dxil, tsv::shaders::Kind::Dxbc}) {
        const std::string k = tsv::shaders::KindName(kind);
        std::vector<uint8_t> out;
        // Premultiplied in: passed through.
        const Constants pass;
        const bool drawn = Render(kind, pass.v, &out);
        Check((k + ": drawn").c_str(), drawn);
        if (!drawn) continue;
        const std::vector<uint8_t> in = Ui();
        int most = 0;
        for (size_t i = 0; i < in.size(); ++i) most = std::max(most, std::abs(static_cast<int>(in[i]) - out[i]));
        Check((k + ": premultiplied passes through").c_str(), most <= 1);
        // The capture's two textures: the matte gives the same premultiplied UI back.
        Constants matte;
        matte.v[16] = 1.0f;
        Render(kind, matte.v, &out);
        most = 0;
        for (size_t i = 0; i < in.size(); ++i) most = std::max(most, std::abs(static_cast<int>(in[i]) - out[i]));
        Check((k + ": the matte over black and white gives the UI's colour and alpha").c_str(), most <= 2);
        // Straight alpha in: multiplied (x = 40: alpha 160; red 160 * 160 / 255 = 100).
        Constants straight;
        straight.v[13] = 1.0f;
        Render(kind, straight.v, &out);
        Check((k + ": straight alpha is multiplied").c_str(), std::abs(Px(out, 40, 3)[0] - 100) <= 2 && Px(out, 40, 3)[3] == 160);
        // The decode for an sRGB target: unpremultiplied, decoded, premultiplied again (x = 40: green
        // 0.5 straight, 0.5^2.2 * 160 = 35; red 1.0 stays 160).
        Constants decode;
        decode.v[15] = 1.0f;
        Render(kind, decode.v, &out);
        Check((k + ": the decode, alpha kept").c_str(), std::abs(Px(out, 40, 3)[1] - 35) <= 2 &&
                                                         std::abs(Px(out, 40, 3)[0] - 160) <= 2 && Px(out, 40, 3)[3] == 160);
        Check((k + ": the decode leaves no colour where there is no alpha").c_str(), Px(out, 0, 3)[0] == 0);
        // A hole: the left half of the image left out (alpha and colour 0), the rest kept.
        Constants holed;
        holed.v[4] = 0.0f, holed.v[5] = 0.0f, holed.v[6] = 0.5f, holed.v[7] = 1.0f;
        Render(kind, holed.v, &out);
        Check((k + ": the hole is see-through").c_str(), Px(out, 20, 4)[3] == 0 && Px(out, 20, 4)[0] == 0);
        Check((k + ": outside the hole kept").c_str(), std::abs(Px(out, 50, 4)[3] - 200) <= 1);
        // The second hole too.
        Constants holed2;
        holed2.v[8] = 0.75f, holed2.v[9] = 0.0f, holed2.v[10] = 1.0f, holed2.v[11] = 1.0f;
        Render(kind, holed2.v, &out);
        Check((k + ": the subtitles' hole").c_str(), Px(out, 60, 4)[3] == 0 && Px(out, 40, 4)[3] == 160);
        // A part of the texture: the right half stretched over the whole.
        Constants part;
        part.v[0] = 0.5f;
        Render(kind, part.v, &out);
        Check((k + ": a part of the texture").c_str(), Px(out, 0, 4)[3] >= 126 && Px(out, 0, 4)[3] <= 132);
        // Opacity.
        Constants half;
        half.v[14] = 0.5f;
        Render(kind, half.v, &out);
        Check((k + ": opacity scales colour and alpha").c_str(),
              std::abs(Px(out, 40, 4)[3] - 80) <= 1 && std::abs(Px(out, 40, 4)[0] - 80) <= 1);
        // The test card: the see-through panel, premultiplied, the texture left out; red top left.
        Constants card;
        card.v[12] = 1.0f;
        Render(kind, card.v, &out);
        Check((k + ": the card leaves the texture out").c_str(), std::abs(Px(out, 60, 3)[3] - 140) <= 2);
        const uint8_t* inside = Px(out, 36, 3);
        Check((k + ": the card's panel, premultiplied").c_str(), std::abs(inside[3] - 140) <= 2 && inside[0] <= inside[3]);
        Check((k + ": red at the top left").c_str(), Px(out, 2, 0)[0] > 200 && Px(out, 2, 0)[1] < 40 && Px(out, 2, 0)[3] == 255);
    }
}

}  // namespace

int main() {
    TestParse();
    TestMode();
    TestRects();
    TestImage();
    TestRecenter();
    TestHud();
    TestShader();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
