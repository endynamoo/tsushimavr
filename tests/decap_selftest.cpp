// Offline checks for the severed head (src/game/Decap.h, docs/DECAPITATION.md stages 2 and 3,
// 2026-12-11):
// 1. The words in dismember.txt (through dismember::Parse): defaults, values, ranges, the rest of
//    the file untouched.
// 2. The launch: along the blade, capped, lifted; the tumble's axis.
// 3. The flight: starts at the cut, falls under gravity, lands on the ground (the skull a head's
//    radius above it), bounces lower each time, slides to rest, never past `fly_most` across the
//    ground, the same pose for the same age (both eyes), held at rest.
// 4. The head block: the seams, the refusals; the head's joints by their distance from the skull.
// 5. The rigid move: model to world and back with a scaled, turned, moved body; at age 0 every
//    joint where the game put it; the shape of the head kept through any turn and move.
// 6. The write check and the stump's pulses.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/Decap.h"
#include "game/Dismember.h"

using namespace tsv::decap;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* what, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

void TestWords() {
    const tsv::dismember::Config d = tsv::dismember::Parse("");
    Check("words: fragment by default (flying-head: the clean stump and a flying head)", d.fly.fly == Fly::Fragment);
    Check("words: head_fly fragment", tsv::dismember::Parse("head_fly clean head_fly fragment").fly.fly == Fly::Fragment);
    Check("words: head_fly palette is fragment", tsv::dismember::Parse("head_fly palette").fly.fly == Fly::Fragment);
    Check("words: head_fly clean", tsv::dismember::Parse("head_fly puppet head_fly clean").fly.fly == Fly::Hide);
    Check("words: head_fly puppet", tsv::dismember::Parse("head_fly puppet").fly.fly == Fly::Puppet);
    Check("words: defaults (bout 293's live file)", d.fly.flyMost == 350.0f && d.fly.push == 0.6f &&
                                                        d.fly.pushMost == 1000.0f && d.fly.lift == 450.0f &&
                                                        d.fly.spin == 720.0f && d.fly.seam == Seam::Upper &&
                                                        d.fly.bleed && d.fly.bleedMs == 1500);
    Check("words: pop, collapse, spray by default", d.fly.pop == 10.0f && d.fly.popMs == 60 && d.fly.collapse &&
                                                        d.fly.spray && d.fly.sprayKind == -1 && d.fly.trail);
    const tsv::dismember::Config n = tsv::dismember::Parse(
        "head_pop 20 pop_ms 100 neck_collapse off head_spray off spray_kind 3 head_trail off");
    Check("words: the new ones", n.fly.pop == 20.0f && n.fly.popMs == 100 && !n.fly.collapse && !n.fly.spray &&
                                     n.fly.sprayKind == 3 && !n.fly.trail);
    Check("words: spray_kind out of range", tsv::dismember::Parse("spray_kind 9").fly.sprayKind == -1);
    const tsv::dismember::Config w = tsv::dismember::Parse(
        "power 0.8 head_fly hide fly_most 90 head_push 0.5 head_push_most 800 head_lift 100 head_spin 360 "
        "head_seam skull head_bleed off bleed_ms 2000 head_across 25");
    Check("words: head_fly hide", w.fly.fly == Fly::Hide);
    Check("words: values", w.fly.flyMost == 90.0f && w.fly.push == 0.5f && w.fly.pushMost == 800.0f &&
                               w.fly.lift == 100.0f && w.fly.spin == 360.0f && w.fly.seam == Seam::Skull &&
                               !w.fly.bleed && w.fly.bleedMs == 2000);
    Check("words: the others still read", w.power == 0.8f && w.headAcross == 25.0f);
    const tsv::dismember::Config bad =
        tsv::dismember::Parse("fly_most 900 head_push 5 head_lift -1 head_seam nowhere bleed_ms x power 0.9");
    Check("words: out of range keeps the default", bad.fly.flyMost == 350.0f && bad.fly.push == 0.6f &&
                                                       bad.fly.lift == 450.0f && bad.fly.seam == Seam::Upper &&
                                                       bad.fly.bleedMs == 1500);
    Check("words: a bad value does not eat the next word", bad.power == 0.9f);
    Check("words: head_seam base", tsv::dismember::Parse("head_seam base").fly.seam == Seam::Base);
    Check("words: head_fly puppet / on", tsv::dismember::Parse("head_fly hide head_fly on").fly.fly == Fly::Puppet);
    Check("words: a change is a change", !(tsv::dismember::Parse("fly_most 100") == d) &&
                                             tsv::dismember::Parse("") == d);
    char text[400];
    Describe(d.fly, text, sizeof(text));
    Check("words: fragment described", std::strstr(text, "fragment") && std::strstr(text, "stump") &&
                                           std::strstr(text, "palette of their own") && std::strstr(text, "350"));
    Describe(tsv::dismember::Parse("head_fly clean").fly, text, sizeof(text));
    Check("words: clean described", std::strstr(text, "clean") && std::strstr(text, "stump") &&
                                        std::strstr(text, "nothing stretches"));
    Check("words: fly names", std::strcmp(FlyName(Fly::Fragment), "fragment") == 0 &&
                                  std::strcmp(FlyName(Fly::Hide), "clean") == 0);
    const tsv::dismember::Config pd = tsv::dismember::Parse("head_fly puppet");
    Describe(pd.fly, text, sizeof(text));
    Check("words: described", std::strstr(text, "puppet") && std::strstr(text, "350") && std::strstr(text, "1500") &&
                                  std::strstr(text, "pops") && std::strstr(text, "collapsed") &&
                                  std::strstr(text, "spray"));
    Describe(w.fly, text, sizeof(text));
    Check("words: hide described", std::strstr(text, "clean") && std::strstr(text, "does not bleed"));
}

void TestLaunch() {
    Settings s;
    float v[3];
    const float move[3] = {1000.0f, 0.0f, 0.0f};
    const float speed = LaunchVelocity(s, move, v);
    Check("launch: along the blade at push", Near(v[0], 600.0f, 0.01f) && Near(v[1], 0.0f, 0.01f));
    Check("launch: lifted", Near(v[2], 450.0f, 0.01f) && Near(speed, std::sqrt(600.0f * 600.0f + 450.0f * 450.0f), 0.1f));
    const float fast[3] = {0.0f, 5000.0f, 0.0f};
    LaunchVelocity(s, fast, v);
    Check("launch: capped at head_push_most", Near(v[1], 1000.0f, 0.01f));
    const float none[3] = {0.0f, 0.0f, 0.0f};
    LaunchVelocity(s, none, v);
    Check("launch: no blade motion: only lifted", v[0] == 0.0f && v[1] == 0.0f && v[2] == 450.0f);
    // 2026-12-14 (bout 322): with `away`, the head always leaves the body.
    const float away[3] = {0.0f, -3.0f, 0.0f};
    LaunchVelocity(s, none, v, away);
    Check("launch guard: no blade motion (Kage-Kubi): away from the player across the ground",
          Near(v[0], 0.0f, 0.01f) && Near(v[1], -kLeastFlat, 0.01f) && Near(v[2], 450.0f, 0.01f));
    const float down[3] = {300.0f, 0.0f, -2000.0f};
    LaunchVelocity(s, down, v, away);
    Check("launch guard: a downward swing never sends it down into the chest", v[2] >= kLeastRise * s.lift - 0.01f);
    Check("launch guard: a slow way across the ground is kept and raised to the least",
          v[0] > 0.0f && Near(std::hypot(v[0], v[1]), kLeastFlat, 0.01f));
    LaunchVelocity(s, move, v, away);
    Check("launch guard: a firm swing is unchanged", Near(v[0], 600.0f, 0.01f) && Near(v[2], 450.0f, 0.01f));
    const float nowhere[3] = {0.0f, 0.0f, 0.0f};
    LaunchVelocity(s, none, v, nowhere);
    Check("launch guard: no way at all: +X", Near(v[0], kLeastFlat, 0.01f) && Near(v[1], 0.0f, 0.01f));
    float axis[3];
    const float vel[3] = {300.0f, 0.0f, 100.0f}, blade[3] = {0, 0, 1}, mv[3] = {1, 0, 0};
    SpinAxis(vel, blade, mv, axis);
    Check("launch: tumbles about the axis across its path", Near(Length(axis), 1.0f, 1e-4f) &&
                                                               Near(axis[1], 1.0f, 1e-4f));
    const float up[3] = {0.0f, 0.0f, 200.0f};
    SpinAxis(up, blade, mv, axis);
    Check("launch: straight up: the blade's plane's normal", Near(std::fabs(axis[1]), 1.0f, 1e-4f));
    const float zero[3] = {0, 0, 0};
    SpinAxis(up, zero, zero, axis);
    Check("launch: nothing known: X", axis[0] == 1.0f);
}

Launch BasicLaunch() {
    Launch l;
    l.at[0] = 1000.0f;
    l.at[1] = -500.0f;
    l.at[2] = 165.0f;  // the skull, his feet at 0
    l.vel[0] = 300.0f;
    l.vel[1] = 100.0f;
    l.vel[2] = 220.0f;
    l.axis[0] = 0.0f;
    l.axis[1] = 1.0f;
    l.spin = 12.0f;
    l.ground = 0.0f;
    l.most = 150.0f;
    return l;
}

