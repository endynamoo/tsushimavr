// Offline checks for xr_capture.txt (src/xr/XrCaptureMath.h, src/xr/XrCapture.cpp,
// shaders/xr_capture.hlsl, docs/XR-CAPTURE.md): the words, the pacing, the readback ring and its
// drop rule, the crop and fit, the camera's rays, the projection, quad and cylinder maths the
// shader mirrors, the blend, and that the switch and the hooks are where they belong.
//
//   build\bin\xr_capture_selftest.exe

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "xr/XrCaptureMath.h"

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

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

std::string ReadRepo(const char* relative) {
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/" + relative, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

void TestParse() {
    Settings s = Parse(false, "on eye left");
    Check("no file: off (shipped off)", !s.on);
    s = Parse(true, "");
    Check("an empty file: on", s.on && s.understood);
    Check("defaults: right eye, 1920x1080, 60 fps", s.eye == Eye::Right && s.width == 1920 && s.height == 1080 && s.fps == 60);
    Check("default pipe", s.pipe == "tsushimavr_xr");
    Check("default crop at 1:1", !s.fit && s.scale == 1.0f);
    s = Parse(true, "off");
    Check("off", !s.on && s.understood);
    s = Parse(true, "on\neye both\nsize 2561 1441\nfps 30\npipe my_cap.1\nfit\n");
    Check("eye both", s.eye == Eye::Both);
    Check("size rounded down to even", s.width == 2560 && s.height == 1440);
    Check("fps 30", s.fps == 30);
    Check("pipe name", s.pipe == "my_cap.1");
    Check("fit", s.fit && s.understood);
    s = Parse(true, "EYE LEFT scale 1.5 crop");
    Check("words in any case", s.eye == Eye::Left && s.scale == 1.5f && !s.fit && s.understood);
    s = Parse(true, "pipe ..\\evil");
    Check("a pipe name with a slash is refused", s.pipe == "tsushimavr_xr" && !s.understood);
    s = Parse(true, "fps 500");
    Check("fps out of range kept", s.fps == 60 && !s.understood);
    s = Parse(true, "size 10 10 fps 30");
    Check("a size too small is refused, the rest still read", s.width == 1920 && s.fps == 30 && !s.understood);
    s = Parse(true, "scale 9");
    Check("scale out of range", s.scale == 1.0f && !s.understood);
    s = Parse(true, "# a comment eye left\neye both");
    Check("a comment to the line's end", s.eye == Eye::Both && s.understood);
    s = Parse(true, "bogus");
    Check("an unknown word", s.on && !s.understood);
}

void TestPacer() {
    Pacer p;
    int due = 0;
    // A 90 Hz headset recorded at 60 fps for 10 s: about 600 frames, never two in one period.
    int64_t lastDue = -1000000;
    bool spaced = true;
    for (int i = 0; i < 900; ++i) {
        const int64_t now = static_cast<int64_t>(i) * 1000000 / 90;
        if (p.Due(now, 60)) {
            ++due;
            if (now - lastDue < 1000000 / 60 - 1000000 / 90) spaced = false;
            lastDue = now;
        }
    }
    Check("90 Hz into 60 fps: 590..610 frames in 10 s", due >= 590 && due <= 610);
    Check("never a burst", spaced);
    Pacer q;
    int at120 = 0;
    for (int i = 0; i < 1200; ++i) at120 += q.Due(static_cast<int64_t>(i) * 1000000 / 120, 30) ? 1 : 0;
    Check("120 Hz into 30 fps: 300 frames", at120 >= 298 && at120 <= 302);
    // A stall: no catching up afterwards.
    Pacer r;
    r.Due(0, 60);
    Check("after a 1 s stall: one frame", r.Due(1000000, 60));
    Check("then not again at once", !r.Due(1000000 + 1000, 60));
    // The headset slower than the recording: every frame.
    Pacer s;
    int every = 0;
    for (int i = 0; i < 72; ++i) every += s.Due(static_cast<int64_t>(i) * 1000000 / 72, 90) ? 1 : 0;
    Check("72 Hz with fps 90: every frame", every == 72);
}

void TestRing() {
    Ring ring;
    // The writer away: the XR thread fills the 4 slots, then drops (never waits).
    for (uint64_t f = 1; f <= 4; ++f) {
        const int slot = ring.Claim();
        Check("a free slot while the ring has room", slot >= 0);
        ring.Submitted(slot, f);
    }
    Check("the 5th frame is dropped", ring.Claim() == -1 && ring.dropped == 1);
    Check("taken 4", ring.taken == 4);
    // The writer only takes a slot the GPU has finished, in order.
    Check("nothing before its fence", ring.Next(0) == -1);
    int slot = ring.Next(1);
    Check("slot 0 first", slot == 0);
    Check("slot 1 waits for fence 2", ring.Next(1) == -1);
    ring.Written(slot);
    Check("a slot again for the XR thread", ring.Claim() == 0);
    ring.Submitted(0, 5);
    Check("full again", ring.Claim() == -1 && ring.dropped == 2);
    // In order: 1, 2, 3, then 0 (fence 5).
    int order[4];
    for (int i = 0; i < 4; ++i) {
        order[i] = ring.Next(100);
        ring.Written(order[i]);
    }
    Check("the writer goes in order", order[0] == 1 && order[1] == 2 && order[2] == 3 && order[3] == 0);
    Check("all free", ring.Claim() >= 0 && ring.Next(100) == -1);
    // A writer that keeps up: no drops over a long run.
    Ring steady;
    for (uint64_t f = 1; f <= 1000; ++f) {
        const int s = steady.Claim();
        steady.Submitted(s, f);
        const int w = steady.Next(f);
        steady.Written(w);
    }
    Check("a writer that keeps up: none dropped", steady.dropped == 0 && steady.taken == 1000);
    Check("readback rows on 256 bytes", RowPitch(1920, 4) == 7680 && RowPitch(1000, 4) == 4096);
    Check("1920 wide: one write a frame", TightRows(1920) && !TightRows(1000));
}

void TestPlace() {
    // The Quest 3 eye (Virtual Desktop's 2688x2880) into 1920x1080: its middle at 1:1.
    Placement p = Place(2688, 2880, 1920, 1080, false, 1.0f);
    Near("crop src x", p.src.x, 384.0f);
    Near("crop src y", p.src.y, 900.0f);
    Near("crop src w", p.src.w, 1920.0f);
    Near("crop src h", p.src.h, 1080.0f);
    Check("crop fills the frame", p.dst.x == 0 && p.dst.y == 0 && p.dst.w == 1920 && p.dst.h == 1080);
    p = Place(2688, 2880, 1920, 1080, false, 1.4f);
    Near("scale 1.4: 2688 wide", p.src.w, 2688.0f, 0.5f);
    Near("scale 1.4: centred", p.src.x, 0.0f, 0.5f);
    p = Place(2688, 2880, 1920, 1080, false, 4.0f);
    Near("scale held to the eye's width", p.src.w, 2688.0f, 0.5f);
    Check("scale held: never past the eye", p.src.x >= -0.01f && p.src.y >= -0.01f && p.src.y + p.src.h <= 2880.01f);
    p = Place(1280, 720, 1920, 1080, false, 1.0f);
    Check("a small eye is stretched to fill", std::fabs(p.src.w - 1280.0f) < 0.5f && std::fabs(p.src.h - 720.0f) < 0.5f);
    p = Place(2688, 2880, 1920, 1080, true, 1.0f);
    Near("fit: the whole eye", p.src.w, 2688.0f);
    Near("fit: 1080 tall", p.dst.h, 1080.0f);
    Near("fit: its aspect", p.dst.w, std::round(2688.0f * 1080.0f / 2880.0f));
    Near("fit: centred with bars", p.dst.x, std::floor((1920.0f - p.dst.w) * 0.5f));
    // Both eyes side by side: each region half the width.
    p = Place(2688, 2880, 960, 1080, false, 1.0f);
    Near("both: each eye 960 wide", p.src.w, 960.0f);
    Near("both: its middle", p.src.x, 864.0f);
}

void TestCamera() {
    // A symmetric eye of 90 degrees: tangents -1..1. The whole image: its corners.
    Rect whole{0, 0, 1000, 1000};
    CameraMap m = MapCamera(whole, 1000, 1000, -1.0f, 1.0f, 1.0f, -1.0f);
    Vec3 d = CameraRay(m, 0.0f, 0.0f);
    Near("top left x", d.x, -1.0f);
    Near("top left y", d.y, 1.0f);
    d = CameraRay(m, 0.5f, 0.5f);
    Near("middle x", d.x, 0.0f);
    Near("middle y", d.y, 0.0f);
    // The middle half of the image: tangents -0.5..0.5.
    Rect mid{250, 250, 500, 500};
    m = MapCamera(mid, 1000, 1000, -1.0f, 1.0f, 1.0f, -1.0f);
    Near("crop left", CameraRay(m, 0.0f, 0.5f).x, -0.5f);
    Near("crop bottom", CameraRay(m, 0.5f, 1.0f).y, -0.5f);
    // The projection view is the camera: each recorded pixel is the eye's own pixel.
    float uv[2];
    const bool hit = ProjectionUv(CameraRay(m, 0.25f, 0.75f), -1.0f, 1.0f, 1.0f, -1.0f, uv);
    Check("the camera's own view: inside", hit);
    Near("the camera's own view: u", uv[0], (250.0f + 0.25f * 500.0f) / 1000.0f);
    Near("the camera's own view: v", uv[1], (250.0f + 0.75f * 500.0f) / 1000.0f);
    // An asymmetric eye (the Quest's inner side narrower).
    m = MapCamera(Rect{0, 0, 2688, 2880}, 2688, 2880, -1.30f, 0.90f, 1.10f, -1.25f);
    Near("asym left edge", CameraRay(m, 0.0f, 0.0f).x, -1.30f);
    Near("asym right edge", CameraRay(m, 1.0f, 1.0f).x, 0.90f);
    // A view turned 10 degrees left of the camera: the middle ray is right of its middle.
    const float half = 0.5f * 10.0f * 3.14159265f / 180.0f;
    const Pose camera{};
    const Pose view{{0.0f, std::sin(half), 0.0f, std::cos(half)}, {}};
    const Quat toView = QMul(Conj(view.q), camera.q);
    const Vec3 inView = Rotate(toView, {0.0f, 0.0f, -1.0f});
    ProjectionUv(inView, -1.0f, 1.0f, 1.0f, -1.0f, uv);
    Near("a turned view: the camera's middle to its right", uv[0], 0.5f + 0.5f * std::tan(10.0f * 3.14159265f / 180.0f));
    Check("behind the view: nothing", !ProjectionUv({0.0f, 0.0f, 1.0f}, -1, 1, 1, -1, uv));
}

void TestQuad() {
    // A 1 x 0.5 m quad 2 m ahead, facing the camera.
    const Pose camera{};
    const Pose quad{{}, {0.0f, 0.0f, -2.0f}};
    Vec3 c, x, y, z;
    LayerFrame(camera, quad, &c, &x, &y, &z);
    float uv[2];
    Check("straight ahead hits it", QuadUv({0, 0, -1}, c, x, y, z, 1.0f, 0.5f, uv));
    Near("its middle u", uv[0], 0.5f);
    Near("its middle v", uv[1], 0.5f);
    Check("its top right corner", QuadUv({0.25f - 1e-4f, 0.125f - 1e-4f, -1}, c, x, y, z, 1.0f, 0.5f, uv));
    Near("top right u", uv[0], 1.0f, 1e-3f);
    Near("top right v (down from the top)", uv[1], 0.0f, 1e-3f);
    Check("past its edge: nothing", !QuadUv({0.3f, 0.0f, -1}, c, x, y, z, 1.0f, 0.5f, uv));
    Check("behind the camera: nothing", !QuadUv({0, 0, 1}, c, x, y, z, 1.0f, 0.5f, uv));
    // The camera turned 90 degrees left: the quad is now to its right.
    const float h = 0.5f * 3.14159265f * 0.5f;
    const Pose turned{{0.0f, std::sin(h), 0.0f, std::cos(h)}, {}};
    LayerFrame(turned, quad, &c, &x, &y, &z);
    Near("turned: the quad to the right", c.x, 2.0f, 1e-3f);
    Check("turned: a ray to the right hits it", QuadUv({1, 0, 0}, c, x, y, z, 1.0f, 0.5f, uv));
    // The camera 0.4 m right of the quad's middle: straight ahead lands near its right edge.
    const Pose moved{{}, {0.4f, 0.0f, 0.0f}};
    LayerFrame(moved, quad, &c, &x, &y, &z);
    Check("moved 0.4 m right: still on it", QuadUv({0, 0, -1}, c, x, y, z, 1.0f, 0.5f, uv));
    Near("moved: near its right edge", uv[0], 0.9f);
    // Its back face shows too.
    const Pose back{{0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -2.0f}};
    LayerFrame(camera, back, &c, &x, &y, &z);
    Check("the back face", QuadUv({0, 0, -1}, c, x, y, z, 1.0f, 0.5f, uv));
}

void TestCylinder() {
    // A 2 m cylinder round the camera, 90 degrees wide, aspect 2 (width 3.14 m, height 1.57 m).
    const float angle = 3.14159265f * 0.5f;
    const float radius = 2.0f;
    const float height = radius * angle / 2.0f;
    Vec3 c, x, y, z;
    LayerFrame(Pose{}, Pose{}, &c, &x, &y, &z);
    float uv[2];
    Check("from its axis, straight ahead", CylinderUv({0, 0, -1}, c, x, y, z, radius, angle, height, uv));
    Near("its middle u", uv[0], 0.5f);
    Near("its middle v", uv[1], 0.5f);
    const float edge = angle * 0.5f - 0.01f;
    Check("near its right end", CylinderUv({std::sin(edge), 0, -std::cos(edge)}, c, x, y, z, radius, angle, height, uv));
    Near("near its right end: u", uv[0], 1.0f, 0.01f);
    Check("past its end: nothing", !CylinderUv({1, 0, 0.2f}, c, x, y, z, radius, angle, height, uv));
    Check("behind: nothing", !CylinderUv({0, 0, 1}, c, x, y, z, radius, angle, height, uv));
    // Up to its top edge: y = height / 2 at the radius.
    Check("its top", CylinderUv({0, (height * 0.5f - 0.01f) / radius, -1}, c, x, y, z, radius, angle, height, uv));
    Near("its top: v", uv[1], 0.0f, 0.01f);
    // The camera 0.5 m forward of the axis: the arc ahead is nearer, straight ahead still its middle.
    LayerFrame(Pose{{}, {0.0f, 0.0f, -0.5f}}, Pose{}, &c, &x, &y, &z);
    Check("off the axis: straight ahead", CylinderUv({0, 0, -1}, c, x, y, z, radius, angle, height, uv));
    Near("off the axis: middle", uv[0], 0.5f);
}

void TestBlend() {
    Near("opaque: the layer alone", Blend(0.7f, 0.2f, 0.0f, Alpha::Opaque), 0.2f);
    Near("premultiplied half", Blend(1.0f, 0.25f, 0.5f, Alpha::Premultiplied), 0.75f);
    Near("unpremultiplied half", Blend(1.0f, 0.5f, 0.5f, Alpha::Unpremultiplied), 0.75f);
    Near("clear: what was under", Blend(0.3f, 0.0f, 0.0f, Alpha::Premultiplied), 0.3f);
}

void TestRepo() {
    const std::string hlsl = ReadRepo("shaders/xr_capture.hlsl");
    Check("shader: there", !hlsl.empty());
    int float4s = 0;
    const size_t cb = hlsl.find("cbuffer Constants");
    const size_t end = hlsl.find("};", cb);
    for (size_t at = hlsl.find("float4 ", cb); at != std::string::npos && at < end; at = hlsl.find("float4 ", at + 1)) {
        ++float4s;
    }
    Check("shader: 8 float4 constants (Constants is 32 floats)", float4s == 8);
    Check("shader: straight code (no discard, no loops)", hlsl.find("discard;") == std::string::npos &&
                                                             hlsl.find("for (") == std::string::npos &&
                                                             hlsl.find("while (") == std::string::npos);
    const std::string cmake = ReadRepo("CMakeLists.txt");
    Check("cmake: the shader is built", cmake.find(" xr_capture") != std::string::npos);
    Check("cmake: XrCapture.cpp in the mod", cmake.find("src/xr/XrCapture.cpp") != std::string::npos);
    const std::string head = ReadRepo("src/xr/HeadTracking.cpp");
    Check("hook: Init", head.find("xrcapture::Init(") != std::string::npos);
    Check("hook: BeginFrame", head.find("xrcapture::BeginFrame()") != std::string::npos);
    Check("hook: the eyes tapped", head.find("xrcapture::Tap(g_list, g_eyeSwapchain[") != std::string::npos);
    Check("hook: the HUD tapped", head.find("xrcapture::Tap(g_list, hudChain") != std::string::npos);
    Check("hook: QueueIdle after the frame's wait", head.find("xrcapture::QueueIdle()") != std::string::npos);
    const size_t endFrame = head.find("const XrResult endResult = xrEndFrame(g_session, &endInfo);");
    const size_t compose = head.find("xrcapture::Compose(");
    Check("hook: Compose right after xrEndFrame", endFrame != std::string::npos && compose > endFrame &&
                                                     compose - endFrame < 600);
    Check("hook: Shutdown", head.find("xrcapture::Shutdown()") != std::string::npos);
    for (const char* file : {"src/xr/MenuRealmLayer.cpp", "src/xr/MenuPanelLayer.cpp", "src/xr/DebugPanelLayer.cpp",
                             "src/xr/FadeSpinnerLayer.cpp", "src/xr/UiWindowLayer.cpp"}) {
        const std::string text = ReadRepo(file);
        Check(file, text.find("xrcapture::Tap(") != std::string::npos);
    }
    const std::string launcher = ReadRepo("src/launcher/LauncherCore.h");
    Check("launcher: a development switch", launcher.find("L\"xr_capture.txt\"") != std::string::npos);
    const std::string shipped = ReadRepo("src/core/ShippedDefaults.h");
    Check("shipped defaults: not shipped, and why", shipped.find("xr_capture") != std::string::npos &&
                                                       shipped.find("{L\"xr_capture.txt\"") == std::string::npos);
    const std::string uninstall = ReadRepo("tools/uninstall.ps1");
    Check("uninstall: takes it away", uninstall.find("'xr_capture.txt'") != std::string::npos);
    Check("docs: XR-CAPTURE.md", !ReadRepo("docs/XR-CAPTURE.md").empty());
    Check("recorder: tools/rec_xr.ps1", ReadRepo("tools/rec_xr.ps1").find("rawvideo") != std::string::npos);
}

}  // namespace

int main() {
    TestParse();
    TestPacer();
    TestRing();
    TestPlace();
    TestCamera();
    TestQuad();
    TestCylinder();
    TestBlend();
    TestRepo();
    std::printf("xr_capture_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
