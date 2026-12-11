// Offline checks for the grab system's core (src/game/Grab.h, docs/GRAB-SYSTEM.md): the data
// model, the hover with its hysteresis, the take's way, slide, roll and grip offset, the mirror
// between the hands (no hand magic), and the recorded presses of today's logs
// (tests/grab_fixtures.inc, made by tools/grab_fixtures.py).
//
//   build\bin\grab_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Grab.h"

using namespace tsv::grabsys;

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

bool Near(float a, float b, float eps = 1.0e-3f) { return std::fabs(a - b) <= eps; }

bool NearFrame(const float a[16], const float b[16], float eps = 1.0e-3f) {
    for (int i = 0; i < 16; ++i) {
        if (!Near(a[i], b[i], eps)) {
            return false;
        }
    }
    return true;
}

// A frame whose Z is `z` (any X square to it), at `at`.
void FrameAlong(const float z0[3], const float at[3], float out[16]) {
    float z[3] = {z0[0], z0[1], z0[2]};
    Unit3(z);
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float side[3] = {0.0f, 1.0f, 0.0f};
    float x[3];
    Cross3(std::fabs(z[2]) < 0.9f ? up : side, z, x);
    Unit3(x);
    float y[3];
    Cross3(z, x, y);
    Identity(out);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = at[k];
    }
}

// A hand of `side` with its palm's centre at `at`, its fist's axis `axis`, and its palm facing
// `face` (made square to the axis).
Hand MakeTestHand(int side, const float at[3], const float axis[3], const float face[3]) {
    float wrist[3];
    for (int k = 0; k < 3; ++k) {
        wrist[k] = at[k] - face[k] * 4.0f;
    }
    Hand h;
    MakeHand(side, at, axis, wrist, &h);
    return h;
}

// A small deterministic random source.
struct Lcg {
    uint32_t s = 12345u;
    float Next() {  // 0 to 1
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(s >> 8) / static_cast<float>(1u << 24);
    }
    float Range(float lo, float hi) { return lo + (hi - lo) * Next(); }
    void Unit(float v[3]) {
        do {
            for (int k = 0; k < 3; ++k) {
                v[k] = Range(-1.0f, 1.0f);
            }
        } while (!(Len3(v) > 0.2f && Len3(v) <= 1.0f));
        Unit3(v);
    }
};

// Jin's things as they hang on his body (a made-up but plausible layout; +X forward, +Y left,
// +Z up, cm over his feet): the katana at his left hip with its hilt forward and across, the
// tanto at the front right of his belt, the bow on his back, the quiver at his right hip, the
// gourd low on his right hip, the kunai along his left forearm, the sticky bomb on his right
// chest, the smoke bomb over his right shoulder.
struct Layout {
    Item items[kItemCount];
    int count = 0;
};

Layout JinLayout(const Reaches& r = Reaches{}, bool crouched = false) {
    Layout l;
    float sword[16], sheath[16], place[16];
    {
        const float tipWay[3] = {-0.8f, 0.35f, -0.45f};  // the blade back, down and out
        float z[3] = {tipWay[0], tipWay[1], tipWay[2]};
        Unit3(z);
        const float guard[3] = {12.0f, 14.0f, 96.0f};
        float at[3];
        for (int k = 0; k < 3; ++k) {
            at[k] = guard[k] - 9.0f * z[k];  // the guard at 9 on its Z
        }
        FrameAlong(z, at, sword);
    }
    {
        const float tipWay[3] = {-0.35f, -0.6f, -0.7f};  // the blade back, right and down
        const float mouth[3] = {16.0f, -9.0f, 98.0f};
        FrameAlong(tipWay, mouth, sheath);
    }
    l.items[l.count++] = Katana(sword, State::InSlot, r);
    l.items[l.count++] = Scabbard(sword, State::InSlot, r);
    l.items[l.count++] = Tanto(sheath, State::InSlot, -4.7f, crouched, r);
    l.items[l.count++] = Sheath(sheath, State::InSlot, 26.0f, r);
    Identity(place);
    const auto at = [&place](float x, float y, float z) {
        place[12] = x;
        place[13] = y;
        place[14] = z;
        return place;
    };
    l.items[l.count++] = AtPlace(kBow, at(-20.0f, -11.0f, 105.0f), State::InSlot, Body::Back,
                                 r.bow, 1.0f / 3.0f, kLeftHand);
    l.items[l.count++] = AtPlace(kQuiver, at(-14.0f, -24.0f, 79.0f), State::InSlot, Body::Hips,
                                 r.quiver, 0.0f);
    l.items[l.count++] = AtPlace(kGourd, at(8.0f, -20.0f, 90.0f), State::InSlot, Body::Belt,
                                 r.gadget + 5.0f, 0.5f);
    {
        const float from[3] = {25.0f, 22.0f, 112.0f}, to[3] = {40.0f, 23.0f, 113.0f};
        Identity(place);
        l.items[l.count++] = AtPlace(kKunai, place, State::InSlot, Body::LeftForearm, r.gadget,
                                     0.5f, kEitherHand, from, to);
    }
    l.items[l.count++] = AtPlace(kSticky, at(12.0f, -12.0f, 135.0f), State::InSlot, Body::Chest,
                                 r.gadget, 0.5f);
    l.items[l.count++] = AtPlace(kSmoke, at(-5.0f, -18.0f, 150.0f), State::InSlot, Body::Chest,
                                 r.gadget, 0.5f);
    return l;
}

// --- Basics ----------------------------------------------------------------------------------
void TestFrames() {
    float m[16];
    const float z[3] = {0.3f, -0.4f, 0.8f}, at[3] = {5.0f, -2.0f, 90.0f};
    FrameAlong(z, at, m);
    Check("frames: FrameAlong is rigid and right-handed", Rigid(m) && RightHanded(m));
    float inv[16], both[16], id[16];
    Inverse(m, inv);
    Compose(m, inv, both);
    Identity(id);
    Check("frames: a frame then its inverse is nothing", NearFrame(both, id));
    const float p[3] = {1.0f, 2.0f, 3.0f};
    float q[3], back[3];
    ToModel(p, m, q);
    ToLocal(q, m, back);
    Check("frames: ToLocal undoes ToModel", Near(back[0], 1.0f) && Near(back[1], 2.0f) &&
                                                  Near(back[2], 3.0f));
    float mirrored[16];
    std::memcpy(mirrored, m, sizeof(m));
    MirrorFrame(mirrored);
    Check("frames: a mirrored frame stays rigid and right-handed", Rigid(mirrored) && RightHanded(mirrored));
    float pm[3], pq[3] = {p[0], p[1], p[2]};
    MirrorPoint(pq);
    ToModel(pq, mirrored, pm);
    MirrorPoint(pm);
    Check("frames: a mirrored point on a mirrored frame is the point mirrored",
          Near(pm[0], q[0]) && Near(pm[1], q[1]) && Near(pm[2], q[2]));
}

