// Offline checks for the controller overlay (controller_overlay.txt, docs/CONTROLLER-OVERLAY.md):
// the inputs in one word (render/ControllerOverlay.h Pack/Unpack), where the two controllers go
// in images of any size (Place), what a press fills (PartFill, AnalogLevel, Build), the
// shader's constants (render/ControllerPainter.h), and the overlay drawn on the software device
// through the pipeline the mod makes, as DXIL and as DXBC, against the CPU's copy (Shade).
//
//   build\bin\controller_overlay_selftest.exe [preview.bmp]
//
// With a path, the drawn 1920 x 1080 image is written there (a .bmp), to see the overlay.

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/ControllerOverlay.h"
#include "render/ControllerPainter.h"
#include "render/ShaderSet.h"

using namespace tsv::controlleroverlay;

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

// --- One word ---------------------------------------------------------------------------

Inputs Sample() {
    Inputs in;
    in.valid = true;
    Hand& l = in.hands[0];
    l.primary = true;
    l.stickTouch = true;
    l.restTouch = true;
    l.trigger = 0.6f;
    l.grip = 1.0f;
    l.stickX = -0.7f;
    l.stickY = 0.7f;
    Hand& r = in.hands[1];
    r.secondary = true;
    r.stickClick = true;
    r.stickTouch = true;
    r.trigger = 0.3f;
    r.stickX = 0.9f;
    r.stickY = -0.2f;
    return in;
}

void TestPacking() {
    Check("pack: nothing read is 0", Pack(Inputs{}) == 0);
    Check("pack: 0 unpacks to nothing read", !Unpack(0).valid);
    Inputs idle;
    idle.valid = true;
    Check("pack: read with nothing pressed is not 0", Pack(idle) != 0 && Unpack(Pack(idle)).valid);

    const Inputs in = Sample();
    const Inputs back = Unpack(Pack(in));
    bool same = back.valid;
    for (int h = 0; h < 2; ++h) {
        const Hand& a = in.hands[h];
        const Hand& b = back.hands[h];
        same = same && a.primary == b.primary && a.secondary == b.secondary && a.menu == b.menu &&
               a.stickClick == b.stickClick && a.stickTouch == b.stickTouch &&
               a.restTouch == b.restTouch && Near(a.trigger, b.trigger, 0.5f / kAnalogSteps) &&
               Near(a.grip, b.grip, 0.5f / kAnalogSteps) &&
               Near(a.stickX, b.stickX, 0.5f / kStickSteps) &&
               Near(a.stickY, b.stickY, 0.5f / kStickSteps);
    }
    Check("pack: round trip, within a step", same);

    // Each button on its own bit: one set reads back as only that one.
    bool alone = true;
    for (int h = 0; h < 2; ++h) {
        for (int i = 0; i < 6; ++i) {
            Inputs one;
            one.valid = true;
            bool* flags[6] = {&one.hands[h].primary,    &one.hands[h].secondary,
                              &one.hands[h].menu,       &one.hands[h].stickClick,
                              &one.hands[h].stickTouch, &one.hands[h].restTouch};
            *flags[i] = true;
            const Inputs got = Unpack(Pack(one));
            int set = 0;
            for (int g = 0; g < 2; ++g) {
                const Hand& x = got.hands[g];
                set += x.primary + x.secondary + x.menu + x.stickClick + x.stickTouch + x.restTouch;
            }
            const Hand& x = got.hands[h];
            const bool flagsBack[6] = {x.primary,    x.secondary,  x.menu,
                                       x.stickClick, x.stickTouch, x.restTouch};
            alone = alone && set == 1 && flagsBack[i];
        }
    }
    Check("pack: each button is its own bit", alone);

    // The ends and what is out of range.
    Inputs ends;
    ends.valid = true;
    ends.hands[0] = {false, false, false, false, false, false, 1.0f, 1.0f, -1.0f, 1.0f};
    ends.hands[1] = {false, false, false, false, false, false, 7.0f, -3.0f, 5.0f, -9.0f};
    const Inputs e = Unpack(Pack(ends));
    Check("pack: full is 1", e.hands[0].trigger == 1.0f && e.hands[0].grip == 1.0f);
    Check("pack: the stick's ends", e.hands[0].stickX == -1.0f && e.hands[0].stickY == 1.0f);
    Check("pack: too much is the end", e.hands[1].trigger == 1.0f && e.hands[1].grip == 0.0f &&
                                           e.hands[1].stickX == 1.0f && e.hands[1].stickY == -1.0f);
    Inputs odd;
    odd.valid = true;
    odd.hands[0].trigger = NAN;
    odd.hands[0].stickX = NAN;
    odd.hands[1].stickY = -0.0001f;
    const Inputs o = Unpack(Pack(odd));
    Check("pack: NaN is 0", o.hands[0].trigger == 0.0f && o.hands[0].stickX == 0.0f);
    Check("pack: a hair below 0 is 0, not -1", o.hands[1].stickY == 0.0f);
    // The sticks' signs do not leak into each other.
    Inputs signs;
    signs.valid = true;
    signs.hands[0].stickX = -1.0f;
    signs.hands[0].stickY = -1.0f;
    signs.hands[1].stickX = -1.0f;
    const Inputs s = Unpack(Pack(signs));
    Check("pack: negative sticks stay apart", s.hands[0].stickX == -1.0f &&
                                                  s.hands[0].stickY == -1.0f &&
                                                  s.hands[1].stickX == -1.0f &&
                                                  s.hands[1].stickY == 0.0f &&
                                                  s.hands[1].trigger == 0.0f);
}

