// Offline checks for the anchor bubble (src/game/AnchorBubble.h, docs/CAMERA-ANCHOR.md).
//
//   build\bin\anchor_bubble_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/AnchorBubble.h"

using namespace tsv::anchorbubble;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

bool Near(float a, float b, float tolerance = 1.0e-3f) { return std::fabs(a - b) <= tolerance; }

constexpr float kBack = 10.5f;  // the neck model's defaults (NativeSpine.h)
constexpr float kDown = 14.7f;
constexpr float kDeg = 0.0174532925f;

// The view's forward and up for a heading and a pitch (down negative), world.
void ViewAxes(float heading, float pitchDeg, float forward[3], float up[3]) {
    const float p = pitchDeg * kDeg;
    forward[0] = std::cos(p) * std::cos(heading);
    forward[1] = std::cos(p) * std::sin(heading);
    forward[2] = std::sin(p);
    up[0] = -std::sin(p) * std::cos(heading);
    up[1] = -std::sin(p) * std::sin(heading);
    up[2] = std::cos(p);
}

float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// The geometry tests were written against the first defaults (eye floor 12, down 5); the
// owner's tune (bout 194: floor 18, down 8) is checked in TestSettings.
Settings FirstDefaults() {
    Settings s;
    s.eyeFloor = 12.0f;
    s.down = 5.0f;
    return s;
}

void TestSettings() {
    const Settings d = Parse("");
    Check("default on", d.on && d.joint == 12 && !d.downCull);
    Check("default eye", Near(d.eyeForward, 14.0f) && Near(d.eyeUp, 30.0f));
    Check("default eye floor", Near(d.eyeFloor, 18.0f) && Near(d.eyeRamp, 6.0f));
    Check("default bubble", Near(d.forward, 15.0f) && Near(d.back, 5.0f) && Near(d.side, 15.0f) &&
                                Near(d.up, 10.0f) && Near(d.down, 8.0f) && Near(d.soft, 3.0f));
    Check("default near hide off", Near(d.nearHide, 0.0f) && Near(d.handover, 0.2f));
    const Settings f = Parse("eye_floor 15\neye_ramp 4\n");
    Check("parse floor", Near(f.eyeFloor, 15.0f) && Near(f.eyeRamp, 4.0f));
    const Settings g = Parse("eye_floor -3\neye_ramp 99\n");
    Check("clamped floor", Near(g.eyeFloor, 0.0f) && Near(g.eyeRamp, 30.0f));
    const Settings s = Parse("JOINT 10\neye_forward=8 # comment\nback: 7\nsoft 2\ndown_cull 1\n"
                             "near_hide 0\nhandover 0.1\nup 12\n");
    Check("parse joint", s.joint == 10);
    Check("parse values", Near(s.eyeForward, 8.0f) && Near(s.back, 7.0f) && Near(s.soft, 2.0f) &&
                              Near(s.up, 12.0f) && Near(s.handover, 0.1f));
    Check("parse switches", s.downCull && Near(s.nearHide, 0.0f));
    Check("off", !Parse("off\n").on && !Parse("off 1").on && Parse("off 0").on);
    Check("on 0", !Parse("on 0").on);
    Check("joint other", Parse("joint 18").joint == 12);
    const Settings bad = Parse("forward -3\nback 900\nsoft 50\neye_up -4\nhandover 9\n");
    Check("clamped forward", Near(bad.forward, 1.0f), bad.forward);
    Check("clamped back", Near(bad.back, 100.0f), bad.back);
    Check("clamped soft fits", bad.soft <= 0.9f * 1.0f + 1.0e-4f, bad.soft);
    Check("clamped eye", Near(bad.eyeUp, 0.0f) && Near(bad.handover, 2.0f));
}

