// Offline checks for grabbing the reins (bout 239, the owner: "Grabbing the reins needs to be as
// natural as the katana ... Sometimes the left hand can't even grab the reins ... the rope
// doesn't go through the hands; it's pinched"): the closest point along a rein's curve (an
// arc-length place, not the nearest joint), a grip sliding along the rope, the drawn joints
// redistributed so the ones at a hand are close (the rope drawn straight through the fist on its
// grip axis), and which presses take the reins, left and right (Reins.h, the fist gate's spare).
// Run: build\bin\rein_grab_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/ReinFree.h"
#include "game/Reins.h"

using namespace tsv;
using reinfree::FreeRope;
using reinfree::Input;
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

void Palm(float yaw, const float at[3], float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = std::cos(yaw);
    m[1] = std::sin(yaw);
    m[4] = -std::sin(yaw);
    m[5] = std::cos(yaw);
    m[10] = m[15] = 1.0f;
    m[12] = at[0];
    m[13] = at[1];
    m[14] = at[2];
}

// The rein's model space as in rein_free_selftest: x forward, y left, z up; the right rein the
// left mirrored.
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

rope::Config FistConfig() {
    rope::Config c;
    c.mode = rope::Mode::On;
    return c;
}

void Run(FreeRope& f, const rope::Config& c, const Input& in, float seconds, Output* last) {
    const int images = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < images; ++i) {
        *last = f.Update(c, in);
    }
}

// The palm (not turned) whose fist (hand `h`, mirrored for the left) is at `fist`.
void PalmForFist(const rope::Config& c, int h, const float fist[3], float m[16]) {
    const float mirror = h == 0 ? -1.0f : 1.0f;
    const float at[3] = {fist[0] - mirror * c.fistAt[0], fist[1] - mirror * c.fistAt[1],
                         fist[2] - mirror * c.fistAt[2]};
    Palm(0.0f, at, m);
}

// ---------------------------------------------------------------------------------------

void TestNearestOnCurve() {
    // An L-shaped rein whose rope is longer than its chord (arcs 0, 120, 220): the place along
    // the rope, not the polyline's own length.
    const float pts[3][3] = {{0, 0, 0}, {100, 0, 0}, {100, 100, 0}};
    const float arcs[3] = {0.0f, 120.0f, 220.0f};
    const float p[3] = {60.0f, 10.0f, 0.0f};
    const reinfree::CurveSpot s = reinfree::NearestOnCurve(pts, arcs, 3, p);
    Check("curve: the nearest point of a segment, not the nearest joint (10 cm, not 41)",
          s.seg == 0 && Near(s.cm, 10.0f, 1e-3f) && Near(s.at[0], 60.0f, 1e-3f));
    Check("curve: its place is the rope's arc (60% of 120 = 72 cm), not the chord's 60",
          Near(s.arc, 72.0f, 1e-3f));
    const float q[3] = {110.0f, 50.0f, 0.0f};
    const reinfree::CurveSpot t = reinfree::NearestOnCurve(pts, arcs, 3, q);
    Check("curve: on the second segment, halfway: arc 170", t.seg == 1 && Near(t.arc, 170.0f, 1e-3f) &&
                                                              Near(t.cm, 10.0f, 1e-3f));
    const float past[3] = {-30.0f, 0.0f, 0.0f};
    Check("curve: before the bit: the bit (arc 0)",
          Near(reinfree::NearestOnCurve(pts, arcs, 3, past).arc, 0.0f, 1e-4f));
    const float nan[3] = {NAN, 0.0f, 0.0f};
    Check("curve: a NaN point or one point: none", reinfree::NearestOnCurve(pts, arcs, 3, nan).seg < 0 &&
                                                   reinfree::NearestOnCurve(pts, arcs, 1, p).seg < 0);
}

