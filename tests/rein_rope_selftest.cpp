// Offline checks for the reins on the rein's own bones (ReinRope.h, R1): reins.txt's rope
// lines, the math, the nearest spot on a rein, FABRIK, the take, the solve (the bit stays, the
// grab reaches its target, the spacing is kept, the tail rides with the hand, two hands on one
// rein), and the hold over time (ease in, let go, mirror symmetry, one hand on both reins,
// NaN guards, determinism).
// Run: build\bin\rein_rope_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/ReinRope.h"

using namespace tsv::rope;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

bool Near3(const float a[3], const float b[3], float tol) { return Apart(a, b) <= tol; }

void Identity(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// A rigid matrix: turned `yaw` about z, then `pitch` about the new y, at `at`.
void Frame(float yaw, float pitch, const float at[3], float m[16]) {
    Identity(m);
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    // Rows: X, Y, Z axes.
    const float x[3] = {cy * cp, sy * cp, -sp};
    const float y[3] = {-sy, cy, 0.0f};
    float z[3];
    Cross(x, y, z);
    std::memcpy(m, x, sizeof(x));
    std::memcpy(m + 4, y, sizeof(y));
    std::memcpy(m + 8, z, sizeof(z));
    m[12] = at[0];
    m[13] = at[1];
    m[14] = at[2];
}

// The game's reins as bout 229 had them (the rein's model space, cm): bit, middle, hand end.
void GameReins(float pts[kReins][kMostLinks][3], int links[kReins]) {
    const float left[3][3] = {{82.0f, 25.0f, 186.0f}, {37.0f, 27.0f, 181.0f}, {-10.0f, 14.0f, 190.0f}};
    for (int j = 0; j < 3; ++j) {
        std::memcpy(pts[0][j], left[j], sizeof(left[j]));
        // The right rein: the left mirrored (y to -y).
        pts[1][j][0] = left[j][0];
        pts[1][j][1] = -left[j][1];
        pts[1][j][2] = left[j][2];
    }
    links[0] = links[1] = 3;
}

void TestParse() {
    int bad = 0;
    Config c = Parse(false, "", &bad);
    Check("parse: no reins.txt is off", c.mode == Mode::Off && bad == 0);
    c = Parse(false, "rope on\n", &bad);
    Check("parse: no reins.txt is off whatever it would say", c.mode == Mode::Off);
    c = Parse(true, "", &bad);
    Check("parse: reins.txt with no rope line is on", c.mode == Mode::On && bad == 0);
    c = Parse(true, "36 24 12 16\n", &bad);
    Check("parse: the reins' numbers are not rope lines", c.mode == Mode::On && bad == 0);
    c = Parse(true, "36 24\nRope Probe\r\n", &bad);
    Check("parse: rope probe, any case, CR LF", c.mode == Mode::Probe && bad == 0);
    c = Parse(true, "rope off\n", &bad);
    Check("parse: rope off", c.mode == Mode::Off);
    c = Parse(true, "rope on\n", &bad);
    Check("parse: rope on", c.mode == Mode::On);
    Check("parse: the default chains are j1 j4 j3 and j7 j10 j9",
          c.links[0] == 3 && c.chain[0][0] == 1 && c.chain[0][1] == 4 && c.chain[0][2] == 3 &&
              c.links[1] == 3 && c.chain[1][0] == 7 && c.chain[1][1] == 10 && c.chain[1][2] == 9);
    c = Parse(true, "rope left 1 4 5 3\nrope right 7 9\n", &bad);
    Check("parse: chains renamed",
          bad == 0 && c.links[0] == 4 && c.chain[0][2] == 5 && c.chain[0][3] == 3 &&
              c.links[1] == 2 && c.chain[1][1] == 9);
    c = Parse(true, "rope left 1 1 3\n", &bad);
    Check("parse: a joint twice is not a chain", bad == 1 && c.links[0] == 3 && c.chain[0][1] == 4);
    c = Parse(true, "rope right 7 13\n", &bad);
    Check("parse: no joint past j12", bad == 1 && c.chain[1][1] == 10);
    c = Parse(true, "rope left 1\n", &bad);
    Check("parse: one joint is not a chain", bad == 1 && c.links[0] == 3);
    c = Parse(true, "rope left 0 1 2 3 4 5 6 7 8\n", &bad);
    Check("parse: at most 8 joints", bad == 1 && c.links[0] == 3);
    c = Parse(true, "rope left 1 x 3\n", &bad);
    Check("parse: no word in a chain", bad == 1 && c.links[0] == 3);
    c = Parse(true, "rope reach 14\nrope reach 99\nrope sideways\n", &bad);
    Check("parse: reach, and out of range or unknown lines are counted",
          Near(c.reach, 14.0f, 1e-6f) && bad == 2);
    Check("parse: Same", Same(Parse(true, "rope probe"), Parse(true, "ROPE PROBE\n")) &&
                             !Same(Parse(true, "rope probe"), Parse(true, "rope on")));
}

void TestMath() {
    float m[16], inv[16], prod[16], id[16];
    const float at[3] = {10.0f, -4.0f, 120.0f};
    Frame(0.7f, -0.3f, at, m);
    Identity(id);
    Check("math: a rigid frame inverts", Inverse(m, inv));
    Mul(m, inv, prod);
    bool same = true;
    for (int i = 0; i < 16; ++i) {
        same = same && Near(prod[i], id[i], 1e-4f);
    }
    Check("math: m * inverse(m) is the identity", same);
    float zero[16] = {};
    Check("math: no inverse of a flat matrix", !Inverse(zero, inv));
    const float p[3] = {3.0f, 5.0f, -2.0f};
    float q[3], back[3];
    Transform(m, p, q);
    Inverse(m, inv);
    Transform(inv, q, back);
    Check("math: transform and back", Near3(p, back, 1e-3f));

    const float a[3] = {1.0f, 0.0f, 0.0f}, b[3] = {0.0f, 2.0f, 0.0f};
    float r[3];
    TurnByArc(a, b, a, r);
    const float unitB[3] = {0.0f, 1.0f, 0.0f};
    Check("math: the arc takes from to to", Near3(r, unitB, 1e-5f));
    const float z[3] = {0.0f, 0.0f, 1.0f};
    TurnByArc(a, b, z, r);
    Check("math: the arc leaves its axis alone", Near3(r, z, 1e-5f));
    const float opposite[3] = {-1.0f, 0.0f, 0.0f};
    TurnByArc(a, opposite, a, r);
    Check("math: half a turn", Near3(r, opposite, 1e-5f));
    const float v[3] = {0.3f, -0.8f, 0.5f};
    const float d1[3] = {0.2f, 0.9f, -0.1f}, d2[3] = {-0.5f, 0.1f, 0.8f};
    TurnByArc(d1, d2, v, r);
    Check("math: an arc keeps lengths", Near(Len(r), Len(v), 1e-5f));
    const float tiny[3] = {0.0f, 0.0f, 0.0f};
    TurnByArc(tiny, d2, v, r);
    Check("math: no direction, no turn", Near3(r, v, 0.0f));
}

void TestClosest() {
    const float pts[3][3] = {{0.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 0.0f}, {10.0f, 10.0f, 0.0f}};
    const float p[3] = {4.0f, 3.0f, 0.0f};
    Spot s = Closest(pts, 3, p);
    Check("closest: on the first segment", s.seg == 0 && Near(s.t, 0.4f, 1e-5f) &&
                                               Near(s.cm, 3.0f, 1e-5f) && Near(s.arc, 4.0f, 1e-5f));
    const float q[3] = {12.0f, 6.0f, 1.0f};
    s = Closest(pts, 3, q);
    Check("closest: on the second", s.seg == 1 && Near(s.t, 0.6f, 1e-5f) &&
                                        Near(s.arc, 16.0f, 1e-5f) && Near(Param(s), 1.6f, 1e-5f));
    const float before[3] = {-5.0f, 0.0f, 0.0f};
    s = Closest(pts, 3, before);
    Check("closest: before the bit, the bit", s.seg == 0 && s.t == 0.0f && Near(s.cm, 5.0f, 1e-5f));
    float bad[3][3];
    std::memcpy(bad, pts, sizeof(bad));
    bad[1][2] = NAN;
    Check("closest: not finite, no spot", Closest(bad, 3, p).seg == -1);
    Check("closest: one point, no spot", Closest(pts, 1, p).seg == -1);
    float at[3];
    PointAt(pts, 3, 1.5f, at);
    const float want[3] = {10.0f, 5.0f, 0.0f};
    Check("closest: the point at 1.5", Near3(at, want, 1e-5f));
    PointAt(pts, 3, 7.0f, at);
    Check("closest: past the end, the end", Near3(at, pts[2], 1e-5f));
}

void TestFabrik() {
    float pts[4][3] = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}, {30, 0, 0}};
    const float lens[3] = {10.0f, 10.0f, 10.0f};
    const float start[3] = {0, 0, 0}, end[3] = {15.0f, 12.0f, 3.0f};
    const float s = Fabrik(pts, 3, lens, start, end);
    bool kept = true;
    for (int i = 0; i < 3; ++i) {
        kept = kept && Near(Apart(pts[i], pts[i + 1]), lens[i], lens[i] * 0.01f);
    }
    Check("fabrik: within reach, the end is reached", Near3(pts[3], end, 1e-4f) && s == 1.0f);
    Check("fabrik: the start stays", Near3(pts[0], start, 0.0f));
    Check("fabrik: the spacing kept within 1%", kept);
    float far[4][3] = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}, {30, 0, 0}};
    const float away[3] = {0.0f, 40.0f, 0.0f};
    const float s2 = Fabrik(far, 3, lens, start, away);
    const float mid[3] = {0.0f, 80.0f / 3.0f, 0.0f};
    Check("fabrik: too far, straight and stretched",
          Near(s2, 40.0f / 30.0f, 1e-5f) && Near3(far[3], away, 1e-5f) && Near3(far[2], mid, 1e-4f));
    float two[2][3] = {{0, 0, 0}, {5, 0, 0}};
    const float one = 5.0f;
    const float target[3] = {0.0f, 3.0f, 0.0f};
    Fabrik(two, 1, &one, start, target);
    Check("fabrik: one segment goes to the end", Near3(two[1], target, 1e-6f));
    float folded[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    const float lens2[2] = {5.0f, 5.0f};
    const float t2[3] = {6.0f, 0.0f, 0.0f};
    Fabrik(folded, 2, lens2, start, t2);
    Check("fabrik: points on top of each other stay finite",
          Finite3(folded[1]) && Near3(folded[2], t2, 1e-4f));
}

