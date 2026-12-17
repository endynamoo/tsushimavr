// Offline checks for the HUD in VR (src/xr/HudLayout.h).
//
//   build\bin\hud_layout_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <initializer_list>
#include <string>
#include <vector>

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
    Check("layout: 1 is the parts", Parse("layout = 1").layout == 1);
    Check("layout: 2 is the single quad", Parse("layout = 2").layout == kLayoutSingle);
    Check("layout: anything past 2 is the single quad", Parse("layout = 7").layout == kLayoutSingle);
    Check("layout: anything else is the parts", Parse("layout = 0.5").layout == 1);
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
        const float yaw = PartYaw(Valid(Settings{}), p);
        Check("parts: left ones on the left", p.u1 <= 0.5f ? yaw > 0.0f : yaw <= 0.0f);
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
        Near("parts: facing the eyes (yaw)", yaw, PartYaw(s, p) * kDeg);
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
    Near("parts: turn with the anchor", y3, 1.0f + PartYaw(s, parts[0]) * kDeg);

    // The bottom row lines up as in the image (bout 153: the area's name broke at the seams):
    // the subtitles' quad meets each bottom corner edge to edge, and sits as far under the
    // corners' middle as in the image.
    const Part& left = parts[0];
    const Part& right = parts[1];
    const Part& middle = parts[4];
    const float halfLeft = 0.5f * (left.u1 - left.u0) * s.size;
    const float halfMiddle = 0.5f * (middle.u1 - middle.u0) * s.size;
    Near("row: left corner meets the subtitles",
         PartYaw(s, left) - halfLeft - (PartYaw(s, middle) + halfMiddle), 0.0f);
    const float halfRight = 0.5f * (right.u1 - right.u0) * s.size;
    Near("row: right corner meets the subtitles",
         (PartYaw(s, middle) - halfMiddle) - (PartYaw(s, right) + halfRight), 0.0f);
    Near("row: the default corners at 15.6 degrees", PartYaw(s, left), 0.34f * 46.0f);
    // A line of text across the row at v = 0.9: the same pitch in the corner and the middle.
    const float cornerTop = PartPitch(s, left) + 0.5f * (left.v1 - left.v0) * s.size * 0.5625f;
    const float middleTop =
        PartPitch(s, middle) + 0.5f * (middle.v1 - middle.v0) * s.size * 0.5625f;
    Near("row: the subtitles' top edge where it is in the corners",
         cornerTop - middleTop, (middle.v0 - left.v0) * s.size * 0.5625f);
    Near("row: the bottom edges meet", (PartPitch(s, left) - 0.5f * (left.v1 - left.v0) * s.size * 0.5625f) -
                                       (PartPitch(s, middle) - 0.5f * (middle.v1 - middle.v0) * s.size * 0.5625f),
         0.0f);

    // The soft rim: 1 inside, 0 at and past the edge.
    const Part& p = parts[0];
    Near("part alpha: inside", PartAlpha(0.15f, 0.85f, p, kPartFeather), 1.0f);
    Near("part alpha: at the edge", PartAlpha(p.u1, 0.85f, p, kPartFeather), 0.0f);
    Near("part alpha: outside", PartAlpha(0.5f, 0.5f, p, kPartFeather), 0.0f);
    Near("part alpha: half in the rim",
         PartAlpha(p.u1 - 0.5f * kPartFeather, 0.85f, p, kPartFeather), 0.5f);
}

// A wash over the image in the UI pass (FitWash: the area banner of 2026-12-04, the red of a hit
// in bout 202). A scene with some spread at the probes (WashProbes(), in its order).
void ProbeScene(float (*pre)[3]) {
    for (int p = 0; p < kWashProbes; ++p) {
        const float t = static_cast<float>(p) / static_cast<float>(kWashProbes - 1);
        pre[p][0] = 0.15f + 0.7f * t;
        pre[p][1] = 0.85f - 0.6f * t;
        pre[p][2] = 0.3f + 0.4f * static_cast<float>(p % 3) / 2.0f;
    }
}

// The hit of bout 202: red, stronger towards the edges (and the top) than in the middle.
const float kHitRed[3] = {0.75f, 0.04f, 0.08f};
float HitStrength(float u, float v, float middle) {
    const float e = std::fmax(std::fabs(u - 0.5f), std::fabs(v - 0.5f)) * 2.0f;
    return Clamp(middle + 0.55f * e * e + (v < 0.5f ? 0.1f * (0.5f - v) : 0.0f), 0.0f, 1.0f);
}
void Washed(const float pre[3], const float c[3], float a, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = pre[k] + a * (c[k] - pre[k]);
}