void TestSlideGrip() {
    Check("slide: a hand within the rope does not slide (never back)",
          Near(reinfree::SlideGrip(0.0f, 10.0f, 30.0f, 4.5f, 100.0f), 30.0f, 1e-5f));
    Check("slide: pulled 50 cm away, the entry gets 3% more than it needs (56 cm)",
          Near(reinfree::SlideGrip(0.0f, 50.0f, 30.0f, 4.5f, 100.0f),
               50.0f * reinfree::kSlip + 4.5f, 1e-4f));
    Check("slide: never past its cap (the rope's end less the fist)",
          Near(reinfree::SlideGrip(0.0f, 200.0f, 30.0f, 4.5f, 100.0f), 100.0f, 1e-5f));
    Check("slide: after another grip (its exit at 40)",
          Near(reinfree::SlideGrip(40.0f, 30.0f, 50.0f, 4.5f, 120.0f),
               40.0f + 30.0f * reinfree::kSlip + 4.5f, 1e-4f));
}

// Spacing and order of PlaceJoints.
bool Ordered(const float a[], int n) {
    for (int j = 1; j < n; ++j) {
        if (!(a[j] >= a[j - 1])) {
            return false;
        }
    }
    return true;
}

void TestPlaceJoints() {
    const float frac3[3] = {0.0f, 0.55f, 1.0f};
    float arcs[8];
    int at[8], role[8];
    // The game's three joints a rein, one hand at 60 cm of 124: entry and exit 9 cm apart.
    {
        const float s[1] = {60.0f};
        const int hand[1] = {1};
        reinfree::PlaceJoints(3, 124.0f, frac3, 1, s, hand, 4.5f, arcs, at, role);
        Check("joints: 3 a rein, one hand: the bit, the entry, the exit (55.5, 64.5)",
              Near(arcs[0], 0.0f, 1e-5f) && Near(arcs[1], 55.5f, 1e-4f) &&
                  Near(arcs[2], 64.5f, 1e-4f) && at[1] == 1 && at[2] == 1 && role[1] == 1 &&
                  role[2] == 2 && at[0] == -1);
        Check("joints: the two at the hand 9 cm apart (the 62 cm before bout 239: <= 15)",
              arcs[2] - arcs[1] <= 15.0f);
    }
    // No hand: the game's spacing.
    {
        reinfree::PlaceJoints(3, 124.0f, frac3, 0, nullptr, nullptr, 4.5f, arcs, at, role);
        Check("joints: no hand, the game's spacing", Near(arcs[1], 0.55f * 124.0f, 1e-4f) &&
                                                         Near(arcs[2], 124.0f, 1e-4f) &&
                                                         at[1] == -1 && at[2] == -1);
    }
    // Six joints a rein (rope left 1 4 5 6 2 3 style): the rest spread, the tail to the end.
    {
        const float frac6[6] = {0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f};
        const float s[1] = {60.0f};
        const int hand[1] = {0};
        reinfree::PlaceJoints(6, 124.0f, frac6, 1, s, hand, 4.5f, arcs, at, role);
        int anchors = 0;
        float mostAtHand = 0.0f, mostGap = 0.0f;
        for (int j = 1; j < 6; ++j) {
            anchors += at[j] == 0 ? 1 : 0;
            const float gap = arcs[j] - arcs[j - 1];
            mostGap = std::fmax(mostGap, gap);
            if (at[j] == 0 && at[j - 1] == 0) {
                mostAtHand = std::fmax(mostAtHand, gap);
            }
        }
        Check("joints: 6 a rein, one hand: in order, two at the hand, 9 cm apart",
              Ordered(arcs, 6) && anchors == 2 && Near(mostAtHand, 9.0f, 1e-3f));
        Check("joints: the others spread (the rope's end drawn, no span over 30 cm)",
              Near(arcs[5], 124.0f, 1e-3f) && mostGap <= 30.0f);
    }
    // Two hands on one rein, five joints: entry and exit for each.
    {
        const float frac5[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
        const float s[2] = {40.0f, 90.0f};
        const int hand[2] = {0, 1};
        reinfree::PlaceJoints(5, 124.0f, frac5, 2, s, hand, 4.5f, arcs, at, role);
        Check("joints: two hands, five joints: each hand an entry and an exit",
              Near(arcs[1], 35.5f, 1e-4f) && Near(arcs[2], 44.5f, 1e-4f) &&
                  Near(arcs[3], 85.5f, 1e-4f) && Near(arcs[4], 94.5f, 1e-4f) && at[1] == 0 &&
                  at[2] == 0 && at[3] == 1 && at[4] == 1);
    }
    // Two hands, three joints: one each, in the middle of each fist.
    {
        const float s[2] = {40.0f, 90.0f};
        const int hand[2] = {1, 0};
        reinfree::PlaceJoints(3, 124.0f, frac3, 2, s, hand, 4.5f, arcs, at, role);
        Check("joints: two hands, three joints: one in each fist",
              Near(arcs[1], 40.0f, 1e-4f) && Near(arcs[2], 90.0f, 1e-4f) && at[1] == 1 &&
                  at[2] == 0 && role[1] == 3 && role[2] == 3);
    }
    // The grip at the rope's end (the logs' "124 cm from its bit (of 124)"): the tail is nothing,
    // the extra joint goes before the hand.
    {
        const float frac4[4] = {0.0f, 0.3f, 0.6f, 1.0f};
        const float s[1] = {119.5f};
        const int hand[1] = {0};
        reinfree::PlaceJoints(4, 124.0f, frac4, 1, s, hand, 4.5f, arcs, at, role);
        Check("joints: a grip at the end: the spare joint between the bit and the hand",
              Ordered(arcs, 4) && at[1] == -1 && Near(arcs[1], 57.5f, 1e-3f) &&
                  Near(arcs[3], 124.0f, 1e-3f));
    }
}

// The rope through the fist, live: the drawn joints at the hand close, the rope on the grip axis.
void TestThroughLive() {
    FreeRope f;
    rope::Config c = FistConfig();
    Input in = Scene();
    Output last;
    Run(f, c, in, 5.0f, &last);
    const float L = f.length(1);
    float spot[3];
    f.At(1, 0.5f * L, spot);
    PalmForFist(c, 1, spot, in.palm[1]);
    in.palmOk[1] = true;
    f.Update(c, in);
    in.held[1] = true;
    const Output took = f.Update(c, in);
    Run(f, c, in, 1.0f, &last);
    const reinfree::Grip& g = f.hand(1).rein[1];
    Check("through: the right hand took the right rein, half the fist 4.5 cm",
          took.took[1] && g.on && Near(g.half, 4.5f, 1e-4f));
    // The rope's direction through the fist is the fist's axis.
    float entry[3], exit[3], axis[3], o[3], tip[3];
    f.At(1, g.s - g.half, entry);
    f.At(1, g.s + g.half, exit);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    rope::Transform(in.palm[1], zero, o);
    rope::Transform(in.palm[1], g.axis, tip);
    float dir[3];
    for (int k = 0; k < 3; ++k) {
        axis[k] = tip[k] - o[k];
        dir[k] = exit[k] - entry[k];
    }
    const float cosine = rope::Dot(axis, dir) / (rope::Len(axis) * rope::Len(dir));
    Check("through: the rope runs along the fist's grip axis (cos > 0.999), 9 cm through it",
          cosine > 0.999f && Near(rope::Len(dir), 9.0f, 0.3f));
    float fist[3];
    rope::Transform(in.palm[1], g.fist, fist);
    float mid[3];
    rope::Lerp3(last.pts[1][1], last.pts[1][2], 0.5f, mid);
    Check("through: the drawn rein's joints at the hand are 9 cm apart, the fist between them",
          Near(last.nearHand[1], 9.0f, 0.3f) && rope::Apart(mid, fist) < 1.0f &&
              last.fistOff[1] >= 0.0f && last.fistOff[1] < 0.3f);
    // The hand pulled away from the bit, further than the rope: the grip slides toward the
    // rope's end, always on the rope, the fist still on it.
    const float* bit = in.pts[1][0];
    float s0 = g.s, sMost = g.s;
    bool monotonic = true, onRope = true;
    for (int i = 1; i <= 90; ++i) {
        const float k = static_cast<float>(i) / 90.0f;
        const float far[3] = {bit[0] - 0.75f * L, bit[1], bit[2]};
        float at[3];
        rope::Lerp3(spot, far, k, at);
        PalmForFist(c, 1, at, in.palm[1]);
        const Output o2 = f.Update(c, in);
        monotonic = monotonic && g.s >= sMost - 1e-4f;
        sMost = std::fmax(sMost, g.s);
        onRope = onRope && o2.fistOff[1] < 1.5f;
    }
    Check("through: pulled away, the grip slides along the rope toward its end, never back",
          monotonic && sMost > s0 + 5.0f && g.s <= L - g.half + 1e-3f);
    Check("through: while it slides the fist stays on the rope (1.5 cm)", onRope);
    // Let go: both joints go back.
    in.held[1] = false;
    Run(f, c, in, 2.0f, &last);
    Check("through: let go, no joint at a hand", last.atGrab[1][1] == -1 && last.atGrab[1][2] == -1);
}

// Which rein a press takes, either hand, either rein, the rein as drawn counts.
void TestTakeEligibility() {
    rope::Config c = FistConfig();
    // The left hand on the left rein and on the right rein; the right hand on each.
    for (int h = 0; h < 2; ++h) {
        for (int r = 0; r < 2; ++r) {
            FreeRope f;
            Input in = Scene();
            Output last;
            Run(f, c, in, 5.0f, &last);
            float spot[3];
            f.At(r, 0.7f * f.length(r), spot);
            // 4 cm outward of its rein, away from the other.
            spot[1] += r == 0 ? 4.0f : -4.0f;
            PalmForFist(c, h, spot, in.palm[h]);
            in.palmOk[h] = true;
            f.Update(c, in);
            in.held[h] = true;
            const Output o = f.Update(c, in);
            char name[160];
            std::snprintf(name, sizeof(name), "take: the %s hand takes the %s rein alone",
                          h == 0 ? "left" : "right", r == 0 ? "left" : "right");
            Check(name, o.took[h] && f.hand(h).rein[r].on && !f.hand(h).rein[1 - r].on &&
                            o.refused[h] == 0);
        }
    }
    // A held grip with no palm seen: refused, said why; then taken once seen.
    {
        FreeRope f;
        Input in = Scene();
        Output last;
        Run(f, c, in, 5.0f, &last);
        in.held[0] = true;
        const Output o = f.Update(c, in);
        Check("take: held with no palm seen: refused (1), nothing taken", o.refused[0] == 1 &&
                                                                          !o.took[0]);
        float spot[3];
        f.At(0, 0.6f * f.length(0), spot);
        PalmForFist(c, 0, spot, in.palm[0]);
        in.palmOk[0] = true;
        const Output p = f.Update(c, in);
        Check("take: then seen: taken", p.took[0] && p.refused[0] == 0);
    }
    // The rein as drawn (its chord, above the rope's sag) is reached: taken there.
    {
        FreeRope f;
        Input in = Scene();
        Output last;
        Run(f, c, in, 5.0f, &last);
        const float* arcs = f.jointArcs(0);
        float a[3];
        rope::Lerp3(last.pts[0][1], last.pts[0][2], 0.5f, a);
        const float drawnArc = 0.5f * (arcs[1] + arcs[2]);
        PalmForFist(c, 0, a, in.palm[0]);
        in.palmOk[0] = true;
        f.Update(c, in);
        in.held[0] = true;
        f.Update(c, in);
        const reinfree::Grip& g = f.hand(0).rein[0];
        Check("take: the fist on the rein as drawn takes it there (found on the drawn rein)",
              g.on && g.drawn && g.found < 0.5f && Near(g.s, drawnArc, 2.0f));
    }
    // One fist in the middle: both reins, side by side, not one inside the other.
    {
        FreeRope f;
        Input in = Scene();
        Output last;
        Run(f, c, in, 5.0f, &last);
        float l[3], r[3], mid[3];
        f.At(0, 0.85f * f.length(0), l);
        f.At(1, 0.85f * f.length(1), r);
        rope::Lerp3(l, r, 0.5f, mid);
        PalmForFist(c, 0, mid, in.palm[0]);
        in.palmOk[0] = true;
        f.Update(c, in);
        in.held[0] = true;
        f.Update(c, in);
        Run(f, c, in, 1.0f, &last);
        float fl[3], fr[3];
        rope::Transform(in.palm[0], f.hand(0).rein[0].fist, fl);
        rope::Transform(in.palm[0], f.hand(0).rein[1].fist, fr);
        Check("take: the left fist in the middle holds both reins, 2 cm apart in it",
              f.hand(0).rein[0].on && f.hand(0).rein[1].on &&
                  Near(rope::Apart(fl, fr), 2.0f * reinfree::kBothApart, 1e-3f));
    }
    // Two hands on one rein, the second right at the first: not inside its fist.
    {
        FreeRope f;
        Input in = Scene();
        Output last;
        Run(f, c, in, 5.0f, &last);
        float a[3];
        f.At(0, 0.5f * f.length(0), a);
        PalmForFist(c, 0, a, in.palm[0]);
        PalmForFist(c, 1, a, in.palm[1]);
        in.palmOk[0] = in.palmOk[1] = true;
        f.Update(c, in);
        in.held[0] = true;
        f.Update(c, in);
        in.held[1] = true;
        f.Update(c, in);
        Run(f, c, in, 1.0f, &last);
        const reinfree::Grip& g0 = f.hand(0).rein[0];
        const reinfree::Grip& g1 = f.hand(1).rein[0];
        Check("take: two hands on one rein: two grips, never inside each other's fist",
              g0.on && g1.on && std::fabs(g0.s - g1.s) >= g0.half + g1.half + 1.0f - 1e-3f &&
                  last.grabs[0] == 2);
    }
}

// Reins.h: which presses take the reins, the left the same as the right (bout 239).
reins::Pose RidingPose() {
    reins::Pose p;
    p.known = p.riding = true;
    p.valid[0] = p.valid[1] = true;
    p.rope = true;
    // Each rein's rope (sagging) and as drawn (straight, 15 cm above the sag at its middle), in
    // the horse's frame: x forward, y left.
    for (int r = 0; r < 2; ++r) {
        const float y = r == 0 ? 12.0f : -12.0f;
        p.ropePoints[r] = 3;
        const float rope3[3][3] = {{100, y, 40}, {60, y, 5}, {20, y, 20}};
        std::memcpy(p.ropeLine[r], rope3, sizeof(rope3));
        p.drawnPoints[r] = 3;
        const float drawn3[3][3] = {{100, y, 40}, {60, y, 20}, {20, y, 20}};
        std::memcpy(p.ropeDrawn[r], drawn3, sizeof(drawn3));
    }
    return p;
}

reins::Output Press(const reins::Config& c, const reins::Pose& pose, int side, const float at[3],
                    bool busy = false, float other = -1.0f) {
    reins::Reins reins;
    reins::Input in;
    in.pose = pose;
    std::memcpy(in.pose.hand[side], at, 3 * sizeof(float));
    in.pose.other[side] = other;
    in.busy[side] = busy;
    in.grip[side] = true;
    return reins.Update(c, in);
}

void TestReinsEligibility() {
    reins::Config c;
    c.on = true;
    const reins::Pose pose = RidingPose();
    // The left hand 3 cm above the drawn left rein: 18 cm above the rope's sag.
    const float atLeft[3] = {60.0f, 12.0f, 23.0f};
    const reins::Output l = Press(c, pose, 0, atLeft);
    Check("reins: the left hand at the drawn left rein takes it (3 cm at most, not the rope's 18)",
          l.held[0] && l.event[0] == reins::Event::Took && l.distance[0] <= 3.0f + 1e-3f &&
              l.nearest[0] == 0);
    const float atRight[3] = {60.0f, -12.0f, 23.0f};
    const reins::Output r = Press(c, pose, 1, atRight);
    Check("reins: the right hand mirrored takes the right rein alike",
          r.held[1] && Near(r.distance[1], l.distance[0], 1e-4f) && r.nearest[1] == 1);
    const reins::Output cross = Press(c, pose, 0, atRight);
    Check("reins: the left hand at the right rein takes the reins too", cross.held[0] &&
                                                                          cross.nearest[0] == 1);
    // The left hand's scabbard anchor nearer than the reins never takes its press (bout 106).
    const float near20[3] = {60.0f, 12.0f, 43.0f};  // 23 cm above the drawn rein
    const reins::Output s = Press(c, pose, 0, near20, false, 8.0f);
    Check("reins: the left hand 23 cm off, the scabbard 8 cm: the reins (in the guard)",
          s.held[0] && s.event[0] == reins::Event::Took);
    // Bout 239's refused left presses were 26 to 32 cm off: within the new guard (30).
    const float at28[3] = {60.0f, 12.0f, 48.0f};
    Check("reins: a press 28 cm off (bout 239 refused it): taken, the guard is 30",
          Press(c, pose, 0, at28).held[0] && c.guard == 30.0f);
    // The right hand gives way to the hilt right at it.
    const reins::Output hilt = Press(c, pose, 1, atRight, false, 2.0f);
    Check("reins: the right hand 3 cm off, the hilt 2 cm: the hilt's (logged)",
          !hilt.held[1] && hilt.event[1] == reins::Event::Nearer);
    const reins::Output busy = Press(c, pose, 0, atLeft, true);
    Check("reins: a busy left hand (the bow in it): not taken, logged as busy",
          !busy.held[0] && busy.event[0] == reins::Event::Busy);
    const float far[3] = {60.0f, 12.0f, 90.0f};
    const reins::Output fo = Press(c, pose, 0, far);
    Check("reins: a press 70 cm off: not taken, logged as too far",
          !fo.held[0] && fo.event[0] == reins::Event::Far && fo.nearest[0] == 0);
    const reins::Output fb = Press(c, pose, 0, far, true);
    Check("reins: busy and far: logged as busy", fb.event[0] == reins::Event::Busy);
    // The fist gate's spare: near the reins in the saddle only.
    reins::Pose p = pose;
    std::memcpy(p.hand[0], atLeft, sizeof(atLeft));
    std::memcpy(p.hand[1], far, sizeof(far));
    Check("fist gate: a hand at the reins in the saddle is spared, one 70 cm off is not",
          reins::SparesFistGate(c, p, 0) && !reins::SparesFistGate(c, p, 1));
    std::memcpy(p.hand[1], atRight, sizeof(atRight));
    Check("fist gate: the right hand alike", reins::SparesFistGate(c, p, 1));
    reins::Pose foot = p;
    foot.riding = false;
    reins::Config off = c;
    off.on = false;
    Check("fist gate: not on foot, not with the reins off, not an unseen hand",
          !reins::SparesFistGate(c, foot, 0) && !reins::SparesFistGate(off, p, 0) &&
              !reins::SparesFistGate(c, p, 2));
}

}  // namespace

int main() {
    TestNearestOnCurve();
    TestSlideGrip();
    TestPlaceJoints();
    TestThroughLive();
    TestTakeEligibility();
    TestReinsEligibility();
    std::printf("rein_grab_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
