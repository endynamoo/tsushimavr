// Offline checks for the free reins (ReinFree.h): reins.txt's auto_grab and free-rope lines,
// the start from the game's pose, the drape from the bit to the saddle front, the neck, the
// rope's length (never stretched: slid through the fist, then stopped short of the hand), a
// grab with no pop, the ease to within reach, the let-go with no pop, two hands on one rein,
// one hand in the middle on both, the horse's head swinging (backing up and turning), a reset,
// NaN guards, mirror symmetry, determinism, both eyes alike, and Reins.h's distance to the rope.
// Run: build\bin\rein_free_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/ReinFree.h"
#include "game/Reins.h"

using namespace tsv;
using reinfree::FreeRope;
using reinfree::Input;
using reinfree::kNodes;
using reinfree::Output;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

constexpr float kDt = 1.0f / 90.0f;

void Identity(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// A palm: turned `yaw` about z, at `at`.
void Palm(float yaw, const float at[3], float m[16]) {
    Identity(m);
    m[0] = std::cos(yaw);
    m[1] = std::sin(yaw);
    m[4] = -std::sin(yaw);
    m[5] = std::cos(yaw);
    m[12] = at[0];
    m[13] = at[1];
    m[14] = at[2];
}

// The rein's model space: x forward, y left, z up. The left rein: bit, middle, hand end (in
// his palm, the game's pose); the right is the left mirrored (y to -y). The saddle front (the
// rest) and the neck (body to head) as a horse has them.
Input Scene() {
    Input in;
    const float left[3][3] = {{90.0f, 9.0f, 150.0f}, {40.0f, 14.0f, 175.0f}, {-5.0f, 15.0f, 185.0f}};
    for (int r = 0; r < 2; ++r) {
        in.links[r] = 3;
        for (int j = 0; j < 3; ++j) {
            in.pts[r][j][0] = left[j][0];
            in.pts[r][j][1] = r == 0 ? left[j][1] : -left[j][1];
            in.pts[r][j][2] = left[j][2];
        }
        in.rest[r][0] = 5.0f;
        in.rest[r][1] = r == 0 ? 12.0f : -12.0f;
        in.rest[r][2] = 160.0f;
        in.restOk[r] = true;
    }
    const float neck[4][3] = {{10.0f, 0.0f, 160.0f}, {35.0f, 0.0f, 168.0f}, {60.0f, 0.0f, 172.0f},
                              {85.0f, 0.0f, 165.0f}};
    std::memcpy(in.neck, neck, sizeof(neck));
    in.neckCount = 4;
    in.dt = kDt;
    return in;
}

// The rope as it was first built: the spot kept where it was (no fist), and no give. The fist's
// own checks (TestFist*) use FistConfig.
rope::Config Config() {
    rope::Config c;
    c.mode = rope::Mode::On;
    c.fist = false;
    c.give = 1.0f;
    return c;
}

rope::Config FistConfig() {
    rope::Config c;
    c.mode = rope::Mode::On;
    return c;
}

float MostMove(const Output& a, const Output& b) {
    float most = 0.0f;
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            most = std::fmax(most, rope::Apart(a.pts[r][j], b.pts[r][j]));
        }
    }
    return most;
}

// The rope's own lengths (its shape: points and grabs): the most any piece is stretched past its
// length, as a share of a segment, and the whole.
void Lengths(const FreeRope& f, int r, float* worstShare, float* total) {
    const float seg = f.length(r) / (kNodes - 1);
    *worstShare = 0.0f;
    *total = 0.0f;
    const auto p = f.shape(r);
    const float* arc = f.shapeArc(r);
    for (int i = 0; i + 1 < f.shapeCount(r); ++i) {
        const float l = rope::Apart(p[i], p[i + 1]);
        *total += l;
        // Stretched only: a piece shorter than its length is slack (a fold), not broken.
        *worstShare = std::fmax(*worstShare, (l - (arc[i + 1] - arc[i])) / seg);
    }
}

// cm from `p` to the rope as it is (its points).
float OffRope(const FreeRope& f, int r, const float p[3]) {
    return rope::Closest(f.shape(r), f.shapeCount(r), p).cm;
}

bool AllFinite(const Output& o) {
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            if (!rope::Finite3(o.pts[r][j])) {
                return false;
            }
        }
    }
    return true;
}

Output Run(FreeRope& f, const rope::Config& c, Input in, float seconds, Output* last = nullptr,
           float* mostMove = nullptr) {
    Output out;
    Output prev;
    bool have = false;
    float most = 0.0f;
    const int images = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < images; ++i) {
        out = f.Update(c, in);
        if (have) {
            most = std::fmax(most, MostMove(prev, out));
        }
        prev = out;
        have = true;
    }
    if (last) {
        *last = out;
    }
    if (mostMove) {
        *mostMove = most;
    }
    return out;
}