// --- Where ------------------------------------------------------------------------------

bool Inside(const Box& b, float w, float h) {
    return b.x >= 0.0f && b.y >= 0.0f && b.x + b.width() <= w + 1e-3f &&
           b.y + b.height() <= h + 1e-3f;
}

bool OverEyeTag(const Box& b) {
    return b.x < kEyeTagPx && b.y < kEyeTagPx;
}

void TestPlace() {
    const Placement p = Place(1920, 1080);
    Check("place: 1080p is drawn", p.draw);
    Check("place: 180 px tall at 1080p", Near(p.boxes[0].height(), 180.0f, 1e-3f) &&
                                             Near(p.boxes[1].height(), 180.0f, 1e-3f));
    Check("place: the left in the lower left corner",
          Near(p.boxes[0].x, 24.0f, 1e-3f) && Near(p.boxes[0].y, 1080.0f - 24.0f - 180.0f, 1e-3f));
    Check("place: the right in the lower right corner",
          Near(p.boxes[1].x + p.boxes[1].width(), 1920.0f - 24.0f, 1.0f) &&
              p.boxes[1].y == p.boxes[0].y);
    const Placement big = Place(3840, 2160);
    Check("place: in proportion at 4K", Near(big.boxes[0].height(), 360.0f, 1e-3f) &&
                                            Near(big.boxes[0].x, 48.0f, 1e-3f));
    const Placement again = Place(1920, 1080);
    Check("place: the same for every image of a size (both eyes)",
          again.draw == p.draw && again.boxes[0].x == p.boxes[0].x &&
              again.boxes[0].y == p.boxes[0].y && again.boxes[1].x == p.boxes[1].x &&
              again.boxes[1].scale == p.boxes[1].scale);

    const uint32_t sizes[][2] = {{1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440},
                                 {1280, 720},  {1080, 1920}, {640, 360},   {300, 200},
                                 {200, 400},   {120, 80},    {64, 64}};
    bool fine = true;
    for (const auto& size : sizes) {
        const float w = static_cast<float>(size[0]);
        const float h = static_cast<float>(size[1]);
        const Placement at = Place(size[0], size[1]);
        if (!at.draw) continue;
        fine = fine && Inside(at.boxes[0], w, h) && Inside(at.boxes[1], w, h) &&
               !OverEyeTag(at.boxes[0]) && !OverEyeTag(at.boxes[1]) &&
               at.boxes[0].x + at.boxes[0].width() <= at.boxes[1].x &&  // apart
               at.boxes[0].y >= kEyeTagPx;
        if (!fine) {
            std::printf("  at %ux%u\n", size[0], size[1]);
            break;
        }
    }
    Check("place: in the image, apart, and off the eye tag at every size", fine);
    Check("place: a narrow window shrinks them to fit", Place(300, 1080).draw &&
                                                            Place(300, 1080).boxes[0].height() < 180.0f);
    Check("place: none in an empty or tiny image",
          !Place(0, 1080).draw && !Place(1920, 0).draw && !Place(16, 16).draw);
}