// The palm of a hand at `at`, turned `yaw`.
void Palm(const float at[3], float yaw, float palm[16]) { Frame(yaw, 0.2f, at, palm); }

void TestTake() {
    Config c;
    c.mode = Mode::On;
    float pts[kReins][kMostLinks][3];
    int links[kReins];
    GameReins(pts, links);
    // A left hand 3 cm above the middle of the left rein's second segment.
    float spot[3];
    PointAt(pts[0], 3, 1.5f, spot);
    const float at[3] = {spot[0], spot[1], spot[2] + 3.0f};
    float palm[16];
    Palm(at, 0.4f, palm);
    Hold h = Take(c, pts, links, palm);
    Check("take: held, the left rein only", h.held && h.rein[0].on && !h.rein[1].on);
    Check("take: at the spot nearest the palm", Near(h.rein[0].u, 1.5f, 0.02f) &&
                                                    Near(h.rein[0].cm, 3.0f, 0.1f));
    float back[3];
    Transform(palm, h.rein[0].local, back);
    float want[3];
    PointAt(pts[0], 3, h.rein[0].u, want);
    Check("take: the offset puts the spot back where it was", Near3(back, want, 1e-3f));
    Transform(palm, h.rein[0].tail[2], back);
    Check("take: the tail recorded in the palm frame", Near3(back, pts[0][2], 1e-3f));

    // 25 cm from the rein: the spot is held at `reach` from the palm.
    const float farAt[3] = {spot[0], spot[1], spot[2] + 25.0f};
    Palm(farAt, 0.0f, palm);
    h = Take(c, pts, links, palm);
    Check("take: far, the spot comes to reach", h.held && Near(Len(h.rein[0].local), c.reach, 1e-3f) &&
                                                    Near(h.rein[0].cm, 25.0f, 1.0f));
    float tailAt[3], spotAt[3];
    Transform(palm, h.rein[0].tail[2], tailAt);
    Transform(palm, h.rein[0].local, spotAt);
    float game[3];
    PointAt(pts[0], 3, h.rein[0].u, game);
    const float moved[3] = {spotAt[0] - game[0], spotAt[1] - game[1], spotAt[2] - game[2]};
    const float tailMoved[3] = {tailAt[0] - pts[0][2][0], tailAt[1] - pts[0][2][1],
                                tailAt[2] - pts[0][2][2]};
    Check("take: the tail comes with it", Near3(moved, tailMoved, 1e-3f));

    // At the bit: the spot is just past it.
    Palm(pts[0][0], 0.0f, palm);
    h = Take(c, pts, links, palm);
    Check("take: never the bit itself", h.held && h.rein[0].u >= kNearBit);

    // Between both reins' hand ends, when they meet (the game's one-hand pose): both.
    float one[kReins][kMostLinks][3];
    std::memcpy(one, pts, sizeof(one));
    const float hand[3] = {-10.0f, -14.0f, 190.0f};
    std::memcpy(one[0][2], hand, sizeof(hand));
    std::memcpy(one[1][2], hand, sizeof(hand));
    const float at2[3] = {-10.0f, -14.0f, 194.0f};
    Palm(at2, 0.0f, palm);
    h = Take(c, one, links, palm);
    Check("take: one hand on both reins", h.held && h.rein[0].on && h.rein[1].on);

    float nan[16];
    Palm(at, 0.0f, nan);
    nan[13] = NAN;
    Check("take: no palm, no hold", !Take(c, pts, links, nan).held);
    int none[kReins] = {1, 0};
    Palm(at, 0.0f, palm);
    Check("take: no chain, no hold", !Take(c, pts, none, palm).held);
}