void TestSoftReach() {
    Check("soft inside", Near(SoftReach(5.0f, 15.0f, 3.0f), 5.0f));
    Check("soft knee", Near(SoftReach(12.0f, 15.0f, 3.0f), 12.0f));
    const float h = 1.0e-2f;
    const float slope = (SoftReach(12.0f + h, 15.0f, 3.0f) - SoftReach(12.0f, 15.0f, 3.0f)) / h;
    Check("soft slope at the knee", Near(slope, 1.0f, 0.01f), slope);
    float last = 0.0f;
    bool monotonic = true, under = true;
    for (float d = 0.0f; d < 200.0f; d += 0.25f) {
        const float r = SoftReach(d, 15.0f, 3.0f);
        monotonic = monotonic && r >= last - 1.0e-5f;
        under = under && r < 15.0f + 1.0e-4f;
        last = r;
    }
    Check("soft monotonic", monotonic);
    Check("soft never past the edge", under, last);
    Check("soft far onto the edge", Near(SoftReach(60.0f, 15.0f, 3.0f), 15.0f, 0.01f));
    Check("hard clamp", Near(SoftReach(20.0f, 15.0f, 0.0f), 15.0f) &&
                            Near(SoftReach(10.0f, 15.0f, 0.0f), 10.0f));
    Check("soft nan", SoftReach(NAN, 15.0f, 3.0f) == 0.0f);
}

void TestReach() {
    const Settings s = FirstDefaults();
    const float f[3] = {1, 0, 0}, b[3] = {-1, 0, 0}, l[3] = {0, 1, 0}, r[3] = {0, -1, 0},
                u[3] = {0, 0, 1}, d[3] = {0, 0, -1};
    Check("reach forward", Near(Reach(f, s), 15.0f));
    Check("reach back", Near(Reach(b, s), 5.0f));
    Check("reach sides", Near(Reach(l, s), 15.0f) && Near(Reach(r, s), 15.0f));
    Check("reach up", Near(Reach(u, s), 10.0f));
    Check("reach down", Near(Reach(d, s), 5.0f));
    const float k = 1.0f / std::sqrt(2.0f);
    const float bd[3] = {-k, 0, -k};
    const float reach = Reach(bd, s);
    Check("reach back and down", reach > 4.9f && reach < 5.1f, reach);
    // Smooth across forward/back: just either side of the side direction.
    const float a[3] = {1.0e-3f, 1.0f, 0.0f}, c[3] = {-1.0e-3f, 1.0f, 0.0f};
    Check("reach smooth across", Near(Reach(a, s), Reach(c, s), 1.0e-2f));
}

void TestHold() {
    const Settings s = FirstDefaults();
    float out[3];
    const float in[3] = {4.0f, -3.0f, 2.0f};
    Check("hold free", Hold(in, s, out) == Zone::Free && Near(out[0], 4.0f) &&
                           Near(out[1], -3.0f) && Near(out[2], 2.0f));
    const float far[3] = {-40.0f, 0.0f, 0.0f};
    Check("hold edge", Hold(far, s, out) == Zone::Edge && out[0] >= -5.0f - 1.0e-3f &&
                           out[0] < -4.9f, out[0]);
    const float cushion[3] = {13.5f, 0.0f, 0.0f};
    const Zone z = Hold(cushion, s, out);
    Check("hold cushion", z == Zone::Cushion && out[0] > 12.0f && out[0] < 13.5f, out[0]);
    const float nan[3] = {NAN, 1.0f, 0.0f};
    Check("hold nan", Hold(nan, s, out) == Zone::Free && Near(out[0], 0.0f) && Near(out[1], 1.0f));
    // The direction is kept.
    const float diag[3] = {30.0f, 30.0f, 0.0f};
    Hold(diag, s, out);
    Check("hold keeps direction", Near(out[0], out[1]) && Length(out) <= 15.0f + 1.0e-3f);
}