void TestMakeHand() {
    const float fist[3] = {0.0f, 0.0f, 0.0f}, axis[3] = {0.0f, 0.0f, 2.0f};
    const float wrist[3] = {-6.0f, 0.0f, -3.0f};
    Hand h;
    Check("hand: made", MakeHand(1, fist, axis, wrist, &h) && h.tracked);
    Check("hand: its axis is unit", Near(Len3(h.axis), 1.0f));
    Check("hand: its normal is square to the axis", Near(Dot3(h.normal, h.axis), 0.0f));
    Check("hand: its normal points from the wrist to the fist's axis", Near(h.normal[0], 1.0f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Hand n;
    Check("hand: not made from a NAN", !MakeHand(0, bad, axis, wrist, &n) && !n.tracked);
}

// --- Measure, gates, score ---------------------------------------------------------------------
void TestMeasure() {
    Reaches r;
    float id[16];
    Identity(id);
    const Item katana = Katana(id, State::InSlot, r);
    const Handle& hilt = katana.handles[0];
    const float zUp[3] = {0.0f, 0.0f, 1.0f}, face[3] = {1.0f, 0.0f, 0.0f};
    {
        const float at[3] = {0.0f, 0.0f, 5.0f};
        const Hand h = MakeTestHand(1, at, zUp, face);
        const Measure m = MeasureHandle(h, katana, hilt);
        Check("measure: a palm on the hilt is 0 from it", m.ok && Near(m.distance, 0.0f));
        Check("measure: 23 cm along it from its end", Near(m.t, 23.0f));
        Check("measure: the fist along it, thumb to the guard: +1", Near(m.along, 1.0f));
    }
    {
        const float at[3] = {-10.0f, 0.0f, -5.0f};
        const Hand h = MakeTestHand(1, at, zUp, face);  // facing +X: toward the hilt
        const Measure m = MeasureHandle(h, katana, hilt);
        Check("measure: 10 cm off its axis is 8.5 from its surface", Near(m.distance, 8.5f));
        Check("measure: the palm facing it: 1", Near(m.facing, 1.0f));
        const float away[3] = {-1.0f, 0.0f, 0.0f};
        const Hand b = MakeTestHand(1, at, zUp, away);
        Check("measure: the palm facing away: -1", Near(MeasureHandle(b, katana, hilt).facing, -1.0f));
    }
    {
        const float at[3] = {0.0f, 0.0f, -30.0f};
        const float zDown[3] = {0.0f, 0.0f, -1.0f};
        const Hand h = MakeTestHand(1, at, zDown, face);
        const Measure m = MeasureHandle(h, katana, hilt);
        Check("measure: past its end: from the end (12 cm, less its radius)",
              Near(m.distance, 10.5f) && Near(m.t, 0.0f));
        Check("measure: the thumb to the pommel: -1", Near(m.along, -1.0f));
    }
    {
        const float at[3] = {3.0f, 4.0f, 0.0f};
        const Item gourd = AtPlace(kGourd, id, State::InSlot, Body::Belt, 17.0f, 0.5f);
        const Hand h = MakeTestHand(1, at, zUp, face);
        const Measure m = MeasureHandle(h, gourd, gourd.handles[0]);
        Check("measure: a point handle: the distance to it, no axis", Near(m.distance, 5.0f) &&
                                                                          !m.hasAxis);
    }
}

void TestGates() {
    Reaches r;
    const Layout l = JinLayout(r);
    float id[16];
    Identity(id);
    const float zUp[3] = {0.0f, 0.0f, 1.0f}, face[3] = {1.0f, 0.0f, 0.0f};
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    Hand right = MakeTestHand(1, origin, zUp, face);
    Hand left = MakeTestHand(0, origin, zUp, face);
    const Item& kunai = l.items[kKunai];
    Check("gates: the left forearm's kunai is not the left hand's", !MayHover(left, kunai, kunai.handles[0]));
    Check("gates: ... but the right hand's", MayHover(right, kunai, kunai.handles[0]));
    const Item& bow = l.items[kBow];
    Check("gates: the bow's grip: the left hand (an engine limit)", MayHover(left, bow, bow.handles[0]));
    Check("gates: ... never the right", !MayHover(right, bow, bow.handles[0]));
    Hand busy = right;
    busy.holding = kGourd;
    Check("gates: a hand that holds something hovers nothing", !MayHover(busy, l.items[kKatana], l.items[kKatana].handles[0]));
    Hand lost = right;
    lost.tracked = false;
    Check("gates: an untracked hand hovers nothing", !MayHover(lost, l.items[kKatana], l.items[kKatana].handles[0]));
    Item held = l.items[kKatana];
    held.state = State::Held;
    held.heldBy = 1;
    bool secondary = false;
    Check("gates: not what the hand holds already", !MayHover(right, held, held.handles[0]));
    Check("gates: the other hand's katana: as its second hand",
          MayHover(left, held, held.handles[0], &secondary) && secondary);
    Item gourd = l.items[kGourd];
    gourd.state = State::Held;
    gourd.heldBy = 1;
    Check("gates: the other hand's gourd (one-handed): taken over",
          MayHover(left, gourd, gourd.handles[0], &secondary) && !secondary);
    Item gone = l.items[kSticky];
    gone.state = State::Absent;
    Check("gates: none left: not there", !MayHover(right, gone, gone.handles[0]));
    gone.state = State::Consumed;
    Check("gates: thrown: not there", !MayHover(right, gone, gone.handles[0]));
    Item loose = l.items[kTanto];
    loose.state = State::Loose;
    Check("gates: lying on the ground: may be picked up", MayHover(left, loose, loose.handles[0]));
    Item string = l.items[kBow];
    string.handles[0].role = Role::Action;
    string.handles[0].hands = kEitherHand;
    Check("gates: an action handle only while the item is held", !MayHover(right, string, string.handles[0]));
    string.state = State::Held;
    string.heldBy = 0;
    Check("gates: ... by the other hand", MayHover(right, string, string.handles[0]));
}

void TestScore() {
    Weights w;
    Handle a;
    a.reach = 20.0f;
    Measure near, far;
    near.distance = 5.0f;
    far.distance = 10.0f;
    near.hasAxis = far.hasAxis = true;
    near.along = far.along = 1.0f;
    Check("score: nearer wins", Score(near, a, w) < Score(far, a, w));
    Measure across = near;
    across.along = 0.0f;
    Check("score: a fist along a handle 10 cm off beats one across it 5 cm off",
          Score(far, a, w) < Score(across, a, w));
    Measure turned = near;
    turned.facing = -1.0f;
    Check("score: the palm facing away costs", Score(turned, a, w) > Score(near, a, w));
    Handle b = a;
    b.priority = 1.0f;
    Check("score: the priority breaks a tie", Score(near, b, w) < Score(near, a, w));
    Handle c = a;
    c.bias = 0.3f;
    c.biasOn = true;
    Check("score: the bias while on", Near(Score(near, a, w) - Score(near, c, w), 0.3f));
    c.biasOn = false;
    Check("score: ... and not while off", Near(Score(near, a, w), Score(near, c, w)));
}

// --- The hover ---------------------------------------------------------------------------------
// Two point things 20 cm apart on Y, each reach 15.
Item Point(int id, float y, float reach) {
    float m[16];
    Identity(m);
    m[13] = y;
    return AtPlace(id, m, State::InSlot, Body::Belt, reach, 0.0f);
}

Hand HandAt(float y, float speed = 0.0f) {
    const float at[3] = {0.0f, y, 0.0f}, axis[3] = {0.0f, 0.0f, 1.0f}, face[3] = {1.0f, 0.0f, 0.0f};
    Hand h = MakeTestHand(1, at, axis, face);
    h.speed = speed;
    return h;
}

void TestHover() {
    Weights w;
    const Item items[2] = {Point(kGourd, 0.0f, 15.0f), Point(kSticky, 20.0f, 15.0f)};
    {
        Hover hv;
        hv.Update(HandAt(2.0f), items, 2, w, 0);
        Check("hover: a slow hand takes the best at once", hv.current().item == 0);
        Check("hover: ... and says it changed", hv.changed());
    }
    {
        Hover hv;
        hv.Update(HandAt(2.0f, 300.0f), items, 2, w, 0);
        Check("hover: a fast hand takes nothing yet", !hv.current().valid());
        Check("hover: ... but a press now takes the best in reach", hv.AtPress().item == 0);
    }
    {
        // Within the margin: the hover stays, however long.
        Hover hv;
        hv.Update(HandAt(9.0f), items, 2, w, 0);  // 9 vs 11: the first
        Check("hover: the nearer first", hv.current().item == 0);
        for (uint64_t t = 0; t <= 2000; t += 10) {
            hv.Update(HandAt(10.5f), items, 2, w, t);  // 10.5 vs 9.5: 0.07 apart (margin 0.15)
        }
        Check("hover: a challenger within the margin never takes it", hv.current().item == 0);
    }
    {
        // Better by more than the margin: only after the dwell.
        Hover hv;
        hv.Update(HandAt(9.0f), items, 2, w, 0);
        hv.Update(HandAt(13.0f), items, 2, w, 1000);  // 13 vs 7: 0.4 apart
        Check("hover: a clearly better challenger waits for the dwell", hv.current().item == 0);
        hv.Update(HandAt(13.0f), items, 2, w, 1050);
        Check("hover: ... still waiting at 50 ms", hv.current().item == 0);
        hv.Update(HandAt(13.0f), items, 2, w, 1100);
        Check("hover: ... and takes it at 100 ms", hv.current().item == 1 && hv.changed());
    }
    {
        // A challenger that comes and goes restarts its dwell.
        Hover hv;
        hv.Update(HandAt(9.0f), items, 2, w, 0);
        hv.Update(HandAt(13.0f), items, 2, w, 1000);
        hv.Update(HandAt(9.0f), items, 2, w, 1060);
        hv.Update(HandAt(13.0f), items, 2, w, 1080);
        hv.Update(HandAt(13.0f), items, 2, w, 1150);
        Check("hover: a broken dwell starts again", hv.current().item == 0);
        hv.Update(HandAt(13.0f), items, 2, w, 1180);
        Check("hover: ... and ends 100 ms after it started again", hv.current().item == 1);
    }
    {
        // A fast hand keeps its hover even past a much better one.
        Hover hv;
        hv.Update(HandAt(5.0f), items, 2, w, 0);
        for (uint64_t t = 10; t <= 500; t += 10) {
            hv.Update(HandAt(17.5f, 250.0f), items, 2, w, t);
        }
        Check("hover: a hand sweeping past keeps what it had (bouts 71, 103)", hv.current().item == 0);
        hv.Update(HandAt(17.5f, 20.0f), items, 2, w, 510);
        hv.Update(HandAt(17.5f, 20.0f), items, 2, w, 620);
        Check("hover: ... until it slows down", hv.current().item == 1);
    }
    {
        // Enter at the reach, let go beyond 1.2 times it.
        const Item one[1] = {Point(kGourd, 0.0f, 10.0f)};
        Hover hv;
        hv.Update(HandAt(11.0f), one, 1, w, 0);
        Check("hover: not taken beyond its reach", !hv.current().valid());
        hv.Update(HandAt(9.0f), one, 1, w, 10);
        hv.Update(HandAt(11.5f), one, 1, w, 20);
        Check("hover: kept up to its exit (1.2 times)", hv.current().item == 0);
        hv.Update(HandAt(12.5f), one, 1, w, 30);
        Check("hover: let go beyond it", !hv.current().valid() && hv.changed());
    }
    {
        // A hand that takes something hovers nothing.
        Hover hv;
        hv.Update(HandAt(2.0f), items, 2, w, 0);
        Hand h = HandAt(2.0f);
        h.holding = kGourd;
        hv.Update(h, items, 2, w, 10);
        Check("hover: a hand that holds something hovers nothing", !hv.current().valid());
    }
}

// --- The mirror: no hand magic ------------------------------------------------------------------
void TestMirror() {
    Reaches r;
    Weights w;
    Lcg rng;
    const Layout l = JinLayout(r);
    Item mirrored[kItemCount];
    for (int i = 0; i < l.count; ++i) {
        mirrored[i] = Mirrored(l.items[i]);
    }
    int same = 0, compared = 0, chose = 0, waysSame = 0, ways = 0;
    for (int trial = 0; trial < 4000; ++trial) {
        // A palm near some handle of some thing, any way round.
        const Item& target = l.items[static_cast<int>(rng.Next() * l.count) % l.count];
        float point[3];
        ToModel(target.handles[0].from, target.frame, point);
        float at[3], axis[3], face[3];
        for (int k = 0; k < 3; ++k) {
            at[k] = point[k] + rng.Range(-25.0f, 25.0f);
        }
        rng.Unit(axis);
        rng.Unit(face);
        const int side = trial & 1;
        Hand h = MakeTestHand(side, at, axis, face);
        h.speed = rng.Range(0.0f, 150.0f);
        const Hand hm = Mirrored(h);
        const Ranking a = Rank(h, l.items, l.count, w);
        const Ranking b = Rank(hm, mirrored, l.count, w);
        ++compared;
        const bool ok = a.best.item == b.best.item && a.best.handle == b.best.handle &&
                        (!a.best.valid() || Near(a.best.score, b.best.score, 1.0e-4f)) &&
                        a.count == b.count;
        same += ok ? 1 : 0;
        if (a.best.valid()) {
            ++chose;
            const Handle& hd = l.items[a.best.item].handles[a.best.handle];
            const Handle& hdm = mirrored[b.best.item].handles[b.best.handle];
            ++ways;
            waysSame += TakeWay(a.best.m.along, hd, w.across) == TakeWay(b.best.m.along, hdm, w.across)
                            ? 1
                            : 0;
        }
    }
    std::printf("mirror: %d of %d random hands chose the same mirrored thing (%d chose something), "
                "%d of %d the same way\n", same, compared, chose, waysSame, ways);
    Check("mirror: every hand and its mirror image choose the same thing", same == compared);
    Check("mirror: ... in the same way", waysSame == ways);
    Check("mirror: the trials chose something often enough to mean it", chose > compared / 4);
    // The hover over time, too: a hand's walk and its mirror image's.
    Hover hv, hvm;
    int steps = 0, agree = 0;
    float at[3] = {10.0f, 0.0f, 100.0f};
    for (uint64_t t = 0; t < 6000; t += 11) {
        for (int k = 0; k < 3; ++k) {
            at[k] += rng.Range(-3.0f, 3.0f);
        }
        at[0] = std::fmax(-25.0f, std::fmin(35.0f, at[0]));
        at[1] = std::fmax(-30.0f, std::fmin(30.0f, at[1]));
        at[2] = std::fmax(70.0f, std::fmin(155.0f, at[2]));
        float axis[3], face[3];
        rng.Unit(axis);
        rng.Unit(face);
        Hand h = MakeTestHand(1, at, axis, face);
        h.speed = rng.Range(0.0f, 140.0f);
        hv.Update(h, l.items, l.count, w, t);
        hvm.Update(Mirrored(h), mirrored, l.count, w, t);
        ++steps;
        agree += Same(hv.current(), hvm.current()) ? 1 : 0;
    }
    Check("mirror: the hover over a long walk is the same as its mirror image's", agree == steps);
}

// --- The take ----------------------------------------------------------------------------------
void TestTake() {
    Reaches r;
    Weights w;
    float id[16];
    Identity(id);
    const Item katana = Katana(id, State::InSlot, r);
    const Item tanto = Tanto(id, State::InSlot, -4.7f, false, r);
    const Handle& hilt = katana.handles[0];
    bool byDefault = false;
    Check("take: thumb toward the guard: forward", TakeWay(0.9f, hilt, w.across) == Way::Forward);
    Check("take: thumb toward the pommel: reverse", TakeWay(-0.9f, hilt, w.across) == Way::Reverse);
    Check("take: -0.3 is not across (0.2): reverse", TakeWay(-0.3f, hilt, w.across) == Way::Reverse);
    Check("take: across the katana's hilt: its default (forward)",
          TakeWay(0.1f, hilt, w.across, &byDefault) == Way::Forward && byDefault);
    Check("take: across the tanto's handle: its default (reverse)",
          TakeWay(-0.1f, tanto.handles[0], w.across, &byDefault) == Way::Reverse && byDefault);
    Check("take: not known: the default", TakeWay(NAN, tanto.handles[0], w.across) == Way::Reverse);
    float place[16];
    Identity(place);
    const Item bow = AtPlace(kBow, place, State::InSlot, Body::Back, 40.0f, 0.3f, kLeftHand);
    Check("take: a handle with one way: that way", TakeWay(-1.0f, bow.handles[0], w.across) == Way::Forward);
    Check("take: the slide is kept to its range", Near(TakeSlide(hilt, 40.0f), 25.0f) &&
                                                     Near(TakeSlide(hilt, -3.0f), 0.0f) &&
                                                     Near(TakeSlide(hilt, 12.0f), 12.0f));

    // The grip offset: forward, from a hand along the hilt, turned any way about it.
    const float tilt[3] = {0.2f, -0.3f, 0.9f}, at[3] = {4.0f, -6.0f, 100.0f};
    float swordFrame[16];
    FrameAlong(tilt, at, swordFrame);
    Item sword = Katana(swordFrame, State::InSlot, r);
    float dir[3] = {swordFrame[8], swordFrame[9], swordFrame[10]};
    float handAt[3];
    const float onHilt[3] = {0.0f, 0.0f, 2.0f};
    ToModel(onHilt, swordFrame, handAt);
    for (int k = 0; k < 3; ++k) {
        handAt[k] += 1.0f;  // a little off it
    }
    const float faces[2][3] = {{swordFrame[0], swordFrame[1], swordFrame[2]},
                               {swordFrame[4], swordFrame[5], swordFrame[6]}};
    float offsets[2][16];
    for (int i = 0; i < 2; ++i) {
        const Hand h = MakeTestHand(1, handAt, dir, faces[i]);
        const Measure m = MeasureHandle(h, sword, sword.handles[0]);
        const Way way = TakeWay(m.along, sword.handles[0], w.across);
        Check("take: a hand along the hilt toward the guard takes it forward", way == Way::Forward);
        const float slide = TakeSlide(sword.handles[0], m.t);
        Check("take: the grip offset is made", GripOffset(h, sword, sword.handles[0], way, slide, offsets[i]));
        // The hilt's axis on the palm's +Z, its point `slide` along in the palm's centre.
        Check("take: forward: the handle along the palm's +Z", Near(offsets[i][10], 1.0f));
        float p[3];
        const float local[3] = {0.0f, 0.0f, -18.0f + slide};
        ToModel(local, offsets[i], p);
        Check("take: the point it was taken at is in the palm's centre",
              Near(p[0], 0.0f) && Near(p[1], 0.0f) && Near(p[2], 0.0f));
        float palm[16], item[16], back[16];
        PalmFrame(h, palm);
        ItemFromPalm(palm, offsets[i], item);
        PalmFromItem(item, offsets[i], back);
        Check("take: palm * offset, then item / offset, is the palm again", NearFrame(palm, back));
    }
    // Its roll is fixed (the edge on the knuckles' side): the item's X in the palm is the same
    // whichever way the palm faced.
    Check("take: a fixed roll is the same for any palm about the handle",
          Near(offsets[0][0], offsets[1][0]) && Near(offsets[0][1], offsets[1][1]));
    {
        // Reverse: the thumb toward the pommel, the handle along the palm's -Z.
        const float back[3] = {-dir[0], -dir[1], -dir[2]};
        const Hand h = MakeTestHand(0, handAt, back, faces[0]);
        const Measure m = MeasureHandle(h, sword, sword.handles[0]);
        const Way way = TakeWay(m.along, sword.handles[0], w.across);
        float off[16];
        Check("take: the thumb toward the pommel: reverse",
              way == Way::Reverse && GripOffset(h, sword, sword.handles[0], way, TakeSlide(sword.handles[0], m.t), off) &&
                  Near(off[10], -1.0f));
    }
    {
        // A free roll keeps the item's roll in the hand as it was.
        Item scabbard = Scabbard(swordFrame, State::InSlot, r);
        const Hand h = MakeTestHand(0, handAt, dir, faces[1]);
        const Measure m = MeasureHandle(h, scabbard, scabbard.handles[0]);
        const Way way = TakeWay(m.along, scabbard.handles[0], w.across);
        float off[16], keep[16];
        GripOffset(h, scabbard, scabbard.handles[0], way, TakeSlide(scabbard.handles[0], m.t), off);
        GripKeep(h, scabbard, keep);
        Check("take: a free roll keeps the item's roll in the palm",
              Near(off[0], keep[0], 2.0e-3f) && Near(off[1], keep[1], 2.0e-3f));
    }
    {
        // A point handle: the item stays where it was in the palm.
        float g[16];
        Identity(g);
        g[12] = 3.0f;
        const Item gourd = AtPlace(kGourd, g, State::InSlot, Body::Belt, 17.0f, 0.5f);
        const float zUp[3] = {0.0f, 0.0f, 1.0f}, face[3] = {1.0f, 0.0f, 0.0f}, o[3] = {0, 0, 0};
        const Hand h = MakeTestHand(1, o, zUp, face);
        float off[16], palm[16], item[16];
        Check("take: no grip offset from a point handle", !GripOffset(h, gourd, gourd.handles[0], Way::Forward, 0.0f, off));
        Check("take: ... it is kept where it is", GripKeep(h, gourd, off));
        PalmFrame(h, palm);
        ItemFromPalm(palm, off, item);
        Check("take: ... and follows the palm from there", NearFrame(item, gourd.frame));
    }
}

// --- The left hand at the katana in its scabbard: hilt or mouth -----------------------------------
// DualWield.h LeftFistOnHilt: the fist from 3 cm past the hilt's end (-23) up to the guard (9),
// within 10 cm of its line, is on the hilt; else the scabbard's mouth. Here they are two handles
// of two items, and the nearest to the palm's centre tells them apart, for EITHER hand.
const char* HiltOrMouth(int side, float along, float off, bool axisUp) {
    Reaches r;
    Weights w;
    float id[16];
    Identity(id);
    const Item items[2] = {Katana(id, State::InSlot, r), Scabbard(id, State::InSlot, r)};
    const float at[3] = {off, 0.0f, along};
    const float axis[3] = {0.0f, 0.0f, axisUp ? 1.0f : -1.0f};
    const float face[3] = {-1.0f, 0.0f, 0.0f};  // toward the line
    const Hand h = MakeTestHand(side, at, axis, face);
    const Ranking k = Rank(h, items, 2, w);
    return k.best.valid() ? items[k.best.item].name : "nothing";
}

void TestHiltOrMouth() {
    // On a line: a fist within 5 cm of it (half a fist and the tracking), 2 cm or more from where
    // the two handles meet at the guard. Further off, the reaches (the mouth's is the longer)
    // decide, which LeftFistOnHilt's 10 cm did not: reported, not required.
    int agree = 0, compared = 0, handsSame = 0, all = 0, allAgree = 0;
    for (float along = -23.0f; along <= 30.0f; along += 0.5f) {
        for (float off = 0.0f; off <= 9.0f; off += 1.0f) {
            const bool oldHilt = along >= -23.0f && along < 9.0f && off <= 10.0f;
            const bool onLine = off <= 5.0f && std::fabs(along - 8.5f) >= 2.0f;
            for (int up = 0; up < 2; ++up) {
                const char* left = HiltOrMouth(0, along, off, up == 1);
                const char* right = HiltOrMouth(1, along, off, up == 1);
                const bool same = std::strcmp(left, oldHilt ? "katana" : "scabbard") == 0;
                ++all;
                allAgree += same ? 1 : 0;
                handsSame += std::strcmp(left, right) == 0 ? 1 : 0;
                if (onLine) {
                    ++compared;
                    agree += same ? 1 : 0;
                    if (!same) {
                        std::printf("  a fist %.1f along, %.0f off, its thumb %s: %s (was %s)\n",
                                    along, off, up ? "up the sword" : "down it", left,
                                    oldHilt ? "the hilt" : "the mouth");
                    }
                }
            }
        }
    }
    std::printf("hilt or mouth: %d of %d fists on the line agree with LeftFistOnHilt (%d of %d "
                "anywhere within 9 cm of it)\n",
                agree, compared, allAgree, all);
    Check("hilt or mouth: as LeftFistOnHilt, for a fist on the line", agree == compared);
    Check("hilt or mouth: the same for the right hand (no hand magic)", handsSame == all);
}

// --- The shadow's presses -------------------------------------------------------------------------
void TestPressWatch() {
    Weights w;
    Item items[kItemCount];
    for (int i = 0; i < kItemCount; ++i) {
        float m[16];
        Identity(m);
        m[13] = 30.0f * static_cast<float>(i);
        items[i] = AtPlace(i, m, i == kKatana ? State::Absent : State::InSlot, Body::Belt, 12.0f, 0.0f);
    }
    const Hand near = HandAt(30.0f * static_cast<float>(kScabbard) + 2.0f);  // at the "scabbard"
    {
        Hover hv;
        PressWatch pw;
        PressReport r;
        hv.Update(near, items, kItemCount, w, 0);
        Check("press: nothing before the press", !pw.Update(false, -1, near, items, kItemCount, hv, 0, 400, &r));
        Check("press: the press itself reports nothing yet", !pw.Update(true, -1, near, items, kItemCount, hv, 10, 400, &r));
        Check("press: waits for the old code", !pw.Update(true, -1, near, items, kItemCount, hv, 50, 400, &r));
        Check("press: the old code took the same: one report",
              pw.Update(true, kScabbard, near, items, kItemCount, hv, 60, 400, &r) && r.compared &&
                  r.agree() && r.oldTook == kScabbard && r.newTook == kScabbard);
        char line[512];
        Describe(r, w, line, sizeof(line));
        Check("press: the line says agree", std::strncmp(line, "agree: the right hand: old took scabbard, new would take scabbard (score", 70) == 0);
        Check("press: one report per press", !pw.Update(true, kScabbard, near, items, kItemCount, hv, 70, 400, &r));
    }
    {
        Hover hv;
        PressWatch pw;
        PressReport r;
        hv.Update(near, items, kItemCount, w, 0);
        pw.Update(true, -1, near, items, kItemCount, hv, 0, 400, &r);
        Check("press: the old code took another thing: DISAGREE",
              pw.Update(true, kTanto, near, items, kItemCount, hv, 30, 400, &r) && r.compared &&
                  !r.agree() && r.oldTook == kTanto && r.newTook == kScabbard);
        char line[512];
        Describe(r, w, line, sizeof(line));
        Check("press: the line says DISAGREE and the old one's numbers",
              std::strncmp(line, "DISAGREE: the right hand: old took tanto, new would take scabbard", 60) == 0 &&
                  std::strstr(line, "the old one's body") != nullptr);
    }
    {
        Hover hv;
        PressWatch pw;
        PressReport r;
        hv.Update(near, items, kItemCount, w, 0);
        pw.Update(true, -1, near, items, kItemCount, hv, 0, 400, &r);
        Check("press: let go with nothing taken: old took nothing",
              pw.Update(false, -1, near, items, kItemCount, hv, 100, 400, &r) && r.oldTook == -1 &&
                  r.newTook == kScabbard && !r.agree());
        pw.Update(true, -1, near, items, kItemCount, hv, 200, 400, &r);
        Check("press: held past the window with nothing taken: old took nothing",
              !pw.Update(true, -1, near, items, kItemCount, hv, 500, 400, &r) &&
                  pw.Update(true, -1, near, items, kItemCount, hv, 600, 400, &r) && r.oldTook == -1);
    }
    {
        Hover hv;
        PressWatch pw;
        PressReport r;
        hv.Update(near, items, kItemCount, w, 0);
        pw.Update(true, kGourd, near, items, kItemCount, hv, 0, 400, &r);
        Check("press: a hand that held something: not compared",
              pw.Update(false, kGourd, near, items, kItemCount, hv, 100, 400, &r) && !r.compared);
        pw.Update(true, -1, near, items, kItemCount, hv, 200, 400, &r);
        Check("press: the old code picked up a thing this core does not model: not compared",
              pw.Update(true, kKatana, near, items, kItemCount, hv, 220, 400, &r) && !r.compared &&
                  std::strstr(r.why, "phase 7") != nullptr);
    }
}

// --- The recorded presses (tests/grab_fixtures.inc) ------------------------------------------------
constexpr float kNan = NAN;
struct Fixture {
    const char* where;
    const char* time;
    const char* event;
    int side;
    const char* took;
    float hilt, scabbard, tanto, sheath, gadget, bow, quiver;
    float palmUp;
    int crouched;
    float fistAlong, fistOff;
    float at[3];
    float dot;
    const char* way;
    const char* how;
};
const Fixture kFixtures[] = {
#include "grab_fixtures.inc"
};
constexpr int kFixtureCount = static_cast<int>(sizeof(kFixtures) / sizeof(kFixtures[0]));

bool Is(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
bool Has(const char* text, const char* part) { return std::strstr(text, part) != nullptr; }

// The owner's defaults: the left hand draws the katana reverse, the right forward; the tanto
// reverse. Do they fall out of where the hilts sit on the body? Every recorded draw from the
// body (the scabbard, the sheath) has the hand's way along the handle at the take: its sign is
// the geometry's answer.
void TestFixtureWays() {
    Reaches r;
    Weights w;
    float id[16];
    Identity(id);
    const Item katana = Katana(id, State::InSlot, r);
    const Item tanto = Tanto(id, State::InSlot, -4.7f, false, r);
    int draws = 0, fallOut = 0, kept = 0, others = 0, changed = 0;
    for (const Fixture& f : kFixtures) {
        if (!Is(f.event, "way") || !std::isfinite(f.dot)) {
            continue;
        }
        const bool isTanto = Is(f.took, "tanto");
        const Handle& hd = isTanto ? tanto.handles[0] : katana.handles[0];
        const Way recorded = Is(f.way, "reverse") ? Way::Reverse : Way::Forward;
        const Way owner = isTanto || f.side == 0 ? Way::Reverse : Way::Forward;
        const Way geometry = f.dot > 0.0f ? Way::Forward : Way::Reverse;
        const bool draw = Has(f.how, "drawn");
        if (draw) {
            ++draws;
            fallOut += geometry == owner ? 1 : 0;
            kept += TakeWay(f.dot, hd, w.across) == recorded ? 1 : 0;
            if (geometry != owner) {
                std::printf("  a draw against the owner's default: %s %s, %s hand, dot %.2f\n",
                            f.where, f.time, SideName(f.side), f.dot);
            }
        } else {
            ++others;
            const Way now = TakeWay(f.dot, hd, w.across);
            if (now != recorded) {
                ++changed;
                std::printf("  the new across band (%.1f) changes %s %s: %s by the %s hand, dot "
                            "%.2f: %s, was %s (%s)\n",
                            w.across, f.where, f.time, f.took, SideName(f.side), f.dot,
                            WayName(now), WayName(recorded), f.how);
            }
        }
    }
    std::printf("ways: %d recorded draws from the body, %d with the owner's default by the "
                "geometry alone, %d as recorded by TakeWay; %d other takes, %d changed by the "
                "narrower across band\n",
                draws, fallOut, kept, others, changed);
    Check("ways: there are recorded draws", draws > 0);
    Check("ways: every recorded draw's default falls out of the hand's way along the handle",
          fallOut == draws);
    Check("ways: TakeWay gives every recorded draw its recorded way", kept == draws);
}

// The left fist's place on the katana when it took the hilt or the mouth.
void TestFixtureFists() {
    int n = 0, agree = 0;
    for (const Fixture& f : kFixtures) {
        if (!Is(f.event, "fist")) {
            continue;
        }
        ++n;
        const char* now = HiltOrMouth(0, f.fistAlong, f.fistOff, false);
        agree += Is(now, f.took) ? 1 : 0;
        if (!Is(now, f.took)) {
            std::printf("  fist %s %s: along %.1f off %.1f: was %s, now %s\n", f.where, f.time,
                        f.fistAlong, f.fistOff, f.took, now);
        }
    }
    std::printf("fists: %d of %d recorded left fists at the katana as recorded\n", agree, n);
    Check("fists: every recorded left fist at the katana takes what it took", agree == n);
}

// The decisions and presses with the old code's own distances (from the wrist; the gadgets from
// the controller's grip) and its own reaches, by this core's score with nothing known of the
// hand's way (the logs have no frames): how often nearness and the priorities alone agree. The
// rest is for the shadow mode's lines (the hand's frame, phase 2) to tell.
struct Replay {
    int n = 0, agree = 0;
};

const char* ReplayPick(const Fixture& f) {
    struct Opt {
        const char* name;
        float d, reach, priority, bias;
    };
    const float crouch = f.crouched == 1 ? 0.3f : 0.0f;
    const Opt opts[] = {
        {"katana", f.hilt, 19.8f, 1.0f, 0.0f},
        {"scabbard", f.scabbard, 24.2f, 1.0f, 0.0f},
        {"tanto", f.tanto, 12.0f, 0.0f, crouch},
        {"sheath", f.sheath, 14.0f, 2.0f / 3.0f, 0.0f},
        {"gadget", f.gadget, 12.0f, 0.5f, 0.0f},
        {"bow", f.bow, 45.0f, 1.0f / 3.0f, 0.0f},
        {"quiver", f.quiver, 30.0f, 0.0f, 0.0f},
    };
    Weights w;
    const char* best = "nothing";
    float bestScore = 1.0e9f;
    for (const Opt& o : opts) {
        if (!(o.d >= 0.0f) || o.d > o.reach) {
            continue;
        }
        Handle h;
        h.reach = o.reach;
        h.priority = o.priority;
        h.bias = o.bias;
        h.biasOn = o.bias > 0.0f;
        Measure m;
        m.distance = o.d;  // no axis, the palm facing it: only nearness and the data
        const float s = Score(m, h, w);
        if (s < bestScore) {
            bestScore = s;
            best = o.name;
        }
    }
    return best;
}

void TestFixtureReplay() {
    Replay decisions, presses;
    int rows = 0;
    for (const Fixture& f : kFixtures) {
        ++rows;
        const bool decision = Is(f.event, "decision");
        const bool press = Is(f.event, "press") && !Is(f.took, "rein") && !Is(f.took, "katana2");
        if (!decision && !press) {
            continue;
        }
        bool any = false;
        for (float d : {f.hilt, f.scabbard, f.tanto, f.sheath, f.gadget, f.bow, f.quiver}) {
            any = any || d >= 0.0f;
        }
        if (!any) {
            continue;  // nothing measured in the line
        }
        const char* now = ReplayPick(f);
        std::string was = f.took;
        if (was == "gourd" || was == "kunai" || was == "sticky" || was == "smoke") {
            was = "gadget";
        }
        Replay& r = decision ? decisions : presses;
        ++r.n;
        r.agree += was == now ? 1 : 0;
    }
    std::printf("replay (nearness and priorities only, the old reaches): decisions %d of %d "
                "agree, presses %d of %d (of %d rows)\n",
                decisions.agree, decisions.n, presses.agree, presses.n, rows);
    Check("replay: the fixtures are there", rows > 0 && decisions.n > 0 && presses.n > 0);
}

}  // namespace

// --- The left hand at the hilt with the right hand busy (2026-12-10) ------------------------------
// The owner, a Mongol saber in the right hand: "it's almost impossible to grab the katana out
// with my left hand to hold it in reverse grip". tsushimavr.log 19:51:02.111: the left hand at
// the hilt 15 cm, along 0.82, facing -0.36 (score 1.30, the palm turned away); the scabbard's
// mouth took it at 18 cm with facing 0.94 (0.97, 19:50:48), the bow at 34 cm (1.16, 19:51:00).
Measure Logged(float distance, float along, float facing, bool hasAxis, bool inside) {
    Measure m;
    m.ok = true;
    m.distance = distance;
    m.along = along;
    m.facing = facing;
    m.hasAxis = hasAxis;
    m.inside = inside;
    return m;
}

// A hand of `side` beside a hilt along +Z at the origin: its palm `off` cm from the axis at
// height `z`, its fist `along` up the sword, its palm `facing` the hilt (the two at right angles).
Hand BesideHilt(int side, float off, float z, float along, float facing) {
    const float sinA = std::sqrt(std::fmax(0.0f, 1.0f - along * along));
    const float sinF = std::sqrt(std::fmax(0.0f, 1.0f - facing * facing));
    const float at[3] = {off, 0.0f, z};
    const float normal[3] = {-facing, sinF, 0.0f};  // toward the hilt is -X
    const float axis[3] = {sinA * sinF, sinA * facing, along};
    return MakeTestHand(side, at, axis, normal);
}

void TestLeftHiltBusyRight() {
    Reaches r;
    Weights w;
    float id[16];
    Identity(id);
    const Item katana = Katana(id, State::InSlot, r);
    const Item scabbard = Scabbard(id, State::InSlot, r);
    const Item bow = AtPlace(kBow, id, State::InSlot, Body::Back, r.bow, 1.0f / 3.0f, kLeftHand);
    {
        // The logged numbers themselves.
        const float hiltNow = Score(Logged(15.0f, 0.82f, -0.36f, true, true), katana.handles[0], w);
        const float mouth = Score(Logged(18.0f, 0.85f, 0.94f, true, false), scabbard.handles[0], w);
        const float bowAt34 = Score(Logged(34.0f, 0.0f, -0.37f, false, false), bow.handles[0], w);
        Handle oldHilt = katana.handles[0];
        oldHilt.anyFacing = false;
        oldHilt.onSpan = false;
        Handle oldBow = bow.handles[0];
        oldBow.reach = 40.0f;
        const float hiltWas = Score(Logged(15.0f, 0.82f, -0.36f, true, true), oldHilt, w);
        const float bowWas = Score(Logged(34.0f, 0.0f, -0.37f, false, false), oldBow, w);
        std::printf("left hilt: 19:51:02 hilt %.2f (was %.2f), mouth 18 cm %.2f, bow 34 cm %.2f "
                    "(was %.2f)\n", hiltNow, hiltWas, mouth, bowAt34, bowWas);
        Check("left hilt: the cause: the palm turned away lost to the bow at 34 cm", bowWas < hiltWas);
        Check("left hilt: 19:51:02 beats the scabbard's mouth by the hover's margin",
              hiltNow + w.margin <= mouth);
        Check("left hilt: 19:51:02 beats the bow at 34 cm by the hover's margin",
              hiltNow + w.margin <= bowAt34);
        Check("left hilt: the bow's reach is 35 (34 cm still in it)", Near(r.bow, 35.0f));
        // Either facing, the same score: forward or reverse alike.
        const float flipped = Score(Logged(15.0f, 0.82f, 0.36f, true, true), katana.handles[0], w);
        const float reverse = Score(Logged(15.0f, -0.82f, -0.36f, true, true), katana.handles[0], w);
        Check("left hilt: the palm turned away scores as the palm toward it", Near(hiltNow, flipped));
        Check("left hilt: a reverse fist scores as a forward one", Near(hiltNow, reverse));
        // The mouth keeps its own: a palm turned away from it still counts against it.
        const float mouthAway = Score(Logged(18.0f, 0.85f, -0.94f, true, false), scabbard.handles[0], w);
        Check("left hilt: the mouth's facing rule is unchanged", mouthAway > mouth + 0.4f);
    }
    // The geometry: the hilt (-18 to 7) and the mouth (10 to 26) end to end along +Z, the bow on
    // his back 34 cm from the palm. A palm 16.5 cm off the hilt (15 from its surface), turned away.
    for (int side = 0; side < 2; ++side) {
        for (int way = 0; way < 2; ++way) {
            const float along = way == 0 ? 0.82f : -0.82f;
            const Hand h = BesideHilt(side, 16.5f, 4.0f, along, -0.36f);
            Item items[3] = {katana, scabbard, bow};
            float place[3];
            for (int k = 0; k < 3; ++k) {
                place[k] = h.at[k] + 34.0f * (-0.37f * h.normal[k] + 0.929f * h.axis[k]);
            }
            std::memcpy(items[2].frame + 12, place, sizeof(place));
            const Ranking rk = Rank(h, items, 3, w);
            const bool hilt = rk.best.valid() && items[rk.best.item].id == kKatana;
            char name[160];
            std::snprintf(name, sizeof(name),
                          "left hilt: the %s hand, %s, palm turned away 15 cm off the hilt: the hilt "
                          "(%s %.2f; runner-up %s %.2f)",
                          SideName(side), WayName(along > 0 ? Way::Forward : Way::Reverse),
                          rk.best.valid() ? ItemName(items[rk.best.item].id) : "nothing",
                          rk.best.score,
                          rk.second.valid() ? ItemName(items[rk.second.item].id) : "nothing",
                          rk.second.score);
            Check(name, hilt);
            if (hilt) {
                Check("left hilt: the take's way follows the fist",
                      TakeWay(rk.best.m.along, katana.handles[0], w.across) ==
                          (along > 0 ? Way::Forward : Way::Reverse));
            }
        }
    }
    // The scabbard draw is not weakened: a palm on the mouth (past the guard) is the mouth's,
    // either hand.
    for (int side = 0; side < 2; ++side) {
        const Hand h = BesideHilt(side, 3.0f, 18.0f, 0.85f, 0.94f);
        const Item items[2] = {katana, scabbard};
        const Ranking rk = Rank(h, items, 2, w);
        Check(side == 0 ? "left hilt: the left palm on the mouth is the mouth's"
                        : "left hilt: the right palm on the mouth is the mouth's",
              rk.best.valid() && items[rk.best.item].id == kScabbard);
    }
    // A hand that holds an enemy's weapon hovers nothing (19:51:02: the left hand with a saber).
    {
        Hand h = BesideHilt(0, 2.0f, 0.0f, 0.9f, 0.9f);
        h.holding = kHoldsForeign;
        const Item items[1] = {katana};
        Check("left hilt: a hand with an enemy's weapon in it hovers nothing",
              !Rank(h, items, 1, w).best.valid());
    }
    {
        const Config c = Parse(true, "onhandle 0.5");
        Check("left hilt: grab_system.txt onhandle", Near(c.weights.onHandle, 0.5f));
        Check("left hilt: onhandle's default 0.3", Near(Weights{}.onHandle, 0.3f));
    }
}

int main() {
    TestFrames();
    TestMakeHand();
    TestMeasure();
    TestGates();
    TestScore();
    TestHover();
    TestMirror();
    TestTake();
    TestHiltOrMouth();
    TestLeftHiltBusyRight();
    TestPressWatch();
    TestFixtureWays();
    TestFixtureFists();
    TestFixtureReplay();
    {
        const Config c = Parse(false, "");
        Check("config: no file: shadow on, selection off", c.shadow && !c.select && !c.exists);
        const Config d = Parse(true, "");
        Check("config: the file: selection on", d.select);
        const Config e = Parse(true, "off noshadow margin 0.3 dwell 150 hilt 18 fast 5 across 2");
        Check("config: off, noshadow, numbers", !e.select && !e.shadow &&
                                                    Near(e.weights.margin, 0.3f) &&
                                                    e.weights.dwellMs == 150 &&
                                                    Near(e.reaches.hilt, 18.0f));
        Check("config: out of range keeps the default",
              Near(e.weights.fastCmS, 100.0f) && Near(e.weights.across, 0.2f));
    }
    std::printf("grab_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