// The solve, through a hold: a palm moved from where it took.
void TestSolve() {
    Config c;
    c.mode = Mode::On;
    float pts[kReins][kMostLinks][3];
    int links[kReins];
    GameReins(pts, links);
    float spot[3];
    PointAt(pts[0], 3, 1.5f, spot);
    float palm[16];
    Palm(spot, 0.3f, palm);
    Hold h = Take(c, pts, links, palm);
    // The hand moves 10 cm forward and 8 up, and turns (within the rein's reach).
    const float to[3] = {spot[0] + 10.0f, spot[1], spot[2] + 8.0f};
    float palm2[16];
    Palm(to, 0.9f, palm2);
    Grab g;
    g.u = h.rein[0].u;
    g.grip = &h.rein[0];
    g.palm = palm2;
    Transform(palm2, h.rein[0].local, g.target);
    float out[kMostLinks][3];
    const float stretch = Solve(pts[0], 3, &g, 1, out);
    Check("solve: the bit stays", Near3(out[0], pts[0][0], 0.0f));
    // The grab spot, between j4 and j3, is not a joint: the joints around it keep their
    // spacing to it.
    float gameSpot[3];
    PointAt(pts[0], 3, g.u, gameSpot);
    const float lenBitMid = Apart(pts[0][0], pts[0][1]);
    const float lenMidSpot = Apart(pts[0][1], gameSpot);
    Check("solve: bit to middle spacing kept within 1%",
          Near(Apart(out[0], out[1]), lenBitMid, lenBitMid * 0.01f));
    Check("solve: the middle to the grab within 1% (the grab reached within 0.5 cm)",
          Near(Apart(out[1], g.target), lenMidSpot, lenMidSpot * 0.01f + 0.5f) && stretch == 1.0f);
    // The tail (j3) rides with the hand: its place in the palm is as at the press.
    float tail[3];
    Transform(palm2, h.rein[0].tail[2], tail);
    Check("solve: the tail is carried with the hand", Near3(out[2], tail, 1e-3f));
    float inv[16], inPalm[3];
    Inverse(palm2, inv);
    Transform(inv, out[2], inPalm);
    Check("solve: the tail kept its place in the palm", Near3(inPalm, h.rein[0].tail[2], 1e-3f));

    // Too far: 300 cm back. Straight from the bit, stretched, the grab still on its target.
    const float farTo[3] = {spot[0] - 300.0f, spot[1], spot[2]};
    float palm3[16];
    Palm(farTo, 0.3f, palm3);
    g.palm = palm3;
    Transform(palm3, h.rein[0].local, g.target);
    const float s2 = Solve(pts[0], 3, &g, 1, out);
    float bitToMid[3], bitToTarget[3], cross[3];
    for (int k = 0; k < 3; ++k) {
        bitToMid[k] = out[1][k] - out[0][k];
        bitToTarget[k] = g.target[k] - out[0][k];
    }
    Cross(bitToMid, bitToTarget, cross);
    Check("solve: too far, stretched (and says so)", s2 > 1.5f);
    Check("solve: too far, the span is straight", Len(cross) < 1e-2f * Len(bitToMid) * Len(bitToTarget));

    // A grab on a joint (the hand end, u = 2): that joint goes to the target.
    PointAt(pts[0], 3, 2.0f, spot);
    Palm(spot, 0.0f, palm);
    h = Take(c, pts, links, palm);
    Check("solve: a take at the hand end holds the end", h.held && Near(h.rein[0].u, 2.0f, 1e-4f));
    const float endTo[3] = {spot[0] + 5.0f, spot[1] + 6.0f, spot[2] - 4.0f};
    Palm(endTo, 0.5f, palm2);
    g.u = h.rein[0].u;
    g.grip = &h.rein[0];
    g.palm = palm2;
    Transform(palm2, h.rein[0].local, g.target);
    Solve(pts[0], 3, &g, 1, out);
    Check("solve: the hand end on its target", Near3(out[2], g.target, 1e-3f));
    Check("solve: and the middle keeps its spacing",
          Near(Apart(out[0], out[1]), lenBitMid, lenBitMid * 0.01f) &&
              Near(Apart(out[1], out[2]), Apart(pts[0][1], pts[0][2]),
                   Apart(pts[0][1], pts[0][2]) * 0.01f));

    // Two hands on one rein: both spots on their targets, given in either order.
    float spotA[3], spotB[3];
    PointAt(pts[0], 3, 0.6f, spotA);
    PointAt(pts[0], 3, 1.7f, spotB);
    float pa[16], pb[16];
    Palm(spotA, 0.0f, pa);
    Palm(spotB, 0.0f, pb);
    const Hold ha = Take(c, pts, links, pa);
    const Hold hb = Take(c, pts, links, pb);
    const float aTo[3] = {spotA[0], spotA[1] + 4.0f, spotA[2] + 3.0f};
    const float bTo[3] = {spotB[0] + 6.0f, spotB[1] - 2.0f, spotB[2] + 3.0f};
    float pa2[16], pb2[16];
    Palm(aTo, 0.0f, pa2);
    Palm(bTo, 0.0f, pb2);
    Grab two[2];
    two[0].u = hb.rein[0].u;  // the further one first: the solve sorts them
    two[0].grip = &hb.rein[0];
    two[0].palm = pb2;
    Transform(pb2, hb.rein[0].local, two[0].target);
    two[1].u = ha.rein[0].u;
    two[1].grip = &ha.rein[0];
    two[1].palm = pa2;
    Transform(pa2, ha.rein[0].local, two[1].target);
    const float wantA[3] = {two[1].target[0], two[1].target[1], two[1].target[2]};
    const float wantB[3] = {two[0].target[0], two[0].target[1], two[0].target[2]};
    Solve(pts[0], 3, two, 2, out);
    // Spot A is between j0 and j1 and B between j1 and j2: j1 keeps the game's spacing to
    // both targets, so both spans were laid between them.
    float gameA[3], gameB[3];
    PointAt(pts[0], 3, ha.rein[0].u, gameA);
    PointAt(pts[0], 3, hb.rein[0].u, gameB);
    const float aMid = Apart(gameA, pts[0][1]), midB = Apart(pts[0][1], gameB);
    Check("solve: two hands, the nearer grab on its target",
          Near(Apart(out[1], wantA), aMid, aMid * 0.01f + 0.5f));
    Check("solve: two hands, the further grab on its target",
          Near(Apart(out[1], wantB), midB, midB * 0.01f + 0.5f));
    Check("solve: two hands, the bit stays", Near3(out[0], pts[0][0], 0.0f));
    float tailB[3];
    Transform(pb2, hb.rein[0].tail[2], tailB);
    Check("solve: two hands, the tail rides with the further hand", Near3(out[2], tailB, 1e-3f));
    Check("solve: no grab, the game's pose", Solve(pts[0], 3, two, 0, out) == 1.0f &&
                                                 Near3(out[1], pts[0][1], 0.0f));
}

