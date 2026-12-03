// Offline checks for the HUD in VR (src/xr/HudLayout.h).
//
//   build\bin\hud_layout_selftest.exe

#include <cmath>
#include <cstdio>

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

}  // namespace

int main() {
    TestParse();
    TestYawPitch();
    TestPlace();
    TestAnchor();
    TestBand();
    std::printf("hud_layout_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