void TestParse() {
    int bad = 0;
    rope::Config c = rope::Parse(true, "", &bad);
    Check("parse: auto_grab is off by default, the rope on", !c.autoGrab &&
                                                              c.mode == rope::Mode::On && bad == 0);
    c = rope::Parse(true, "auto_grab on\n", &bad);
    Check("parse: auto_grab on", c.autoGrab && bad == 0);
    c = rope::Parse(true, "Auto_Grab ON\r\nrope auto_grab off\n", &bad);
    Check("parse: rope auto_grab off, the last line wins", !c.autoGrab && bad == 0);
    c = rope::Parse(true, "auto_grab maybe\n", &bad);
    Check("parse: auto_grab with a wrong word is counted", !c.autoGrab && bad == 1);
    c = rope::Parse(true, "36 24 12 16\nauto_grab on\nrope probe\n", &bad);
    Check("parse: the reins' numbers are not rope lines", c.autoGrab &&
                                                          c.mode == rope::Mode::Probe && bad == 0);
    c = rope::Parse(true, "rope length 120\n", &bad);
    Check("parse: rope length", Near(c.length, 120.0f, 1e-6f) && bad == 0);
    c = rope::Parse(true, "rope length 120\nrope length auto\nrope length 900\n", &bad);
    Check("parse: rope length auto; too long counted", c.length == 0.0f && bad == 1);
    c = rope::Parse(true, "rope neck off\n", &bad);
    Check("parse: rope neck off", c.neck == 0.0f && bad == 0);
    c = rope::Parse(true, "rope neck 12\nrope neck 99\n", &bad);
    Check("parse: rope neck cm; out of range counted", Near(c.neck, 12.0f, 1e-6f) && bad == 1);
    c = rope::Parse(true, "rope neck auto\n", &bad);
    Check("parse: rope neck auto", c.neck < 0.0f && bad == 0);
    c = rope::Parse(true, "rope rest left 5\nrope rest right 11\nrope rest right 13\n"
                          "rope rest left 2.5\n", &bad);
    Check("parse: rope rest left/right; out of the job or not whole counted",
          c.rest[0] == 5 && c.rest[1] == 11 && bad == 2);
    c = rope::Parse(true, "rope both 5\nrope settle 1\nrope settle 0\n", &bad);
    Check("parse: rope both, rope settle", Near(c.both, 5.0f, 1e-6f) &&
                                               Near(c.settle, 1.0f, 1e-6f) && bad == 1);
    Check("parse: Same sees auto_grab and the free-rope numbers",
          !rope::Same(rope::Parse(true, "auto_grab on"), rope::Parse(true, "")) &&
              !rope::Same(rope::Parse(true, "rope length 100"), rope::Parse(true, "")) &&
              !rope::Same(rope::Parse(true, "rope rest left 3"), rope::Parse(true, "")) &&
              rope::Same(rope::Parse(true, "auto_grab off"), rope::Parse(true, "")));
}

void TestStartAndDrape() {
    const rope::Config c = Config();
    Input in = Scene();
    FreeRope f;
    const Output first = f.Update(c, in);
    bool same = true;
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            same = same && rope::Apart(first.pts[r][j], in.pts[r][j]) < 1e-3f;
        }
    }
    Check("start: the first image is the game's pose (no pop on getting on)",
          same && first.write[0] && first.write[1]);
    const float auto0 = reinfree::kAutoScale * rope::Apart(in.pts[0][0], in.rest[0]);
    Check("start: the auto length is 1.2 times the bit to the saddle front",
          Near(f.length(0), auto0, 1e-3f) && Near(f.length(1), auto0, 1e-3f));
    Output last;
    float most = 0.0f;
    Run(f, c, in, 1.5f, &last, &most);
    Check("getting on: no joint jumps more than 3 cm in an image", most < 3.0f);
    Output settled = Run(f, c, in, 4.0f, &last, &most);
    const Output again = f.Update(c, in);
    Check("drape: settled (under 0.05 cm in an image)", MostMove(settled, again) < 0.05f);
    Check("drape: the bit stays the game's",
          rope::Apart(again.pts[0][0], in.pts[0][0]) < 1e-3f &&
              rope::Apart(again.pts[1][0], in.pts[1][0]) < 1e-3f);
    Check("drape: each rein's hand end hangs at the saddle front (within 1.5 cm)",
          again.hang[0] >= 0.0f && again.hang[0] < 1.5f && again.hang[1] >= 0.0f &&
              again.hang[1] < 1.5f &&
              rope::Apart(again.pts[0][2], in.rest[0]) < 2.0f &&
              rope::Apart(again.pts[1][2], in.rest[1]) < 2.0f);
    float worst = 0.0f, total = 0.0f;
    Lengths(f, 0, &worst, &total);
    Check("drape: no segment stretched by more than 2%, the whole within 2%",
          worst < 0.02f && Near(total, f.length(0), 0.02f * f.length(0)));
    // It sags: the middle of the rope is below the line from the bit to the rest.
    const auto p = f.shape(0);
    float mid[3];
    rope::Lerp3(p[0], in.rest[0], 0.5f, mid);
    Check("drape: it hangs (the middle at least 3 cm below the straight line)",
          p[kNodes / 2][2] < mid[2] - 3.0f);
    // The neck: no point inside it.
    bool outside = true;
    for (int r = 0; r < 2; ++r) {
        for (int i = 1; i < f.shapeCount(r); ++i) {
            float at[3];
            const float d = reinfree::NearestOnNeck(in.neck, in.neckCount, f.shape(r)[i], at);
            outside = outside && d >= again.neck[r] - 0.3f;
        }
    }
    Check("drape: it lies on the neck, never in it", again.neck[0] > 3.0f && outside);
    Check("drape: nothing written is NaN", AllFinite(again));
}

// A rope settled, then a hand at a spot on the left rein.
struct Held {
    FreeRope f;
    rope::Config c = Config();
    Input in = Scene();
    Output before, took;
};

void Settle(Held& h) { Run(h.f, h.c, h.in, 5.0f, &h.before); }