void TestPlace() {
    const Settings s = FirstDefaults();
    const float neck[3] = {100.0f, 200.0f, 150.0f};
    const float none[3] = {0.0f, 0.0f, 0.0f};
    float fwd[3], up[3];

    // Level, no lean: the eye `eye_forward` in front of the anchor and `eye_up` over it.
    ViewAxes(0.0f, 0.0f, fwd, up);
    Placed p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, s);
    Check("place valid", p.valid && p.zone == Zone::Free);
    Check("place level eye", Near(p.eye[0], 114.0f) && Near(p.eye[1], 200.0f) &&
                                 Near(p.eye[2], 180.0f), p.eye[0]);
    Check("place level, no lift", Near(p.lift, 0.0f) && Near(p.height, 30.0f));

    // Jin facing +Y: the eye is in front along +Y.
    ViewAxes(1.57079633f, 0.0f, fwd, up);
    p = Place(neck, neck, 1.57079633f, none, fwd, up, kBack, kDown, s);
    Check("place turned", Near(p.eye[0], 100.0f, 1.0e-3f) && Near(p.eye[1], 214.0f, 1.0e-3f),
          p.eye[1]);

    // Inside the bubble the player's neck moves 1:1.
    ViewAxes(0.0f, 0.0f, fwd, up);
    const float lean[3] = {5.0f, 3.0f, -2.0f};
    p = Place(neck, neck, 0.0f, lean, fwd, up, kBack, kDown, s);
    Check("place 1:1", Near(p.eye[0], 119.0f) && Near(p.eye[1], 203.0f) && Near(p.eye[2], 178.0f));

    // What his spine and legs already follow does not change the view inside the bubble.
    const float drawn[3] = {neck[0] + 4.0f, neck[1] + 2.0f, neck[2] - 1.0f};
    const Placed q = Place(neck, drawn, 0.0f, lean, fwd, up, kBack, kDown, s);
    Check("place drawn lean no change", Near(q.eye[0], p.eye[0]) && Near(q.eye[1], p.eye[1]) &&
                                            Near(q.eye[2], p.eye[2]));

    // Looking down is a rotation about the neck: never clamped, and the eye goes forward,
    // in front of the anchor, as on a real head.
    for (float pitch = 0.0f; pitch >= -90.0f; pitch -= 10.0f) {
        ViewAxes(0.0f, pitch, fwd, up);
        p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, s);
        Check("look down free", p.zone == Zone::Free, pitch);
        Check("look down ahead of the anchor", p.eye[0] - neck[0] >= s.eyeForward - 1.0e-3f,
              p.eye[0] - neck[0]);
    }
    ViewAxes(0.0f, -60.0f, fwd, up);
    p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, s);
    Check("60 down ahead", p.eye[0] - neck[0] > 16.0f, p.eye[0] - neck[0]);
    Check("60 down over", p.eye[2] - neck[2] > 4.0f, p.eye[2] - neck[2]);

    // Leaning far back: the neck held at most `back` behind the drawn pivot; looking down 80
    // degrees from there the eye is still in front of the anchor.
    const float backLean[3] = {-30.0f, 0.0f, 0.0f};
    ViewAxes(0.0f, -80.0f, fwd, up);
    p = Place(neck, neck, 0.0f, backLean, fwd, up, kBack, kDown, s);
    float pivot[3];
    Pivot(s, kBack, kDown, pivot);
    Check("back held", p.zone == Zone::Edge && p.neck[0] - (neck[0] + pivot[0]) >= -5.0f - 1e-3f,
          p.neck[0] - (neck[0] + pivot[0]));
    Check("back look down ahead", p.eye[0] - neck[0] > 9.0f, p.eye[0] - neck[0]);

    // His lean lagging ahead of the player (12 forward drawn, the player 5 back): measured
    // against the drawn neck, the view is still held at most `back` behind it.
    const float ahead[3] = {neck[0] + 12.0f, neck[1], neck[2]};
    const float playerBack[3] = {-5.0f, 0.0f, 0.0f};
    ViewAxes(0.0f, 0.0f, fwd, up);
    p = Place(neck, ahead, 0.0f, playerBack, fwd, up, kBack, kDown, s);
    Check("lagging lean held", p.neck[0] - (ahead[0] + pivot[0]) >= -5.0f - 1e-3f,
          p.neck[0] - (ahead[0] + pivot[0]));

    // A real crouch the legs follow: free, 1:1. Without the legs: held `down` under.
    const float crouch[3] = {0.0f, 0.0f, -40.0f};
    const float dropped[3] = {neck[0], neck[1], neck[2] - 38.0f};
    p = Place(neck, dropped, 0.0f, crouch, fwd, up, kBack, kDown, s);
    Check("crouch followed", p.zone == Zone::Free && Near(p.eye[2], neck[2] + 30.0f - 40.0f),
          p.eye[2]);
    p = Place(neck, neck, 0.0f, crouch, fwd, up, kBack, kDown, s);
    Check("crouch held", p.zone == Zone::Edge && p.neck[2] - (neck[2] + pivot[2]) >= -5.0f - 1e-3f,
          p.neck[2] - (neck[2] + pivot[2]));

    // No step anywhere: the view never moves further than the player's neck did.
    float last[3] = {};
    bool smooth = true;
    float worst = 0.0f;
    for (int i = 0; i <= 1200; ++i) {
        const float x = -60.0f + 0.1f * static_cast<float>(i);
        const float l[3] = {x, 0.3f * x, 0.1f * x};
        const Placed r = Place(neck, neck, 0.0f, l, fwd, up, kBack, kDown, s);
        if (i > 0) {
            const float step[3] = {r.eye[0] - last[0], r.eye[1] - last[1], r.eye[2] - last[2]};
            const float moved = Length(step);
            const float asked = 0.1f * std::sqrt(1.0f + 0.09f + 0.01f);
            worst = std::fmax(worst, moved / asked);
            smooth = smooth && moved <= asked * 1.05f;
        }
        for (int k = 0; k < 3; ++k) last[k] = r.eye[k];
    }
    Check("no step", smooth, worst);

    // Bad input.
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("place nan", !Place(bad, neck, 0.0f, none, fwd, up, kBack, kDown, s).valid);
    const float faraway[3] = {neck[0] + 500.0f, neck[1], neck[2]};
    Check("place far", !Place(neck, faraway, 0.0f, none, fwd, up, kBack, kDown, s).valid);
}