// --- What -------------------------------------------------------------------------------

void TestFills() {
    Check("fill: pressed is full", PartFill(true, false) == kPressedAlpha &&
                                       PartFill(true, true) == kPressedAlpha);
    Check("fill: only touched is light", PartFill(false, true) == kTouchedAlpha &&
                                             kTouchedAlpha < kPressedAlpha && kTouchedAlpha > 0.0f);
    Check("fill: neither is none", PartFill(false, false) == 0.0f);
    Check("analog: the dead zone is none", AnalogLevel(0.0f) == 0.0f &&
                                               AnalogLevel(kAnalogDeadZone) == 0.0f &&
                                               AnalogLevel(NAN) == 0.0f && AnalogLevel(-1.0f) == 0.0f);
    Check("analog: as pressed", AnalogLevel(0.5f) == 0.5f && AnalogLevel(1.0f) == 1.0f &&
                                    AnalogLevel(3.0f) == 1.0f);
}

// The composite of a controller's shapes at a pixel's centre over black, and its coverage
// over white (how much of the image it hides).
struct Pixel {
    float rgb[3];
    float alpha;
};
Pixel At(const Shape* shapes, int count, float x, float y) {
    float black[3] = {0.0f, 0.0f, 0.0f};
    float white[3] = {1.0f, 1.0f, 1.0f};
    Composite(shapes, count, x + 0.5f, y + 0.5f, black);
    Composite(shapes, count, x + 0.5f, y + 0.5f, white);
    return {{black[0], black[1], black[2]}, 1.0f - (white[0] - black[0])};
}

// A unit point of a controller in a box, in pixels (mirrored on the right).
void UnitToPixel(const Box& box, int side, float ux, float uy, float* x, float* y) {
    *x = box.x + (side == 1 ? kUnitsW - ux : ux) * box.scale;
    *y = box.y + uy * box.scale;
}

