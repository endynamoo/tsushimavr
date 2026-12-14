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
    Check("words: clean by default (2026-12-14: the puppet's neck stretches)", d.fly.fly == Fly::Hide);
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
    Check("words: clean described", std::strstr(text, "clean") && std::strstr(text, "stump") &&
                                        std::strstr(text, "nothing stretches"));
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

int main() {
    TestWords();
    TestLaunch();
    TestFlight();
    TestBlock();
    TestRigid();
    TestCollapse();
    TestNames();
    TestCheckAndBlood();
    std::printf("decap_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
