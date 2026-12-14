// Offline checks for FSR frame generation per eye (fsr_framegen.txt, render/FsrFrameGen.h,
// docs/UPSCALE.md "FSR frame generation per eye"): AMD's layouts and constants as the mod hands
// them over, the switch's words, the pacing of made and real frames, and the made frame's pose.
//   build\bin\fsr_framegen_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "render/FsrFrameGen.h"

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

bool Near(float a, float b, float t) { return std::fabs(a - b) <= t; }

void TestConstants() {
    using namespace fsrfg;
    Check("format: R8G8B8A8_UNORM (28) is AMD's 10", SurfaceFromDxgi(28) == 10);
    Check("format: R8G8B8A8_TYPELESS (27) read as UNORM", SurfaceFromDxgi(27) == 10);
    Check("format: R8G8B8A8_UNORM_SRGB (29) is 12", SurfaceFromDxgi(29) == 12);
    Check("format: B8G8R8A8_UNORM (87) is 14", SurfaceFromDxgi(87) == 14);
    Check("format: R10G10B10A2_UNORM (24) is 17", SurfaceFromDxgi(24) == 17);
    Check("format: R16G16B16A16_FLOAT (10) is 4", SurfaceFromDxgi(10) == 4);
    Check("format: unknown stays unknown", SurfaceFromDxgi(999) == kFormatUnknown);
    Check("state: common", D3d12State(kStateCommon) == 0);
    Check("state: pixel read", D3d12State(kStatePixelRead) == 0x80);
    Check("state: pixel and compute read", D3d12State(kStatePixelComputeRead) == 0xC0);
    Check("state: uav", D3d12State(kStateUav) == 0x8);
    Check("state: copy source", D3d12State(kStateCopySrc) == 0x800);
    Check("state: copy dest", D3d12State(kStateCopyDest) == 0x400);
    Check("state: render target", D3d12State(kStateRenderTarget) == 0x4);
    Check("state: generic read is copy source and compute read",
          D3d12State(kStateCopySrc | kStateComputeRead) == (0x800 | 0x40));
    // The game's upscale flags 0x8 (depth inverted, as in the owner's log): the same for FG.
    Check("flags: depth inverted carried", FgFlagsFromUpscale(0x8) == kFgDepthInverted);
    Check("flags: HDR (1) and auto exposure (32) dropped", FgFlagsFromUpscale(0x1 | 0x20 | 0x10) == kFgDepthInfinite);
    Check("flags: the motion-vector bits carried", FgFlagsFromUpscale(0x6) == (kFgDisplayResMotionVectors | kFgJitterCancellation));
    const ffx::Resource r = Texture(reinterpret_cast<void*>(0x1234), 2960, 3168, kFormatRgba8Unorm, kUsageUav, kStatePixelRead);
    Check("texture: its description", r.description.type == kTypeTexture2D && r.description.width == 2960 &&
                                          r.description.height == 3168 && r.description.depth == 1 &&
                                          r.description.mipCount == 1 && r.description.usage == kUsageUav &&
                                          r.state == kStatePixelRead && r.description.format == 10);
    float camera[16] = {1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  100, 200, 300, 1};
    const PrepareCameraInfo c = CameraInfo(camera);
    Check("camera: the type", c.header.type == kPrepareCameraInfo && c.header.next == nullptr);
    Check("camera: forward, right (minus left), up, place",
          c.cameraForward[0] == 1 && c.cameraRight[1] == -1 && c.cameraUp[2] == 1 && c.cameraPosition[0] == 100 &&
              c.cameraPosition[2] == 300);
}

void TestParse() {
    using namespace fsrfg;
    Check("parse: no file", !Parse(false, "debug=1").there);
    const Settings none = Parse(true, "");
    Check("parse: empty", none.there && !none.debug && !none.debugView && !none.only);
    const Settings all = Parse(true, "DEBUG=1\r\ndebug_view 1\nonly=yes\n");
    Check("parse: all words", all.debug && all.debugView && all.only);
    const Settings view = Parse(true, "debug_view=1");
    Check("parse: debug_view is not debug", view.debugView && !view.debug);
    Check("parse: 0 is no", !Parse(true, "debug=0").debug);
}