// The eye's floor and the skeleton (docs/CAMERA-ANCHOR.md section 8): with the defaults (14
// forward and 30 up of joint 12, the neck model 10.5 back and 14.7 down) looking down rotates
// the eye about the neck pivot (3.5 forward, 15.3 up of joint 12): forward over the chest, and
// never under the floor.
void TestFloor() {
    const Settings s = FirstDefaults();
    const float neck[3] = {0.0f, 0.0f, 150.0f};
    const float none[3] = {0.0f, 0.0f, 0.0f};
    float fwd[3], up[3];
    struct Row {
        float pitch, ahead, over;
    };
    // Without the floor, from the neck model alone.
    const Row rows[] = {{0.0f, 14.0f, 30.0f},   {-30.0f, 19.9f, 22.8f}, {-45.0f, 21.3f, 18.3f},
                        {-60.0f, 21.5f, 13.6f}, {-75.0f, 20.4f, 9.0f},  {-90.0f, 18.2f, 4.8f}};
    Settings bare = s;
    bare.eyeFloor = 0.0f;
    for (const Row& r : rows) {
        ViewAxes(0.0f, r.pitch, fwd, up);
        const Placed p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, bare);
        Check("skeleton: ahead of joint 12", Near(p.eye[0] - neck[0], r.ahead, 0.1f), p.eye[0]);
        Check("skeleton: over joint 12", Near(p.eye[2] - neck[2], r.over, 0.1f), p.eye[2] - neck[2]);
    }
    // With it: never under the floor, nothing at or over floor + ramp, and smooth.
    float last = 0.0f;
    bool smooth = true, above = true;
    for (float pitch = 0.0f; pitch >= -90.0f; pitch -= 0.5f) {
        ViewAxes(0.0f, pitch, fwd, up);
        const Placed p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, s);
        const float over = p.eye[2] - neck[2];
        above = above && over >= s.eyeFloor - 1.0e-3f;
        if (p.height >= s.eyeFloor + s.eyeRamp) {
            Check("floor: nothing over the ramp", Near(p.lift, 0.0f), p.lift);
        }
        if (pitch < 0.0f) smooth = smooth && std::fabs(over - last) < 0.5f;
        last = over;
    }
    Check("floor: never under it", above);
    Check("floor: smooth with the pitch", smooth);
    ViewAxes(0.0f, -90.0f, fwd, up);
    Placed p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, s);
    Check("floor: straight down, onto it", Near(p.eye[2] - neck[2], 12.0f, 0.01f) &&
                                               Near(p.lift, 7.2f, 0.1f), p.lift);
    // A real crouch his legs cannot follow, his drawn chest bent 8 cm forward: the player's
    // neck 20 cm under his drawn one. The bubble holds the neck 5 under, the floor the eye.
    const float drawnHigh[3] = {neck[0] + 8.0f, neck[1], neck[2] + 20.0f};
    ViewAxes(0.0f, -70.0f, fwd, up);
    p = Place(neck, drawnHigh, 0.0f, none, fwd, up, kBack, kDown, s);
    Check("floor: crouched, the eye over his neck", p.eye[2] - drawnHigh[2] >= s.eyeFloor - 1.0e-3f,
          p.eye[2] - drawnHigh[2]);
    Settings off = s;
    off.eyeFloor = 0.0f;
    ViewAxes(0.0f, -90.0f, fwd, up);
    p = Place(neck, neck, 0.0f, none, fwd, up, kBack, kDown, off);
    Check("floor: 0 is off", Near(p.lift, 0.0f) && p.eye[2] - neck[2] < 5.0f);
}