void TestFlight() {
    const Launch l = BasicLaunch();
    const Flight f = Plan(l);
    float p[3], a = 0.0f;
    At(f, 0.0f, p, &a);
    Check("flight: starts at the cut", Near(p[0], l.at[0], 1e-3f) && Near(p[1], l.at[1], 1e-3f) &&
                                           Near(p[2], l.at[2], 1e-3f) && a == 0.0f);
    At(f, 0.01f, p, &a);
    Check("flight: leaves along its velocity", p[0] > l.at[0] && p[2] > l.at[2] && a > 0.0f);
    Check("flight: lands", f.landAt > 0.2f && f.landAt < 2.0f);
    At(f, f.landAt, p, &a);
    Check("flight: lands a head's radius above the ground", Near(p[2], l.ground + kHeadRadius, 0.05f));
    Check("flight: rests after it lands", f.restAt >= f.landAt && f.n >= 2);
    Check("flight: rests on the ground", Near(f.rest[2], kHeadRadius, 0.01f));
    Check("flight: within fly_most", f.reach <= l.most + 0.01f);
    // Never under the ground, never past fly_most, at any time.
    bool above = true, inside = true, smooth = true;
    float last[3];
    At(f, 0.0f, last, &a);
    for (int i = 1; i <= 600; ++i) {
        const float t = f.restAt * 1.2f * static_cast<float>(i) / 600.0f;
        At(f, t, p, &a);
        above &= p[2] >= kHeadRadius - 0.05f;
        inside &= std::hypot(p[0] - l.at[0], p[1] - l.at[1]) <= l.most + 0.5f;
        smooth &= Apart(p, last) < 30.0f;  // no jump between steps of under 4 ms
        std::memcpy(last, p, sizeof(p));
    }
    Check("flight: never under the ground", above);
    Check("flight: never past fly_most", inside);
    Check("flight: no jumps", smooth);
    // The same age gives the same pose (both eyes); held at rest.
    float q[3], b = 0.0f;
    At(f, 0.37f, p, &a);
    At(f, 0.37f, q, &b);
    Check("flight: the same age, the same pose", std::memcmp(p, q, sizeof(p)) == 0 && a == b);
    At(f, f.restAt + 5.0f, p, &a);
    At(f, f.restAt + 50.0f, q, &b);
    Check("flight: held at rest", std::memcmp(p, q, sizeof(p)) == 0 && a == b && a == f.restAngle);
    // A strong swing is scaled down to fly_most.
    Launch hard = l;
    hard.vel[0] = 600.0f;
    hard.vel[1] = 0.0f;
    hard.vel[2] = 400.0f;
    const Flight h = Plan(hard);
    Check("flight: a hard swing scaled to fly_most", h.scaled < 1.0f && h.reach <= hard.most + 0.01f &&
                                                         h.reach > 0.5f * hard.most);
    // Bounces lower each time.
    Launch drop = l;
    drop.vel[0] = drop.vel[1] = 0.0f;
    drop.vel[2] = 0.0f;
    drop.at[2] = 400.0f;
    drop.most = 400.0f;
    const Flight d = Plan(drop);
    Check("flight: a drop bounces", d.bounces >= 1);
    bool lower = true;
    for (int i = 1; i + 1 < d.n; ++i) {
        if (!d.seg[i].air) continue;
        lower &= d.seg[i].v0[2] < (i > 1 ? d.seg[i - 1].v0[2] : 1e9f);
    }
    Check("flight: each bounce lower", lower);
    Check("flight: a drop straight down rests under the cut", Near(d.rest[0], drop.at[0], 0.01f) &&
                                                               Near(d.rest[1], drop.at[1], 0.01f));
    // A cut below the head's rest height (a kneeling man on a slope) lands where it is.
    Launch low = l;
    low.at[2] = 5.0f;
    low.vel[2] = 0.0f;
    const Flight lw = Plan(low);
    At(lw, lw.restAt, p, &a);
    Check("flight: a cut under the rest height stays at its height", Near(p[2], 5.0f, 0.01f));
    // The spin falls at bounces and stops at rest.
    Check("flight: spins in the air", f.seg[0].w == l.spin);
    Check("flight: the spin stops", f.restAngle > 0.0f && std::isfinite(f.restAngle));
    // The guess for the ray: the first landing.
    float g[3];
    Guess(l, g);
    Check("flight: the ray's spot is the landing", Near(g[0], f.landed[0], 0.01f) && Near(g[1], f.landed[1], 0.01f));
    // The pop: straight up off the neck first, then the arc from there, continuous.
    Launch pl = l;
    pl.pop = 10.0f;
    pl.popS = 0.06f;
    const Flight pf = Plan(pl);
    At(pf, 0.0f, p, &a);
    Check("pop: starts at the cut", Near(p[2], l.at[2], 1e-3f) && Near(p[0], l.at[0], 1e-3f));
    At(pf, 0.03f, p, &a);
    Check("pop: rises straight up, no tumble yet", Near(p[0], l.at[0], 1e-3f) && p[2] > l.at[2] + 5.0f &&
                                                       p[2] < l.at[2] + 10.0f && a == 0.0f);
    float before[3], after[3];
    At(pf, 0.06f - 1e-4f, before, &a);
    At(pf, 0.06f + 1e-4f, after, &b);
    Check("pop: the arc starts at its top", Near(before[2], l.at[2] + 10.0f, 0.05f) && Apart(before, after) < 0.5f);
    Check("pop: the times shifted", Near(pf.landAt, Plan([&] { Launch t = l; t.at[2] += 10.0f; return t; }()).landAt + 0.06f, 1e-3f));
    Check("pop: still within fly_most", pf.reach <= pl.most + 0.01f);
    // The owner's live numbers: a 1000 cm/s swing at the defaults flies far, inside fly_most.
    Settings sd;
    Launch live = l;
    const float swing[3] = {1000.0f, 0.0f, 0.0f};
    LaunchVelocity(sd, swing, live.vel);
    live.most = sd.flyMost;
    const Flight lf = Plan(live);
    Check("live: flies well past bout 293's 84 cm", lf.landAt > 0.0f &&
                                                       std::hypot(lf.landed[0] - live.at[0], lf.landed[1] - live.at[1]) > 150.0f &&
                                                       lf.reach <= sd.flyMost + 0.01f);
}

void TestBlock() {
    Block b = PickBlock(Seam::Upper, 9, 14, 531);
    Check("block: upper starts above the neck's base", b.ok() && b.first == 10 && b.skull == 14 && b.last == 531 &&
                                                          b.moved() == 522);
    Check("block: the neck's base is the body's side, written", b.low == 9 && b.size() == 523);
    Check("block: roles", RoleOf(b, 9) == Role::Body && RoleOf(b, 10) == Role::Neck && RoleOf(b, 13) == Role::Neck &&
                              RoleOf(b, 14) == Role::Head && RoleOf(b, 531) == Role::Head);
    b = PickBlock(Seam::Base, 9, 14, 531);
    Check("block: base (no body side)", b.ok() && b.first == 9 && b.low == 9);
    b = PickBlock(Seam::Skull, -1, 14, 531);
    Check("block: skull needs no neck", b.ok() && b.first == 14 && b.low == 14);
    b = PickBlock(Seam::Skull, 9, 14, 531);
    Check("block: skull with a neck: the neck is the body's side", b.ok() && b.low == 9 && RoleOf(b, 13) == Role::Body);
    Check("block: no skull", PickBlock(Seam::Upper, 9, -1, 531).why == BlockWhy::NoSkull);
    Check("block: no last", PickBlock(Seam::Upper, 9, 14, -1).why == BlockWhy::NoLast);
    Check("block: no neck", PickBlock(Seam::Upper, -1, 14, 531).why == BlockWhy::NoNeck);
    Check("block: out of order", PickBlock(Seam::Upper, 9, 14, 12).why == BlockWhy::Order);
    Check("block: too big", PickBlock(Seam::Base, 1, 14, 900).why == BlockWhy::Size);
    Check("block: neck right under the skull", PickBlock(Seam::Upper, 14, 14, 30).first == 14);
    // The head's joints by distance.
    std::vector<float> m(5 * 16, 0.0f);
    const float places[5][3] = {{0, 0, -12}, {0, 0, 0}, {5, 5, 10}, {0, 0, 39}, {60, 0, 0}};
    for (int i = 0; i < 5; ++i) {
        m[i * 16 + 0] = m[i * 16 + 5] = m[i * 16 + 10] = m[i * 16 + 15] = 1.0f;
        for (int k = 0; k < 3; ++k) m[i * 16 + 12 + k] = places[i][k];
    }
    uint8_t head[5];
    const int n = MarkHead(m.data(), 5, 1, head);
    Check("block: the head's joints within 40 cm", n == 4 && head[0] && head[3] && !head[4]);
    m[2 * 16 + 13] = NAN;
    Check("block: a place not finite refuses", MarkHead(m.data(), 5, 1, head) < 0);
}

// A body's world matrix: turned `yaw` about Z, scaled `scale`, at `at`.
void BodyMatrix(float yaw, float scale, const float at[3], float w[16]) {
    std::memset(w, 0, 16 * sizeof(float));
    const float c = std::cos(yaw), s = std::sin(yaw);
    w[0] = c * scale;
    w[1] = s * scale;
    w[4] = -s * scale;
    w[5] = c * scale;
    w[10] = scale;
    w[12] = at[0];
    w[13] = at[1];
    w[14] = at[2];
    w[15] = 1.0f;
}