void TestWash() {
    const WashProbe* probes = WashProbes();
    Check("wash: 36 probes", kWashProbes == 36);
    // The middle's probes are in no part (the edge rows are at the image's very edge, which the
    // HUD keeps clear: no HUD within 1.5 % of it in bout 202's frames), and none is at the very
    // middle (the bow's reticle).
    Check("wash: the middle's probes are in no part", [&] {
        for (int p = 0; p < 16; ++p)
            for (int i = 0; i < kParts; ++i)
                if (PartAlpha(probes[p].u, probes[p].v, Parts()[i], 0.0f) > 0.0f) return false;
        return true;
    }());
    bool offMiddle = true;
    for (int p = 0; p < kWashProbes; ++p)
        offMiddle = offMiddle && !(std::fabs(probes[p].u - 0.5f) < 0.03f && std::fabs(probes[p].v - 0.5f) < 0.03f);
    Check("wash: none at the very middle", offMiddle);

    float pre[kWashProbes][3], post[kWashProbes][3];
    ProbeScene(pre);
    const float m = 0.03f;
    const float scene[3] = {0.4f, 0.5f, 0.6f}, white[3] = {1.0f, 1.0f, 1.0f};
    float out[3], ref[3];

    // No wash: the mask is MaskPixel's.
    for (int p = 0; p < kWashProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = pre[p][c];
    const Wash none = FitWash(post, pre, m);
    Near("wash: none, not full", none.full, 0.0f);
    Near("wash: none, keeps the quads", WashKeep(none), 1.0f);
    Near("wash: none, the HUD as before", MaskPixelWash(white, scene, m, none, 0.1f, 0.9f, out),
         MaskPixel(white, scene, m, ref));
    Near("wash: none, the scene clear", MaskPixelWash(scene, scene, m, none, 0.1f, 0.9f, out), 0.0f);

    // A few markers in the middle (3 of 16: an enemy's marker, the reticle): no wash.
    for (int p : {1, 6, 11}) post[p][0] = post[p][1] = post[p][2] = 1.0f;
    const Wash markers = FitWash(post, pre, m);
    Near("wash: markers are none", markers.full, 0.0f);
    Near("wash: markers keep the quads", WashKeep(markers), 1.0f);

    // A grey veil at 50 % over the whole image (the banner's backdrop).
    for (int p = 0; p < kWashProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = 0.5f * pre[p][c] + 0.5f * 0.35f;
    const Wash veil = FitWash(post, pre, m);
    Near("wash: a veil is full", veil.full, 1.0f);
    Near("wash: a veil's colour", veil.colour[1], 0.35f, 0.01f);
    Near("wash: a veil's strength", veil.strength[20], 0.5f, 0.01f);
    Near("wash: a veil fits", veil.fit, 1.0f);
    float veiled[3];
    for (int c = 0; c < 3; ++c) veiled[c] = 0.5f * scene[c] + 0.175f;
    Check("wash: without the fix the veil is HUD", MaskPixel(veiled, scene, m, ref) > 0.5f);
    Near("wash: the veil itself is clear", MaskPixelWash(veiled, scene, m, veil, 0.1f, 0.9f, out), 0.0f);
    Near("wash: the HUD over the veil stays", MaskPixelWash(white, scene, m, veil, 0.1f, 0.9f, out), 1.0f);
    Check("wash: premultiplied", out[0] <= 1.0f && out[1] <= 1.0f && out[2] <= 1.0f);

    // A fade to black.
    for (int p = 0; p < kWashProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = 0.3f * pre[p][c];
    const Wash fade = FitWash(post, pre, m);
    Near("wash: a fade is full", fade.full, 1.0f);
    Near("wash: a fade fits", fade.fit, 1.0f);
    Near("wash: a fade is towards black", fade.colour[0], 0.0f, 0.02f);
    float faded[3];
    for (int c = 0; c < 3; ++c) faded[c] = 0.3f * scene[c];
    Near("wash: the faded scene is clear", MaskPixelWash(faded, scene, m, fade, 0.9f, 0.1f, out), 0.0f);

    // Bout 202: Jin hit. Red over everything, stronger at the edges and the top.
    for (int p = 0; p < kWashProbes; ++p)
        Washed(pre[p], kHitRed, HitStrength(probes[p].u, probes[p].v, 0.3f), post[p]);
    const Wash hit = FitWash(post, pre, m);
    Near("hit: a wash", hit.full, 1.0f);
    Near("hit: it fits", hit.fit, 1.0f);
    Near("hit: its colour (red)", hit.colour[0], kHitRed[0], 0.02f);
    Near("hit: its colour (green)", hit.colour[1], kHitRed[1], 0.02f);
    Near("hit: the top's strength", hit.strength[19], HitStrength(0.5f, kEdgeNear, 0.3f), 0.04f);
    // The scene under it, at each part's middle and corners: clear, or nearly (the strength
    // between the probes is theirs, blended).
    const float at[][2] = {{0.10f, 0.85f}, {0.03f, 0.97f}, {0.90f, 0.85f}, {0.97f, 0.97f},
                           {0.10f, 0.10f}, {0.03f, 0.03f}, {0.90f, 0.12f}, {0.50f, 0.90f},
                           {0.25f, 0.70f}, {0.50f, 0.60f}};
    float worst = 0.0f, before = 1.0f;
    for (const auto& uv : at) {
        float red[3];
        Washed(scene, kHitRed, HitStrength(uv[0], uv[1], 0.3f), red);
        worst = std::fmax(worst, MaskPixelWash(red, scene, m, hit, uv[0], uv[1], out));
        before = std::fmin(before, MaskPixel(red, scene, m, ref));
    }
    Check("hit: without the fix, the red is HUD on every part", before > 0.9f);
    Check("hit: the red is (nearly) clear on the parts", worst < 0.15f);
    if (!(worst < 0.15f)) std::printf("  hit: worst alpha %.3f\n", worst);
    // The HUD over it stays: white text, and the red health bar.
    float text[3];
    Washed(scene, kHitRed, HitStrength(0.1f, 0.95f, 0.3f), text);
    for (int c = 0; c < 3; ++c) text[c] = 0.1f * text[c] + 0.9f;
    Check("hit: white text over the red stays", MaskPixelWash(text, scene, m, hit, 0.1f, 0.95f, out) > 0.9f);

    // The fade's tail (72.25 s): the middle clear again, the edges still red.
    for (int p = 0; p < kWashProbes; ++p) {
        const float a = probes[p].group == 0 ? 0.0f : 0.45f;
        Washed(pre[p], kHitRed, a, post[p]);
    }
    const Wash tail = FitWash(post, pre, m);
    Near("tail: the middle is clear", tail.cover[0], 0.0f);
    Near("tail: still a wash (the edges)", tail.full, 1.0f);
    float edge[3];
    Washed(scene, kHitRed, 0.45f, edge);
    Check("tail: without the fix the edge is HUD", MaskPixel(edge, scene, m, ref) > 0.9f);
    Check("tail: the edge's red is (nearly) clear", MaskPixelWash(edge, scene, m, tail, 0.05f, 0.95f, out) < 0.2f);
    // Only the top still red: that group alone is a wash.
    for (int p = 0; p < kWashProbes; ++p) {
        const float a = probes[p].group == 1 ? 0.3f : 0.0f;
        Washed(pre[p], kHitRed, a, post[p]);
    }
    const Wash top = FitWash(post, pre, m);
    Near("top: the top alone is a wash", top.full, 1.0f);
    float topRed[3];
    Washed(scene, kHitRed, 0.3f, topRed);
    Check("top: the red at the top is (nearly) clear", MaskPixelWash(topRed, scene, m, top, 0.1f, 0.03f, out) < 0.2f);
    Check("top: the bottom keeps its HUD", MaskPixelWash(white, scene, m, top, 0.1f, 0.95f, out) > 0.9f);
    // The red health bar is the wash's colour: kept where the wash is not.
    const float bar[3] = {0.69f, 0.13f, 0.22f};
    Check("top: the red health bar at the bottom stays", MaskPixelWash(bar, scene, m, top, 0.1f, 0.976f, out) > 0.8f);
    // The pixel's own strength, within the tolerance of the probes'.
    Near("strength: its own (c from the top's 7 probes)", PixelStrength(top, 0.3f, topRed, scene), 0.3f, 0.08f);
    Near("strength: no more than the tolerance over", PixelStrength(top, 0.0f, bar, scene), kWashTolerance);
    Near("strength: white points away from the red", PixelStrength(top, 0.3f, white, scene), 0.3f - kWashTolerance);

    // An even scene (fog, night): every line is one, c leans on where they went.
    float flat[kWashProbes][3];
    for (int p = 0; p < kWashProbes; ++p)
        for (int c = 0; c < 3; ++c) {
            flat[p][c] = 0.2f;
            post[p][c] = 0.45f;
        }
    const Wash even = FitWash(post, flat, m);
    Near("even: full", even.full, 1.0f);
    Near("even: fits", even.fit, 1.0f);
    const float fog[3] = {0.2f, 0.2f, 0.2f}, fogged[3] = {0.45f, 0.45f, 0.45f};
    Near("even: the fogged scene is clear", MaskPixelWash(fogged, fog, m, even, 0.1f, 0.9f, out), 0.0f);

    // A layer that is no wash (a picture): the quads are empty while it is up.
    for (int p = 0; p < kWashProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = ((p + c) % 2) ? 0.95f : 0.05f;
    const Wash picture = FitWash(post, pre, m);
    Near("picture: full", picture.full, 1.0f);
    Near("picture: no wash fits", picture.fit, 0.0f);
    Near("picture: empties the quads", WashKeep(picture), 0.0f);
    Near("picture: nothing", MaskPixelWash(white, scene, m, picture, 0.1f, 0.9f, out), 0.0f);
    Check("picture: nothing, premultiplied", out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);

    // The strength between probes is theirs: at a probe, its own.
    Near("strength: at a probe, its own", WashStrength(hit, probes[5].u, probes[5].v),
         hit.strength[5], 0.05f);

    // Solve3.
    const float mm[9] = {2, 1, 0, 1, 3, 1, 0, 1, 4};
    const float rr[3] = {3, 5, 5};
    float x[3] = {};
    Check("solve: solves", Solve3(mm, rr, x));
    Near("solve: x", x[0], 1.0f);
    Near("solve: y", x[1], 1.0f);
    Near("solve: z", x[2], 1.0f);
    const float singular[9] = {1, 2, 3, 2, 4, 6, 1, 1, 1};
    Check("solve: a singular matrix is refused", !Solve3(singular, rr, x));

    // hud.txt: on by default, full_layer = 0 turns it off.
    Check("wash: on by default", Parse("").fullLayer);
    Check("wash: full_layer = 0", !Parse("full_layer = 0").fullLayer);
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
    // The prompt line, by its share.
    {
        const Part& line = PromptPart();
        char rect[96];
        std::snprintf(rect, sizeof(rect), "float4(%.2f, %.2f, %.2f, %.2f)) * prompt", line.u0,
                      line.v0, line.u1, line.v1);
        Check("shader: has the prompt line", text.find(rect) != std::string::npos);
    }
    // The same probes as WashProbes(), in its order, and FitWash's numbers.
    const WashProbe* probes = WashProbes();
    for (int p = 0; p < kWashProbes; ++p) {
        char probe[64];
        std::snprintf(probe, sizeof(probe), "#define P%d float2(%.*f, %.*f)", p,
                      probes[p].u == 0.015f || probes[p].u == 0.985f ? 3 : 2, probes[p].u,
                      probes[p].v == 0.015f || probes[p].v == 0.985f ? 3 : 2, probes[p].v);
        char label[96];
        std::snprintf(label, sizeof(label), "shader: has the probe %s", probe);
        Check(label, text.find(probe) != std::string::npos);
        char gather[48];
        std::snprintf(gather, sizeof(gather), "Gather(P%d, t, %s", p,
                      probes[p].group == 0   ? "MID, 0.0"
                      : probes[p].group == 1 ? "TOP, 0.0"
                      : probes[p].group == 2 ? "LOW, 0.0"
                      : probes[p].group == 3 ? "LEFT, 0.0"
                                             : "NONE, 1.0");
        std::snprintf(label, sizeof(label), "shader: gathers %s", gather);
        Check(label, text.find(gather) != std::string::npos);
        char strength[48];
        std::snprintf(strength, sizeof(strength), "Strength(P%d, colour, t, e)", p);
        Check("shader: each probe's strength", text.find(strength) != std::string::npos);
        char weigh[48];
        std::snprintf(weigh, sizeof(weigh), "Weigh(uv, P%d, input.a%d.%c, sum)", p, p / 4, "xyzw"[p % 4]);
        Check("shader: each probe weighed", text.find(weigh) != std::string::npos);
    }
    char cover[96];
    std::snprintf(cover, sizeof(cover), "smoothstep(%.2f, %.2f, s.cover / float4(%d.0, %d.0, %d.0, %d.0))",
                  kLayerCover, kLayerCoverFull, kLayerSide * kLayerSide, kEdgeRow, kEdgeRow, kEdgeSide);
    Check("shader: the same cover", text.find(cover) != std::string::npos);
    std::snprintf(cover, sizeof(cover), "smoothstep(%.2f, %.2f, s.right / %d.0)", kLayerCover,
                  kLayerCoverFull, kEdgeSide);
    Check("shader: the same cover on the right", text.find(cover) != std::string::npos);
    char ridge[64];
    std::snprintf(ridge, sizeof(ridge), "float ridge = %.2f * s.weights", kWashRidge);
    Check("shader: the same ridge", text.find(ridge) != std::string::npos);
    char near[96];
    std::snprintf(near, sizeof(near), "(uv - at) * float2(1.0, %.4f);", kWashAspect);
    Check("shader: the same aspect", text.find(near) != std::string::npos);
    std::snprintf(near, sizeof(near), "1.0 / (dot(d, d) + %.4f);", kWashNear);
    Check("shader: the same nearness", text.find(near) != std::string::npos);
    char tolerance[96];
    std::snprintf(tolerance, sizeof(tolerance), "clamp(went, sum.x / sum.y - %.2f, sum.x / sum.y + %.2f)",
                  kWashTolerance, kWashTolerance);
    Check("shader: the same tolerance", text.find(tolerance) != std::string::npos);
    // The probes in the vertex shader: the same for every pixel, not interpolated.
    Check("shader: the wash is not interpolated",
          text.find("nointerpolation float4 wash") != std::string::npos);
    // The NVIDIA rule (render/ShaderSet.h): straight code.
    Check("shader: no loops", text.find("for (") == std::string::npos &&
                                  text.find("while (") == std::string::npos);
    Check("shader: no branches", text.find("if (") == std::string::npos &&
                                     text.find(" ? ") == std::string::npos);
    Check("shader: no discard", text.find("discard;") == std::string::npos);
}

// The pop-ups and the banner at the right (the owner, bout 257).
void TestPopups() {
    const Settings d = Valid(Settings{});
    Near("popups: popup_scale 0.25 by default", d.popupScale, 0.25f);
    Near("popups: banner_scale 0.25 by default", d.bannerScale, 0.25f);
    Near("popups: banner_yaw 18 by default", d.bannerYaw, 18.0f);
    Near("popups: popup_min 40 by default", d.popupMin, 40.0f);
    const Settings w = Parse("popup_scale = 0.5\nbanner_scale 0.3\nbanner_yaw 25\npopup_min 10");
    Near("popups: popup_scale read", w.popupScale, 0.5f);
    Near("popups: banner_scale read", w.bannerScale, 0.3f);
    Near("popups: banner_yaw read", w.bannerYaw, 25.0f);
    Near("popups: popup_min read", w.popupMin, 10.0f);
    const Settings c = Parse("popup_scale 7\nbanner_scale -1\nbanner_yaw 400\npopup_min -5");
    Check("popups: clamped", c.popupScale == 1.0f && c.bannerScale == 0.0f &&
                                 c.bannerYaw == 60.0f && c.popupMin == 0.0f);

    // The sizes: 2 atan(tanH); scale times it, at least popup_min, at most the image.
    Near("popups: the eyes' image 90 degrees at tanH 1", ImageDegrees(1.0f), 90.0f, 1.0e-2f);
    Near("popups: a quarter of the eyes", PopupDegrees(0.25f, 1.0f, 0.0f), 22.5f, 1.0e-2f);
    Near("popups: never under popup_min", PopupDegrees(0.25f, 1.0f, 40.0f), 40.0f);
    Near("popups: never over the eyes", PopupDegrees(1.0f, 1.0f, 120.0f), 90.0f, 1.0e-2f);
    Check("popups: smaller than in the eyes by default",
          PopupDegrees(d.popupScale, 1.3f, d.popupMin) < 0.5f * ImageDegrees(1.3f));

    // The regions: in the image, clear of each other, the parts and the prompt line; holding
    // what bout 257 showed.
    const Part& b = BannerPart();
    const Part& p = PopupPart();
    Check("banner: holds EXPLORING TSUSHIMA (u 0.664-1.00, v 0.52-0.70)",
          b.u0 <= 0.664f && b.u1 >= 1.0f && b.v0 <= 0.52f && b.v1 >= 0.70f);
    Check("banner: holds the bow's names (v 0.672-0.715)", b.v0 <= 0.672f && b.v1 >= 0.715f);
    Check("popups: hold the area's name (u 0.39-0.61, v 0.22-0.27)",
          p.u0 <= 0.39f && p.u1 >= 0.61f && p.v0 <= 0.22f && p.v1 >= 0.27f);
    const auto overlap = [](const Part& a, const Part& q) {
        return a.u0 < q.u1 && q.u0 < a.u1 && a.v0 < q.v1 && q.v0 < a.v1;
    };
    bool clear = !overlap(b, p) && !overlap(b, PromptPart()) && !overlap(p, PromptPart());
    for (int i = 0; i < kParts; ++i)
        clear = clear && !overlap(b, Parts()[i]) && !overlap(p, Parts()[i]);
    Check("popups: no overlap with any other quad", clear);
    const WashProbe* probes = WashProbes();
    bool probesClear = true;
    for (int k = 0; k < 16; ++k)
        probesClear = probesClear && PartAlpha(probes[k].u, probes[k].v, b, 0.0f) <= 0.0f &&
                      PartAlpha(probes[k].u, probes[k].v, p, 0.0f) <= 0.0f;
    Check("popups: the middle's wash probes are in neither", probesClear);

    // Placement: the banner banner_yaw right of the anchor, the pop-ups where they are in the
    // image, shrunk towards the anchor; both at the HUD's distance, facing the eyes.
    Settings s = d;
    Anchor a;
    a.placed = true;
    a.yaw = 0.3f;
    a.pitch = -0.1f;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float tanH = 1.3f, tanV = 1.3f * 0.5625f;
    const float deg = PopupDegrees(s.bannerScale, tanH, s.popupMin);
    const Quad qb = PlacePopup(s, a, head, tanH, tanV, b, deg, s.bannerYaw);
    float yaw = 0, pitch = 0;
    YawPitch(qb.orientation, &yaw, &pitch);
    Near("banner: banner_yaw to the right", yaw, a.yaw - s.bannerYaw * kDeg);
    Check("banner: near the eyes' level", std::fabs(pitch - a.pitch) < 3.0f * kDeg);
    const float dist = std::sqrt((qb.position[0] - head[0]) * (qb.position[0] - head[0]) +
                                 (qb.position[1] - head[1]) * (qb.position[1] - head[1]) +
                                 (qb.position[2] - head[2]) * (qb.position[2] - head[2]));
    Near("banner: at the HUD's distance", dist, s.distance);
    Near("banner: its width", qb.width, 2.0f * s.distance * std::tan(0.5f * (b.u1 - b.u0) * deg * kDeg));
    Near("banner: the image's shape kept", qb.height / qb.width,
         (b.v1 - b.v0) / (b.u1 - b.u0) * ImageAspect(tanH, tanV));
    // Its text (EXPLORING TSUSHIMA, 0.13 of the image) at least 4 degrees wide: readable.
    Check("banner: its title readable", 0.13f * deg >= 4.0f);
    // Well inside the view: its right edge within 30 degrees of the middle.
    Check("banner: brought in from the edge", s.bannerYaw + 0.5f * (b.u1 - b.u0) * deg <= 30.0f);
    const Quad qp = PlacePopup(s, a, head, tanH, tanV, p, deg, -1.0f);
    YawPitch(qp.orientation, &yaw, &pitch);
    Near("popups: straight ahead", yaw, a.yaw);
    Near("popups: above, as in the image, shrunk",
         pitch, a.pitch + (0.5f - 0.5f * (p.v0 + p.v1)) * deg * ImageAspect(tanH, tanV) * kDeg);
    Check("popups: above the eyes", pitch > a.pitch);
    Near("popups: half as wide at twice smaller",
         PlacePopup(s, a, head, tanH, tanV, p, 20.0f, -1.0f).width /
             PlacePopup(s, a, head, tanH, tanV, p, 40.0f, -1.0f).width,
         0.5f, 0.01f);

    // shaders/hud.hlsl: the same rectangles, switched by extra.y and extra.z.
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    char rect[128];
    std::snprintf(rect, sizeof(rect), "float4(%.2f, %.2f, %.2f, %.2f)) * saturate(extra.y)", b.u0,
                  b.v0, b.u1, b.v1);
    Check("shader: has the banner", text.find(rect) != std::string::npos);
    std::snprintf(rect, sizeof(rect), "float4(%.2f, %.2f, %.2f, %.2f)) * saturate(extra.z)", p.u0,
                  p.v0, p.u1, p.v1);
    Check("shader: has the pop-ups", text.find(rect) != std::string::npos);
    Check("quads: room for all", kMostQuads == kParts + 4);
}

// Whole or not at all (the owner, bout 258: "now it's cut two ways").
void TestWhole() {
    // Boxes of UI (u0, v0 to u1, v1) in the image.
    struct Box {
        float u0, v0, u1, v1;
    };
    const auto image = [](std::initializer_list<Box> boxes) {
        return [boxes = std::vector<Box>(boxes)](float u, float v) {
            for (const Box& b : boxes)
                if (u >= b.u0 && u <= b.u1 && v >= b.v0 && v <= b.v1) return 1.0f;
            return 0.0f;
        };
    };
    Check("whole: nothing on screen, all on their quads", Whole(image({})) == kWholeAll);
    // Bout 258's new-item card (2560 x 1440, 17:47:47): the diamond, the arrows' lines (2 px),
    // the rules, the name, "Press (>) to view": all of it in the eyes, nothing on the quads.
    const float line = 2.0f / 1440.0f;
    const auto card = image({{0.42f, 0.24f, 0.58f, 0.53f},
                             {0.16f, 0.385f, 0.37f, 0.385f + line},
                             {0.62f, 0.385f, 0.84f, 0.385f + line},
                             {0.295f, 0.62f, 0.705f, 0.62f + line},
                             {0.37f, 0.64f, 0.63f, 0.67f},
                             {0.295f, 0.81f, 0.705f, 0.81f + line},
                             {0.45f, 0.90f, 0.55f, 0.92f}});
    Check("whole: the card stays whole in the eyes (no banner, pop-ups, subtitles or corners)",
          Whole(card) == 0);
    // Bout 257's banner, the bow's names and the area's name: whole on their quads.
    Check("whole: EXPLORING TSUSHIMA stays on its quad",
          Whole(image({{0.664f, 0.52f, 1.0f, 0.70f}, {0.70f, 0.672f, 0.95f, 0.715f}})) ==
              kWholeAll);
    Check("whole: the area's name stays on its quad",
          Whole(image({{0.39f, 0.22f, 0.61f, 0.27f}})) == kWholeAll);
    // The HUD itself, a long subtitle line, a prompt in the world: nothing crosses.
    Check("whole: the HUD, a subtitle line and a prompt stay as they were",
          Whole(image({{0.02f, 0.80f, 0.30f, 0.97f}, {0.70f, 0.75f, 0.98f, 0.97f},
                       {0.20f, 0.87f, 0.80f, 0.90f}, {0.40f, 0.55f, 0.60f, 0.60f}})) ==
              kWholeAll);
    // The card's diamond alone (a bright scene hides its arrows), or a dim diamond's tip with
    // its arrow: still a card.
    Check("whole: the diamond alone is a card", Whole(image({{0.45f, 0.24f, 0.55f, 0.53f}})) == 0);
    Check("whole: a thin crossing of both regions is a card",
          Whole(image({{0.49f, 0.30f, 0.51f, 0.34f}, {0.62f, 0.385f, 0.84f, 0.395f}})) == 0);
    // Text across the banner's edge: the banner in the eyes, the rest as it was.
    Check("whole: text across the banner's edge keeps the banner whole in the eyes",
          Whole(image({{0.55f, 0.50f, 0.80f, 0.53f}})) == (kWholeAll & ~kWholeBanner));
    // A small prompt across the pop-ups' bottom: the pop-ups in the eyes, not a card.
    Check("whole: a small prompt across the pop-ups' edge is not a card",
          Whole(image({{0.48f, 0.30f, 0.52f, 0.34f}})) == (kWholeAll & ~kWholePopup));
    // Beside an edge, not across it: nothing changes.
    Check("whole: UI beside the banner's edge only",
          Whole(image({{0.55f, 0.40f, 0.645f, 0.45f}, {0.656f, 0.50f, 0.70f, 0.55f}})) ==
              kWholeAll);

    // shaders/hud.hlsl: the same seams and gap, the same card, each region switched by them.
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    char buf[200];
    std::snprintf(buf, sizeof(buf), "#define GAP %.3f", kSeamGap);
    Check("shader: the same gap", text.find(buf) != std::string::npos);
    const Seam* seams = Seams();
    for (int i = 0; i < kSeams; ++i) {
        const Seam& s = seams[i];
        bool all = true;
        for (int k = 0; k < s.samples; k += 16) {
            std::snprintf(buf, sizeof(buf),
                          "seam.%c += Edge16(float4(%.1f, %.3f, %.3f, %.5f), %d.0,",
                          s.banner ? 'x' : 'y', s.vertical ? 1.0f : 0.0f, s.at, s.from,
                          (s.to - s.from) / static_cast<float>(s.samples), k);
            all = all && text.find(buf) != std::string::npos;
        }
        std::snprintf(buf, sizeof(buf), "shader: the seam %s", s.name);
        Check(buf, all);
    }
    std::snprintf(buf, sizeof(buf),
                  "float card = max(max(step(%.1f, seam.y), now.x * now.y), heldCard) * on;",
                  kCardCrossings);
    Check("shader: the same card", text.find(buf) != std::string::npos);
    Check("shader: the banner by whole.x",
          text.find("saturate(extra.y) * whole.x") != std::string::npos);
    Check("shader: the pop-ups by whole.y",
          text.find("saturate(extra.z) * whole.y") != std::string::npos);
    Check("shader: the subtitles and the bottom corners by whole.z, .w",
          text.find("float4(0.32, 0.80, 0.68, 1.00)) * whole.z * whole.w") != std::string::npos &&
              text.find("float4(0.00, 0.66, 0.32, 1.00)) * whole.z") != std::string::npos &&
              text.find("float4(0.68, 0.72, 1.00, 1.00)) * whole.w") != std::string::npos);
}

// Held, not frame by frame (the owner, bout 266: "it flickers back and forth really fast").
void TestHold() {
    const Settings d = Parse("");
    Check("hold: defaults card_scale 0.55, card_hold 1 s, card_frames 2",
          d.cardScale == 0.55f && d.cardHold == 1.0f && d.cardFrames == 2);
    const Settings t = Parse("card_scale = 0.4\ncard_hold = 2.5\ncard_frames = 3\n");
    Check("hold: hud.txt's words", t.cardScale == 0.4f && t.cardHold == 2.5f && t.cardFrames == 3);
    const Settings c = Parse("card_scale = 7\ncard_hold = -1\ncard_frames = 0\n");
    Check("hold: clamped", c.cardScale == 1.0f && c.cardHold == 0.0f && c.cardFrames == 1);
    Check("hold: card_scale 0 leaves the card in the eyes", Parse("card_scale = 0").cardScale == 0.0f);
    Check("stall_guard: off by default (the release), 1 turns it on",
          !d.stallGuard && !Parse("stall_guard = 0").stallGuard && Parse("stall_guard = 1").stallGuard);

    Check("crossings: none", Crossings(0.0f, 0.0f) == 0);
    Check("crossings: the banner", Crossings(1.0f, 0.0f) == kCrossBanner);
    Check("crossings: a prompt across the pop-ups", Crossings(0.0f, 2.0f) == kCrossPopup);
    Check("crossings: a card", Crossings(0.0f, 13.0f) == (kCrossPopup | kCrossCard));
    Check("crossings: both regions are a card",
          Crossings(1.0f, 1.0f) == (kCrossBanner | kCrossPopup | kCrossCard));

    const float dt = 1.0f / 90.0f;
    // A card fading in: seen every other frame (it crosses and un-crosses), then steady.
    {
        CrossHold h;
        const int card = kCrossPopup | kCrossCard;
        Check("hold: one frame is not enough", h.Update(card, dt, 1.0f, 2) == 0);
        Check("hold: a gap starts the count again", h.Update(0, dt, 1.0f, 2) == 0);
        h.Update(card, dt, 1.0f, 2);
        Check("hold: two frames in a row hold the card", h.Update(card, dt, 1.0f, 2) == card);
        // Now it flaps for 2 s (the old flicker): held throughout.
        bool steady = true;
        for (int i = 0; i < 180; ++i) steady = steady && h.Update((i & 1) ? card : 0, dt, 1.0f, 2) == card;
        Check("hold: a flapping card stays held, no flicker", steady);
        // Gone: held for card_hold after it was last seen, then back on the quads.
        bool kept = true;
        for (int i = 0; i < 85; ++i) kept = kept && h.Update(0, dt, 1.0f, 2) == card;
        Check("hold: held a second after it is last seen", kept);
        for (int i = 0; i < 10; ++i) h.Update(0, dt, 1.0f, 2);
        Check("hold: let go after card_hold", h.held == 0);
    }
    // Each region on its own; a bad clock adds no time.
    {
        CrossHold h;
        h.Update(kCrossBanner, dt, 0.5f, 1);
        Check("hold: card_frames 1 holds at once", h.held == kCrossBanner);
        h.Update(kCrossPopup, dt, 0.5f, 1);
        Check("hold: regions held apart", h.held == (kCrossBanner | kCrossPopup));
        h.Update(0, -5.0f, 0.5f, 1);
        h.Update(0, 1.0e9f, 0.5f, 1);
        Check("hold: a bad dt is no time", h.held == (kCrossBanner | kCrossPopup));
        h.Update(0, 0.6f, 0.5f, 1);
        Check("hold: both let go", h.held == 0);
    }
    // A card scaling in over the seams (the shader's sums each frame): without the hold the
    // regions changed most frames; with it, once in and once out.
    {
        CrossHold h;
        int rawChanges = 0, heldChanges = 0, lastRaw = -1, lastHeld = -1;
        for (int f = 0; f < 120; ++f) {
            // The diamond grows and pulses: its top crosses v 0.32 on some frames only.
            const float top =
                f < 100 ? 0.30f + 0.04f * static_cast<float>((f * 7) % 5) / 4.0f : 1.0f;
            const auto image = [top](float u, float v) {
                return (top < 1.0f && u >= 0.45f && u <= 0.55f && v >= top && v <= 0.53f) ? 1.0f
                                                                                          : 0.0f;
            };
            float banner = 0.0f, popup = 0.0f;
            SeamSums(image, &banner, &popup);
            const int raw = WholeOf(Crossings(banner, popup));
            const int held = WholeOf(h.Update(Crossings(banner, popup), dt, 1.0f, 2));
            if (raw != lastRaw) ++rawChanges;
            if (held != lastHeld) ++heldChanges;
            lastRaw = raw;
            lastHeld = held;
        }
        char buf[120];
        std::snprintf(buf, sizeof(buf), "hold: a pulsing card flips %d times alone, %d held",
                      rawChanges - 1, heldChanges - 1);
        Check(buf, rawChanges > 10 && heldChanges <= 2);
    }
    // The card's quad: the bounding box of its two rectangles, and which quads leave for it.
    Check("card: the box holds both rectangles",
          CardBox().u0 <= CardPart().u0 && CardBox().u1 >= CardPart().u1 &&
              CardBox().v0 <= CardPart().v0 && CardBox().v1 >= CardFoot().v1 &&
              CardBox().u0 <= CardFoot().u0 && CardBox().u1 >= CardFoot().u1);
    const Part* parts = Parts();
    int kept = 0;
    for (int i = 0; i < kParts; ++i) kept += Overlap(parts[i], CardBox()) ? 0 : 1;
    Check("card: only the top corners keep their quads", kept == 2);
    Check("card: the banner, the pop-ups and the prompt line leave",
          Overlap(BannerPart(), CardBox()) && Overlap(PopupPart(), CardBox()) &&
              Overlap(PromptPart(), CardBox()));
    // shaders/hud.hlsl: the same rectangles, the held bits, the probe.
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    char buf[160];
    std::snprintf(buf, sizeof(buf), "PartAlpha(uv, float4(%.2f, %.2f, %.2f, %.2f))", CardPart().u0,
                  CardPart().v0, CardPart().u1, CardPart().v1);
    Check("shader: the card's rectangle", text.find(buf) != std::string::npos);
    std::snprintf(buf, sizeof(buf), "PartAlpha(uv, float4(%.2f, %.2f, %.2f, %.2f))", CardFoot().u0,
                  CardFoot().v0, CardFoot().u1, CardFoot().v1);
    Check("shader: the card's foot", text.find(buf) != std::string::npos);
    Check("shader: the held bits (extra.w)",
          text.find("float heldCard = step(3.5, bits);") != std::string::npos &&
              text.find("float cardQuad = step(7.5, bits);") != std::string::npos);
    Check("shader: red-only changes kept off the middle quads (bout 266)",
          text.find("tintKeep = tintKeep * (1.0 - reddish * middle * (1.0 - step(0.5, mask.w)));") !=
              std::string::npos);
    Check("shader: the probe writes the sums",
          text.find("float4(input.seam.x, input.seam.y, input.notice.x, input.notice.y), probe)") !=
              std::string::npos);
}

void TestNoticeLive();

// A notice that never goes (the UI audit, bouts 270 to 281: "NEW GHOST WEAPON AVAILABLE").
void TestNotice() {
    Near("notice: default notice_max", Settings{}.noticeMax, 8.0f);
    Near("notice: parsed", Parse("notice_max = 20\n").noticeMax, 20.0f);
    Near("notice: 0 keeps it", Parse("notice_max=0").noticeMax, 0.0f);
    Near("notice: clamped", Parse("notice_max=-3").noticeMax, 0.0f);
    // The weight: fixed, in [0, 1).
    bool inRange = true;
    for (int j = 0; j < kNoticeGrid; ++j) {
        for (int i = 0; i < kNoticeGrid; ++i) {
            float u = 0, v = 0;
            NoticePoint(i, j, &u, &v);
            const float w = NoticeWeight(u, v);
            inRange = inRange && w >= 0.0f && w < 1.0f && u > BannerPart().u0 &&
                      u < BannerPart().u1 && v > BannerPart().v0 && v < BannerPart().v1;
        }
    }
    Check("notice: points inside the banner, weights in [0, 1)", inRange);
    // The ghost weapon card (u 0.665 to 1.00, v 0.52 to 0.70) as the probe sees it.
    const auto card = [](float u, float v) {
        return (u >= 0.665f && v >= 0.52f && v <= 0.70f) ? 1.0f : 0.0f;
    };
    float cover = 0, weighted = 0;
    NoticeSums(card, &cover, &weighted);
    Check("notice: the card covers the grid", cover >= kNoticeLeast);
    const float dt = 1.0f / 90.0f;
    {
        NoticeHold h;
        bool keptOn = true;
        for (int f = 0; f < 90 * 7; ++f) keptOn = keptOn && !h.Update(cover, weighted, dt, 8.0f);
        Check("notice: on the headset for its first seconds", keptOn);
        for (int f = 0; f < 90 * 2; ++f) h.Update(cover, weighted, dt, 8.0f);
        Check("notice: the same card after 8 s is taken out", h.off && h.taken == 1);
        // A blink (the "Press" icon) under kNoticeGoneS keeps it out.
        for (int f = 0; f < 20; ++f) h.Update(0.0f, 0.0f, dt, 8.0f);
        Check("notice: a short gap keeps it out", h.off);
        h.Update(cover, weighted, dt, 8.0f);
        Check("notice: still out when it comes back the same", h.off);
        // Gone for good: reset, and a new card gets its own time.
        for (int f = 0; f < 60; ++f) h.Update(0.0f, 0.0f, dt, 8.0f);
        Check("notice: gone resets", !h.off && !h.there);
        Check("notice: a card back after it went is shown again", !h.Update(cover, weighted, dt, 8.0f));
    }
    {
        // A prompt in the world moving with the head: a small mark that slides across.
        NoticeHold h;
        bool everOff = false;
        for (int f = 0; f < 90 * 20; ++f) {
            const float x = 0.70f + 0.25f * (0.5f + 0.5f * std::sin(f * 0.01f));
            const auto mark = [x](float u, float v) {
                return (std::fabs(u - x) < 0.06f && v >= 0.45f && v <= 0.62f) ? 1.0f : 0.0f;
            };
            float c = 0, w = 0;
            NoticeSums(mark, &c, &w);
            everOff = h.Update(c, w, dt, 8.0f) || everOff;
        }
        Check("notice: a moving prompt in the world is never taken out", !everOff);
    }
    {
        // notice_max 0: never; a NaN reading and a bad clock add no time.
        NoticeHold h;
        bool everOff = false;
        for (int f = 0; f < 90 * 20; ++f) everOff = h.Update(cover, weighted, dt, 0.0f) || everOff;
        Check("notice: notice_max 0 keeps it", !everOff);
        NoticeHold g;
        g.Update(cover, weighted, dt, 8.0f);
        g.Update(cover, weighted, 1.0e9f, 8.0f);
        g.Update(cover, weighted, -1.0f, 8.0f);
        Check("notice: a bad dt is no time", !g.off && g.age < 0.1f);
    }
    // shaders/hud.hlsl: the same grid, weight, and the bit.
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    bool grid = true;
    char buf[96];
    for (int k = 0; k < kNoticeGrid; ++k) {
        float u = 0, v = 0;
        NoticePoint(k, k, &u, &v);
        std::snprintf(buf, sizeof(buf), "NoticeAt(float2(%.6f, v)", u);
        grid = grid && text.find(buf) != std::string::npos;
        std::snprintf(buf, sizeof(buf), "NoticeRow(%.4f, t", v);
        grid = grid && text.find(buf) != std::string::npos;
    }
    Check("shader: the notice grid matches NoticePoint", grid);
    Check("shader: the notice weight matches NoticeWeight",
          text.find("frac(sin(at.x * 12.9898 + at.y * 78.233) * 43758.5453)") != std::string::npos);
    Check("shader: bit 16 takes the banner's region out, bit 32 only the card's rows",
          text.find("float noticeCard = step(31.5, bits);") != std::string::npos &&
              text.find("float noticeOff = step(15.5, bits);") != std::string::npos &&
              text.find("o.notice = float4(notice.x, notice.y, noticeOff * on, noticeCard);") !=
                  std::string::npos &&
              text.find("keep = keep * (1.0 - input.notice.z * PartAlpha(uv, float4(0.65, lerp(0.36, 0.50, input.notice.w), 1.00, 0.72)));") !=
                  std::string::npos);
    Check("notice: the card's rows inside the banner",
          NoticeCardPart().u0 == BannerPart().u0 && NoticeCardPart().u1 == BannerPart().u1 &&
              NoticeCardPart().v1 == BannerPart().v1 && NoticeCardPart().v0 > BannerPart().v0 &&
              NoticeCardPart().v0 <= 0.52f);
    TestNoticeLive();
}

// The 2026-12-10 20:38 run (tsushimavr.log): the card read cover 28 to 31, signature 0.403 to
// 0.417, with odd frames (hit flashes) between; it was taken out after 8 s and back 0.25 s later.
void TestNoticeLive() {
    const float dt = 1.0f / 72.0f;
    const auto at = [](float cover, float signature, float* c, float* w) {
        *c = cover;
        *w = cover * signature;
    };
    float c = 0, w = 0;
    Check("notice: the logged card is the card", NoticeIsCard(29.8f, 0.417f) &&
                                                     NoticeIsCard(28.5f, 0.403f) &&
                                                     NoticeIsCard(31.3f, 0.411f));
    Check("notice: a small mark is not the card", !NoticeIsCard(8.0f, 0.41f));
    Check("notice: another signature is not the card", !NoticeIsCard(30.0f, 0.55f));
    {
        // The card from play start: out within 3 s, not before kNoticeCardS.
        NoticeHold h;
        float firstOff = -1.0f;
        for (int f = 0; f < 72 * 4; ++f) {
            const float t = f * dt;
            at(29.8f + 1.5f * std::sin(t * 7.0f), 0.41f + 0.006f * std::sin(t * 3.0f), &c, &w);
            if (h.Update(c, w, dt, 8.0f) && firstOff < 0.0f) firstOff = t;
        }
        Check("notice: the card is out within 3 s", firstOff > 0.0f && firstOff <= 3.0f);
        Check("notice: not before kNoticeCardS", firstOff >= kNoticeCardS - 0.05f);
        Check("notice: as the card (its rows only)", h.off && h.card);
        // An odd frame (a hit's flash: cover 15, another signature) keeps it out.
        at(15.0f, 0.6f, &c, &w);
        h.Update(c, w, dt, 8.0f);
        h.Update(c, w, dt, 8.0f);
        at(28.0f, 0.415f, &c, &w);
        Check("notice: odd frames keep it out (20:39:46.692)", h.Update(c, w, dt, 8.0f) && h.taken == 1);
        // 0.4 s of something else over it: still out.
        bool out = true;
        for (int f = 0; f < 29; ++f) {
            at(40.0f, 0.55f, &c, &w);
            out = h.Update(c, w, dt, 8.0f) && out;
        }
        Check("notice: a short change keeps it out", out);
        at(29.0f, 0.41f, &c, &w);
        h.Update(c, w, dt, 8.0f);
        // A change that lasts: a new picture, back on the headset.
        for (int f = 0; f < 72; ++f) {
            at(40.0f, 0.55f, &c, &w);
            h.Update(c, w, dt, 8.0f);
        }
        Check("notice: a lasting change is shown again", !h.off && !h.card);
    }
    {
        // An unknown still picture keeps notice_max, with odd frames every second.
        NoticeHold h;
        float firstOff = -1.0f;
        for (int f = 0; f < 72 * 10; ++f) {
            at(f % 72 == 0 ? 2.0f : 12.0f, 0.62f, &c, &w);
            if (h.Update(c, w, dt, 8.0f) && firstOff < 0.0f) firstOff = f * dt;
        }
        Check("notice: an unknown picture waits notice_max through odd frames",
              firstOff >= 7.9f && firstOff <= 8.2f && !h.card);
    }
    {
        // A slow drift of the same picture is the same picture.
        NoticeHold h;
        for (int f = 0; f < 72 * 10; ++f) {
            const float k = static_cast<float>(f) / (72.0f * 10.0f);
            at(20.0f + 10.0f * k, 0.60f + 0.05f * k, &c, &w);
            h.Update(c, w, dt, 8.0f);
        }
        Check("notice: a slow drift is the same picture", h.off && h.taken == 1);
    }
    {
        // notice_max under kNoticeCardS wins.
        NoticeHold h;
        float firstOff = -1.0f;
        for (int f = 0; f < 72 * 3; ++f) {
            at(30.0f, 0.41f, &c, &w);
            if (h.Update(c, w, dt, 1.0f) && firstOff < 0.0f) firstOff = f * dt;
        }
        Check("notice: notice_max under the card's hold wins", firstOff > 0.9f && firstOff < 1.1f);
    }
}


// Every part's rectangle in the HUD's image (the quads' subImage), at native stereo's eye-size UI
// target (2688 x 2880, hud_texture sharp) and at the old image (1600 x 1714): the same fraction of
// either, inside it, never empty, row 0 at the top (y0 < y1: no flip), its shape kept.
void TestSourceRects() {
    struct Size {
        uint32_t w, h;
    };
    const Size sizes[] = {{2688, 2880}, {1600, 1714}};
    std::vector<const Part*> all;
    for (int i = 0; i < kParts; ++i) all.push_back(&Parts()[i]);
    for (const Part* p : {&PromptPart(), &BannerPart(), &PopupPart(), &CardPart(), &CardFoot(), &CardBox(),
                          &NoticeCardPart()}) {
        all.push_back(p);
    }
    for (const Part* p : all) {
        float shapes[2] = {};
        for (int k = 0; k < 2; ++k) {
            const Size& z = sizes[k];
            const PixelRect r = SourceRect(*p, z.w, z.h);
            char label[160];
            std::snprintf(label, sizeof(label), "source rect %s at %ux%u: inside, not empty", p->name, z.w, z.h);
            Check(label, r.x >= 0 && r.y >= 0 && r.w >= 1 && r.h >= 1 && r.x + r.w <= static_cast<int32_t>(z.w) &&
                             r.y + r.h <= static_cast<int32_t>(z.h));
            std::snprintf(label, sizeof(label), "source rect %s at %ux%u: u0 v0 at its top left", p->name, z.w, z.h);
            Near(label, static_cast<float>(r.x) / z.w, p->u0, 1.0f / z.w);
            Near(label, static_cast<float>(r.y) / z.h, p->v0, 1.0f / z.h);
            std::snprintf(label, sizeof(label), "source rect %s at %ux%u: u1 v1 at its bottom right", p->name, z.w,
                          z.h);
            Near(label, static_cast<float>(r.x + r.w) / z.w, p->u1, 1.0f / z.w);
            Near(label, static_cast<float>(r.y + r.h) / z.h, p->v1, 1.0f / z.h);
            shapes[k] = static_cast<float>(r.h) / static_cast<float>(r.w) * z.w / z.h;
        }
        char label[128];
        std::snprintf(label, sizeof(label), "source rect %s: the same shape in both images", p->name);
        Near(label, shapes[0], shapes[1], 0.01f * shapes[0]);
    }
    // The bottom row is below the top row in the image (v down) in both sizes: health and Resolve
    // (bottom left) start lower than the objective (top left) ends.
    for (const Size& z : sizes) {
        const PixelRect bl = SourceRect(Parts()[0], z.w, z.h);
        const PixelRect tl = SourceRect(Parts()[2], z.w, z.h);
        Check("source rect: bottom left under top left (no flip)", bl.y > tl.y + tl.h);
        const PixelRect br = SourceRect(Parts()[1], z.w, z.h);
        Check("source rect: bottom right right of bottom left (no mirror)", br.x > bl.x + bl.w);
    }
    // Out of range and empty input: clamped, never past the image.
    const PixelRect clamp = SourceRect(-0.2f, 0.9f, 1.4f, 0.9f, 1600, 1714);
    Check("source rect: clamped", clamp.x == 0 && clamp.w == 1600 && clamp.h == 1 && clamp.y + clamp.h <= 1714);
    const PixelRect edge = SourceRect(1.0f, 1.0f, 1.0f, 1.0f, 2688, 2880);
    Check("source rect: an empty one at the far edge stays inside", edge.x == 2687 && edge.y == 2879);
}

// Each part's place in the headset, with native stereo's eye-shaped image (tan 1.376 x 1.428) and
// the shipped vr_ui.txt numbers (52 deg, bottom -27, top 2, up_max 6): within comfortable angles
// of the anchor (35 deg off it at most, UI-AUDIT 3.4 + the bottom row's 27), nothing above 15 up.
void TestPartPlaces() {
    Settings s;
    s.size = 52.0f;
    s.upMax = 6.0f;
    s.followPitch = false;
    s.threshold = 45.0f;
    Anchor a;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    a.Update(s, 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < kParts; ++i) {
        const Part& p = Parts()[i];
        const Quad q = PlacePart(s, a, head, 1.376f, 1.428f, p);
        const float dx = q.position[0] - head[0], dy = q.position[1] - head[1], dz = q.position[2] - head[2];
        const float pitch = std::atan2(dy, std::sqrt(dx * dx + dz * dz)) / kDeg;
        const float yaw = std::atan2(-dx, -dz) / kDeg;
        const float halfH = std::atan(0.5f * q.height / s.distance) / kDeg;
        const float halfW = std::atan(0.5f * q.width / s.distance) / kDeg;
        char label[128];
        std::snprintf(label, sizeof(label), "place %s: its far edge within 40 deg down, 15 up", p.name);
        Check(label, pitch - halfH >= -40.0f && pitch + halfH <= 15.0f);
        std::snprintf(label, sizeof(label), "place %s: within 35 deg left or right", p.name);
        Check(label, std::fabs(yaw) + halfW <= 35.0f);
        std::snprintf(label, sizeof(label), "place %s: the bottom row below, the top above", p.name);
        Check(label, p.below ? pitch < -10.0f : pitch > -5.0f);
        std::snprintf(label, sizeof(label), "place %s: not upside down (orientation w > 0)", p.name);
        Check(label, q.orientation[3] > 0.0f);
    }
}

// The UI's map: counting, the text, a part's cut edges, the rows with UI.
void TestUiMap() {
    UiMap m;
    std::vector<float> cells(kMapRows * 40, 0.0f);  // a stride wider than the map, as the readback's
    const auto lightRect = [&](float u0, float v0, float u1, float v1) {
        for (int r = 0; r < kMapRows; ++r)
            for (int c = 0; c < kMapCols; ++c) {
                const float u = (c + 0.5f) / kMapCols, v = (r + 0.5f) / kMapRows;
                if (u >= u0 && u < u1 && v >= v0 && v < v1) cells[r * 40 + c] = 0.5f;
            }
    };
    // An area name across the pop-ups' top edge (v 0.14), as a top-anchored one on the eye's shape.
    lightRect(0.40f, 0.10f, 0.60f, 0.18f);
    // Health at the very bottom left.
    lightRect(0.03f, 0.90f, 0.25f, 0.97f);
    m.Add(cells.data(), 40);
    m.Add(cells.data(), 40);
    Check("map: two readings", m.readings == 2);
    Near("map: a lit cell's share", m.Share(MapRow(0.15f), MapCol(0.5f)), 1.0f);
    Near("map: a dark cell's share", m.Share(MapRow(0.5f), MapCol(0.5f)), 0.0f);
    Near("map: out of range is 0", m.Share(-1, 3), 0.0f);
    m.Add(nullptr, 40);
    m.Add(cells.data(), 3);
    Check("map: bad readings left out", m.readings == 2);
    const Cut popup = MapCut(m, PopupPart());
    Check("map: the pop-ups' top edge cuts the area name", std::string(popup.edge) == "top" && popup.share > 0.4f);
    const Cut bottomLeft = MapCut(m, Parts()[0]);
    Check("map: health inside the bottom left: no cut", bottomLeft.share == 0.0f);
    char text[16 * 18 + 18];
    MapText(m, text, sizeof(text));
    Check("map: text is 18 rows of 16", std::strlen(text) == 16 * 18 + 17);
    Check("map: text has UI", std::strchr(text, '#') != nullptr);
    Check("map: first row empty", std::string(text, 16) == std::string(16, ' '));
    float v0 = 0, v1 = 0;
    MapRowsWithUi(m, 0.0f, 0.32f, kMapCutLeast, &v0, &v1);
    Check("map: the left band's UI at the bottom", v0 > 0.85f && v1 > 0.95f);
    MapRowsWithUi(m, 0.68f, 1.0f, kMapCutLeast, &v0, &v1);
    Check("map: the right band has none", v0 < 0.0f && v1 < 0.0f);
    // Under kMapLit is no UI; a NaN is none.
    UiMap dim;
    std::vector<float> faint(kMapRows * kMapCols, kMapLit * 0.5f);
    faint[5] = std::nanf("");
    dim.Add(faint.data(), kMapCols);
    Near("map: faint is none", dim.Share(0, 0), 0.0f);
    Near("map: NaN is none", dim.Share(0, 5), 0.0f);
    m.Reset();
    Check("map: reset", m.readings == 0 && m.Share(MapRow(0.15f), MapCol(0.5f)) == 0.0f);
    // The UI's box and its hollow middle (the single flat quad's research).
    {
        UiMap b;
        std::vector<float> c2(kMapRows * kMapCols, 0.0f);
        const auto lit = [&](float u0, float v0, float u1, float v1) {
            for (int r = 0; r < kMapRows; ++r)
                for (int c = 0; c < kMapCols; ++c) {
                    const float u = (c + 0.5f) / kMapCols, v = (r + 0.5f) / kMapRows;
                    if (u >= u0 && u < u1 && v >= v0 && v < v1) c2[r * kMapCols + c] = 0.5f;
                }
        };
        lit(0.05f, 0.05f, 0.30f, 0.20f);  // the objective, top left
        lit(0.70f, 0.80f, 0.95f, 0.95f);  // the tools, bottom right
        b.Add(c2.data(), kMapCols);
        const MapExtent e = MapBox(b, kMapCutLeast);
        Check("box: around both", e.u0 <= 0.07f && e.u1 >= 0.93f && e.v0 <= 0.06f && e.v1 >= 0.94f);
        Check("box: the hollow middle", e.gap0 >= 0.19f && e.gap0 <= 0.23f && e.gap1 >= 0.77f && e.gap1 <= 0.81f);
        const MapExtent none = MapBox(UiMap{}, kMapCutLeast);
        Check("box: none", none.u0 < 0.0f && none.gap0 < 0.0f);
        char full[kMapCols * kMapRows + kMapRows];
        MapTextFull(b, full, sizeof(full));
        Check("box: the full map's size", std::strlen(full) == static_cast<size_t>(kMapCols * kMapRows + kMapRows - 1));
        Check("box: the full map has UI", std::strchr(full, '#') != nullptr);
        Check("box: ui_map_full off by default", !Parse("").uiMapFull);
        Check("box: ui_map_full = 1", Parse("ui_map_full = 1").uiMapFull);
    }
    // A flat quad's corners and its text (Quest 3: 35 deg corners).
    Near("fit: a 16:9 quad within 35 deg", FlatWidthForCorner(35.0f, 9.0f / 16.0f), 62.8f, 0.3f);
    Near("fit: and back", FlatCornerDeg(FlatWidthForCorner(35.0f, 9.0f / 16.0f), 9.0f / 16.0f), 35.0f, 0.01f);
    Near("fit: 22 px text at 63 deg", FlatFeatureDeg(22.0f / 2560.0f, 62.8f), 0.60f, 0.02f);
    Near("fit: the width for 0.6 deg", FlatWidthForFeature(22.0f / 2560.0f, FlatFeatureDeg(22.0f / 2560.0f, 50.0f)),
         50.0f, 0.01f);
    Near("fit: the eye's shape within 35 deg", FlatWidthForCorner(35.0f, 2880.0f / 2688.0f), 51.1f, 0.2f);
    // The settings word.
    Check("map: on by default", Parse("").uiMap);
    Check("map: ui_map = 0", !Parse("ui_map = 0").uiMap);
    // The shader draws it (mask.w 4) with the same cell size and samples.
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string hlsl((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Check("map: the shader's mode", hlsl.find("float map = step(3.5, mask.w);") != std::string::npos);
    Check("map: the shader's 16 samples", hlsl.find("lit / 16.0") != std::string::npos && kMapSub * kMapSub == 16);
    Check("map: the shader's last sample",
          hlsl.find("ChangedAny(corner + float2(0.875, 0.875) * cell") != std::string::npos);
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
    TestWash();
    TestPopups();
    TestWhole();
    TestHold();
    TestNotice();
    TestSourceRects();
    TestPartPlaces();
    TestUiMap();
    std::printf("hud_layout_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