void TestGrab() {
    Held h;
    Settle(h);
    const float L = h.f.length(0);
    float spot[3];
    h.f.At(0, 0.8f * L, spot);
    // The palm 6 cm above the spot.
    float palmAt[3] = {spot[0], spot[1], spot[2] + 6.0f};
    Palm(0.3f, palmAt, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.before = h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    h.took = h.f.Update(h.c, h.in);
    Check("grab: the left hand took the left rein only",
          h.took.took[0] && h.f.hand(0).rein[0].on && !h.f.hand(0).rein[1].on);
    // The nearest spot of the rein: on the rope or on the rein as drawn (its joints, bout 239),
    // whichever is nearer, as a place along the rope.
    reinfree::CurveSpot nearest =
        reinfree::NearestOnCurve(h.f.shape(0), h.f.shapeArc(0), h.f.shapeCount(0), palmAt);
    const reinfree::CurveSpot drawn =
        reinfree::NearestOnCurve(h.before.pts[0], h.f.jointArcs(0), 3, palmAt);
    if (drawn.seg >= 0 && drawn.cm < nearest.cm) {
        nearest = drawn;
    }
    Check("grab: at the spot of the rein nearest the palm (rope or drawn), along the rope",
          Near(h.f.hand(0).rein[0].s, nearest.arc, 0.5f) &&
              Near(h.f.hand(0).rein[0].found, nearest.cm, 0.3f) && nearest.cm <= 6.0f);
    Check("grab: no pop at the press (under 0.5 cm)", MostMove(h.before, h.took) < 0.5f);
    float most = 0.0f;
    Output last;
    Run(h.f, h.c, h.in, 1.0f, &last, &most);
    const reinfree::Grip& g = h.f.hand(0).rein[0];
    float target[3];
    rope::Transform(h.in.palm[0], g.local, target);
    Check("grab: held, the rope runs through its spot in the hand (within 0.5 cm)",
          OffRope(h.f, 0, target) < 0.5f);
    Check("grab: its distance off the palm is kept (within reach: no snap)",
          Near(rope::Len(g.local), g.cm, 1e-3f));
    Check("grab: the hold eases in, no jump over 3 cm in an image", most < 3.0f);
    // The hand moves up 20 cm and forward 10 over a second: the spot goes with it.
    bool on = true;
    float worstShare = 0.0f;
    for (int i = 1; i <= 90; ++i) {
        const float k = static_cast<float>(i) / 90.0f;
        const float moved[3] = {palmAt[0] + 10.0f * k, palmAt[1], palmAt[2] + 20.0f * k};
        Palm(0.3f, moved, h.in.palm[0]);
        h.f.Update(h.c, h.in);
        rope::Transform(h.in.palm[0], g.local, target);
        on = on && OffRope(h.f, 0, target) < 1.0f;
        float w = 0.0f, t = 0.0f;
        Lengths(h.f, 0, &w, &t);
        worstShare = std::fmax(worstShare, w);
    }
    Check("grab: the spot follows a moving hand (within 1 cm each image)", on);
    Check("grab: the rope keeps its length while moved (2%)", worstShare < 0.02f);
    // Let go: no pop, and the rein hangs back at the saddle.
    const Output held = h.f.Update(h.c, h.in);
    h.in.held[0] = false;
    const Output let = h.f.Update(h.c, h.in);
    Check("let go: the hand lets go", let.letGo[0] && !h.f.hand(0).held);
    Check("let go: no pop (under 1 cm)", MostMove(held, let) < 1.0f);
    Run(h.f, h.c, h.in, 2.0f, &last, &most);
    Check("let go: no joint jumps more than 3 cm in an image after", most < 3.0f);
    Run(h.f, h.c, h.in, 3.0f, &last);
    Check("let go: the rein hangs back at the saddle front (within 1.5 cm)",
          last.hang[0] >= 0.0f && last.hang[0] < 1.5f);
}

void TestFarGrabEases() {
    Held h;
    Settle(h);
    float spot[3];
    h.f.At(0, 0.6f * h.f.length(0), spot);
    const float palmAt[3] = {spot[0], spot[1] + 18.0f, spot[2]};
    Palm(0.0f, palmAt, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.before = h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    h.took = h.f.Update(h.c, h.in);
    // The spot in the hand eases in smoothly; the rest of the rope moves no faster than its cap
    // (the end may lift off the saddle and swing: that is the rope, not a pop).
    float most = 0.0f, spotMost = 0.0f;
    Output prev = h.took;
    float spotWas[3];
    rope::Transform(h.in.palm[0], h.f.hand(0).rein[0].local, spotWas);
    for (int i = 0; i < 54; ++i) {
        const Output o = h.f.Update(h.c, h.in);
        most = std::fmax(most, MostMove(prev, o));
        prev = o;
        float spotNow[3];
        rope::Transform(h.in.palm[0], h.f.hand(0).rein[0].local, spotNow);
        spotMost = std::fmax(spotMost, rope::Apart(spotNow, spotWas));
        std::memcpy(spotWas, spotNow, sizeof(spotWas));
    }
    Check("far grab: no pop at the press", MostMove(h.before, h.took) < 0.5f);
    Check("far grab: comes to within reach of the palm",
          Near(rope::Len(h.f.hand(0).rein[0].local), h.c.reach, 1e-3f));
    Check("far grab: the spot eases into the hand (under 1.5 cm in an image)", spotMost < 1.5f);
    Check("far grab: nothing faster than the rope's cap", most <= reinfree::kMostSpeed * kDt);
}

void TestLength() {
    Held h;
    Settle(h);
    const float L = h.f.length(0);
    float spot[3];
    h.f.At(0, 0.5f * L, spot);
    Palm(0.0f, spot, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    h.f.Update(h.c, h.in);
    const float s0 = h.f.hand(0).rein[0].s;
    // The hand goes 3 rope lengths back from the bit, over 1.5 s.
    const float* bit = h.in.pts[0][0];
    const float away[3] = {bit[0] - 3.0f * L, bit[1] + 10.0f, bit[2] + 30.0f};
    bool kept = true, spotOk = true, finite = true;
    float slid = 0.0f, taut = 1.0f;
    for (int i = 1; i <= 135; ++i) {
        const float k = static_cast<float>(i) / 135.0f;
        float at[3];
        rope::Lerp3(spot, away, k, at);
        Palm(0.0f, at, h.in.palm[0]);
        const Output o = h.f.Update(h.c, h.in);
        float w = 0.0f, total = 0.0f;
        Lengths(h.f, 0, &w, &total);
        kept = kept && total <= 1.02f * L;
        const reinfree::Grip& g = h.f.hand(0).rein[0];
        float s[3];
        h.f.At(0, g.s, s);
        spotOk = spotOk && rope::Apart(s, bit) <= g.s + 0.5f;
        finite = finite && AllFinite(o);
        slid += o.slid[0];
        taut = std::fmax(taut, o.taut[0]);
    }
    const reinfree::Grip& g = h.f.hand(0).rein[0];
    Check("length: pulled 3 lengths away, the rope is never longer than itself (2%)", kept);
    Check("length: the spot is never further from the bit than the rope to it", spotOk);
    Check("length: the rein slid through the fist to its end", slid > 0.0f && g.s > s0 &&
                                                                Near(g.s, L, 1e-3f));
    Check("length: past its end the rope stops short of the hand (taut)", taut > 1.5f);
    // Straight: the middle on the line from the bit to the hand.
    const auto p = h.f.shape(0);
    const int last = h.f.shapeCount(0) - 1;
    const float line = reins::SegmentDistance(p[last / 2], p[0], p[last]);
    Check("length: taut, it lies about straight (the middle within 8 cm of the line)",
          line < 8.0f);
    Check("length: nothing NaN", finite);
}

void TestTwoHandsOneRein() {
    Held h;
    Settle(h);
    const float L = h.f.length(0);
    float a[3], b[3];
    h.f.At(0, 0.4f * L, a);
    h.f.At(0, 0.9f * L, b);
    Palm(0.0f, a, h.in.palm[0]);
    Palm(0.0f, b, h.in.palm[1]);
    h.in.palmOk[0] = h.in.palmOk[1] = true;
    h.f.Update(h.c, h.in);
    h.in.held[0] = h.in.held[1] = true;
    h.f.Update(h.c, h.in);
    Check("two hands: both on the left rein",
          h.f.hand(0).rein[0].on && h.f.hand(1).rein[0].on && !h.f.hand(1).rein[1].on);
    // Both hands lift 8 cm.
    a[2] += 8.0f;
    b[2] += 8.0f;
    Palm(0.0f, a, h.in.palm[0]);
    Palm(0.0f, b, h.in.palm[1]);
    Output last;
    Run(h.f, h.c, h.in, 1.0f, &last);
    bool on = true;
    for (int hand = 0; hand < 2; ++hand) {
        const reinfree::Grip& g = h.f.hand(hand).rein[0];
        float target[3];
        rope::Transform(h.in.palm[hand], g.local, target);
        on = on && OffRope(h.f, 0, target) < 0.5f;
    }
    float w = 0.0f, total = 0.0f;
    Lengths(h.f, 0, &w, &total);
    Check("two hands: the rope runs through both spots (0.5 cm)", on);
    Check("two hands: the rope keeps its length (2%)", w < 0.02f && last.grabs[0] == 2);
}

void TestMiddleTakesBoth() {
    Held h;
    Settle(h);
    // Between the two reins, 0.85 of the way from the bit, 1.5 cm off the middle.
    float l[3], r[3], mid[3];
    h.f.At(0, 0.85f * h.f.length(0), l);
    h.f.At(1, 0.85f * h.f.length(1), r);
    rope::Lerp3(l, r, 0.5f, mid);
    mid[1] += 1.5f;
    Palm(0.0f, mid, h.in.palm[1]);
    h.in.palmOk[1] = true;
    h.f.Update(h.c, h.in);
    h.in.held[1] = true;
    const Output took = h.f.Update(h.c, h.in);
    Check("middle: one hand between the reins takes both",
          took.took[1] && h.f.hand(1).rein[0].on && h.f.hand(1).rein[1].on);
    Output last;
    Run(h.f, h.c, h.in, 1.0f, &last);
    bool near = true;
    for (int rein = 0; rein < 2; ++rein) {
        float at[3];
        h.f.At(rein, h.f.hand(1).rein[rein].s, at);
        near = near && rope::Apart(at, mid) <= h.c.reach + 0.5f;
    }
    Check("middle: both reins come into that fist (within reach)", near && last.grabs[0] == 1 &&
                                                                    last.grabs[1] == 1);
    // Near one rein only: that one alone.
    Held k;
    Settle(k);
    float spot[3];
    k.f.At(1, 0.7f * k.f.length(1), spot);
    spot[2] += 3.0f;
    Palm(0.0f, spot, k.in.palm[0]);
    k.in.palmOk[0] = true;
    k.f.Update(k.c, k.in);
    k.in.held[0] = true;
    k.f.Update(k.c, k.in);
    Check("either hand, either rein: the left hand on the right rein alone",
          k.f.hand(0).rein[1].on && !k.f.hand(0).rein[0].on);
}

void TestHeadSwings() {
    Held h;
    Settle(h);
    // Held at the hand end, then the horse's head swings 40 cm to the side and back (backing up
    // and turning), and the horse tilts 10 degrees, for 3 s.
    float spot[3];
    h.f.At(0, 0.95f * h.f.length(0), spot);
    Palm(0.0f, spot, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    const Input base = h.in;
    bool finite = true, noReset = true;
    float worst = 0.0f, most = 0.0f;
    Output prev = h.f.Update(h.c, h.in);
    for (int i = 0; i < 270; ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float swing = 40.0f * std::sin(t * 6.2831853f / 0.6f);
        for (int r = 0; r < 2; ++r) {
            h.in.pts[r][0][1] = base.pts[r][0][1] + swing;
            h.in.pts[r][0][0] = base.pts[r][0][0] - std::fabs(swing) * 0.3f;
        }
        const float tilt = 0.1745f * std::sin(t * 3.0f);
        h.in.down[0] = std::sin(tilt);
        h.in.down[2] = -std::cos(tilt);
        const Output o = h.f.Update(h.c, h.in);
        finite = finite && AllFinite(o);
        noReset = noReset && !o.reset[0] && !o.reset[1];
        float w = 0.0f, total = 0.0f;
        Lengths(h.f, 0, &w, &total);
        worst = std::fmax(worst, w);
        if (i > 0) {
            // A rope point moves at most its speed cap plus the bit's own swing.
            for (int r = 0; r < 2; ++r) {
                for (int j = 1; j < 3; ++j) {
                    most = std::fmax(most, rope::Apart(o.pts[r][j], prev.pts[r][j]));
                }
            }
        }
        prev = o;
    }
    Check("swing: the head swinging 40 cm, nothing NaN and no restart", finite && noReset);
    Check("swing: the held rope keeps its length (5%)", worst < 0.05f);
    Check("swing: no rope joint moves faster than its cap (about 9 cm in an image)",
          most <= reinfree::kMostSpeed * kDt + 1.0f);
}

void TestResetAndGuards() {
    Held h;
    Settle(h);
    // The horse is somewhere else at once (a new horse or a teleport): it starts again.
    Input far = h.in;
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            far.pts[r][j][0] += 1000.0f;
        }
        far.rest[r][0] += 1000.0f;
    }
    const Output o = h.f.Update(h.c, far);
    bool game = true;
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            game = game && rope::Apart(o.pts[r][j], far.pts[r][j]) < 1e-3f;
        }
    }
    Check("reset: a rope that went far starts again from the game's pose",
          o.reset[0] && o.reset[1] && game && AllFinite(o));
    // NaN palms and NaN game joints.
    Held n;
    Settle(n);
    for (float& v : n.in.palm[0]) {
        v = NAN;
    }
    n.in.palmOk[0] = true;
    n.in.held[0] = true;
    const Output a = n.f.Update(n.c, n.in);
    Check("guard: a NaN palm takes nothing, writes nothing NaN",
          !a.took[0] && !n.f.hand(0).held && AllFinite(a));
    FreeRope fresh;
    Input bad = Scene();
    bad.pts[0][1][2] = NAN;
    const Output b = fresh.Update(Config(), bad);
    Check("guard: a NaN game joint leaves that rein alone (not written), the other goes",
          !b.write[0] && b.write[1] && rope::Finite3(b.pts[1][1]));
    Input nodt = Scene();
    nodt.dt = NAN;
    const Output c = fresh.Update(Config(), nodt);
    Check("guard: a NaN dt is no time", AllFinite(c) && c.steps == 0);
    // Dismount and get on again: Reset, and the first image is the game's again.
    n.f.Reset();
    const Input sc = Scene();
    const Output d = n.f.Update(n.c, sc);
    Check("reset: after getting off and on, the first image is the game's pose",
          rope::Apart(d.pts[0][2], sc.pts[0][2]) < 1e-3f && !n.f.hand(0).held);
}