void TestRigid() {
    const float at0[3] = {100.0f, 200.0f, 5.0f};
    float w0[16];
    BodyMatrix(0.7f, 1.0f, at0, w0);
    // Three joints of a head in his model space, turned a little each.
    float joints[3][16] = {};
    const float places[3][3] = {{0, 2, 150}, {0, 3, 165}, {4, 10, 170}};
    for (int i = 0; i < 3; ++i) {
        const float ax[3] = {0.3f, 0.5f, 0.81f};
        float n[3] = {ax[0], ax[1], ax[2]};
        Normalize(n);
        const float ex[3] = {1, 0, 0}, ey[3] = {0, 1, 0}, ez[3] = {0, 0, 1};
        Rotate(n, 0.4f * static_cast<float>(i), ex, joints[i]);
        Rotate(n, 0.4f * static_cast<float>(i), ey, joints[i] + 4);
        Rotate(n, 0.4f * static_cast<float>(i), ez, joints[i] + 8);
        for (int k = 0; k < 3; ++k) joints[i][12 + k] = places[i][k];
        joints[i][15] = 1.0f;
    }
    float skull[3];
    ModelToWorld(w0, joints[1] + 12, skull);
    Rigid r[3];
    for (int i = 0; i < 3; ++i) ToRigid(w0, joints[i], skull, &r[i]);
    // At age 0 with the body where it was: every joint where the game put it.
    const float axis[3] = {0.0f, 1.0f, 0.0f};
    bool same = true;
    for (int i = 0; i < 3; ++i) {
        float m[16];
        std::memcpy(m, joints[i], sizeof(m));
        same &= FromRigid(w0, r[i], skull, axis, 0.0f, m);
        for (int k = 0; k < 16; ++k) same &= Near(m[k], joints[i][k], 1e-3f);
    }
    Check("rigid: at the start, the game's own pose", same);
    // The body has fallen and turned (a scaled rig too); the head flown and turned: the head keeps
    // its shape in the world, and its skull is where the flight says.
    const float at1[3] = {130.0f, 180.0f, -20.0f};
    float w1[16];
    BodyMatrix(2.1f, 1.1f, at1, w1);
    const float now[3] = {220.0f, 260.0f, 11.0f};
    float world[3][3], rows[3][9];
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        float m[16] = {};
        m[15] = 1.0f;
        ok &= FromRigid(w1, r[i], now, axis, 1.3f, m);
        ModelToWorld(w1, m + 12, world[i]);
        for (int row = 0; row < 3; ++row) ModelToWorld(w1, m + row * 4, rows[i] + row * 3, false);
    }
    Check("rigid: written", ok);
    Check("rigid: the skull is the flight's", Near(world[1][0], now[0], 1e-2f) && Near(world[1][1], now[1], 1e-2f) &&
                                                  Near(world[1][2], now[2], 1e-2f));
    float before[3][3];
    for (int i = 0; i < 3; ++i) ModelToWorld(w0, joints[i] + 12, before[i]);
    Check("rigid: the head keeps its shape", Near(Apart(world[0], world[1]), Apart(before[0], before[1]), 1e-2f) &&
                                                 Near(Apart(world[2], world[0]), Apart(before[2], before[0]), 1e-2f));
    float turned[3];
    Rotate(axis, 1.3f, r[2].rows, turned);
    Check("rigid: the joint's rows turned with it", Near(rows[2][0], turned[0], 1e-3f) &&
                                                        Near(rows[2][1], turned[1], 1e-3f) &&
                                                        Near(rows[2][2], turned[2], 1e-3f));
    float degenerate[16] = {};
    float m[16] = {};
    Check("rigid: a degenerate body refuses", !FromRigid(degenerate, r[0], now, axis, 0.0f, m));
}

// A vertex skinned to joints (each a model matrix and its inverse bind, here the identity) with
// weights: the game's linear blend.
void Skin(const float* const* joints, const float* weights, int n, const float v[3], float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    for (int j = 0; j < n; ++j) {
        float p[3];
        ModelToWorld(joints[j], v, p);
        for (int k = 0; k < 3; ++k) out[k] += weights[j] * p[k];
    }
}

void TestCollapse() {
    // The cut's two sides: the body's neck joint at P, the head's neck joint flown to Q (far away).
    // Without the collapse a vertex weighted to both is drawn between them: a stretched sheet. With
    // it, every such vertex lies on PQ: its triangles have no area.
    float body[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 150, 1};
    float head[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 120, 40, 30, 1};  // flown and turned
    const float* js[2] = {body, head};
    const float tri[3][3] = {{4, 0, 152}, {-4, 2, 153}, {0, -4, 155}};
    const float w[3][2] = {{0.7f, 0.3f}, {0.4f, 0.6f}, {0.5f, 0.5f}};
    float drawn[3][3];
    for (int i = 0; i < 3; ++i) Skin(js, w[i], 2, tri[i], drawn[i]);
    const auto area = [](float a[3], float b[3], float c[3]) {
        const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        float x[3];
        Cross(u, v, x);
        return 0.5f * Length(x);
    };
    const float sheet = area(drawn[0], drawn[1], drawn[2]);
    Check("collapse: without it, the seam's triangle is a stretched sheet", sheet > 1.0f);
    const float P[3] = {0, 0, 150}, Q[3] = {120, 40, 30};
    Collapse(body, P);
    Collapse(head, Q);
    for (int i = 0; i < 3; ++i) Skin(js, w[i], 2, tri[i], drawn[i]);
    // What is left is the 1e-4 scale of the vertices' bind-space places (here the model's own, up to
    // 155 cm: a sliver under 0.05 cm wide), a thousandth of the sheet.
    Check("collapse: with it, no area to speak of", area(drawn[0], drawn[1], drawn[2]) < 0.001f * sheet);
    float pq[3] = {Q[0] - P[0], Q[1] - P[1], Q[2] - P[2]};
    Normalize(pq);
    bool onLine = true;
    for (int i = 0; i < 3; ++i) {
        const float d[3] = {drawn[i][0] - P[0], drawn[i][1] - P[1], drawn[i][2] - P[2]};
        float x[3];
        Cross(d, pq, x);
        onLine &= Length(x) < 0.05f;
    }
    Check("collapse: every seam vertex on the line PQ", onLine);
    Check("collapse: the rows ~0, the place the point", Near(body[0], kCollapseScale, 1e-9f) && body[12] == 0.0f &&
                                                           body[14] == 150.0f && Near(head[1], kCollapseScale, 1e-9f));
}

void TestCheckAndBlood() {
    StickCheck c;
    c.Add(1.0f, 3.0f);  // too small an offset: not counted
    Check("stick: small offsets do not count", c.checks() == 0);
    for (int i = 0; i < StickCheck::kChecks; ++i) c.Add(1.0f, 40.0f);
    Check("stick: drawn where written: sticks", c.Known() && c.Sticks());
    StickCheck no;
    for (int i = 0; i < StickCheck::kChecks; ++i) no.Add(40.0f, 40.0f);
    Check("stick: drawn where the game put it: does not stick", no.Known() && !no.Sticks());
    Check("blood: pulses", Pulses(1500) == 6 && Pulses(0) == 0 && Pulses(100) == 0);
    Check("blood: each pulse smaller", PulseAmount(1, 6) > PulseAmount(5, 6) && PulseAmount(0, 6) == 1.0f &&
                                           PulseAmount(6, 6) == 0.0f && PulseAmount(5, 6) > 0.0f);
}


void TestNames() {
    // A rig like bout 303's: neck base 9, head's neck 10-13, skull 14, last 30; Jin's head names are
    // 100.., his neck names 200..; joints 20-24 are his own (collar armour or a helmet's).
    std::vector<uint64_t> hashes(40, 0);
    for (int j = 0; j < 40; ++j) hashes[j] = 1000 + j;  // not Jin's
    const uint64_t head[] = {100, 101, 102, 103, 104, 105};  // sorted
    const uint64_t neck[] = {200, 201};
    hashes[14] = 100;
    hashes[15] = 101;
    hashes[16] = 102;
    hashes[25] = 103;
    hashes[30] = 105;
    hashes[26] = 201;  // a joint named as Jin's neck after the skull
    const Block b = PickBlock(Seam::Upper, 9, 14, 30);
    uint8_t roles[64];
    int counts[5];
    Classify(b, hashes.data(), head, 6, neck, 2, roles, counts);
    const auto role = [&](int j) { return static_cast<Role>(roles[j - b.low]); };
    Check("names: the body's side", role(9) == Role::Body);
    Check("names: the head's neck", role(10) == Role::Neck && role(13) == Role::Neck);
    Check("names: the skull and Jin's head names fly", role(14) == Role::Head && role(15) == Role::Head &&
                                                           role(25) == Role::Head && role(30) == Role::Head);
    Check("names: Jin's neck names are the neck", role(26) == Role::Neck);
    Check("names: his own joints wait to be placed", role(20) == Role::Extra && role(24) == Role::Extra);
    Check("names: counted", counts[static_cast<int>(Role::Body)] == 1 && counts[static_cast<int>(Role::Head)] == 5 &&
                                counts[static_cast<int>(Role::Neck)] == 5 &&
                                counts[static_cast<int>(Role::Extra)] == 30 - 14 - 5 + 1 - 1);
    // Placing an extra: the neck from (0,0,140) to the skull (0,0,160).
    const float base[3] = {0, 0, 140}, skull[3] = {0, 0, 160};
    const float helmet[3] = {0, 4, 172}, topknot[3] = {0, -8, 175}, collar[3] = {12, 0, 138}, shoulder[3] = {20, 0, 135},
                lowNeck[3] = {6, 0, 146}, farUp[3] = {0, 0, 200};
    Check("place: a helmet's joint flies", ExtraIsHead(helmet, base, skull));
    Check("place: a topknot flies", ExtraIsHead(topknot, base, skull));
    Check("place: the collar stays", !ExtraIsHead(collar, base, skull));
    Check("place: the shoulder armour stays", !ExtraIsHead(shoulder, base, skull));
    Check("place: below the neck's middle stays", !ExtraIsHead(lowNeck, base, skull));
    Check("place: far from the skull stays", !ExtraIsHead(farUp, base, skull));
    Check("place: no neck, nothing flies", !ExtraIsHead(helmet, skull, skull));
    Check("names: role names", std::strcmp(RoleName(Role::Stay), "stay") == 0);
}
}  // namespace