void TestBuild() {
    const Placement p = Place(1920, 1080);
    Shape shapes[kMaxShapes];
    Hand idle;
    const int left = Build(idle, 0, p.boxes[0], true, shapes);
    const int right = Build(idle, 1, p.boxes[1], true, shapes);
    Check("build: within kMaxShapes", left <= kMaxShapes && right <= kMaxShapes && left > 8);
    Check("build: the menu button is on the left only", left == right + 1);

    // Nothing drawn outside its box (the panel's corners round off inside it).
    bool contained = true;
    for (int side = 0; side < 2; ++side) {
        Hand busy = Sample().hands[side];
        busy.stickX = side ? 1.0f : -1.0f;
        busy.stickY = 1.0f;
        const Box& b = p.boxes[side];
        const int n = Build(busy, side, b, true, shapes);
        for (float y = b.y - 6.0f; y <= b.y + b.height() + 6.0f; y += 1.0f) {
            for (float x = b.x - 6.0f; x <= b.x + b.width() + 6.0f; x += 1.0f) {
                // The pixel's centre more than a pixel outside (its edge is smoothed over one).
                const bool out = x + 0.5f < b.x - 1.0f || y + 0.5f < b.y - 1.0f ||
                                 x + 0.5f > b.x + b.width() + 1.0f ||
                                 y + 0.5f > b.y + b.height() + 1.0f;
                if (out && At(shapes, n, x, y).alpha > 0.002f) contained = false;
            }
        }
    }
    Check("build: nothing outside its box", contained);

    // A press fills its part: the X button's middle, pressed and not.
    float x = 0.0f, y = 0.0f;
    UnitToPixel(p.boxes[0], 0, 35.0f, 46.0f, &x, &y);
    Hand pressed;
    pressed.primary = true;
    int n = Build(idle, 0, p.boxes[0], true, shapes);
    const float before = At(shapes, n, x, y).rgb[0];
    n = Build(pressed, 0, p.boxes[0], true, shapes);
    const float after = At(shapes, n, x, y).rgb[0];
    Check("build: X pressed is filled white, not pressed dark", after > 0.9f && before < 0.15f);

    // The thumb rest: touched is a light fill, between none and pressed.
    UnitToPixel(p.boxes[1], 1, 56.0f, 68.0f, &x, &y);
    Hand rest;
    rest.restTouch = true;
    n = Build(idle, 1, p.boxes[1], true, shapes);
    const float restOff = At(shapes, n, x, y).rgb[0];
    n = Build(rest, 1, p.boxes[1], true, shapes);
    const float restOn = At(shapes, n, x, y).rgb[0];
    Check("build: the thumb rest touched is a light fill", restOn > restOff + 0.2f && restOn < 0.6f);

    // The trigger at half: its lower half filled, its upper half not.
    Hand half;
    half.trigger = 0.5f;
    n = Build(half, 0, p.boxes[0], true, shapes);
    float tx = 0.0f, low = 0.0f, high = 0.0f;
    UnitToPixel(p.boxes[0], 0, 98.0f, 44.0f + 8.0f, &tx, &low);
    UnitToPixel(p.boxes[0], 0, 98.0f, 44.0f - 8.0f, &tx, &high);
    Check("build: the trigger fills from the bottom",
          At(shapes, n, tx, low).rgb[0] > 0.9f && At(shapes, n, tx, high).rgb[0] < 0.15f);

    // The stick: touched is light, clicked full, and the cap and dot follow the push.
    Hand touch;
    touch.stickTouch = true;
    Hand click;
    click.stickClick = true;
    UnitToPixel(p.boxes[0], 0, 68.0f, 40.0f, &x, &y);
    n = Build(touch, 0, p.boxes[0], true, shapes);
    const float touched = At(shapes, n, x, y).rgb[0];
    n = Build(click, 0, p.boxes[0], true, shapes);
    const float clicked = At(shapes, n, x, y).rgb[0];
    Check("build: the stick touched is light, clicked full", touched > 0.2f && touched < 0.6f &&
                                                                 clicked > 0.9f);
    Hand up;
    up.stickY = 1.0f;
    n = Build(up, 0, p.boxes[0], true, shapes);
    const Shape& dot = shapes[7];
    Check("build: pushed forward, the dot is above the well",
          dot.cy < p.boxes[0].y + 40.0f * p.boxes[0].scale - 10.0f && dot.fill[3] == 1.0f);
    Hand rightPush;
    rightPush.stickX = 1.0f;
    for (int side = 0; side < 2; ++side) {
        n = Build(rightPush, side, p.boxes[side], true, shapes);
        float wellX = 0.0f, wellY = 0.0f;
        UnitToPixel(p.boxes[side], side, 68.0f, 40.0f, &wellX, &wellY);
        char label[96];
        std::snprintf(label, sizeof(label), "build: pushed right is to the right on the %s",
                      side ? "right" : "left");
        Check(label, shapes[7].cx > wellX + 10.0f && shapes[6].cx > wellX);
    }
    n = Build(idle, 0, p.boxes[0], true, shapes);
    Check("build: at rest, no dot", shapes[7].fill[3] == 0.0f);

    // Mirrored: the right is the left mirrored, part for part (but its menu button).
    Inputs both;
    both.valid = true;
    both.hands[0].primary = both.hands[1].primary = true;
    both.hands[0].trigger = both.hands[1].trigger = 0.7f;
    both.hands[0].restTouch = both.hands[1].restTouch = true;
    Shape l[kMaxShapes], r[kMaxShapes];
    const int nl = Build(both.hands[0], 0, p.boxes[0], true, l);
    const int nr = Build(both.hands[1], 1, p.boxes[1], true, r);
    float worst = 0.0f;
    for (float uy = 2.0f; uy < kUnitsH - 2.0f; uy += 3.0f) {
        for (float ux = 2.0f; ux < 50.0f; ux += 3.0f) {
            if ((ux - 31.0f) * (ux - 31.0f) + (uy - 66.0f) * (uy - 66.0f) < 49.0f) continue;  // the left's menu
            float lx, ly, rx, ry;
            UnitToPixel(p.boxes[0], 0, ux, uy, &lx, &ly);
            UnitToPixel(p.boxes[1], 1, ux, uy, &rx, &ry);
            // The same point's centre: mirrored about the pixel's centre.
            float a[3] = {0, 0, 0}, b[3] = {0, 0, 0};
            Composite(l, nl, lx, ly, a);
            Composite(r, nr, rx, ry, b);
            worst = std::fmax(worst, std::fabs(a[0] - b[0]));
        }
    }
    Check("build: the right is the left mirrored", worst < 0.02f);

    // Nothing read: outlines only, no part filled.
    n = Build(Sample().hands[0], 0, p.boxes[0], false, shapes);
    bool none = true;
    for (int i = 2; i < n; ++i) {
        none = none && (shapes[i].fill[3] == 0.0f || shapes[i].fill[3] == kBodyAlpha) &&
               shapes[i].line[3] <= kStaleLineAlpha;
    }
    Check("build: nothing read is outlines only, dimmer", none);
}