void TestAim() {
    float m[16];
    const float at[3] = {1.0f, 2.0f, 3.0f};
    Frame(0.4f, 0.1f, at, m);
    const float from[3] = {1.0f, 0.0f, 0.0f}, to[3] = {0.0f, 0.6f, 0.8f};
    const float place[3] = {9.0f, 8.0f, 7.0f};
    float out[16];
    Aim(m, from, to, place, out);
    bool unit = true;
    for (int r = 0; r < 3; ++r) {
        unit = unit && Near(Len(out + r * 4), 1.0f, 1e-4f);
    }
    Check("aim: the axes stay unit", unit);
    Check("aim: the axes stay square",
          Near(Dot(out, out + 4), 0.0f, 1e-4f) && Near(Dot(out + 4, out + 8), 0.0f, 1e-4f));
    Check("aim: the place is set", out[12] == 9.0f && out[13] == 8.0f && out[14] == 7.0f);
    float pts[3][3] = {{0, 0, 0}, {1, 0, 0}, {1, 2, 0}};
    float d[3];
    ChainDir(pts, 3, 0, d);
    const float d0[3] = {1, 0, 0}, d2[3] = {0, 2, 0};
    Check("aim: a joint's direction is to the next", Near3(d, d0, 0.0f));
    ChainDir(pts, 3, 2, d);
    Check("aim: the last joint's, from the one before", Near3(d, d2, 0.0f));
}