void TestPacer() {
    using namespace fsrfg;
    // 72 Hz headset, pairs every 3 frames (24 pairs/s).
    Pacer p;
    int made = 0, real = 0;
    for (int frame = 0; frame < 300; ++frame) {
        const bool newPair = frame % 3 == 0;
        if (p.Frame(newPair, true)) ++made; else ++real;
    }
    std::printf("  every 3rd frame a pair: %.2f frames a pair, %u made frames a pair; %d made, %d real\n",
                p.FramesPerPair(), p.MadeFrames(), made, real);
    Check("pacer: 3 frames a pair", Near(static_cast<float>(p.FramesPerPair()), 3.0f, 0.01f));
    Check("pacer: 1 made frame, 2 real (half rounded down)", p.MadeFrames() == 1);
    Check("pacer: the made frame comes first", [] {
        Pacer q;
        for (int i = 0; i < 30; ++i) q.Frame(i % 3 == 0, true);
        return q.Frame(true, true) && !q.Frame(false, true) && !q.Frame(false, true);
    }());
    // Pairs every 2 frames: one made, one real: real, made, real, made.
    Pacer two;
    for (int i = 0; i < 40; ++i) two.Frame(i % 2 == 0, true);
    Check("pacer: every 2nd frame a pair: one made, one real", two.MadeFrames() == 1 && two.Worth());
    // Every 4.
    Pacer four;
    for (int i = 0; i < 80; ++i) four.Frame(i % 4 == 0, true);
    Check("pacer: every 4th: 2 made, 2 real", four.MadeFrames() == 2);
    // At the headset's rate: nothing made.
    Pacer fast;
    int shown = 0;
    for (int i = 0; i < 50; ++i) shown += fast.Frame(true, true) ? 1 : 0;
    Check("pacer: pairs at the headset's rate: never a made frame", shown == 0 && !fast.Worth());
    // Not generated: the real pair.
    Pacer none;
    int noneShown = 0;
    for (int i = 0; i < 60; ++i) noneShown += none.Frame(i % 3 == 0, false) ? 1 : 0;
    Check("pacer: nothing made, nothing shown", noneShown == 0);
    // Cancel.
    Pacer c;
    for (int i = 0; i < 30; ++i) c.Frame(i % 3 == 0, true);
    const bool first = c.Frame(true, true);
    c.Cancel();
    Check("pacer: a cancelled made frame gives the real pair", first && !c.Frame(false, true) && c.LastMade() == 0);
    // only=1: the made frame for the whole pair.
    Pacer o;
    for (int i = 0; i < 30; ++i) o.Frame(i % 3 == 0, true, true);
    Check("pacer: only shows the made frame all along", o.Frame(true, true, true) && o.Frame(false, true, true) &&
                                                             o.Frame(false, true, true));
    Check("pacer: the first pair has nothing made (no earlier pair)", [] {
        Pacer q;
        return !q.Frame(true, true);
    }());
}

void TestMidway() {
    cameramath::HeadSample a, b;
    a.position[0] = 0.0f;
    b.position[0] = 0.1f;
    const float half = 0.5f * 20.0f / 57.2957795f;  // 20 degrees about y
    b.orientation[1] = std::sin(half);
    b.orientation[3] = std::cos(half);
    const cameramath::HeadSample m = fsrfg::Midway(a, b);
    Check("midway: the place halfway", Near(m.position[0], 0.05f, 1e-6f));
    const float angle = 2.0f * std::acos(m.orientation[3]) * 57.2957795f;
    Check("midway: 10 degrees of 20", Near(angle, 10.0f, 0.01f));
    cameramath::HeadSample neg = b;
    for (float& v : neg.orientation) v = -v;
    const cameramath::HeadSample n = fsrfg::Midway(a, neg);
    Check("midway: the same with the other sign of the quaternion",
          Near(2.0f * std::acos(std::fabs(n.orientation[3])) * 57.2957795f, 10.0f, 0.01f));
}