// 7. The head's own palette (flying-head): the rows' move, the size, the parts, the sites.
void TestPalette() {
    // A skinning row set: a joint turned 90 deg about Z and placed at (10, 20, 150) in the world, the
    // camera at (1000, -500, 30): the worker's row is relative to the camera.
    const float cam[3] = {1000.0f, -500.0f, 30.0f};
    float rows[2 * kRowFloats] = {
        0, -1, 0, 10 - cam[0],  1, 0, 0, 20 - cam[1],  0, 0, 1, 150 - cam[2],
        2, 0, 0, 5 - cam[0],    0, 2, 0, 6 - cam[1],   0, 0, 2, 7 - cam[2]};
    float kept[2 * kRowFloats];
    Absolute(rows, 2, cam, kept);
    float v[3] = {1.0f, 2.0f, 3.0f}, p[3];
    Apply(kept, v, p);
    Check("palette: absolute rows draw in the world", Near(p[0], 10 - 2, 1e-4f) && Near(p[1], 20 + 1, 1e-4f) &&
                                                          Near(p[2], 153, 1e-4f));
    // At age 0 the move is none: the copy is the game's rows, also for another camera.
    const float skull[3] = {12.0f, 21.0f, 160.0f};
    const float axis[3] = {1.0f, 0.0f, 0.0f};
    Move none = FlightMove(skull, skull, axis, 0.0f);
    float out[2 * kRowFloats];
    const float cam2[3] = {-40.0f, 7.0f, 3.0f};
    Check("palette: moved", Moved(kept, 2, none, cam2, out));
    bool same = true;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 4; ++k) {
                const float want = kept[j * 12 + i * 4 + k] - (k == 3 ? cam2[i] : 0.0f);
                same = same && Near(out[j * 12 + i * 4 + k], want, 1e-3f);
            }
        }
    }
    Check("palette: no move at the cut (another camera)", same);
    // Moved 100 cm along X and turned 90 deg about X round the skull: a vertex skinned to the joint
    // goes where the rigid move takes its world place.
    const float to[3] = {112.0f, 21.0f, 160.0f};
    const Move m = FlightMove(skull, to, axis, kPi / 2.0f);
    Moved(kept, 2, m, cam2, out);
    float world[3], drawn[3];
    Apply(kept, v, world);  // (8, 21, 153)
    const float d[3] = {world[0] - skull[0], world[1] - skull[1], world[2] - skull[2]};  // (-4, 0, -7)
    float turned[3];
    Rotate(axis, kPi / 2.0f, d, turned);  // (-4, 7, 0)
    Apply(out, v, drawn);
    Check("palette: the rigid move of a skinned vertex", Near(drawn[0] + cam2[0], to[0] + turned[0], 1e-3f) &&
                                                             Near(drawn[1] + cam2[1], to[1] + turned[1], 1e-3f) &&
                                                             Near(drawn[2] + cam2[2], to[2] + turned[2], 1e-3f));
    // Two vertices of the head keep their distance (no stretch), whatever the move.
    float a0[3], b0[3], a1[3], b1[3];
    const float va[3] = {0, 0, 0}, vb[3] = {3, -2, 5};
    Apply(kept, va, a0);
    Apply(kept + 12, vb, b0);
    Apply(out, va, a1);
    Apply(out + 12, vb, b1);
    Check("palette: the head keeps its shape", Near(Apart(a0, b0), Apart(a1, b1), 1e-3f));
    float bad[kRowFloats];
    for (float& x : bad) x = NAN;
    Check("palette: a row not finite refuses", !Moved(bad, 1, m, cam2, out));
    // The turn's rows are a rotation.
    float R[9];
    const float tilt[3] = {0.6f, 0.0f, 0.8f};
    TurnRows(tilt, 1.1f, R);
    const float det = R[0] * (R[4] * R[8] - R[5] * R[7]) - R[1] * (R[3] * R[8] - R[5] * R[6]) +
                      R[2] * (R[3] * R[7] - R[4] * R[6]);
    Check("palette: the turn is a rotation", Near(det, 1.0f, 1e-4f) &&
                                                Near(R[0] * R[0] + R[3] * R[3] + R[6] * R[6], 1.0f, 1e-4f));

    // The head's own palette: L rows, then G for his gear, never past the buffer made for it.
    int32_t n = 0;
    Check("own: his joints", OwnRows(655, 0, &n) && n == 655);
    Check("own: no joints refused", !OwnRows(0, 0, &n) && !OwnRows(kMostPaletteJoints + 1, 0, &n));

    // The parts.
    PartFacts f;
    Check("part: no mesh", PartFlies(f, 655) == PartWhy::NoMesh);
    f.mesh = true;
    Check("part: no record: his skeleton's own rows (start 0) fly", PartFlies(f, 655) == PartWhy::Ok);
    Check("part: no record and no joints read: not", PartFlies(f, 0) != PartWhy::Ok);
    f.record = 0;
    Check("part: not skinned", PartFlies(f, 655) == PartWhy::NotSkinned);
    f.skinned = true;
    Check("part: no start", PartFlies(f, 655) == PartWhy::NoStart);
    f.start = 0;
    f.joints = 655;
    Check("part: the skeleton's record flies", PartFlies(f, 655) == PartWhy::Ok);
    f.start = 655;
    f.joints = 40;
    // 2026-12-16 (fix/decap-masked-heads): a record wholly after his joints is the game's simulated
    // gear (the Oni masks' groups: "2 with a part that cannot fly: its skin record lies past his
    // joints"); it flies rigid on the skull.
    Check("part: a record past his joints is simulated gear", PartFlies(f, 655) == PartWhy::Gear);
    Check("part: gear flies when rigid", PartCanFly(PartWhy::Gear, true) && !PartCanFly(PartWhy::Gear, false));
    Check("part: his skeleton's rows fly either way", PartCanFly(PartWhy::Ok, false) && PartCanFly(PartWhy::Ok, true));
    Check("part: nothing else flies", !PartCanFly(PartWhy::PastHim, true) && !PartCanFly(PartWhy::NotSkinned, true));
    f.start = 700;
    Check("part: a later section is gear too", PartFlies(f, 655) == PartWhy::Gear);
    f.start = 640;
    Check("part: a record straddling his joints does not fly", PartFlies(f, 655) == PartWhy::PastHim);
    f.start = 655;
    f.joints = kMostGearRows + 1;
    Check("part: too many gear rows does not fly", PartFlies(f, 655) == PartWhy::PastHim);
    f.joints = 0;
    Check("part: a record with no rows does not fly", PartFlies(f, 655) == PartWhy::PastHim);
    Check("part: why named", std::strcmp(PartWhyName(PartWhy::PastHim), "flies") != 0 &&
                                 std::strcmp(PartWhyName(PartWhy::Gear), "flies") != 0);
    Check("group: flies", GroupFateOf(4, 4, 0) == GroupFate::Flies);
    Check("group: one part cannot: hidden", GroupFateOf(4, 3, 0) == GroupFate::Hidden);
    Check("group: attached things: hidden", GroupFateOf(4, 4, 1) == GroupFate::Hidden);
    Check("group: nothing drawn: empty", GroupFateOf(0, 0, 0) == GroupFate::Empty);

    // The head's groups at the cut, as today's masked Oni had them (bout of 2026-12-16 08:33): his
    // head on his skeleton's rows, the Oni mask's mask, hair and rope simulated by the game.
    {
        GroupParts head, mask, rope, mixed, hung, empty;
        for (int k = 0; k < 6; ++k) head.Add(PartWhy::Ok, 0);
        mask.Add(PartWhy::Gear, 48);
        mask.Add(PartWhy::Gear, 64);
        mask.Add(PartWhy::NoMesh, 0);
        rope.Add(PartWhy::Gear, 12);
        mixed.Add(PartWhy::Ok, 0);
        mixed.Add(PartWhy::Gear, 30);
        hung.Add(PartWhy::Ok, 0);
        hung.children = 1;
        Check("groups: the head flies", head.Fate(true) == GroupFate::Flies && head.Fate(false) == GroupFate::Flies);
        Check("groups: the mask flies rigid", mask.Fate(true) == GroupFate::Flies && mask.parts == 2 &&
                                                  mask.gear == 2 && mask.gearRows == 64);
        Check("groups: the mask hidden with `head_gear hide`", mask.Fate(false) == GroupFate::Hidden &&
                                                                   std::strlen(mask.Why(false)) > 0);
        Check("groups: a rope flies", rope.Fate(true) == GroupFate::Flies && rope.Flying(true) == 1);
        Check("groups: a group of both flies whole", mixed.Fate(true) == GroupFate::Flies &&
                                                         mixed.Fate(false) == GroupFate::Hidden);
        Check("groups: attached things stay hidden", hung.Fate(true) == GroupFate::Hidden &&
                                                         std::strcmp(hung.Why(true), "attached things") == 0);
        Check("groups: nothing drawn is empty", empty.Fate(true) == GroupFate::Empty);
        GroupParts bad;
        bad.Add(PartWhy::Ok, 0);
        bad.Add(PartWhy::PastHim, 2000);
        Check("groups: a part that cannot fly hides the group", bad.Fate(true) == GroupFate::Hidden &&
                                                                    bad.firstNo == PartWhy::PastHim);
    }

    // With gear rows: L + G, and the biggest head fits the buffer.
    Check("own: gear rows after his joints", OwnRows(655, 64, &n) && n == 655 + 64);
    Check("own: the biggest fits the buffer", OwnRows(kMostPaletteJoints, kMostGearRows, &n) && n == kOwnRows);
    Check("own: too many gear rows refused", !OwnRows(655, kMostGearRows + 1, &n) && !OwnRows(655, -1, &n));

    // The skull's bind place from its inverse bind, and the check of his gear's rigid row.
    {
        // His skull bound at p = (3, -4, 150) in his model, turned 90 deg about Z: the inverse bind
        // is x -> R^T (x - p).
        const float p[3] = {3.0f, -4.0f, 150.0f};
        const float R[9] = {0, -1, 0, 1, 0, 0, 0, 0, 1};  // rows
        float ib[12];
        for (int i = 0; i < 3; ++i) {
            // Row i of R^T is column i of R.
            const float r[3] = {R[i], R[3 + i], R[6 + i]};
            ib[i * 4] = r[0];
            ib[i * 4 + 1] = r[1];
            ib[i * 4 + 2] = r[2];
            ib[i * 4 + 3] = -(r[0] * p[0] + r[1] * p[1] + r[2] * p[2]);
        }
        float bind[3];
        Check("bind: the skull's bind place", BindPlace(ib, bind) && Near(bind[0], 3.0f, 1e-4f) &&
                                                  Near(bind[1], -4.0f, 1e-4f) && Near(bind[2], 150.0f, 1e-4f));
        float flat[12] = {};
        Check("bind: not invertible refused", !BindPlace(flat, bind));
        // His skull posed at world (500, 200, 160), turned 30 deg about Z from the bind: the skinning
        // row is pose * inverse bind (absolute). It draws the bind place at the skull.
        const float c = std::cos(kPi / 6.0f), s = std::sin(kPi / 6.0f);
        const float P[9] = {c, -s, 0, s, c, 0, 0, 0, 1};  // the joint's world turn, rows
        const float at[3] = {500.0f, 200.0f, 160.0f};
        float row[kRowFloats];
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k) {
                row[i * 4 + k] = P[i * 3] * ib[k] + P[i * 3 + 1] * ib[4 + k] + P[i * 3 + 2] * ib[8 + k];
            }
            row[i * 4 + 3] = P[i * 3] * ib[3] + P[i * 3 + 1] * ib[7] + P[i * 3 + 2] * ib[11] + at[i];
        }
        float off = -1.0f;
        Check("gear: the skull's row checks", GearRowChecks(row, bind, at, &off) && off < 1e-3f);
        const float elsewhere[3] = {500.0f, 200.0f, 185.0f};
        Check("gear: a row off his skull refused", !GearRowChecks(row, bind, elsewhere, &off) && Near(off, 25.0f, 1e-3f));
        // A vertex of the mask 12 cm in front of his face in the bind pose keeps its 12 cm from the
        // skull on the flying head, wherever the flight takes it.
        const float vertex[3] = {p[0] + 12.0f, p[1], p[2]};
        float drawn[3];
        Apply(row, vertex, drawn);
        Check("gear: the mask sits on the skull as authored", Near(Apart(drawn, at), 12.0f, 1e-3f));
        const float cam[3] = {100.0f, 50.0f, 10.0f};
        const float to[3] = {700.0f, 260.0f, 20.0f};
        const float axis[3] = {0.0f, 1.0f, 0.0f};
        const Move m = FlightMove(at, to, axis, 2.0f);
        float moved[kRowFloats];
        Check("gear: the row moves with the flight", Moved(row, 1, m, cam, moved));
        float flown[3], skullFlown[3];
        Apply(moved, vertex, flown);
        Apply(moved, bind, skullFlown);
        for (int k = 0; k < 3; ++k) {
            flown[k] += cam[k];
            skullFlown[k] += cam[k];
        }
        Check("gear: the skull lands where the head flies", Apart(skullFlown, to) < 1e-2f);
        Check("gear: the mask stays 12 cm from the flying skull", Near(Apart(flown, skullFlown), 12.0f, 1e-2f));
    }

    // The word.
    {
        Settings g;
        // Bout 368 (2026-12-17): "the head comes off but without the helmet": on again, its cause gone.
        Check("word: head_gear rigid by default", g.gearRigid);
        const std::string hide[2] = {"head_gear", "hide"};
        int at = 0;
        Check("word: head_gear hide", ParseWord(hide, 2, &at, &g) && !g.gearRigid && at == 1);
        const std::string rigid[2] = {"head_gear", "rigid"};
        at = 0;
        Check("word: head_gear rigid", ParseWord(rigid, 2, &at, &g) && g.gearRigid && at == 1);
        char text[1200];
        Describe(Settings{}, text, sizeof(text));
        Check("word: described", std::strstr(text, "head_gear rigid") != nullptr);
        g.gearRigid = false;
        Describe(g, text, sizeof(text));
        Check("word: described hidden", std::strstr(text, "head_gear hide") != nullptr);
    }
    PartSet set;
    set.Add(3);
    set.Add(3);
    set.Add(4095);
    set.Add(4096);
    set.Add(-1);
    Check("parts: set", set.Has(3) && set.Has(4095) && !set.Has(4) && !set.Has(4096) && set.count == 2);

    // The sites: found at their place in a fake image, by their pattern elsewhere, not at all else.
    std::vector<uint8_t> image(0xB00000, 0x90);
    const auto put = [&](uint32_t at, const char* pattern) {
        size_t i = 0;
        for (const char* q = pattern; *q;) {
            while (*q == ' ') ++q;
            if (!*q) break;
            if (q[0] != '?') image[at + i] = static_cast<uint8_t>(std::strtoul(std::string(q, 2).c_str(), nullptr, 16));
            q += 2;
            ++i;
        }
    };
    for (int k = 0; k < kSiteCount; ++k) put(kSites[k]->rva, kSites[k]->pattern);
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        return rva + size <= image.size() ? image.data() + rva : nullptr;
    };
    const auto nowhere = [](const char*) -> uint32_t { return 0; };
    uint32_t at[kSiteCount] = {};
    LocateSites(fetch, nowhere, at);
    Check("sites: at their places", at[0] == 0x59F93B && at[1] == 0x59EFC8 && at[2] == 0x59F352 && at[3] == 0xAADA10 &&
                                        at[4] == 0x778CD5 && at[5] == 0xAADA34 && at[6] == 0xAADA6C);
    image[kDrawSite.rva + 5] = 0x00;  // the binder's bytes changed
    const auto moved = [](const char* pattern) -> uint32_t {
        return std::strcmp(pattern, kDrawSite.pattern) == 0 ? 0x123400u : 0u;
    };
    LocateSites(fetch, moved, at);
    Check("sites: by the pattern elsewhere", at[3] == 0x123400 + kDrawSite.hook && at[0] == 0x59F93B);
    LocateSites(fetch, nowhere, at);
    Check("sites: not found", at[3] == 0);
    // The kinds used by name are where they are said to be.
    Check("sites: by name", kSites[kAtSize] == &kSizeSite && kSites[kAtFillA] == &kFillSiteA &&
                                kSites[kAtFillB] == &kFillSiteB && kSites[kAtDraw] == &kDrawSite);
    // The calls beside the hooks: read, and refused when the bytes differ.
    put(0x300000, kIndexCall);
    const int32_t rel = 0x4000;
    std::memcpy(&image[0x300000 + PatternSize(kIndexCall)], &rel, 4);
    Check("calls: the target", CallTarget(fetch, 0x300000, kIndexCall) == 0x300000 + PatternSize(kIndexCall) + 4 + 0x4000);
    Check("calls: not the pattern", CallTarget(fetch, 0x300001, kIndexCall) == 0 && CallTarget(fetch, 0, kIndexCall) == 0);
    Check("sites: pattern size", PatternSize(kSizeSite.pattern) == 19 && PatternSize(kFillSiteB.pattern) == 17);
}