void TestConstants() {
    Shape s;
    s.cx = 10.0f;
    s.cy = 20.0f;
    s.hx = 3.0f;
    s.hy = 4.0f;
    s.radius = 2.0f;
    s.angle = 0.5f;
    s.stroke = 1.5f;
    s.level = 0.25f;
    s.fill[0] = 0.1f;
    s.fill[3] = 0.9f;
    s.line[1] = 0.2f;
    s.line[3] = 0.8f;
    const Constants c = ConstantsFor(s, 1920, 1080);
    const float* f = reinterpret_cast<const float*>(&c);
    Check("constants: 20 floats in the shader's order",
          sizeof(Constants) == 80 && f[0] == 10.0f && f[1] == 20.0f && f[2] == 3.0f &&
              f[3] == 4.0f && f[4] == 2.0f && Near(f[5], std::cos(0.5f), 1e-6f) &&
              Near(f[6], std::sin(0.5f), 1e-6f) && f[7] == 1.5f && f[8] == 0.1f &&
              f[11] == 0.9f && f[13] == 0.2f && f[15] == 0.8f && f[16] == 0.25f &&
              Near(f[17], 2.0f / 1920.0f, 1e-9f) && Near(f[18], 2.0f / 1080.0f, 1e-9f));
    Check("constants: an empty target is no scale", ConstantsFor(s, 0, 0).extra[1] == 0.0f);
}

// --- On the software device ---------------------------------------------------------------

constexpr UINT kWidth = 1920, kHeight = 1080;
constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

// The background: eight stripes, so the panel's transparency shows.
void Stripe(UINT x, float rgb[3]) {
    static const float kColours[8][3] = {{0.55f, 0.62f, 0.70f}, {0.35f, 0.45f, 0.30f},
                                         {0.80f, 0.75f, 0.60f}, {0.20f, 0.22f, 0.28f},
                                         {0.65f, 0.40f, 0.30f}, {0.90f, 0.90f, 0.90f},
                                         {0.10f, 0.10f, 0.10f}, {0.45f, 0.55f, 0.65f}};
    const UINT i = x * 8 / kWidth;
    for (int k = 0; k < 3; ++k) rgb[k] = kColours[i][k];
}

struct Device {
    ID3D12Device* device = nullptr;
    bool Make() {
        IDXGIFactory4* factory = nullptr;
        IDXGIAdapter* adapter = nullptr;
        return SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
               SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) &&
               SUCCEEDED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));
    }
};

