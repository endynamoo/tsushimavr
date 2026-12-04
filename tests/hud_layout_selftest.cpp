// Offline checks for the HUD in VR (src/xr/HudLayout.h).
//
//   build\bin\hud_layout_selftest.exe

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "xr/HudLayout.h"

using namespace tsv::hud;

namespace {

int g_checks = 0;
int g_failures = 0;

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// Yaw (left positive) then pitch (up positive), as the quad's orientation is built.
void HeadAt(float yaw, float pitch, float q[4]) {
    Anchor a;
    a.yaw = yaw;
    a.pitch = pitch;
    Settings s;
    s.tilt = 0.0f;
    const float head[3] = {0, 0, 0};
    const Quad quad = Place(s, a, head, 1.0f, 1.0f);
    for (int i = 0; i < 4; ++i) q[i] = quad.orientation[i];
}

void TestParse() {
    const Settings d = Parse("");
    Near("parse: empty gives the distance", d.distance, Settings{}.distance);
    Near("parse: empty gives the size", d.size, Settings{}.size);
    const Settings s = Parse(
        "# the HUD\r\ndistance = 2\r\nsize=60\nBAND: 0.3 ; wide\nopacity 0.5\nkey=0.4\n"
        "reanchor=5\nthreshold=45\nsmooth=0.5\ntilt=-10\nfollow_pitch=0\nunknown=3\n");
    Near("parse: distance", s.distance, 2.0f);
    Near("parse: size", s.size, 60.0f);
    Near("parse: band", s.band, 0.3f);
    Near("parse: opacity", s.opacity, 0.5f);
    Near("parse: key", s.key, 0.4f);
    Near("parse: reanchor", s.reanchor, 5.0f);
    Near("parse: threshold", s.threshold, 45.0f);
    Near("parse: smooth", s.smooth, 0.5f);
    Near("parse: tilt", s.tilt, -10.0f);
    Check("parse: follow_pitch", !s.followPitch);
    Near("parse: scale multiplies the size", Parse("scale=0.5").size, Settings{}.size * 0.5f);
    const Settings bad = Parse("distance=100\nsize=1\nband=nan\nopacity=-3\n");
    Near("parse: distance clamped", bad.distance, 5.0f);
    Near("parse: size clamped", bad.size, 15.0f);
    Near("parse: NAN band is the least", bad.band, 0.05f);
    Near("parse: opacity clamped", bad.opacity, 0.1f);
}

void TestYawPitch() {
    for (float yaw : {0.0f, 0.5f, -1.2f, 2.9f}) {
        for (float pitch : {0.0f, 0.3f, -0.6f}) {
            float q[4];
            HeadAt(yaw, pitch, q);
            float y = 0, p = 0;
            YawPitch(q, &y, &p);
            Near("yaw from the quad's own orientation", WrapAngle(y - yaw), 0.0f);
            Near("pitch from the quad's own orientation", p, pitch);
        }
    }
    // Looking ahead: identity.
    const float identity[4] = {0, 0, 0, 1};
    float y = 1, p = 1;
    YawPitch(identity, &y, &p);
    Near("identity yaw", y, 0.0f);
    Near("identity pitch", p, 0.0f);
}

void TestPlace() {
    Settings s;
    s.tilt = 0.0f;
    s.distance = 2.0f;
    s.size = 90.0f;
    Anchor a;
    a.placed = true;
    const float head[3] = {1.0f, 1.6f, -0.5f};
    Quad q = Place(s, a, head, 1.0f, 0.5f);
    Near("place: ahead x", q.position[0], 1.0f);
    Near("place: ahead y", q.position[1], 1.6f);
    Near("place: ahead z", q.position[2], -2.5f);
    Near("place: width of 90 degrees at 2 m", q.width, 4.0f);
    Near("place: shape of the image", q.height, 2.0f);
    a.yaw = kPi * 0.5f;  // turned left: ahead is -X
    q = Place(s, a, head, 1.0f, 0.5f);
    Near("place: left x", q.position[0], -1.0f);
    Near("place: left z", q.position[2], -0.5f);
    s.tilt = -10.0f;
    a.yaw = 0.0f;
    q = Place(s, a, head, 1.0f, 0.5f);
    Near("place: tilted below", q.position[1], 1.6f - 2.0f * std::sin(10.0f * kDeg));
}

void TestAnchor() {
    Settings s = Valid(Settings{});
    Anchor a;
    a.Update(s, 0.3f, 0.1f, 0.016f);
    Near("anchor: first placed at the head", a.yaw, 0.3f);
    // A small look around: it stays, for as long as the head stays near.
    for (int i = 0; i < 600; ++i) a.Update(s, 0.3f + 5.0f * kDeg, 0.1f, 0.016f);
    Near("anchor: stays for a small look", a.yaw, 0.3f);
    Check("anchor: not gliding for a small look", !a.gliding);
    // Past the threshold: it glides at once, and arrives.
    const bool started = a.Update(s, 0.3f + 40.0f * kDeg, 0.1f, 0.016f);
    Check("anchor: a big turn starts a glide", started && a.gliding);
    for (int i = 0; i < 300; ++i) a.Update(s, 0.3f + 40.0f * kDeg, 0.1f, 0.016f);
    Near("anchor: arrives in front", a.yaw, 0.3f + 40.0f * kDeg, 1.0f * kDeg);
    Check("anchor: done gliding", !a.gliding);
    // Looking 15 degrees away (under the threshold) for longer than reanchor: it comes.
    const float side = 0.3f + 55.0f * kDeg;
    int frames = 0;
    while (!a.gliding && frames < 1000) {
        a.Update(s, side, 0.1f, 0.016f);
        ++frames;
    }
    Near("anchor: comes after reanchor seconds", frames * 0.016f, s.reanchor, 0.05f);
    // Across the back (yaw wraps): it goes the short way.
    Anchor w;
    w.Update(s, 3.0f, 0.0f, 0.016f);
    for (int i = 0; i < 300; ++i) w.Update(s, -3.0f, 0.0f, 0.016f);
    Near("anchor: wraps the short way", WrapAngle(w.yaw - (-3.0f)), 0.0f, 1.0f * kDeg);
    // Without pitch follow, it stays level.
    s.followPitch = false;
    Anchor l;
    l.Update(s, 0.0f, 0.5f, 0.016f);
    Near("anchor: level without follow_pitch", l.pitch, 0.0f);
    // A bad dt does no harm.
    l.Update(s, 0.0f, 0.0f, NAN);
    Check("anchor: NAN dt", l.yaw == l.yaw && l.pitch == l.pitch);
}

void TestBand() {
    Near("band: the edge is kept", BandAlpha(0.01f, 0.5f, 0.25f), 1.0f);
    Near("band: the middle is clear", BandAlpha(0.5f, 0.5f, 0.25f), 0.0f);
    Near("band: inside the band", BandAlpha(0.15f, 0.5f, 0.25f), 1.0f);
    Near("band: just past it", BandAlpha(0.26f, 0.5f, 0.25f), 0.0f);
    const float mid = BandAlpha(0.21875f, 0.5f, 0.25f);
    Near("band: half in the feather", mid, 0.5f);
}

void TestLayoutParse() {
    Check("layout: the parts by default", Parse("").layout == 1);
    Check("layout: 0 is the band", Parse("layout = 0").layout == 0);
    Check("layout: anything else is the parts", Parse("layout = 7").layout == 1);
    Near("spread: default", Parse("").spread, 1.0f);
    Near("spread: read", Parse("spread=1.5").spread, 1.5f);
    Near("spread: clamped", Parse("spread=9").spread, 2.0f);
    Near("rows: bottom by default", Parse("").bottom, -27.0f);
    Near("rows: top by default", Parse("").top, 2.0f);
    Near("rows: bottom read", Parse("bottom=-30").bottom, -30.0f);
    Near("rows: top read", Parse("top=-3").top, -3.0f);
    Near("rows: bottom never above the eyes", Parse("bottom=10").bottom, 0.0f);
    Near("mask: default", Parse("").mask, 0.03f);
    Near("mask: read", Parse("mask=0.1").mask, 0.1f);
    Near("key: on by default, for images with no copy from before the UI",
         Parse("").key, 0.6f);
    // The rows move the parts, not the band (its tilt still places that).
    Settings s = Valid(Settings{});
    Anchor a;
    a.placed = true;
    const float head[3] = {0, 0, 0};
    const Part& p = Parts()[0];
    Settings lower = s;
    lower.bottom = -35.0f;
    float y1 = 0, p1 = 0, y2 = 0, p2 = 0;
    YawPitch(PlacePart(s, a, head, 1.0f, 0.56f, p).orientation, &y1, &p1);
    YawPitch(PlacePart(lower, a, head, 1.0f, 0.56f, p).orientation, &y2, &p2);
    Near("rows: bottom moves the bottom parts", (p1 - p2) / kDeg, 8.0f, 1.0e-2f);
    Near("rows: and not the band", Place(lower, a, head, 1.0f, 0.56f).position[1],
         Place(s, a, head, 1.0f, 0.56f).position[1]);
}

// Only the HUD's own pixels (MaskPixel): what the UI pass changed.
void TestMask() {
    const float scene[3] = {0.30f, 0.45f, 0.20f};
    float out[3];
    // Untouched by the UI: clear.
    Near("mask: the scene alone is clear", MaskPixel(scene, scene, 0.03f, out), 0.0f);
    Near("mask: and adds nothing", out[0] + out[1] + out[2], 0.0f);
    // A tiny change (dithering, a compression's noise) is under the threshold.
    const float noise[3] = {0.31f, 0.45f, 0.20f};
    Near("mask: noise is clear", MaskPixel(noise, scene, 0.03f, out), 0.0f);
    // An opaque white HUD pixel: all of it, its own colour.
    const float white[3] = {1.0f, 1.0f, 1.0f};
    Near("mask: an opaque HUD pixel is kept", MaskPixel(white, scene, 0.03f, out), 1.0f);
    Near("mask: in its own colour", out[1], 1.0f);
    // White at half over the scene: kept, and its colour is the UI's part, not the scene's.
    float half[3];
    for (int i = 0; i < 3; ++i) half[i] = 0.5f * 1.0f + 0.5f * scene[i];
    const float a = MaskPixel(half, scene, 0.03f, out);
    Near("mask: a blended HUD pixel is kept", a, 1.0f);
    Near("mask: without the scene behind it (red)", out[0], half[0] - (1.0f - a) * scene[0]);
    // Bout 131 (subtitles on): the letterbox bars and the subtitles' dark boxes are drawn in
    // the UI pass; black over the scene is dropped, not shown as black rectangles.
    const float sky[3] = {0.8f, 0.85f, 0.9f};
    const float black[3] = {0.0f, 0.0f, 0.0f};
    Near("mask: a black letterbox bar over the sky is dropped", MaskPixel(black, sky, 0.03f, out),
         0.0f);
    Near("mask: and adds nothing", out[0] + out[1] + out[2], 0.0f);
    const float panel[3] = {0.1f, 0.1f, 0.1f};
    Near("mask: a near-black box is dropped", MaskPixel(panel, sky, 0.03f, out), 0.0f);
    // A subtitle box at 60 % over the sky: darker by 60 %, its own colour black: dropped.
    float box[3];
    for (int i = 0; i < 3; ++i) box[i] = 0.4f * sky[i];
    Near("mask: a translucent black box is dropped", MaskPixel(box, sky, 0.03f, out), 0.0f);
    // The subtitle's white text on that box: kept, white.
    Near("mask: the subtitle's text is kept", MaskPixel(white, sky, 0.03f, out), 1.0f);
    Near("mask: in white", out[0], 1.0f);
    // A grey HUD element (a light panel) is kept.
    const float grey[3] = {0.5f, 0.5f, 0.5f};
    Near("mask: a grey HUD element is kept", MaskPixel(grey, scene, 0.03f, out), 1.0f);
    // Never brighter than its alpha (premultiplied).
    const float rim[3] = {0.36f, 0.5f, 0.26f};
    const float ra = MaskPixel(rim, scene, 0.03f, out);
    Check("mask: a soft rim is partly kept", ra > 0.0f && ra < 1.0f);
    Check("mask: premultiplied", out[0] <= ra && out[1] <= ra && out[2] <= ra);
}

void TestParts() {
    const Part* parts = Parts();
    // Inside the image, and none in its middle (where the world is seen).
    for (int i = 0; i < kParts; ++i) {
        const Part& p = parts[i];
        Check("parts: inside the image",
              p.u0 >= 0.0f && p.v0 >= 0.0f && p.u1 <= 1.0f && p.v1 <= 1.0f && p.u0 < p.u1 &&
                  p.v0 < p.v1);
        Check("parts: not over the middle of the image",
              !(p.u0 < 0.5f && p.u1 > 0.5f && p.v0 < 0.5f && p.v1 > 0.5f));
        Check("parts: the image's bottom parts are in the row below", p.below == (p.v1 > 0.5f));
        const float row = PartPitch(Valid(Settings{}), p);
        // The owner, bout 126: lower. The bottom row 25 to 30 degrees below the line of sight,
        // the top row at most 5 above it.
        Check("parts: the bottom row well below the eyes",
              !p.below || (row <= -25.0f && row >= -31.0f));
        Check("parts: the top row near the eyes", p.below || (row >= -5.0f && row <= 5.0f));
        Check("parts: left ones on the left", p.u1 <= 0.5f ? p.yaw > 0.0f : p.yaw <= 0.0f);
    }
    // No two overlap in the image (each pixel belongs to one quad).
    for (int i = 0; i < kParts; ++i) {
        for (int j = i + 1; j < kParts; ++j) {
            const Part& a = parts[i];
            const Part& b = parts[j];
            const bool overlap = a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1;
            Check("parts: no two overlap", !overlap);
        }
    }

    Settings s = Valid(Settings{});
    s.tilt = 0.0f;
    Anchor a;
    a.placed = true;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const Quad band = Place(s, a, head, 1.0f, 0.5625f);
    for (int i = 0; i < kParts; ++i) {
        const Part& p = parts[i];
        const Quad q = PlacePart(s, a, head, 1.0f, 0.5625f, p);
        // At the HUD's distance, facing the eyes.
        const float d = std::sqrt((q.position[0] - head[0]) * (q.position[0] - head[0]) +
                                  (q.position[1] - head[1]) * (q.position[1] - head[1]) +
                                  (q.position[2] - head[2]) * (q.position[2] - head[2]));
        Near("parts: at the HUD's distance", d, s.distance);
        float yaw = 0, pitch = 0;
        YawPitch(q.orientation, &yaw, &pitch);
        Near("parts: facing the eyes (yaw)", yaw, p.yaw * kDeg);
        Near("parts: facing the eyes (pitch)", pitch, PartPitch(s, p) * kDeg);
        // As big as in the band's quad, to within its curve: the same text size.
        Near("parts: about as wide as in the band", q.width / band.width, p.u1 - p.u0, 0.02f);
        Near("parts: the image's shape kept", q.height / q.width,
             (p.v1 - p.v0) / (p.u1 - p.u0) * 0.5625f, 1.0e-3f);
    }
    // The spread moves them out, not bigger.
    Settings wide = s;
    wide.spread = 1.5f;
    const Quad q1 = PlacePart(s, a, head, 1.0f, 0.5625f, parts[0]);
    const Quad q2 = PlacePart(wide, a, head, 1.0f, 0.5625f, parts[0]);
    Near("spread: the same size", q2.width, q1.width);
    float y1 = 0, y2 = 0, p1 = 0, p2 = 0;
    YawPitch(q1.orientation, &y1, &p1);
    YawPitch(q2.orientation, &y2, &p2);
    Near("spread: further out", y2 / y1, 1.5f, 1.0e-3f);
    // They follow the anchor (the lazy follow is the band's).
    Anchor turned = a;
    turned.yaw = 1.0f;
    const Quad q3 = PlacePart(s, turned, head, 1.0f, 0.5625f, parts[0]);
    float y3 = 0, p3 = 0;
    YawPitch(q3.orientation, &y3, &p3);
    Near("parts: turn with the anchor", y3, 1.0f + parts[0].yaw * kDeg);

    // The soft rim: 1 inside, 0 at and past the edge.
    const Part& p = parts[0];
    Near("part alpha: inside", PartAlpha(0.15f, 0.85f, p, kPartFeather), 1.0f);
    Near("part alpha: at the edge", PartAlpha(p.u1, 0.85f, p, kPartFeather), 0.0f);
    Near("part alpha: outside", PartAlpha(0.5f, 0.5f, p, kPartFeather), 0.0f);
    Near("part alpha: half in the rim",
         PartAlpha(p.u1 - 0.5f * kPartFeather, 0.85f, p, kPartFeather), 0.5f);
}

// shaders/hud.hlsl has the same rectangles as Parts(): a change to one alone would show the
// game's world, or cut the HUD, at a part's edge.
void TestShaderRects() {
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    Check("shader: hud.hlsl is there", !text.empty());
    const Part* parts = Parts();
    for (int i = 0; i < kParts; ++i) {
        char rect[96];
        std::snprintf(rect, sizeof(rect), "float4(%.2f, %.2f, %.2f, %.2f)", parts[i].u0,
                      parts[i].v0, parts[i].u1, parts[i].v1);
        char label[160];
        std::snprintf(label, sizeof(label), "shader: has the %s part %s", parts[i].name, rect);
        Check(label, text.find(rect) != std::string::npos);
    }
    char feather[32];
    std::snprintf(feather, sizeof(feather), "smoothstep(0.0, %.3f,", kPartFeather);
    Check("shader: the same rim", text.find(feather) != std::string::npos);
    // The NVIDIA rule (render/ShaderSet.h): straight code.
    Check("shader: no loops", text.find("for (") == std::string::npos &&
                                  text.find("while") == std::string::npos);
    Check("shader: no branches", text.find("if (") == std::string::npos &&
                                     text.find(" ? ") == std::string::npos);
    Check("shader: no discard", text.find("discard;") == std::string::npos);
}

}  // namespace

int main() {
    TestParse();
    TestYawPitch();
    TestPlace();
    TestAnchor();
    TestBand();
    TestLayoutParse();
    TestParts();
    TestShaderRects();
    TestMask();
    std::printf("hud_layout_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