// fix/fsr-framegen-2: the matched-pair decision, its reasons, the runtime's divided rate, and
// when the FG context is made again (FSR Quality: render 1792x1920, display 2688x2880).
void TestGate() {
    using namespace fsrfg;
    GateIn pair;
    pair.showVr = true;
    pair.leftVr = pair.rightVr = true;
    pair.leftPair = pair.rightPair = 42;
    pair.perEye = true;
    pair.ffx = true;
    Check("gate: a matched pair from the head is used", Decide(pair) == Gate::Use);
    GateIn g = pair;
    g.leftPair = g.rightPair = 0;
    Check("gate: a mono image is Mono", Decide(g) == Gate::Mono);
    g = pair;
    g.rightPair = 41;
    Check("gate: different pairs are OneEye", Decide(g) == Gate::OneEye);
    g = pair;
    g.leftPair = 0;
    Check("gate: one eye mono is OneEye", Decide(g) == Gate::OneEye);
    g = pair;
    g.showVr = false;
    Check("gate: no image from the head", Decide(g) == Gate::NoImage);
    g = pair;
    g.rightVr = false;
    Check("gate: the right image not from the head", Decide(g) == Gate::NoImage);
    g = pair;
    g.diagnostic = true;
    Check("gate: a test view", Decide(g) == Gate::Diagnostic);
    g = pair;
    g.reproject = true;
    Check("gate: the middle-view warp", Decide(g) == Gate::Reproject);
    g = pair;
    g.panel = true;
    Check("gate: the panel", Decide(g) == Gate::Panel);
    g = pair;
    g.perEye = false;
    Check("gate: no FSR per eye", Decide(g) == Gate::NoPerEye);
    g = pair;
    g.ffx = false;
    Check("gate: no AMD entry points", Decide(g) == Gate::NoFfx);
    g = pair;
    g.leftPair = g.rightPair = 0;
    g.perEye = false;
    Check("gate: mono is named before FSR per eye", Decide(g) == Gate::Mono);
    bool distinct = true;
    const Gate all[] = {Gate::Use, Gate::NoImage, Gate::Diagnostic, Gate::Mono, Gate::OneEye,
                        Gate::Reproject, Gate::Panel, Gate::NoPerEye, Gate::NoFfx};
    for (Gate a : all)
        for (Gate b : all)
            if (a != b && std::strcmp(GateWhy(a), GateWhy(b)) == 0) distinct = false;
    Check("gate: each reason its own line", distinct);

    RateWatch r;
    r.Note(13888889);
    Check("rate: 72 Hz not divided", !r.Divided() && Near(static_cast<float>(r.HeadsetHz()), 72.0f, 0.01f));
    r.Note(27777778);
    Check("rate: 36 of 72 Hz divided (Virtual Desktop's SSW, 2026-12-14)", r.Divided() &&
          Near(static_cast<float>(r.Hz()), 36.0f, 0.01f) && Near(static_cast<float>(r.HeadsetHz()), 72.0f, 0.01f));
    r.Note(13888889);
    Check("rate: back at 72 Hz", !r.Divided());
    r.Note(0);
    Check("rate: a zero period ignored", r.Period() == 13888889);
    RateWatch r90;
    r90.Note(11111111);
    r90.Note(13888889);
    Check("rate: 72 after 90 Hz is not called divided", !r90.Divided());

    const ffx::Dimensions2D native{2688, 2880}, quality{1792, 1920}, display{2688, 2880};
    Check("context: kept for the same sizes", !NeedNewContext(native, display, 8, native, display, 8));
    Check("context: kept at Quality under a native-made context", !NeedNewContext(native, display, 8, quality, display, 8));
    Check("context: made again for native under a Quality-made context",
          NeedNewContext(quality, display, 8, native, display, 8));
    Check("context: made again for another display", NeedNewContext(native, display, 8, native, {2000, 2000}, 8));
    Check("context: made again for other flags", NeedNewContext(native, display, 8, native, display, 0));
    const ffx::Dimensions2D m = MaxRender(quality, {1700, 1800});
    Check("max render: the game's quality mode's", m.width == 1792 && m.height == 1920);
    const ffx::Dimensions2D unknown = MaxRender({0, 0}, quality);
    Check("max render: the dispatch's when the game's is not known", unknown.width == 1792 && unknown.height == 1920);
}

}  // namespace

int main() {
    TestConstants();
    TestParse();
    TestPacer();
    TestMidway();
    TestGate();
    std::printf("fsr_framegen: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