// The overlay for `inputs` over the stripes, with the eye tag, through the mod's pipeline.
bool Render(ID3D12Device* device, const Inputs& inputs, std::vector<uint8_t>* out) {
    Painter painter;
    Error error;
    if (!painter.Initialize(device, kFormat, &error)) {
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
    image.Format = kFormat;
    image.SampleDesc = {1, 0};
    image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;  // 7680 bytes a row is aligned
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
                                               D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL draw: could not set up the test\n");
        return false;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    for (UINT i = 0; i < 8; ++i) {
        float rgb[3];
        Stripe(i * kWidth / 8, rgb);
        const float colour[4] = {rgb[0], rgb[1], rgb[2], 1.0f};
        const D3D12_RECT rect{static_cast<LONG>(i * kWidth / 8), 0,
                              static_cast<LONG>((i + 1) * kWidth / 8), static_cast<LONG>(kHeight)};
        list->ClearRenderTargetView(rtv, colour, 1, &rect);
    }
    // As FrameCapture.cpp: the overlay, then the eye tag (white: the right eye).
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    const Placement place = Place(kWidth, kHeight);
    Shape shapes[2 * kMaxShapes];
    int count = 0;
    for (int side = 0; side < 2; ++side) {
        count += Build(inputs.hands[side], side, place.boxes[side], inputs.valid, shapes + count);
    }
    painter.Draw(list, shapes, count, kWidth, kHeight);
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const D3D12_RECT corner{0, 0, kEyeTagPx, kEyeTagPx};
    list->ClearRenderTargetView(rtv, white, 1, &corner);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = readback;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {kFormat, kWidth, kHeight, 1, kWidth * 4};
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
        out->resize(static_cast<size_t>(kWidth) * 4 * kHeight);
        std::memcpy(out->data(), data, out->size());
        readback->Unmap(0, nullptr);
    } else {
        std::printf("FAIL draw: the device did not finish\n");
    }
    painter.Stop();
    return ok;  // the process ends soon, so the rest is left to it
}

bool WriteBmp(const char* path, const std::vector<uint8_t>& rgba) {
    FILE* file = nullptr;
    if (fopen_s(&file, path, "wb") != 0 || !file) return false;
    const uint32_t row = kWidth * 3;  // a multiple of 4
    const uint32_t size = 54 + row * kHeight;
    uint8_t header[54] = {'B', 'M'};
    const auto put = [&](int at, uint32_t v) { std::memcpy(header + at, &v, 4); };
    put(2, size);
    put(10, 54);
    put(14, 40);
    put(18, kWidth);
    put(22, kHeight);
    header[26] = 1;
    header[28] = 24;
    put(34, row * kHeight);
    std::fwrite(header, 1, sizeof(header), file);
    std::vector<uint8_t> line(row);
    for (int y = static_cast<int>(kHeight) - 1; y >= 0; --y) {
        for (UINT x = 0; x < kWidth; ++x) {
            const uint8_t* p = &rgba[(static_cast<size_t>(y) * kWidth + x) * 4];
            line[x * 3 + 0] = p[2];
            line[x * 3 + 1] = p[1];
            line[x * 3 + 2] = p[0];
        }
        std::fwrite(line.data(), 1, line.size(), file);
    }
    std::fclose(file);
    return true;
}