// 8. With the game's exe (read only): each site's bytes at its place on the pinned build.
void TestExe(const char* path) {
    FILE* file = std::fopen(path, "rb");
    if (!file) {
        std::printf("skipped: no game exe at %s\n", path);
        return;
    }
    std::vector<uint8_t> data;
    uint8_t chunk[1 << 16];
    size_t got = 0;
    while ((got = std::fread(chunk, 1, sizeof(chunk), file)) > 0) data.insert(data.end(), chunk, chunk + got);
    std::fclose(file);
    const auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &data[o], 2); return v; };
    const auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &data[o], 4); return v; };
    if (data.size() < 0x400 || data[0] != 'M') return;
    const size_t pe = u32(0x3C);
    const size_t first = pe + 24 + u16(pe + 20);
    struct Sec { uint32_t rva, size, raw, rawSize; };
    std::vector<Sec> secs;
    for (uint16_t i = 0; i < u16(pe + 6); ++i) {
        const size_t sh = first + i * 40;
        secs.push_back({u32(sh + 12), u32(sh + 8), u32(sh + 20), u32(sh + 16)});
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        for (const Sec& s : secs) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return data.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    };
    const auto nowhere = [](const char*) -> uint32_t { return 0; };
    uint32_t at[kSiteCount] = {};
    LocateSites(fetch, nowhere, at);
    std::printf("game exe: the palette's size +0x%X, workers +0x%X +0x%X, binder +0x%X, skinning job +0x%X\n", at[0],
                at[1], at[2], at[3], at[4]);
    if (data.size() != 29413840) return;  // only the pinned build is checked
    Check("exe: every site at its place", at[0] == 0x59F93B && at[1] == 0x59EFC8 && at[2] == 0x59F352 &&
                                              at[3] == 0xAADA10 && at[4] == 0x778CD5 && at[5] == 0xAADA34 &&
                                              at[6] == 0xAADA6C);
    // Bout 368: the head's own buffers, with the game's functions, and where the binder writes the
    // palettes' indices (its block at [rsp+0x20]: +0x14 this frame's, +0x54 the last's).
    Check("exe: a palette's buffer is made by +0x7E2A20 (the size's own call)",
          CallTarget(fetch, at[kAtSize] + kMakeCallAt, kMakeCall) == 0x7E2A20);
    Check("exe: its index is +0x7E2460's (the binder's own call)",
          CallTarget(fetch, at[kAtDraw] + kIndexCallAt, kIndexCall) == 0x7E2460);
    Check("exe: the index is cached at [holder+0x14]",
          PatternAt(fetch(0x7E2480, 3), "8B 41 14") && PatternAt(fetch(0x7E24B6, 3), "89 43 14"));
    Check("exe: an empty holder as the game's constructor leaves it (+0x7E2340)",
          PatternAt(fetch(0x7E2342, 8), "48 C7 41 10 FF FF FF FF") && PatternAt(fetch(0x7E235C, 7), "C7 41 18 FF FF FF FF") &&
              PatternAt(fetch(0x7E2363, 4), "0F BA E8 09"));
    Check("exe: the skinning job's holder waits at [rsp+0xA8]",
          PatternAt(fetch(0x778C2D, 8), "48 89 84 24 A8 00 00 00") && PatternAt(fetch(0x778DA1, 8), "48 8B 94 24 A8 00 00 00"));
    // Bout 357: the skinning job's start is the binder's own lookup (+0x9D8770's second caller).
    const uint8_t* job = fetch(0x778CD0, 5);
    int32_t jobRel = 0;
    std::memcpy(&jobRel, job + 1, 4);
    Check("exe: the skinning job asks +0x9D8770 for the part's start", job[0] == 0xE8 && 0x778CD0 + 5 + jobRel == 0x9D8770);
    Check("exe: the job's item: binding [+0x10], part [+0x18]", PatternAt(fetch(0x778C0D, 4), "4D 8B 77 10") &&
                                                                  PatternAt(fetch(0x778CC9, 4), "49 8B 57 18"));
    Check("exe: the job keeps the start (`mov r14d, eax`)", PatternAt(fetch(0x778CE5, 3), "44 8B F0"));
    // The census's binder callers: site A's and site B's calls return to +0x6473E8 and +0xAAFD37,
    // and the binder's frame keeps its return address at [rbp+0x98] (`mov rax, rsp; push rbp;
    // push r13; lea rbp, [rax-0x98]`).
    const auto callsBinder = [&](uint32_t at) {
        const uint8_t* c = fetch(at, 5);
        int32_t r = 0;
        if (!c) return false;
        std::memcpy(&r, c + 1, 4);
        return c[0] == 0xE8 && at + 5 + r == 0xAAD940;
    };
    Check("exe: site A and site B call the binder", callsBinder(0x6473E3) && callsBinder(0xAAFD32));
    Check("exe: the binder's return address at [rbp+0x98]", PatternAt(fetch(0xAAD940, 13), "48 8B C4 55 41 55 48 8D A8 68 FF FF FF"));
    // The size's call is +0x5793B0; the binder's is +0x9D8770; the first worker reads his joints
    // at +0x280.
    const uint8_t* size = fetch(kSizeSite.rva, 5);
    const uint8_t* draw = fetch(kDrawSite.rva, 5);
    int32_t rel = 0;
    std::memcpy(&rel, size + 1, 4);
    Check("exe: the size is +0x5793B0's", kSizeSite.rva + 5 + rel == 0x5793B0);
    std::memcpy(&rel, draw + 1, 4);
    Check("exe: the binder's start is +0x9D8770's", kDrawSite.rva + 5 + rel == 0x9D8770);
    // The head's simulated gear (Decap.h, 2026-12-16): what the research read, at its place.
    const auto at_ = [&](uint32_t rva, const char* pattern) { return PatternAt(fetch(rva, PatternSize(pattern)), pattern); };
    Check("exe: the size starts the records after his skeleton's rows (word [binding+0x90])",
          at_(0x5793BF, "44 0F B7 82 90 00 00 00"));
    Check("exe: a record with [rec+0x18] gets start [rec+0x9C] and [[rec+0x10]] rows",
          at_(0x5793EB, "4A 83 7C 08 18 00") && at_(0x5793FA, "4A 8B 4C 08 10 41 8B D0 44 03 01 42 89 94 08 9C 00 00 00"));
    Check("exe: [rec+0x18] and [rec+0x20] are the simulation's two buffers (+0x57A570)",
          at_(0x57A576, "48 83 79 18 00") && at_(0x57A5C3, "48 89 43 18") && at_(0x57A606, "48 89 7B 20"));
    Check("exe: the simulation's job writes its record's section (+0x57D2A0: [job+0x100] = the start)",
          at_(0x57DCF8, "8B 8C 01 9C 00 00 00 41 89 8E 00 01 00 00"));
    const uint8_t* make = fetch(0x9D71CA, 5);
    std::memcpy(&rel, make + 1, 4);
    Check("exe: a shown part's record gets its buffers (+0x9D7070 calls +0x57A570)",
          make[0] == 0xE8 && 0x9D71CA + 5 + rel == 0x57A570);
    // 2026-12-16 10:19 (bout 355): the head's own upload is the game's +0x5063C0, called right
    // after both fill hooks.
    Check("exe: both workers' upload is +0x5063C0", UploadTarget(fetch, 0x59EFC8, 0x59F352) == 0x5063C0);
    Check("exe: the upload takes (rows, bytes, buffer, offset): `mov ebp, r9d` is the copy's offset",
          at_(0x50642E, "41 8B E9") && at_(0x50648B, "48 89 6C 24 38"));
    Check("exe: the buffer's rows at +0x38 (+0x7E2440)", at_(0x7E2448, "8B 40 38 C3"));
}