// The hold over images.
void TestRope() {
    Config c;
    c.mode = Mode::On;
    Rope rope;
    Rope::Input in;
    GameReins(in.pts, in.links);
    float spot[3];
    PointAt(in.pts[0], 3, 2.0f, spot);
    Palm(spot, 0.2f, in.palm[0]);
    in.palmOk[0] = true;
    in.dt = 0.011f;
    Rope::Output out = rope.Update(c, in);
    Check("rope: no grip, nothing written", !out.write[0] && !out.write[1] && !out.took[0]);
    in.held[0] = true;
    out = rope.Update(c, in);
    Check("rope: the press takes the left rein", out.took[0] && rope.hold(0).held &&
                                                     rope.hold(0).rein[0].on && !rope.hold(0).rein[1].on);
    Check("rope: it eases in", out.write[0] && out.weight[0] > 0.0f && out.weight[0] < 1.0f &&
                                   !out.write[1]);
    // The hand moves 10 cm up; after 0.2 s the end is there.
    const float up[3] = {spot[0], spot[1], spot[2] + 10.0f};
    Palm(up, 0.2f, in.palm[0]);
    for (int i = 0; i < 20; ++i) {
        out = rope.Update(c, in);
    }
    float want[3];
    Transform(in.palm[0], rope.hold(0).rein[0].local, want);
    Check("rope: held, the end follows the hand", out.weight[0] == 1.0f &&
                                                      Near3(out.pts[0][2], want, 1e-3f));
    Check("rope: the bit stays", Near3(out.pts[0][0], in.pts[0][0], 0.0f));
    Check("rope: a second image does not take again", !out.took[0]);
    // Let go: back to the game's pose within 0.25 s.
    in.held[0] = false;
    out = rope.Update(c, in);
    Check("rope: let go", out.letGo[0] && !rope.hold(0).held && rope.hold(0).kept &&
                              out.write[0] && out.weight[0] < 1.0f);
    for (int i = 0; i < 30; ++i) {
        out = rope.Update(c, in);
    }
    Check("rope: eased back to the game's pose", !out.write[0] && out.weight[0] == 0.0f &&
                                                     Near3(out.pts[0][2], in.pts[0][2], 0.0f));
    Check("rope: and the hold is gone", !rope.hold(0).kept && !rope.hold(0).rein[0].on);

    // No palm at the press: no take until there is one.
    Rope late;
    Rope::Input noPalm = in;
    noPalm.held[0] = true;
    noPalm.palmOk[0] = false;
    out = late.Update(c, noPalm);
    Check("rope: no palm, no take", !out.took[0] && !late.hold(0).held);
    noPalm.palmOk[0] = true;
    out = late.Update(c, noPalm);
    Check("rope: the palm comes, the take", out.took[0]);

    // Mirror symmetry: the left hand on the left rein, and the right hand on the right rein
    // mirrored, give mirrored reins.
    Rope left, right;
    Rope::Input li, ri;
    GameReins(li.pts, li.links);
    GameReins(ri.pts, ri.links);
    float s1[3];
    PointAt(li.pts[0], 3, 1.4f, s1);
    const float lAt[3] = {s1[0] + 1.0f, s1[1] + 2.0f, s1[2] + 3.0f};
    const float rAt[3] = {lAt[0], -lAt[1], lAt[2]};
    // A mirrored frame: y flipped, and the y axis negated to stay right-handed.
    float lp[16], rp[16];
    Palm(lAt, 0.5f, lp);
    std::memcpy(rp, lp, sizeof(rp));
    for (int row = 0; row < 4; ++row) {
        rp[row * 4 + 1] = -rp[row * 4 + 1];
    }
    for (int k = 0; k < 3; ++k) {
        rp[4 + k] = -rp[4 + k];
    }
    (void)rAt;
    std::memcpy(li.palm[0], lp, sizeof(lp));
    std::memcpy(ri.palm[1], rp, sizeof(rp));
    li.palmOk[0] = ri.palmOk[1] = true;
    li.held[0] = ri.held[1] = true;
    li.dt = ri.dt = 0.05f;
    Rope::Output lo{}, ro{};
    for (int i = 0; i < 2; ++i) {
        lo = left.Update(c, li);
        ro = right.Update(c, ri);
    }
    float lMove[3], rMove[3];
    const float lTo[3] = {lAt[0] - 6.0f, lAt[1] + 4.0f, lAt[2] + 5.0f};
    Palm(lTo, 0.8f, lp);
    std::memcpy(rp, lp, sizeof(rp));
    for (int row = 0; row < 4; ++row) {
        rp[row * 4 + 1] = -rp[row * 4 + 1];
    }
    for (int k = 0; k < 3; ++k) {
        rp[4 + k] = -rp[4 + k];
    }
    std::memcpy(li.palm[0], lp, sizeof(lp));
    std::memcpy(ri.palm[1], rp, sizeof(rp));
    for (int i = 0; i < 4; ++i) {
        lo = left.Update(c, li);
        ro = right.Update(c, ri);
    }
    bool mirrored = lo.write[0] && ro.write[1] && !lo.write[1] && !ro.write[0];
    for (int j = 0; j < 3; ++j) {
        lMove[0] = lo.pts[0][j][0];
        lMove[1] = -lo.pts[0][j][1];
        lMove[2] = lo.pts[0][j][2];
        std::memcpy(rMove, ro.pts[1][j], sizeof(rMove));
        mirrored = mirrored && Near3(lMove, rMove, 1e-3f);
    }
    Check("rope: mirror symmetry (left on left = right on right, mirrored)", mirrored);

    // Either hand, either rein: the right hand on the left rein.
    Rope cross;
    Rope::Input ci;
    GameReins(ci.pts, ci.links);
    PointAt(ci.pts[0], 3, 1.0f, s1);
    Palm(s1, 0.0f, ci.palm[1]);
    ci.palmOk[1] = true;
    ci.held[1] = true;
    ci.dt = 0.05f;
    out = cross.Update(c, ci);
    Check("rope: the right hand takes the left rein", out.took[1] && cross.hold(1).rein[0].on &&
                                                          !cross.hold(1).rein[1].on);

    // One hand on both reins: both follow it.
    Rope both;
    Rope::Input bi;
    GameReins(bi.pts, bi.links);
    const float hand[3] = {-10.0f, -14.0f, 190.0f};
    std::memcpy(bi.pts[0][2], hand, sizeof(hand));
    std::memcpy(bi.pts[1][2], hand, sizeof(hand));
    Palm(hand, 0.0f, bi.palm[1]);
    bi.palmOk[1] = true;
    bi.held[1] = true;
    bi.dt = 0.2f;
    out = both.Update(c, bi);
    const float handTo[3] = {hand[0] - 5.0f, hand[1] + 3.0f, hand[2] + 6.0f};
    Palm(handTo, 0.0f, bi.palm[1]);
    out = both.Update(c, bi);
    out = both.Update(c, bi);
    Check("rope: one hand on both reins moves both", out.write[0] && out.write[1] &&
                                                         Near3(out.pts[0][2], handTo, 1e-3f) &&
                                                         Near3(out.pts[1][2], handTo, 1e-3f));

    // Determinism: the same images, the same reins.
    Rope a, b;
    Rope::Input di = bi;
    Rope::Output oa{}, ob{};
    for (int i = 0; i < 5; ++i) {
        oa = a.Update(c, di);
        ob = b.Update(c, di);
    }
    Check("rope: deterministic", std::memcmp(oa.pts, ob.pts, sizeof(oa.pts)) == 0 &&
                                     oa.weight[1] == ob.weight[1]);

    // A NaN palm while held: nothing written, nothing NaN.
    Rope n;
    Rope::Input ni = bi;
    out = n.Update(c, ni);
    ni.palm[1][12] = NAN;
    out = n.Update(c, ni);
    bool finite = true;
    for (int r = 0; r < kReins; ++r) {
        for (int j = 0; j < 3; ++j) {
            finite = finite && Finite3(out.pts[r][j]);
        }
    }
    Check("rope: a NaN palm writes nothing", !out.write[0] && !out.write[1] && finite);
    // A NaN dt is no time.
    Rope t;
    Rope::Input ti = bi;
    ti.dt = NAN;
    out = t.Update(c, ti);
    Check("rope: a NaN dt does not ease", out.took[1] && out.weight[1] == 0.0f && !out.write[1]);
    // A re-take while easing back takes again.
    Rope re;
    Rope::Input rei = bi;
    re.Update(c, rei);
    rei.held[1] = false;
    re.Update(c, rei);
    rei.held[1] = true;
    out = re.Update(c, rei);
    Check("rope: a re-take while easing back", out.took[1] && re.hold(1).held);
    // Reset.
    re.Reset();
    Check("rope: reset drops the holds", !re.hold(1).held && !re.hold(1).kept);
}

}  // namespace

int main() {
    TestParse();
    TestMath();
    TestClosest();
    TestFabrik();
    TestTake();
    TestSolve();
    TestAim();
    TestRope();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