Input Mirror(const Input& in) {
    Input m = in;
    for (int r = 0; r < 2; ++r) {
        m.links[r] = in.links[1 - r];
        m.restOk[r] = in.restOk[1 - r];
        for (int j = 0; j < rope::kMostLinks; ++j) {
            for (int k = 0; k < 3; ++k) {
                m.pts[r][j][k] = in.pts[1 - r][j][k] * (k == 1 ? -1.0f : 1.0f);
            }
        }
        for (int k = 0; k < 3; ++k) {
            m.rest[r][k] = in.rest[1 - r][k] * (k == 1 ? -1.0f : 1.0f);
        }
    }
    for (int i = 0; i < in.neckCount; ++i) {
        m.neck[i][1] = -in.neck[i][1];
    }
    m.down[1] = -in.down[1];
    for (int h = 0; h < 2; ++h) {
        m.palmOk[h] = in.palmOk[1 - h];
        m.held[h] = in.held[1 - h];
        // A mirrored palm: y flipped on both sides (rows and columns).
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                const float s = ((row == 1) != (col == 1)) ? -1.0f : 1.0f;
                m.palm[h][row * 4 + col] = in.palm[1 - h][row * 4 + col] * s;
            }
        }
    }
    return m;
}

void TestMirrorAndDeterminism() {
    const rope::Config c = Config();
    FreeRope a, b, d;
    Input in = Scene();
    // The right hand takes the left rein, at 0.7, and lifts.
    for (int i = 0; i < 300; ++i) {
        if (i == 200) {
            float spot[3];
            a.At(0, 0.7f * a.length(0), spot);
            spot[2] += 4.0f;
            Palm(0.2f, spot, in.palm[1]);
            in.palmOk[1] = true;
            in.held[1] = true;
        }
        if (i > 200) {
            in.palm[1][14] += 0.1f;
        }
        const Output oa = a.Update(c, in);
        const Output ob = b.Update(c, Mirror(in));
        const Output od = d.Update(c, in);
        if (i == 299) {
            bool mirrored = true, same = true;
            for (int r = 0; r < 2; ++r) {
                for (int j = 0; j < 3; ++j) {
                    const float* p = oa.pts[r][j];
                    const float* q = ob.pts[1 - r][j];
                    mirrored = mirrored && Near(p[0], q[0], 1e-2f) && Near(p[1], -q[1], 1e-2f) &&
                               Near(p[2], q[2], 1e-2f);
                    same = same && std::memcmp(p, od.pts[r][j], 3 * sizeof(float)) == 0;
                }
            }
            Check("mirror: the left hand on the right rein is the right on the left, mirrored",
                  mirrored && b.hand(0).rein[1].on && a.hand(1).rein[0].on);
            Check("determinism: the same images give the same rope, bit for bit", same);
        }
    }
    // Both eyes: a second image with no time gives the same rope.
    Input eye = in;
    eye.dt = 0.0f;
    const Output first = a.Update(c, in);
    const Output second = a.Update(c, eye);
    bool same = true;
    for (int r = 0; r < 2; ++r) {
        for (int j = 0; j < 3; ++j) {
            same = same && std::memcmp(first.pts[r][j], second.pts[r][j], 3 * sizeof(float)) == 0;
        }
    }
    Check("both eyes: the second eye's image (no time) is the same rope", same);
}