// 9. The headset session of 2026-12-16 10:19 (bout 355): "Unmasked enemies' hair mangles the neck
// mesh up, and no head shown as dismembered, nor stump." Every unmasked Mongol's hair group
// (6E56E2EEF35DAC22, 28 parts: 10 on his skeleton's rows, 18 simulated, 39 rows) on a 650-joint rig.
void TestSession355() {
    const int32_t L = 650, hair = 39;  // his joints, the hair's record
    // 1. The draws came before the copy: the main view's draw of his head is recorded before the bone
    //    job has written this frame's rows; the frame the buffers were turned over for decides.
    const uint32_t frame = 4711;
    Check("355: a draw before the frame's rows reads the head's palette", DrawTakesOwn(frame, frame));
    Check("355: another frame's does not", !DrawTakesOwn(frame + 1, frame) && !DrawTakesOwn(frame, 0xFFFFFFFFu) &&
                                               !DrawTakesOwn(0xFFFFFFFFu, 0xFFFFFFFFu));
    // 2. The upload covered the simulated sections of his own palette. The head's own palette is another
    //    buffer: his is never written by the mod.
    int32_t rows = 0;
    Check("355: the head's palette", OwnRows(L, hair, &rows) && rows == L + hair);
    // The hair group flies whole with its 18 simulated parts drawn rigid (the session's line).
    GroupParts hairGroup;
    for (int k = 0; k < 10; ++k) hairGroup.Add(PartWhy::Ok, 0);
    for (int k = 0; k < 18; ++k) hairGroup.Add(PartWhy::Gear, 39);
    Check("355: the hair group flies", hairGroup.Fate(true) == GroupFate::Flies && hairGroup.gearRows == 39 &&
                                           hairGroup.parts == 28);
    // The upload target in a fake image: both calls, and refused when they disagree or are missing.
    std::vector<uint8_t> image(0x700000, 0x90);
    const auto put = [&](uint32_t at, const char* pattern) {
        size_t i = 0;
        for (const char* q = pattern; *q;) {
            while (*q == ' ') ++q;
            if (!*q) break;
            image[at + i] = static_cast<uint8_t>(std::strtoul(std::string(q, 2).c_str(), nullptr, 16));
            q += 2;
            ++i;
        }
    };
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        return rva + size <= image.size() ? image.data() + rva : nullptr;
    };
    const uint32_t fa = 0x59EFC8, fb = 0x59F352;
    // call +0x5063C0 at fa + 9 and at fb + 24.
    const int32_t ra = 0x5063C0 - static_cast<int32_t>(fa + 9 + 5), rb = 0x5063C0 - static_cast<int32_t>(fb + 24 + 5);
    image[fa + 9] = 0xE8;
    std::memcpy(&image[fa + 10], &ra, 4);
    put(fb + 17, kFillBUploadTail);
    std::memcpy(&image[fb + 25], &rb, 4);
    Check("upload: found after both fills", UploadTarget(fetch, fa, fb) == 0x5063C0);
    const int32_t wrong = rb + 0x10;
    std::memcpy(&image[fb + 25], &wrong, 4);
    Check("upload: refused when the two calls disagree", UploadTarget(fetch, fa, fb) == 0);
    std::memcpy(&image[fb + 25], &rb, 4);
    image[fa + 9] = 0x90;
    Check("upload: refused with no call", UploadTarget(fetch, fa, fb) == 0 && UploadTarget(fetch, 0, fb) == 0);
}