void TestWithLead() {
    const Settings s = FirstDefaults();
    const Settings l = WithLead(s, 10.0f);
    Check("lead: forward and sides", Near(l.forward, 10.0f) && Near(l.side, 10.0f));
    Check("lead: back stays shorter", Near(l.back, 5.0f));
    Check("lead: up and down kept", Near(l.up, s.up) && Near(l.down, s.down));
    Check("lead: the rest kept", Near(l.eyeUp, s.eyeUp) && Near(l.eyeFloor, s.eyeFloor));
    const Settings tight = WithLead(s, 4.0f);
    Check("lead: tight", Near(tight.back, 4.0f) && tight.soft <= 0.9f * 4.0f + 1.0e-4f, tight.soft);
    const Settings none = WithLead(s, 0.0f);
    Check("lead: 0 keeps the bubble", Near(none.forward, 15.0f));
    // Strict: a lead at the wall is held at 10 cm, in the cushion's way.
    float out[3];
    const float wall[3] = {30.0f, 0.0f, 0.0f};
    Check("lead: held", Hold(wall, l, out) == Zone::Edge && out[0] <= 10.0f + 1.0e-3f, out[0]);
}

void TestHandover() {
    Handover h;
    Check("handover first snaps", Near(h.Update(true, 1.0f, 0.2f), 1.0f));
    float w = 1.0f;
    for (int i = 0; i < 5; ++i) w = h.Update(false, 0.02f, 0.2f);
    Check("handover half way", w > 0.2f && w < 0.8f, w);
    Check("handover right eye holds", Near(h.Update(false, 0.0f, 0.2f), w));
    for (int i = 0; i < 10; ++i) w = h.Update(false, 0.02f, 0.2f);
    Check("handover out", Near(w, 0.0f));
    Check("handover gap snaps", Near(h.Update(true, 0.8f, 0.2f), 1.0f));
    Check("handover none", Near(h.Update(false, 0.01f, 0.0f), 0.0f));
}

}  // namespace

int main() {
    TestSettings();
    TestSoftReach();
    TestReach();
    TestHold();
    TestPlace();
    TestFloor();
    TestWithLead();
    TestHandover();
    std::printf("anchor_bubble_selftest: %d of %d checks passed\n", g_checks - g_failures,
                g_checks);
    return g_failures == 0 ? 0 : 1;
}