void TestReinsDistance() {
    reins::Config c;
    c.on = true;
    reins::Pose pose;
    pose.known = pose.riding = true;
    const float hand[3] = {0.0f, 0.0f, 0.0f};
    const float barDistance = reins::ReinDistance(c, pose, hand);
    pose.rope = true;
    pose.ropePoints[0] = 2;
    const float a[3] = {100.0f, 50.0f, 0.0f}, b[3] = {100.0f, -50.0f, 0.0f};
    std::memcpy(pose.ropeLine[0][0], a, sizeof(a));
    std::memcpy(pose.ropeLine[0][1], b, sizeof(b));
    Check("reins: with the free reins known, only they are the reins (the bar is not)",
          Near(reins::ReinDistance(c, pose, hand), 100.0f, 1e-3f) && barDistance < 100.0f);
    pose.ropePoints[0] = 0;
    Check("reins: no rope points, the bar as before",
          Near(reins::ReinDistance(c, pose, hand), barDistance, 1e-4f));
}

}  // namespace


// The fist's middle for hand `h` in the world (the palm * its fist point).
void FistAt(const FreeRope& f, const Input& in, int h, int r, float out[3]) {
    rope::Transform(in.palm[h], f.hand(h).rein[r].fist, out);
}

void TestFistParse() {
    int bad = 0;
    rope::Config c = rope::Parse(true, "", &bad);
    Check("fist parse: on by default, give 1.12", c.fist && Near(c.give, 1.12f, 1e-6f) && bad == 0);
    c = rope::Parse(true, "rope fist off\nrope give 1.0\n", &bad);
    Check("fist parse: rope fist off, rope give 1.0", !c.fist && Near(c.give, 1.0f, 1e-6f) &&
                                                          bad == 0);
    c = rope::Parse(true, "rope fist -6 -2 -1.5\nrope give 2\nrope fist maybe\n", &bad);
    Check("fist parse: the fist's place; a give out of range and a wrong word counted",
          c.fist && Near(c.fistAt[0], -6.0f, 1e-6f) && Near(c.fistAt[2], -1.5f, 1e-6f) &&
              Near(c.give, 1.12f, 1e-6f) && bad == 2);
    rope::Config d = rope::Parse(true, "", &bad);
    Check("fist parse: Same sees the fist and the give", !rope::Same(c, d));
    // The gesture's words are not the rope's (counted by neither as wrong).
    rope::Parse(true, "steer gesture\nwhip 6\ndecay 8\n", &bad);
    Check("fist parse: the steer words are not rope lines", bad == 0);
}