// 10. The headset sessions of 2026-12-16 11:18 and 11:31 (bouts 356, 357): the owner's GIF of
// 11:20:57 showed the cut and no flying head anywhere; at 11:31 "Heads NOT cutting off ... and the
// hair bug is back".
void TestSession357() {
    // The GIF's cut: the camera update's clock was read before the take in the same update, so the
    // unsigned `now - take` was huge and the head was hidden at once ("his palette was not made in
    // 500 ms", logged at the take's own millisecond, 11:20:57.103).
    const uint64_t take = 1000500, now = 1000499;
    Check("357: a clock read before the take is no time at all", Elapsed(now, take) == 0);
    Check("357: the old test was fooled", now - take > 500);
    Check("357: time after the take", Elapsed(take + 600, take) == 600);
    // The main view: his skinning job moved none of his head's parts (the head stayed on his body
    // in the view while the shadows flew): hidden instead after 500 ms; a person the job never
    // skins is judged by the other passes only.
    // Bout 359 (12:48, "Still on body"): every cut said "THE MAIN VIEW 0 part draw(s) from the copy
    // (its skinning job, 0 call(s) for him)" and the old rule (the job's calls > 0) never tripped.
    // Now no main-view draw from the copy 300 ms after the first copy hides the head, whoever skins.
    Check("359: no main-view draw of the copy in 300 ms: hidden", MainViewMissed(0, 301, 300));
    Check("359: not before 300 ms", !MainViewMissed(0, 299, 300));
    Check("359: the main view drew the copy: it flies", !MainViewMissed(40, 600, 300));
    Check("359: the session's case: the job never saw him, the main view 0: hidden", MainViewMissed(0, 1500, 300));
    // The census that settles the cause at the next cut (none happened from 13:27 to 13:54).
    Census none;
    Check("census: nothing seen", CauseOf(none, 0) == MainCause::NotSeen);
    Check("census: the main view moved his head: it flies", CauseOf(none, 12) == MainCause::Flies);
    Census kept;
    kept.ownHead = 30;
    kept.ownBody = 200;
    Check("census: his head reached the sites, kept on his rows", CauseOf(kept, 0) == MainCause::KeptOnRows);
    Census other;
    other.ownBody = 150;
    for (int k = 0; k < 40; ++k) other.AddOther(0x5000 + (k % 3) * 0x100, 0xABC0 + (k % 20));
    Check("census: another model of his", CauseOf(other, 0) == MainCause::OtherModel && other.other == 40 &&
                                              other.bindingCount == 3 && other.keyCount == Census::kMostKeys);
    other.AddOther(0x9000, 0);
    Check("census: a key of 0 not kept", other.bindingCount == 4 && other.keyCount == Census::kMostKeys);
    Census body;
    body.ownBody = 80;
    Check("census: his body but not his head", CauseOf(body, 0) == MainCause::HeadElsewhere);
    Check("census: every cause named", std::strlen(CauseName(MainCause::OtherModel)) > 20 &&
                                           std::strlen(CauseName(MainCause::KeptOnRows)) > 20);
    // The hair: the unmasked Mongols' hair group (10 parts on his skeleton, 18 simulated) flies with
    // the head (since bout 368; hidden with the cut from bout 357 on).
    GroupParts hair;
    for (int k = 0; k < 10; ++k) hair.Add(PartWhy::Ok, 0);
    for (int k = 0; k < 18; ++k) hair.Add(PartWhy::Gear, 39);
    GroupParts head;
    for (int k = 0; k < 19; ++k) head.Add(PartWhy::Ok, 0);
    const Settings d;
    Check("357: the hair flies by default", hair.Fate(d.gearRigid) == GroupFate::Flies);
    Check("357: `head_gear hide` hides it", hair.Fate(false) == GroupFate::Hidden);
    Check("357: the head flies", head.Fate(d.gearRigid) == GroupFate::Flies);
    // The rule is the same for the binder and the job.
    Check("357: the job's draw reads the head's palette", DrawTakesOwn(77, 77));
}

// What the game's vertex shader draws for a vertex `v` of a part with start `start`, bound to joints
// `a` and `b` (signed, half and half), from the palette `rows` (relative to the camera).
void Shade(const float* rows, int32_t start, int32_t a, int32_t b, const float v[3], float out[3]) {
    float pa[3], pb[3];
    Apply(rows + static_cast<size_t>(ShaderRow(start, a)) * kRowFloats, v, pa);
    Apply(rows + static_cast<size_t>(ShaderRow(start, b)) * kRowFloats, v, pb);
    for (int k = 0; k < 3; ++k) out[k] = 0.5f * (pa[k] + pb[k]);
}

// 11. The headset session of 2026-12-17 08:06 (bout 368): "when the head has no helmet it never comes
// off but tries to", "the head comes off but without the helmet", with every log line saying "the main
// view draws the flying copy". The game's 318 skinned vertex shaders read a skeleton's joint straight
// from the bound palette and never add the part's start (Decap.h ShaderRow).
void TestSession368() {
    Check("368: a skeleton's joint is its own row, whatever the start", ShaderRow(0, 14) == 14 && ShaderRow(700, 14) == 14 &&
                                                                             ShaderRow(700, 0) == 0);
    Check("368: a particle is in its part's rows", ShaderRow(700, -2) == 700 && ShaderRow(700, -3) == 701 &&
                                                        ShaderRow(0, -2) == 0);
    Check("368: no joint (-1) is not one", ShaderRow(700, -1) == -1);

    // His palette: L joints at rest at (1000, 0, 150), then one simulated piece of P rows, the GPU's.
    const int32_t L = 20, P = 4, skull = 14, B = L + P;
    const auto place = [](float* row, float x, float y, float z) {
        const float r[kRowFloats] = {1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z};
        std::memcpy(row, r, sizeof(r));
    };
    std::vector<float> old(static_cast<size_t>(B + L + P) * kRowFloats), own(static_cast<size_t>(L + P) * kRowFloats);
    for (int32_t j = 0; j < B; ++j) place(&old[static_cast<size_t>(j) * kRowFloats], 1000.0f, 0.0f, 150.0f);
    // The flight has the head 60 cm up and 200 cm away.
    for (int32_t j = 0; j < L + P; ++j) {
        place(&old[static_cast<size_t>(B + j) * kRowFloats], 1200.0f, 0.0f, 210.0f);
        place(&own[static_cast<size_t>(j) * kRowFloats], 1200.0f, 0.0f, 210.0f);
    }
    const float face[3] = {10.0f, 0.0f, 5.0f};
    const float onBody[3] = {1010.0f, 0.0f, 155.0f}, flying[3] = {1210.0f, 0.0f, 215.0f};
    float at[3];
    // As it was: the copy at [B, B + L) of his palette, the draw's start moved by B.
    Shade(old.data(), 0, skull, 13, face, at);
    Check("368: before the cut the face is on his shoulders", Apart(at, onBody) < 1e-3f);
    Shade(old.data(), B, skull, 13, face, at);
    Check("368: the moved start left it there (what the owner saw)", Apart(at, onBody) < 1e-3f);
    // The simulated hair at B + L: its own particles flew, the vertices sewn to the scalp did not.
    Shade(old.data(), B + L, -2, skull, face, at);
    Check("368: and tore the simulated hair between the two", Apart(at, onBody) > 50.0f && Apart(at, flying) > 50.0f);
    // Now: a palette of the head's own.
    const uint32_t headStart = OwnStart(false, 0, L), gearStart = OwnStart(true, static_cast<uint32_t>(L), L);
    Check("368: the starts in it", headStart == 0 && gearStart == static_cast<uint32_t>(L));
    Shade(own.data(), static_cast<int32_t>(headStart), skull, 13, face, at);
    Check("368: the face flies", Apart(at, flying) < 1e-3f);
    Shade(own.data(), static_cast<int32_t>(gearStart), -2, skull, face, at);
    Check("368: the hair or a helmet's fur flies whole with it", Apart(at, flying) < 1e-3f);
    Shade(own.data(), static_cast<int32_t>(gearStart), -2 - (P - 1), -2, face, at);
    Check("368: its last particle too", Apart(at, flying) < 1e-3f);
    // His body's and the stump's draws keep his own palette.
    Shade(old.data(), 0, 10, 13, face, at);
    Check("368: the stump stays", Apart(at, onBody) < 1e-3f);

    // The motion vectors' palette: 40 his own now, 41 his last; 70 and 71 the head's.
    Check("368: the first frame: his last palette (the head was on his shoulders)", LastPalette(41, 40, 70, 71, false) == 41);
    Check("368: then the head's last", LastPalette(41, 40, 70, 71, true) == 71);
    Check("368: a draw with no motion of its own: the head's now", LastPalette(40, 40, 70, 71, true) == 70 &&
                                                                        LastPalette(40, 40, 70, 71, false) == 70);
    const Holder h;
    Check("368: an empty holder", h.buffer == 0 && h.srv == -1 && h.uav == -1 && h.flags == 0x200);
}