void TestDraw(const char* preview) {
    Device d;
    if (!d.Make()) {
        Check("draw: a software device", false);
        return;
    }
    // The shader as DXIL and DXBC (render/ShaderSet.h): both make a pipeline.
    Check("draw: built in as signed DXIL", tsv::shaders::HasDxil("controller_overlay") &&
                                                tsv::shaders::DxilSigned("controller_overlay"));
    {
        D3D12_ROOT_PARAMETER parameter{};
        parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameter.Constants.Num32BitValues = kConstantValues;
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 1;
        rootDesc.pParameters = &parameter;
        ID3DBlob* blob = nullptr;
        ID3D12RootSignature* root = nullptr;
        const bool rooted =
            SUCCEEDED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) &&
            SUCCEEDED(d.device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                    IID_PPV_ARGS(&root)));
        for (const tsv::shaders::Kind kind : {tsv::shaders::Kind::Dxil, tsv::shaders::Kind::Dxbc}) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = root;
            desc.SampleMask = UINT_MAX;
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = kFormat;
            desc.SampleDesc = {1, 0};
            ID3D12PipelineState* pso = nullptr;
            const char* step = "";
            const HRESULT hr = rooted ? tsv::shaders::CreatePipelineAs(d.device, desc, "controller_overlay",
                                                                       kind, &pso, &step)
                                      : E_FAIL;
            char label[96];
            std::snprintf(label, sizeof(label), "draw: makes a pipeline as %s", tsv::shaders::KindName(kind));
            if (FAILED(hr)) std::printf("  %s: %s failed (0x%08X)\n", label, step, static_cast<unsigned>(hr));
            Check(label, SUCCEEDED(hr) && pso);
            if (pso) pso->Release();
        }
    }

    const Inputs inputs = Sample();
    std::vector<uint8_t> image;
    if (!Render(d.device, inputs, &image)) {
        Check("draw: rendered", false);
        return;
    }
    if (preview) {
        const bool written = WriteBmp(preview, image);
        Check("draw: the preview is written", written);
        if (written) std::printf("  preview: %s\n", preview);
    }
    const auto red = [&](UINT x, UINT y) { return static_cast<int>(image[(y * kWidth + x) * 4]); };
    const auto alpha = [&](UINT x, UINT y) { return static_cast<int>(image[(y * kWidth + x) * 4 + 3]); };

    // The GPU against the CPU's copy, all over both boxes.
    const Placement place = Place(kWidth, kHeight);
    Shape shapes[2 * kMaxShapes];
    int count = 0;
    for (int side = 0; side < 2; ++side) {
        count += Build(inputs.hands[side], side, place.boxes[side], true, shapes + count);
    }
    int worst = 0;
    long compared = 0;
    for (int side = 0; side < 2; ++side) {
        const Box& b = place.boxes[side];
        for (UINT y = static_cast<UINT>(b.y) - 4; y < static_cast<UINT>(b.y + b.height()) + 4; ++y) {
            for (UINT x = static_cast<UINT>(b.x) - 4; x < static_cast<UINT>(b.x + b.width()) + 4; ++x) {
                float rgb[3];
                Stripe(x, rgb);
                Composite(shapes, count, x + 0.5f, y + 0.5f, rgb);
                for (int k = 0; k < 3; ++k) {
                    const int want = static_cast<int>(std::lround(rgb[k] * 255.0f));
                    const int got = image[(y * kWidth + x) * 4 + k];
                    worst = std::max(worst, std::abs(want - got));
                }
                ++compared;
            }
        }
    }
    if (worst > 3) std::printf("  the worst pixel is %d of 255 off\n", worst);
    Check("draw: as the CPU's copy says, within 3 of 255", worst <= 3 && compared > 50000);

    float stripe[3];
    Stripe(960, stripe);
    Check("draw: the middle of the image is untouched",
          red(960, 540) == static_cast<int>(std::lround(stripe[0] * 255.0f)));
    Check("draw: the eye tag's corner is untouched (white)", red(0, 0) == 255 && red(15, 15) == 255);
    Check("draw: the image's alpha stays", alpha(100, 1000) == 255 && alpha(1800, 1000) == 255);
    // The pressed X is white, the panel darkens what is behind it.
    float x = 0.0f, y = 0.0f;
    UnitToPixel(place.boxes[0], 0, 35.0f, 46.0f, &x, &y);
    Check("draw: the pressed X is white", red(static_cast<UINT>(x), static_cast<UINT>(y)) >= 240);
    UnitToPixel(place.boxes[0], 0, 6.0f, 130.0f, &x, &y);
    Stripe(static_cast<UINT>(x), stripe);
    const int under = static_cast<int>(std::lround(stripe[0] * 255.0f));
    const int panel = red(static_cast<UINT>(x), static_cast<UINT>(y));
    Check("draw: the panel darkens, but shows through",
          panel < under && panel > static_cast<int>(under * (1.0f - kBackingAlpha)) - 3);
}

}  // namespace

int main(int argc, char** argv) {
    TestPacking();
    TestPlace();
    TestFills();
    TestBuild();
    TestConstants();
    TestDraw(argc > 1 ? argv[1] : nullptr);
    std::printf("controller_overlay_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