void TestFist() {
    Held h;
    h.c = FistConfig();
    Settle(h);
    const float L = h.f.length(0);
    float spot[3];
    h.f.At(0, 0.6f * L, spot);
    // The left palm 6 cm above the spot: its fist is not on the rope at the press.
    float palmAt[3] = {spot[0], spot[1], spot[2] + 6.0f};
    Palm(0.3f, palmAt, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.before = h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    h.took = h.f.Update(h.c, h.in);
    const reinfree::Grip& g = h.f.hand(0).rein[0];
    Check("fist: the left hand took the left rein, its fist the right's mirrored",
          h.took.took[0] && g.on && Near(g.fist[0], -h.c.fistAt[0], 1e-6f) &&
              Near(g.fist[1], -h.c.fistAt[1], 1e-6f) && Near(g.fist[2], -h.c.fistAt[2], 1e-6f));
    Check("fist: no pop at the press (under 0.5 cm)", MostMove(h.before, h.took) < 0.5f);
    // The spot eases into the fist: under 1.5 cm an image; the rest of the rope no faster than
    // its cap (the end may lift off the saddle and swing: that is the rope, not a pop).
    float most = 0.0f, spotMost = 0.0f;
    Output last = h.took;
    float spotWas[3];
    rope::Transform(h.in.palm[0], g.local, spotWas);
    for (int i = 0; i < 90; ++i) {
        const Output o = h.f.Update(h.c, h.in);
        most = std::fmax(most, MostMove(last, o));
        last = o;
        float spotNow[3];
        rope::Transform(h.in.palm[0], g.local, spotNow);
        spotMost = std::fmax(spotMost, rope::Apart(spotNow, spotWas));
        std::memcpy(spotWas, spotNow, sizeof(spotWas));
    }
    float fist[3];
    FistAt(h.f, h.in, 0, 0, fist);
    Check("fist: the spot eased into the fist (the local spot is the fist's middle)",
          Near(g.w, 1.0f, 1e-4f) && rope::Apart(g.local, g.fist) < 1e-3f);
    Check("fist: the rope runs through the middle of the fist (within 0.5 cm)",
          OffRope(h.f, 0, fist) < 0.5f && last.fistOff[0] >= 0.0f && last.fistOff[0] < 0.5f);
    Check("fist: the spot eases into the fist (under 1.5 cm an image), nothing past the cap",
          spotMost < 1.5f && most <= reinfree::kMostSpeed * kDt);
    float between[3];
    rope::Lerp3(last.pts[0][1], last.pts[0][2], 0.5f, between);
    Check("fist: the rope through the fist is drawn between two joints (its entry and exit), "
          "the fist between them (within 1 cm), throughCm apart",
          last.atGrab[0][1] == 0 && last.atGrab[0][2] == 0 && last.role[0][1] == 1 &&
              last.role[0][2] == 2 && rope::Apart(between, fist) < 1.0f &&
              Near(rope::Apart(last.pts[0][1], last.pts[0][2]), h.c.throughCm, 0.5f) &&
              Near(last.nearHand[0], h.c.throughCm, 0.5f));
    const float aimLen = rope::Len(last.aim[0][1]);
    Check("fist: that joint aims along the fist's axis (a unit axis, a share 0 to 1)",
          Near(aimLen, 1.0f, 1e-3f) && last.aimShare[0][1] >= 0.0f &&
              last.aimShare[0][1] <= 1.0f);
    // The axis turned toward the rope's hand end.
    float o[3], tip[3], toward[3], a[3], b[3];
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    rope::Transform(h.in.palm[0], zero, o);
    rope::Transform(h.in.palm[0], g.axis, tip);
    h.f.At(0, g.s - 3.0f, a);
    h.f.At(0, g.s + 3.0f, b);
    for (int k = 0; k < 3; ++k) {
        toward[k] = b[k] - a[k];
        tip[k] -= o[k];
    }
    Check("fist: the axis points along the rope toward its hand end", rope::Dot(tip, toward) > 0.0f);
    Check("fist: the right rein's middle joint is not moved (no hand on it)",
          last.atGrab[1][1] == -1);
    // The hand moves: the fist stays on the rope.
    bool on = true;
    for (int i = 1; i <= 90; ++i) {
        const float k = static_cast<float>(i) / 90.0f;
        const float moved[3] = {palmAt[0] - 8.0f * k, palmAt[1] + 4.0f * k, palmAt[2] + 12.0f * k};
        Palm(0.3f + 0.4f * k, moved, h.in.palm[0]);
        const Output out = h.f.Update(h.c, h.in);
        on = on && out.fistOff[0] < 1.0f;
    }
    Check("fist: a moving hand keeps the rope in its fist (within 1 cm each image)", on);
    // Let go: the joint goes back along the rope, with no jump.
    const Output held = h.f.Update(h.c, h.in);
    h.in.held[0] = false;
    const Output let = h.f.Update(h.c, h.in);
    Check("fist: let go, no pop (under 1 cm)", MostMove(held, let) < 1.0f);
    Run(h.f, h.c, h.in, 2.0f, &last, &most);
    Check("fist: let go, no joint jumps over 3 cm in an image after", most < 3.0f);
    Check("fist: let go, the middle joint is the rope's again", last.atGrab[0][1] == -1 &&
                                                                  last.fistOff[0] < 0.0f);
}

void TestFistGive() {
    Held h;
    h.c = FistConfig();
    Settle(h);
    const float L = h.f.length(0);
    float spot[3];
    h.f.At(0, 0.5f * L, spot);
    // The palm put so that its fist is on the spot.
    Palm(0.0f, spot, h.in.palm[0]);
    const float fistLocal[3] = {-h.c.fistAt[0], -h.c.fistAt[1], -h.c.fistAt[2]};
    float fistNow[3];
    rope::Transform(h.in.palm[0], fistLocal, fistNow);
    float palmAt[3];
    for (int k = 0; k < 3; ++k) {
        palmAt[k] = spot[k] - (fistNow[k] - spot[k]);
    }
    Palm(0.0f, palmAt, h.in.palm[0]);
    h.in.palmOk[0] = true;
    h.f.Update(h.c, h.in);
    h.in.held[0] = true;
    h.f.Update(h.c, h.in);
    Run(h.f, h.c, h.in, 0.5f);
    // The hand pulled back toward the chest: the fist 1.08 rope lengths from the bit, behind it
    // (the rope up to the fist's entry: rope through ends the rein at the fist's exit).
    const float* bit = h.in.pts[0][0];
    const float usable = (L - h.c.throughCm) / L;
    // The fist from the spot to `share` rope lengths behind the bit, `k` of the way.
    const auto PlaceFist = [&](float share, float k = 1.0f) {
        const float far[3] = {bit[0] - share * L, bit[1], bit[2] + 10.0f};
        float to[3];
        rope::Lerp3(spot, far, k, to);
        float at[3];
        for (int k = 0; k < 3; ++k) {
            at[k] = to[k] - fistLocal[k];  // the palm is not turned: the fist is at palm + local
        }
        Palm(0.0f, at, h.in.palm[0]);
    };
    float worstOff = 0.0f;
    bool kept = true;
    float worstTotal = 0.0f;
    for (int i = 1; i <= 90; ++i) {
        PlaceFist(1.08f * usable, static_cast<float>(i) / 90.0f);
        const Output o = h.f.Update(h.c, h.in);
        worstOff = std::fmax(worstOff, o.fistOff[0]);
        float w = 0.0f, total = 0.0f;
        Lengths(h.f, 0, &w, &total);
        kept = kept && total <= 1.12f * 1.02f * L;
        worstTotal = std::fmax(worstTotal, total);
    }
    Output last;
    Run(h.f, h.c, h.in, 0.5f, &last);
    Check("fist give: pulled to 108% of the rope, the hand keeps it (within 1.5 cm)",
          worstOff < 1.5f && last.fistOff[0] < 1.5f);
    Check("fist give: the rope never longer than its give (112%, 2%)", kept);
    // Further than the give: the rope leaves the fist, as before.
    for (int i = 1; i <= 45; ++i) {
        PlaceFist(1.08f * usable + 0.3f * static_cast<float>(i) / 45.0f);
        h.f.Update(h.c, h.in);
    }
    Run(h.f, h.c, h.in, 0.3f, &last);
    float w = 0.0f, total = 0.0f;
    Lengths(h.f, 0, &w, &total);
    Check("fist give: past 112% the rope stops short of the hand (taut), not longer",
          last.taut[0] > 1.05f && total <= 1.12f * 1.02f * L && AllFinite(last));
}

void TestFistOneHandBoth() {
    Held h;
    h.c = FistConfig();
    Settle(h);
    float l[3], r[3], mid[3];
    h.f.At(0, 0.85f * h.f.length(0), l);
    h.f.At(1, 0.85f * h.f.length(1), r);
    rope::Lerp3(l, r, 0.5f, mid);
    // The fist (what the player sees and reaches with) in the middle.
    const float fistAt[3] = {mid[0] - h.c.fistAt[0], mid[1] - h.c.fistAt[1],
                             mid[2] - h.c.fistAt[2]};
    Palm(0.0f, fistAt, h.in.palm[1]);
    h.in.palmOk[1] = true;
    h.f.Update(h.c, h.in);
    h.in.held[1] = true;
    h.f.Update(h.c, h.in);
    Output last;
    Run(h.f, h.c, h.in, 1.0f, &last);
    float fl[3], fr[3];
    FistAt(h.f, h.in, 1, 0, fl);
    FistAt(h.f, h.in, 1, 1, fr);
    Check("fist one hand: the right hand in the middle holds both reins in its fist",
          h.f.hand(1).rein[0].on && h.f.hand(1).rein[1].on && OffRope(h.f, 0, fl) < 0.5f &&
              OffRope(h.f, 1, fr) < 0.5f);
    Check("fist one hand: each rein's middle joint is in that fist",
          last.atGrab[0][1] == 1 && last.atGrab[1][1] == 1);
}

void TestFistTwoHandsOneRein() {
    Held h;
    h.c = FistConfig();
    Settle(h);
    const float L = h.f.length(0);
    float a[3], b[3];
    h.f.At(0, 0.4f * L, a);
    h.f.At(0, 0.9f * L, b);
    Palm(0.0f, a, h.in.palm[0]);
    Palm(0.0f, b, h.in.palm[1]);
    h.in.palmOk[0] = h.in.palmOk[1] = true;
    h.f.Update(h.c, h.in);
    h.in.held[0] = h.in.held[1] = true;
    h.f.Update(h.c, h.in);
    Output last;
    Run(h.f, h.c, h.in, 1.0f, &last);
    float f0[3], f1[3];
    FistAt(h.f, h.in, 0, 0, f0);
    FistAt(h.f, h.in, 1, 0, f1);
    Check("fist two hands: the rope through both fists (0.5 cm)",
          OffRope(h.f, 0, f0) < 0.5f && OffRope(h.f, 0, f1) < 0.5f);
    Check("fist two hands: the one middle joint goes to the hand nearer the bit",
          last.atGrab[0][1] == 0);
}

int main() {
    TestParse();
    TestStartAndDrape();
    TestGrab();
    TestFarGrabEases();
    TestLength();
    TestTwoHandsOneRein();
    TestMiddleTakesBoth();
    TestHeadSwings();
    TestResetAndGuards();
    TestMirrorAndDeterminism();
    TestReinsDistance();
    TestFistParse();
    TestFist();
    TestFistGive();
    TestFistOneHandBoth();
    TestFistTwoHandsOneRein();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
