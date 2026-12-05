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

// A layer over the whole image in the UI pass (FitFullLayer, the area banner of 2026-12-04).
// A scene with some spread at the probes (kLayerU x kLayerV, row by row).
void ProbeScene(float (*pre)[3]) {
    for (int p = 0; p < kLayerProbes; ++p) {
        const float t = static_cast<float>(p) / static_cast<float>(kLayerProbes - 1);
        pre[p][0] = 0.15f + 0.7f * t;
        pre[p][1] = 0.85f - 0.6f * t;
        pre[p][2] = 0.3f + 0.4f * static_cast<float>(p % 3) / 2.0f;
    }
}

void TestFullLayer() {
    float pre[kLayerProbes][3], post[kLayerProbes][3];
    ProbeScene(pre);
    const float m = 0.03f;

    // No layer: the middle unchanged; the mask is MaskPixel's.
    for (int p = 0; p < kLayerProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = pre[p][c];
    FullLayer none = FitFullLayer(post, pre, kLayerProbes, m);
    Near("layer: none, no cover", none.cover, 0.0f);
    Near("layer: none, not full", none.full, 0.0f);
    Near("layer: none, keeps the quads", LayerKeep(none), 1.0f);
    const float scene[3] = {0.4f, 0.5f, 0.6f}, white[3] = {1.0f, 1.0f, 1.0f};
    float out[3], ref[3];
    Near("layer: none, the HUD as before", MaskPixelLayer(white, scene, m, none, out),
         MaskPixel(white, scene, m, ref));
    Near("layer: none, the scene clear", MaskPixelLayer(scene, scene, m, none, out), 0.0f);

    // A few markers in the middle (3 of 16 probes: an enemy's marker, the bow's reticle): no
    // layer.
    for (int p : {1, 6, 11}) post[p][0] = post[p][1] = post[p][2] = 1.0f;
    FullLayer markers = FitFullLayer(post, pre, kLayerProbes, m);
    Near("layer: markers are not a layer", markers.full, 0.0f);
    Near("layer: markers keep the quads", LayerKeep(markers), 1.0f);

    // A grey veil at 50 % over the whole image (the banner's backdrop): a straight line.
    for (int p = 0; p < kLayerProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = 0.5f * pre[p][c] + 0.5f * 0.35f;
    FullLayer veil = FitFullLayer(post, pre, kLayerProbes, m);
    Near("layer: a veil covers the middle", veil.cover, 1.0f, 0.01f);
    Near("layer: a veil is full", veil.full, 1.0f);
    Near("layer: a veil's gain", veil.gain[0], 0.5f, 1.0e-3f);
    Near("layer: a veil's offset", veil.offset[1], 0.175f, 1.0e-3f);
    Near("layer: a veil fits", veil.fit, 1.0f);
    Near("layer: a veil keeps the quads", LayerKeep(veil), 1.0f);
    // The scene under the veil is clear (through MaskPixel alone it was a grey sheet).
    float veiled[3];
    for (int c = 0; c < 3; ++c) veiled[c] = 0.5f * scene[c] + 0.175f;
    Check("layer: without the fix the veil is HUD", MaskPixel(veiled, scene, m, ref) > 0.5f);
    Near("layer: the veil itself is clear", MaskPixelLayer(veiled, scene, m, veil, out), 0.0f);
    // The health bar's white over the veil stays.
    Near("layer: the HUD over the veil stays", MaskPixelLayer(white, scene, m, veil, out), 1.0f);
    Check("layer: premultiplied", out[0] <= 1.0f && out[1] <= 1.0f && out[2] <= 1.0f);

    // A fade to black (the screen going dark): a line too.
    for (int p = 0; p < kLayerProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = 0.3f * pre[p][c];
    FullLayer fade = FitFullLayer(post, pre, kLayerProbes, m);
    Near("layer: a fade is full", fade.full, 1.0f);
    Near("layer: a fade fits", fade.fit, 1.0f);
    float faded[3];
    for (int c = 0; c < 3; ++c) faded[c] = 0.3f * scene[c];
    Near("layer: the faded scene is clear", MaskPixelLayer(faded, scene, m, fade, out), 0.0f);

    // An even scene (fog, night): no spread in pre, so the change is an offset alone.
    float flat[kLayerProbes][3];
    for (int p = 0; p < kLayerProbes; ++p)
        for (int c = 0; c < 3; ++c) {
            flat[p][c] = 0.2f;
            post[p][c] = 0.2f + 0.25f;
        }
    FullLayer even = FitFullLayer(post, flat, kLayerProbes, m);
    Near("layer: even scene, full", even.full, 1.0f);
    Near("layer: even scene, gain 1", even.gain[0], 1.0f);
    Near("layer: even scene, the offset", even.offset[2], 0.25f, 1.0e-3f);
    Near("layer: even scene, fits", even.fit, 1.0f);

    // A layer that is no straight line (a blurred picture, a gradient): the quads are empty
    // while it is up, never opaque.
    for (int p = 0; p < kLayerProbes; ++p)
        for (int c = 0; c < 3; ++c) post[p][c] = (p % 2) ? 0.95f : 0.05f;
    FullLayer picture = FitFullLayer(post, pre, kLayerProbes, m);
    Near("layer: a picture is full", picture.full, 1.0f);
    Near("layer: a picture does not fit", picture.fit, 0.0f);
    Near("layer: a picture empties the quads", LayerKeep(picture), 0.0f);
    Near("layer: nothing under a picture", MaskPixelLayer(white, scene, m, picture, out), 0.0f);
    Check("layer: nothing, premultiplied", out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);

    // No probes.
    Near("layer: no probes", FitFullLayer(post, pre, 0, m).full, 0.0f);

    // hud.txt: on by default, full_layer = 0 turns it off.
    Check("layer: on by default", Parse("").fullLayer);
    Check("layer: full_layer = 0", !Parse("full_layer = 0").fullLayer);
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
    // The same probes as FitFullLayer, and its numbers.
    for (int j = 0; j < kLayerSide; ++j) {
        for (int i = 0; i < kLayerSide; ++i) {
            char probe[64];
            std::snprintf(probe, sizeof(probe), "Probe(float2(%.2f, %.2f)", kLayerU[i], kLayerV[j]);
            char label[96];
            std::snprintf(label, sizeof(label), "shader: has the probe %s", probe);
            Check(label, text.find(probe) != std::string::npos);
        }
    }
    char cover[64];
    std::snprintf(cover, sizeof(cover), "smoothstep(%.2f, %.2f, s.cover / %d.0)", kLayerCover,
                  kLayerCoverFull, kLayerProbes);
    Check("shader: the same cover", text.find(cover) != std::string::npos);
    char spread[64];
    std::snprintf(spread, sizeof(spread), "smoothstep(%.4f, %.3f, vxx)", kLayerSpread,
                  kLayerSpreadFull);
    Check("shader: the same spread", text.find(spread) != std::string::npos);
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
    TestFullLayer();
    std::printf("hud_layout_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