// "The head's neck closed" (2026-12-17; the owner: "head dismemberments need they bottom of the flying
// head to be closed with gore it's currently open"): the arm caps' table, where one goes, and that in
// any pose of the neck and any flight the cap still covers the collar's end.
void TestNeckCap() {
    const Settings d;
    Check("cap: closed by default, a brute's body too", d.neckCap && d.bodyCap && d.capSize == 1.0f && d.capOut == 0.0f &&
                                                            d.neckShrink == 0.0f);
    const Settings w = tsv::dismember::Parse("power 0.8 neck_cap off neck_cap_out -1.5 neck_cap_size 1.2 neck_cap_turn 90 "
                                             "neck_shrink 0.7 body_cap off body_cap_up 2 body_cap_size 0.8 head_lift 300")
                           .fly;
    Check("cap: the words", !w.neckCap && w.capOut == -1.5f && w.capSize == 1.2f && w.capTurn == 90.0f &&
                                w.neckShrink == 0.7f && !w.bodyCap && w.bodyCapUp == 2.0f && w.bodyCapSize == 0.8f &&
                                w.lift == 300.0f);
    Check("cap: out of range words are left", tsv::dismember::Parse("neck_cap_size 9 neck_shrink 3").fly == Settings{});
    char said[1400];
    Describe(d, said, sizeof(said));
    Check("cap: described", std::strstr(said, "its neck closed with an arm's gore cap") != nullptr);

    // The table.
    bool sorted = true, sane = true, ownJoints = true;
    int byShape[2][2] = {};
    for (int i = 0; i < kNeckCapCount; ++i) {
        const NeckCap& c = kNeckCaps[i];
        sorted = sorted && (i == 0 || kNeckCaps[i - 1].hash < c.hash) && FindNeckCap(c.hash) == &c;
        sane = sane && (c.side == 0 ? c.at[1] > 40.0f && c.normal[1] > 0.9f : c.at[1] < -40.0f && c.normal[1] < -0.9f) &&
               c.half[0] > 2.5f && c.half[1] > 2.5f && c.half[0] < 9.0f && c.half[1] < 9.0f;
        // No head mesh reads a joint of his arms (c_head..last head joint end before 531).
        ownJoints = ownJoints && c.joint >= 532 && CapHasJoint(c, c.joint) && CapLastJoint(c) >= c.joint &&
                    CapLastJoint(c) < 600 && !CapHasJoint(c, 534) && !CapHasJoint(c, 569);
        ++byShape[c.at[2] > 160.0f ? 1 : 0][c.side];
    }
    Check("cap: the table sorted, each found", sorted && FindNeckCap(1) == nullptr && FindNeckCap(~0ull) == nullptr);
    Check("cap: each an elbow's, its gore out of the arm", sane);
    Check("cap: joints of the arm alone", ownJoints);
    Check("cap: both arms of men and brutes", byShape[0][0] > 5 && byShape[0][1] > 5 && byShape[1][0] > 2 && byShape[1][1] > 2);
    Check("cap: the Japanese men's", FindNeckCap(tsv::dismember::GameHash("jpm_body_arms_r_cap_grp")) != nullptr);
    Check("cap: the brutes' own", FindNeckCap(tsv::dismember::GameHash("mongols_heavy_body_l_arm_cap_grp")) != nullptr &&
                                      FindNeckCap(tsv::dismember::GameHash("mongols_heavy_body_r_arm_cap_grp")) != nullptr);
    Check("cap: hats on the back are gear by name, and stay on him",
          tsv::dismember::HeadKindOf(tsv::dismember::kBackHats[0]) == tsv::dismember::HeadKind::Gear &&
              tsv::dismember::HeadKindOf(tsv::dismember::kBackHats[1]) == tsv::dismember::HeadKind::Gear &&
              tsv::dismember::OnHisBack(tsv::dismember::kBackHats[1]) &&
              !tsv::dismember::OnHisBack(tsv::dismember::GameHash("ped_male_strawhat_cone_grp")));

    // The shape, by c_neck's bind place.
    const float man[3] = {0.3f, 0.0f, 152.8f}, brute[3] = {-0.3f, 0.0f, 175.3f}, other[3] = {0.0f, 0.0f, 120.0f};
    Check("cap: a man's neck, a brute's, no other", PickNeckShape(man) == &kNeckShapes[0] &&
                                                        PickNeckShape(brute) == &kNeckShapes[1] && !PickNeckShape(other));

    // Where a cap goes, for every cap with its own shape.
    bool middle = true, out = true, proper = true, size = true, covers = true, bodyUp = true;
    for (int i = 0; i < kNeckCapCount; ++i) {
        const NeckCap& c = kNeckCaps[i];
        const NeckShape& s = kNeckShapes[c.at[2] > 160.0f ? 1 : 0];
        float t[kRowFloats], at[3], up[3], tip[3];
        Unit(s.up, up);
        HeadCapPlace(s, c, d, t);
        Apply(t, c.at, at);
        middle = middle && Apart(at, s.at) < 0.01f;
        const float far[3] = {c.at[0] + c.normal[0], c.at[1] + c.normal[1], c.at[2] + c.normal[2]};
        Apply(t, far, tip);
        const float way[3] = {tip[0] - at[0], tip[1] - at[1], tip[2] - at[2]};
        out = out && Dot(way, up) < -0.8f;  // out of the head, down its neck
        const float det = t[0] * (t[5] * t[10] - t[6] * t[9]) - t[1] * (t[4] * t[10] - t[6] * t[8]) +
                          t[2] * (t[4] * t[9] - t[5] * t[8]);
        proper = proper && det > 0.1f;  // never turned inside out
        // The rim's end along up lands `half[0]` from the middle, across his shoulders.
        float n[3], a[3];
        Unit(c.normal, n);
        const float v[3] = {-n[2] * n[0], -n[2] * n[1], 1.0f - n[2] * n[2]};
        Unit(v, a);
        const float edge[3] = {c.at[0] + a[0] * c.half[0], c.at[1] + a[1] * c.half[0], c.at[2] + a[2] * c.half[0]};
        Apply(t, edge, tip);
        size = size && Near(Apart(tip, at), s.half[0], 0.02f) && Near(std::fabs(tip[1] - at[1]), s.half[0], 0.1f);

        // Posed and flown: c_neck's row turned and moved, then the flight. The collar's rim (round, as
        // wide as the mesh's) drawn in by NeckPull lies flat under the cap and inside it.
        const float axis[3] = {0.36f, 0.48f, 0.8f};
        const Move pose = FlightMove(man, brute, axis, 1.1f), flight = FlightMove(man, other, axis, 2.3f);
        float neck[kRowFloats], pull[kRowFloats], still[kRowFloats], capRow[kRowFloats], rimRow[kRowFloats];
        for (int r = 0; r < 3; ++r) {
            for (int k = 0; k < 3; ++k) neck[r * 4 + k] = pose.R[r * 3 + k];
            neck[r * 4 + 3] = pose.t[r];
        }
        const float cam[3] = {100.0f, -50.0f, 20.0f};
        Compose(neck, t, still);
        covers = covers && Moved(still, 1, flight, cam, capRow);
        NeckPull(s, s.shrink, pull);
        Compose(neck, pull, still);
        covers = covers && Moved(still, 1, flight, cam, rimRow);
        float capAt[3], capOut[3], o[3];
        Apply(capRow, c.at, capAt);
        Apply(capRow, far, tip);
        for (int k = 0; k < 3; ++k) o[k] = tip[k] - capAt[k];
        Unit(o, capOut);
        const float across = s.ring[2] > 160.0f ? 17.0f : 13.3f, front = s.ring[2] > 160.0f ? 14.6f : 9.5f;
        for (int k = 0; k < 16; ++k) {
            const float g = static_cast<float>(k) * kPi / 8.0f;
            // High at the shoulders, low at his chest and back, as the mesh's.
            const float p[3] = {s.ring[0] + front * std::cos(g), s.ring[1] + across * std::sin(g),
                                s.ring[2] + 5.0f * (std::fabs(std::sin(g)) - 0.5f) - 0.2f * front * std::cos(g)};
            Apply(rimRow, p, at);
            const float off[3] = {at[0] - capAt[0], at[1] - capAt[1], at[2] - capAt[2]};
            const float along = Dot(off, capOut);
            const float flat = std::sqrt(std::fabs(Dot(off, off) - along * along));
            covers = covers && std::fabs(along) < 1.6f && flat < (s.half[0] > s.half[1] ? s.half[0] : s.half[1]) + 0.6f;
        }

        // The body's: gore up, on the hole.
        BodyCapPlace(s, c, d, t);
        Apply(t, c.at, at);
        Apply(t, far, tip);
        bodyUp = bodyUp && Apart(at, s.bodyTo) < 0.01f && tip[2] - at[2] > 0.8f;
    }
    Check("cap: its middle on the neck's end", middle);
    Check("cap: its gore out of the head", out);
    Check("cap: never inside out", proper);
    Check("cap: sized to the neck", size);
    Check("cap: covers the collar's end in any pose and flight", covers);
    Check("cap: on a body, gore up", bodyUp);

    // The words move it: out of the neck, larger.
    {
        const NeckCap& c = kNeckCaps[0];
        Settings m;
        m.capOut = 3.0f;
        m.capSize = 2.0f;
        float t[kRowFloats], u[kRowFloats], a[3], b[3];
        HeadCapPlace(kNeckShapes[0], c, d, t);
        HeadCapPlace(kNeckShapes[0], c, m, u);
        Apply(t, c.at, a);
        Apply(u, c.at, b);
        Check("cap: `neck_cap_out` moves it down the neck", Near(Apart(a, b), 3.0f, 0.01f) && b[2] < a[2]);
        const float tip[3] = {c.at[0], c.at[1], c.at[2] + 4.0f};
        float p[3], q[3];
        Apply(t, tip, p);
        Apply(u, tip, q);
        Check("cap: `neck_cap_size` widens it", Apart(q, b) > 1.8f * Apart(p, a));
        NeckPull(kNeckShapes[0], 1.0f, t);
        Check("cap: a collar not drawn in keeps its width", Near(t[5], 1.0f, 1e-4f));
    }

    // The body's rim, as the game skins it: one place for three equal rows, between them when apart.
    {
        const float one[kRowFloats] = {1, 0, 0, 5, 0, 1, 0, 6, 0, 0, 1, 7};
        float two[kRowFloats], r[kRowFloats];
        std::memcpy(two, one, sizeof(two));
        two[3] = 15.0f;
        RimRow(one, one, one, r);
        Check("cap: the body's rim with its joints together", Near(r[0], 1.0f, 1e-5f) && Near(r[3], 5.0f, 1e-4f));
        RimRow(one, two, one, r);
        Check("cap: and one of them moved", Near(r[3], 7.9f, 1e-3f));
    }

    // Which arm's.
    const bool both[2] = {true, true}, right[2] = {false, true}, none[2] = {false, false};
    Check("cap: the left arm's on the head", PlanCaps(both, false).head == 0 && PlanCaps(both, false).body == -1);
    Check("cap: a brute: the right one on his body", PlanCaps(both, true).head == 0 && PlanCaps(both, true).body == 1);
    Check("cap: the left arm off: the right one on the head, his body open", PlanCaps(right, true).head == 1 &&
                                                                                 PlanCaps(right, true).body == -1);
    Check("cap: no arm: open", PlanCaps(none, true).head == -1 && PlanCaps(none, true).body == -1);
}

int main() {
    TestWords();
    TestLaunch();
    TestFlight();
    TestBlock();
    TestRigid();
    TestCollapse();
    TestNames();
    TestCheckAndBlood();
    TestPalette();
    TestSession355();
    TestSession357();
    TestSession368();
    TestNeckCap();
    TestExe("C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe");
    std::printf("decap_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
