// Offline checks for the game's bow sitting over the left shoulder, where the left grip takes it
// (src/game/BowPlace.h, back_slot.txt's bow_* words; fix/bow-visible-spot, 2026-12-16): the words,
// the ease between foot and saddle, its axes (the game's own diagonal from the 13:54 log), the
// place on the chest and into the game's joint and back, its shape, and where it sits against a
// modeled head, neck, back, shoulders, arms, the player's view however the head turns or leans,
// a modeled saddle in the riding pose, and the grab spot on its grip.
// Run: build\bin\bow_place_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BackSlot.h"
#include "game/BowGrips.h"
#include "game/BowPlace.h"
#include "game/NativeDraw.h"
#include "game/QuiverMesh.h"
#include "game/QuiverPlace.h"
#include "game/TorsoGadgets.h"

namespace bp = tsv::bowplace;
namespace qp = tsv::quiverplace;
namespace tg = tsv::torsogadgets;
namespace grips = tsv::bowgrips;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }
bool Near3(const float a[3], const float b[3], float tolerance = 0.01f) {
    return Near(a[0], b[0], tolerance) && Near(a[1], b[1], tolerance) && Near(a[2], b[2], tolerance);
}
float Dist(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

bool Orthonormal(const float m[16]) {
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            const float d = m[i * 4] * m[j * 4] + m[i * 4 + 1] * m[j * 4 + 1] + m[i * 4 + 2] * m[j * 4 + 2];
            if (!Near(d, i == j ? 1.0f : 0.0f, 0.002f)) return false;
        }
    }
    float c[3];
    qp::Cross(m, m + 4, c);
    return qp::Dot(c, m + 8) > 0.99f;  // right-handed
}

void TurnRows(float m[16], const float axis[3], float deg) {
    for (int r = 0; r < 3; ++r) qp::TurnAbout(axis, deg, m + r * 4, m + r * 4);
}

const float kForward[3] = {1, 0, 0}, kLeft[3] = {0, 1, 0}, kUp[3] = {0, 0, 1};

// His body with the chest joint at the origin and his own axes: the chest's frame is the model's.
tg::Body ChestAtOrigin() {
    tg::Body b;
    b.hips[2] = -31.0f;  // the rest body's hips under the chest (TorsoGadgets.h RestBody: 129, 98)
    return b;
}

bp::Place FootPlace(const tg::Body& body, const bp::Settings& s = bp::Settings(), float saddle = 0.0f) {
    qp::Frame f;
    bp::Place p;
    const bool ok = bp::ChestFrame(body, &f) && bp::Plan(f, bp::Worn(s, saddle), &p);
    Check("plan: made", ok);
    return p;
}

// ---------------------------------------------------------------------------------------------
// The words.

void TestParse() {
    const bp::Settings d = bp::Parse("");
    Check("parse: no words: on", d.on);
    Check("parse: no words: the grip 16 behind, 15 left, 47 over the chest joint",
          d.offset[0] == -16.0f && d.offset[1] == 15.0f && d.offset[2] == 47.0f);
    Check("parse: no words: tilted 31, leaning 6, rolled 20",
          d.turn[0] == 31.0f && d.turn[1] == 6.0f && d.turn[2] == 20.0f);
    Check("parse: no words: in the saddle 11 cm higher, tilted 38",
          d.saddleOffset[0] == -16.0f && d.saddleOffset[1] == 15.0f && d.saddleOffset[2] == 58.0f &&
              d.saddleTurn[0] == 38.0f && d.saddleTurn[1] == 6.0f && d.saddleTurn[2] == 20.0f);
    Check("parse: bow_place 0", !bp::Parse("bow_place 0\n").on);
    Check("parse: BOW_PLACE 1 with a comment", bp::Parse("BOW_PLACE 1 # yes\n").on);
    Check("parse: a commented word is nothing", bp::Parse("# bow_place 0\n").on);
    const bp::Settings o = bp::Parse("bow_offset -10 20 40\n");
    Check("parse: bow_offset", o.offset[0] == -10.0f && o.offset[1] == 20.0f && o.offset[2] == 40.0f);
    Check("parse: bow_offset leaves the saddle's", o.saddleOffset[2] == 58.0f);
    Check("parse: bow_offset needs three", bp::Parse("bow_offset 1 2\n").offset[0] == -16.0f);
    Check("parse: bow_offset past 80 is left", bp::Parse("bow_offset -90 0 0\n").offset[0] == -16.0f);
    const bp::Settings t1 = bp::Parse("bow_turn 40\n");
    Check("parse: bow_turn with the tilt only keeps the lean and the roll",
          t1.turn[0] == 40.0f && t1.turn[1] == 6.0f && t1.turn[2] == 20.0f);
    const bp::Settings t3 = bp::Parse("bow_turn 40 -5 90\n");
    Check("parse: bow_turn all three", t3.turn[0] == 40.0f && t3.turn[1] == -5.0f && t3.turn[2] == 90.0f);
    Check("parse: a tilt past 85 leaves the word", bp::Parse("bow_turn 95\n").turn[0] == 31.0f);
    Check("parse: a lean past 60 leaves the word", bp::Parse("bow_turn 30 70\n").turn[0] == 31.0f);
    const bp::Settings sad = bp::Parse("bow_saddle_offset -20 10 60\nbow_saddle_turn 45 0 30\n");
    Check("parse: the saddle's words",
          sad.saddleOffset[0] == -20.0f && sad.saddleOffset[1] == 10.0f && sad.saddleOffset[2] == 60.0f &&
              sad.saddleTurn[0] == 45.0f && sad.saddleTurn[1] == 0.0f && sad.saddleTurn[2] == 30.0f);
    Check("parse: the saddle's words leave the foot's", sad.offset[2] == 47.0f && sad.turn[0] == 31.0f);
    // One file for three: the back slot's and the quiver's words leave the bow, and the bow's
    // leave them.
    const std::string all = "reach 30\nquiver_offset -10 -20 20\nbow_offset -12 14 44\nbow_turn 35\n";
    const bp::Settings mixed = bp::Parse(all);
    Check("parse: among the quiver's and the slot's words", mixed.offset[2] == 44.0f && mixed.turn[0] == 35.0f);
    const qp::Settings quiver = qp::Parse(all);
    Check("parse: the quiver's words untouched by the bow's", quiver.offset[0] == -10.0f &&
                                                                  quiver.turn[0] == 75.0f);
    const tsv::backslot::Config slot = tsv::backslot::Parse(all);
    Check("parse: the back slot still on, its reach read", slot.on && slot.reach == 30.0f);
    Check("parse: the back slot not turned off by bow_place 0", tsv::backslot::Parse("bow_place 0\n").on);
    Check("parse: same", bp::Same(d, bp::Parse("")) && !bp::Same(d, o));
}

// ---------------------------------------------------------------------------------------------
// Foot and saddle.

void TestWear() {
    const bp::Settings s;
    const bp::Wear foot = bp::Worn(s, 0.0f), sad = bp::Worn(s, 1.0f), half = bp::Worn(s, 0.5f);
    Check("wear: on foot the foot's", Near3(foot.offset, s.offset) && Near3(foot.turn, s.turn));
    Check("wear: in the saddle the saddle's", Near3(sad.offset, s.saddleOffset) && Near3(sad.turn, s.saddleTurn));
    Check("wear: half way between", Near(half.offset[2], 52.5f) && Near(half.turn[0], 34.5f));
    Check("wear: past either end held", Near3(bp::Worn(s, 3.0f).offset, s.saddleOffset) &&
                                             Near3(bp::Worn(s, -1.0f).offset, s.offset));
    Check("wear: not a number is on foot", Near3(bp::Worn(s, NAN).offset, s.offset));
    Check("ease: into the saddle over 0.4 s", Near(bp::Ease(0.0f, true, 0.2f), 0.5f) &&
                                                   Near(bp::Ease(0.5f, true, 1.0f), 1.0f));
    Check("ease: out of it", Near(bp::Ease(1.0f, false, 0.1f), 0.75f) && Near(bp::Ease(0.1f, false, 1.0f), 0.0f));
    Check("ease: no time, no move", Near(bp::Ease(0.3f, true, 0.0f), 0.3f));
    Check("ease: not a number goes to the way", Near(bp::Ease(NAN, true, 0.0f), 1.0f));
}

// ---------------------------------------------------------------------------------------------
// Its axes.

void TestAxes() {
    float z[3], s[3];
    const float upright[3] = {0, 0, 0};
    Check("axes: upright", bp::Axes(upright, z, s) && Near3(z, kUp, 1e-5f));
    Check("axes: upright, the string side flat on the back toward his left", Near3(s, kLeft, 1e-5f));
    const float rolled[3] = {0, 0, 90};
    bp::Axes(rolled, z, s);
    const float back[3] = {-1, 0, 0};
    Check("axes: rolled 90, the string side to his back", Near3(s, back, 1e-5f));
    const float leaned[3] = {0, 30, 0};
    bp::Axes(leaned, z, s);
    Check("axes: leaning, the upper limb forward", Near(z[0], 0.5f, 1e-4f) && Near(z[2], 0.866f, 1e-3f));
    // The game's own diagonal (the 13:54 log, "bow: on his back as the game hangs it (joint 5), in
    // his chest's frame": its length (-0.03, 0.47, 0.88), its string side (-0.34, 0.82, -0.45)) is
    // this convention's tilt 28, lean -2, roll 20.
    const float own[3] = {28.1f, -1.7f, 20.0f};
    bp::Axes(own, z, s);
    const float logZ[3] = {-0.03f, 0.47f, 0.88f}, logS[3] = {-0.34f, 0.82f, -0.45f};
    Check("axes: the game's own length from the log", Near3(z, logZ, 0.01f));
    Check("axes: the game's own string side from the log", Near3(s, logS, 0.015f));
    // Ours: the same kind of diagonal, rising to his upper left, the string toward his lower left.
    const bp::Settings d;
    bp::Axes(d.turn, z, s);
    Check("axes: the length rises to his upper left", z[1] > 0.45f && z[2] > 0.8f);
    Check("axes: the string side toward his lower left, a little out from the back",
          s[1] > 0.7f && s[2] < -0.3f && s[0] < -0.2f);
    Check("axes: square", Near(qp::Dot(z, s), 0.0f, 1e-5f));
}

// ---------------------------------------------------------------------------------------------
// The place, the world and the game's joint.

void TestPlan() {
    const bp::Settings s;
    const tg::Body body = ChestAtOrigin();
    const bp::Place p = FootPlace(body, s);
    Check("plan: rows a turn", Orthonormal(p.rows));
    Check("plan: the grip on the offset", Near3(p.grip, s.offset, 1e-4f) && Near3(p.rows + 12, s.offset, 1e-4f));
    float z[3], str[3];
    bp::Axes(s.turn, z, str);
    Check("plan: its Z the length, its -X the string side",
          Near3(p.rows + 8, z, 1e-5f) && Near(-p.rows[0], str[0], 1e-5f) && Near(-p.rows[1], str[1], 1e-5f) &&
              Near(-p.rows[2], str[2], 1e-5f));
    // It follows the chest: turned to his left, leaning, crouched.
    tg::Body turned = tg::RestBody();
    turned.forward[0] = 0.0f;
    turned.forward[1] = 1.0f;
    turned.left[0] = -1.0f;
    turned.left[1] = 0.0f;
    const bp::Place t = FootPlace(turned, s);
    Check("plan: turned to his left (his forward +Y, his left -X), the grip turns with him",
          Near(t.grip[0], turned.chest[0] - 15.0f, 1e-3f) && Near(t.grip[1], -16.0f, 1e-3f) &&
              Near(t.grip[2], turned.chest[2] + 47.0f, 1e-3f));
    const float sn = std::sin(0.5236f), c = std::cos(0.5236f);
    tg::Body lean = tg::RestBody();
    lean.forward[0] = c;
    lean.forward[2] = -sn;
    lean.up[0] = sn;
    lean.up[2] = c;
    const bp::Place l = FootPlace(lean, s);
    const bp::Place r = FootPlace(tg::RestBody(), s);
    Check("plan: leaning, as far from the chest joint", Near(Dist(l.grip, lean.chest), Dist(r.grip, tg::RestBody().chest), 1e-3f));
    Check("plan: leaning, the grip tips forward with the chest", l.grip[0] > r.grip[0] + 10.0f);
    tg::Body flat = body;
    flat.up[2] = 0.0f;
    qp::Frame f;
    Check("plan: no chest frame without its axes", !bp::ChestFrame(flat, &f));
}

void TestWorld() {
    // His root: turned 130 deg and far out in the world.
    float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -108385.0f, -427192.0f, 3835.0f, 1};
    TurnRows(root, kUp, 130.0f);
    const tg::Body body = tg::RestBody();
    const bp::Place p = FootPlace(body);
    float world[16];
    bp::ToWorld(root, p, world);
    Check("world: rows a turn", Orthonormal(world));
    float back[3];
    tsv::nativedraw::ToLocal(world + 12, root, back);
    Check("world: the grip back in his model space", Near3(back, p.grip, 0.01f));
    // Joint 5 (the lower spine) as the game hangs it: +X up, +Y his right, +Z forward, 20 cm
    // under the chest joint, a little twisted and leaning, in the world.
    float j5[16] = {0, 0, 1, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1};
    const float at[3] = {body.chest[0] - 2.0f, body.chest[1], body.chest[2] - 20.0f};
    TurnRows(j5, kLeft, 12.0f);
    TurnRows(j5, kUp, -15.0f);
    for (int r = 0; r < 3; ++r) {
        float row[3];
        for (int k = 0; k < 3; ++k) row[k] = j5[r * 4 + k];
        float w[3];
        for (int k = 0; k < 3; ++k) w[k] = row[0] * root[k] + row[1] * root[4 + k] + row[2] * root[8 + k];
        for (int k = 0; k < 3; ++k) j5[r * 4 + k] = w[k];
    }
    for (int k = 0; k < 3; ++k) j5[12 + k] = root[12 + k] + at[0] * root[k] + at[1] * root[4 + k] + at[2] * root[8 + k];
    float local[3], rows[16];
    Check("joint: solved in joint 5", qp::LocalIn(j5, world, local, rows));
    Check("joint: its turn a turn", Orthonormal(rows));
    const float len = std::sqrt(qp::Dot(local, local));
    Check("joint: 60 to 90 cm from joint 5, within the bow's reach of it", len > 60.0f && len < 90.0f && bp::LocalOk(local));
    float out[16], origin[3];
    qp::WorldOf(j5, rows, out);
    tsv::nativedraw::ToModel(local, j5, origin);
    Check("joint: back out, the same rows", Near3(out, world, 1e-4f) && Near3(out + 4, world + 4, 1e-4f) &&
                                                Near3(out + 8, world + 8, 1e-4f));
    Check("joint: back out, the same grip", Near3(origin, world + 12, 0.01f));
    // In the saddle it is past the quiver's 70 cm limit (qp::kMostLocal), within the bow's own.
    const bp::Place sad = FootPlace(body, bp::Settings(), 1.0f);
    bp::ToWorld(root, sad, world);
    float sadLocal[3], sadRows[16];
    qp::LocalIn(j5, world, sadLocal, sadRows);
    Check("joint: in the saddle past the quiver's limit, within the bow's",
          !qp::LocalOk(sadLocal) && bp::LocalOk(sadLocal));
    const float far[3] = {100, 100, 0};
    Check("joint: 140 cm from the joint is a bad read", !bp::LocalOk(far));
    const float bad[3] = {NAN, 0, 0};
    Check("joint: not finite is a bad read", !bp::LocalOk(bad));
    // +0x110 either way, there and back.
    for (const int way : {1, -1}) {
        float q[4], again[16];
        qp::QuatFromRows(way, rows, q);
        Check("joint: the turn as +0x110 holds it, there and back",
              qp::RowsFromQuat(way, q, again) && Near3(again, rows, 1e-4f) && Near3(again + 4, rows + 4, 1e-4f) &&
                  Near3(again + 8, rows + 8, 1e-4f));
    }
}

// ---------------------------------------------------------------------------------------------
// Its shape.

void TestShape() {
    const tg::Body body = ChestAtOrigin();
    const bp::Place p = FootPlace(body);
    float pts[bp::kPoints][3];
    bp::Points(p, pts);
    const float* z = p.rows + 8;
    float upAlong[3], s[3] = {-p.rows[0], -p.rows[1], -p.rows[2]};
    for (int k = 0; k < 3; ++k) upAlong[k] = pts[bp::kUpperTip][k] - p.grip[k];
    Check("shape: the upper tip 80 up its length, 22 to the string side",
          Near(qp::Dot(upAlong, z), bp::kTipAlong, 1e-3f) && Near(qp::Dot(upAlong, s), bp::kBrace, 1e-3f));
    Check("shape: the grip is a point of it", Near(bp::Room(p, p.grip), -bp::kRadius, 1e-4f));
    float side[3];
    for (int k = 0; k < 3; ++k) side[k] = p.grip[k] + 10.0f * p.rows[4 + k];  // its Y: off the bow's plane
    Check("shape: 10 cm off its plane at the grip, 8 of room", Near(bp::Room(p, side), 8.0f, 0.01f));
    const float none[3] = {0, 0, 0};
    Check("shape: no up, no lowest point", std::isnan(bp::LowestOver(p, none, body.hips)));
    // Where it sits: the grip behind the left shoulder, beside and behind the head; the upper limb
    // rising over the left shoulder, its tip behind and beside the head; the lower limb across the
    // back toward the right hip.
    const float* g = p.grip;
    const float* up = pts[bp::kUpperTip];
    const float* low = pts[bp::kLowerTip];
    Check("shape: its grip behind the head and left of the neck, over the shoulder",
          g[0] < -12.0f && g[1] > 8.0f && g[2] > 22.0f);
    Check("shape: its upper tip over the head, well left of it and behind it",
          up[2] > 60.0f && up[1] > 40.0f && up[0] < -9.0f);
    Check("shape: its lower tip right of the spine, low on the back by the hips",
          low[1] < 0.0f && low[1] < g[1] - 15.0f && low[2] < -20.0f && low[0] < -15.0f);
    // The old take (12:19 to 13:18 of 2026-12-16): the game's own grip was low in the middle of
    // the back, 50 cm under ours.
    const float own[3] = {-17, -12, -4};
    Check("shape: 50 cm or more above the game's own grip", g[2] - own[2] >= 50.0f);
}

// ---------------------------------------------------------------------------------------------
// (a) A modeled body in the chest's frame (cm: forward, left, up of the chest joint, Jin standing
// upright). Not measured from the game's mesh: from the logs' places (the eye 9 forward and 40 up
// of the chest joint, the neck base 14 behind and 30 under the eye: "anchor: bubble ... joint 12,
// the eye 14 cm in front of it and 30 over"), a head's size, and the game's own bow just clear of
// the back (its grip at -17 -12 -4, TestGameOwn).

struct Sphere {
    float at[3];
    float r;
};
struct Capsule {
    float a[3], b[3];
    float r;
};
struct Box {
    float lo[3], hi[3];
};

const Sphere kHead = {{1, 0, 40}, 12};    // with the hair
const Sphere kKnot = {{-8, 0, 49}, 5};    // the topknot
const Capsule kNeck = {{-5, 0, 10}, {-1, 0, 32}, 7};
const Box kTorso = {{-13, -19, -35}, {12, 19, 12}};
const Box kHips = {{-14, -18, -50}, {12, 18, -35}};
const Sphere kShoulders[2] = {{{-2, 17, 13}, 9}, {{-2, -17, 13}, 9}};
const Capsule kArms[2] = {{{-2, 19, 13}, {-4, 22, -15}, 6}, {{-2, -19, 13}, {-4, -22, -15}, 6}};

float BoxDistance(const float p[3], const Box& b) {
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float v = p[k] < b.lo[k] ? b.lo[k] - p[k] : p[k] > b.hi[k] ? p[k] - b.hi[k] : 0.0f;
        d2 += v * v;
    }
    return std::sqrt(d2);
}

// Points along the bow's shape (kSegment), 40 to a segment.
template <typename F>
void Along(const bp::Place& p, F&& f) {
    float pts[bp::kPoints][3];
    bp::Points(p, pts);
    for (const auto& seg : bp::kSegment) {
        for (int i = 0; i <= 40; ++i) {
            const float t = i / 40.0f;
            float q[3];
            for (int k = 0; k < 3; ++k) q[k] = pts[seg[0]][k] + (pts[seg[1]][k] - pts[seg[0]][k]) * t;
            f(q);
        }
    }
}

struct BodyRoom {
    float head = 1e9f, knot = 1e9f, neck = 1e9f, torso = 1e9f, hips = 1e9f, shoulder = 1e9f, arm = 1e9f;
};

BodyRoom RoomOnBody(const bp::Place& p) {
    BodyRoom r;
    Along(p, [&](const float q[3]) {
        r.head = std::fmin(r.head, Dist(q, kHead.at) - kHead.r - bp::kRadius);
        r.knot = std::fmin(r.knot, Dist(q, kKnot.at) - kKnot.r - bp::kRadius);
        r.neck = std::fmin(r.neck, bp::SegmentDistance(q, kNeck.a, kNeck.b) - kNeck.r - bp::kRadius);
        r.torso = std::fmin(r.torso, BoxDistance(q, kTorso) - bp::kRadius);
        r.hips = std::fmin(r.hips, BoxDistance(q, kHips) - bp::kRadius);
        for (const Sphere& s : kShoulders) r.shoulder = std::fmin(r.shoulder, Dist(q, s.at) - s.r - bp::kRadius);
        for (const Capsule& c : kArms) r.arm = std::fmin(r.arm, bp::SegmentDistance(q, c.a, c.b) - c.r - bp::kRadius);
    });
    return r;
}

void TestGameOwn() {
    // The model against the game's own place: the game's bow just clears the modeled back, and
    // its tips come to the log's (-27 44 56 and -22 -31 -85).
    bp::Settings own;
    const float grip[3] = {-17, -12, -4}, turn[3] = {28.1f, -1.7f, 20.0f};
    std::memcpy(own.offset, grip, sizeof(grip));
    std::memcpy(own.turn, turn, sizeof(turn));
    const bp::Place p = FootPlace(ChestAtOrigin(), own);
    float pts[bp::kPoints][3];
    bp::Points(p, pts);
    const float logUp[3] = {-27, 44, 56}, logLow[3] = {-22, -31, -85};
    Check("game's own: its tips where the log has them (2 cm)",
          Dist(pts[bp::kUpperTip], logUp) < 2.0f && Dist(pts[bp::kLowerTip], logLow) < 2.0f);
    const BodyRoom r = RoomOnBody(p);
    char name[160];
    std::snprintf(name, sizeof(name), "game's own: just clear of the modeled back (%.1f cm)", r.torso);
    Check(name, r.torso > 0.0f && r.torso < 4.0f);
}

void TestOnBody() {
    const bp::Place p = FootPlace(ChestAtOrigin());
    const BodyRoom r = RoomOnBody(p);
    char name[200];
    std::snprintf(name, sizeof(name),
                  "body: clear by 5 cm or more (head %.1f, topknot %.1f, neck %.1f, back %.1f, hips %.1f, "
                  "shoulders %.1f, arms %.1f)",
                  r.head, r.knot, r.neck, r.torso, r.hips, r.shoulder, r.arm);
    Check(name, r.head >= 5.0f && r.knot >= 5.0f && r.neck >= 5.0f && r.torso >= 5.0f && r.hips >= 5.0f &&
                    r.shoulder >= 5.0f && r.arm >= 5.0f);
    std::printf("on foot: %s\n", name + 6);
    // Without the lean the lower limb comes against the upper back: the lean is for that.
    bp::Settings flat;
    flat.turn[1] = 0.0f;
    const BodyRoom f = RoomOnBody(FootPlace(ChestAtOrigin(), flat));
    Check("body: with no lean, less room on the back", f.torso < r.torso - 1.5f);
    // The take's old spot (5 behind, 48 up): a grip there runs the lower limb through the head.
    bp::Settings old;
    old.offset[0] = -5.0f;
    old.offset[2] = 48.0f;
    Check("body: the grip on the take's old spot would go through the head",
          RoomOnBody(FootPlace(ChestAtOrigin(), old)).head < 0.0f);
    // In the saddle's place too (it is worn with the same chest).
    const BodyRoom s = RoomOnBody(FootPlace(ChestAtOrigin(), bp::Settings(), 1.0f));
    std::snprintf(name, sizeof(name), "body: the saddle's place clear by 5 cm or more (head %.1f, neck %.1f, back %.1f)",
                  s.head, s.neck, s.torso);
    Check(name, s.head >= 5.0f && s.knot >= 5.0f && s.neck >= 5.0f && s.torso >= 5.0f && s.shoulder >= 5.0f &&
                    s.arm >= 5.0f);
}

// (b) The view: the player's eyes, however the head turns (about a neck 10 cm behind the eyes) and
// leans within the anchor bubble's 15 to the side, 5 back, 10 up ("the player's neck free 15
// forward, 5 back, 15 to the sides, 10 up"). The view-only head hide does not hide the bow, so
// it must stay out of the eyes' way: 8 cm or more.
float EyeRoom(const bp::Place& p, char* worst, size_t size) {
    const float pivot[3] = {-1, 0, 40};
    float least = 1e9f;
    for (const float yaw : {0.0f, 45.0f, 90.0f, 120.0f, -45.0f, -90.0f, -120.0f}) {
        const float a = yaw * 0.0174533f;
        const float eye[3] = {pivot[0] + 10.0f * std::cos(a), pivot[1] + 10.0f * std::sin(a), pivot[2]};
        const float leans[4][3] = {{0, 0, 0}, {0, 15, 0}, {-5, 0, 0}, {0, 0, 10}};
        for (int l = 0; l < 4; ++l) {
            if (l > 0 && yaw != 0.0f && yaw != 90.0f) continue;
            const float e[3] = {eye[0] + leans[l][0], eye[1] + leans[l][1], eye[2] + leans[l][2]};
            const float room = bp::Room(p, e);
            if (room < least) {
                least = room;
                std::snprintf(worst, size, "turned %.0f, lean %d", yaw, l);
            }
        }
    }
    return least;
}

// The least angle (deg) between where the eye looks and any of the bow, from the rest eye.
float LeastAngle(const bp::Place& p, const float look[3]) {
    const float eye[3] = {9, 0, 40};
    float least = 180.0f;
    Along(p, [&](const float q[3]) {
        const float d[3] = {q[0] - eye[0], q[1] - eye[1], q[2] - eye[2]};
        least = std::fmin(least, qp::AngleDeg(d, look));
    });
    return least;
}

void TestView() {
    char worst[64] = "";
    char name[200];
    const bp::Place p = FootPlace(ChestAtOrigin());
    const float room = EyeRoom(p, worst, sizeof(worst));
    std::snprintf(name, sizeof(name), "view: 8 cm or more from the eyes however the head turns or leans (%.1f, %s)",
                  room, worst);
    Check(name, room >= 8.0f);
    std::printf("%s\n", name);
    const float sadRoom = EyeRoom(FootPlace(ChestAtOrigin(), bp::Settings(), 1.0f), worst, sizeof(worst));
    std::snprintf(name, sizeof(name), "view: in the saddle too (%.1f, %s)", sadRoom, worst);
    Check(name, sadRoom >= 8.0f);
    // Looking ahead none of it is in front of the eyes; turned 45 deg to the left it stays out of a
    // headset's view (55 deg each way). It is seen over the left shoulder.
    const float ahead = LeastAngle(p, kForward);
    std::snprintf(name, sizeof(name), "view: looking ahead, all of it behind the eyes (%.0f deg)", ahead);
    Check(name, ahead > 95.0f);
    const float half[3] = {0.7071f, 0.7071f, 0.0f};
    const float turned = LeastAngle(p, half);
    std::snprintf(name, sizeof(name), "view: turned 45 deg left, out of the view (%.0f deg)", turned);
    Check(name, turned > 55.0f);
    const float overShoulder[3] = {-0.3f, 0.8f, 0.52f};  // over the left shoulder, up and back
    std::snprintf(name, sizeof(name), "view: looking over the left shoulder, the upper limb in view (%.0f deg)",
                  LeastAngle(p, overShoulder));
    Check(name, LeastAngle(p, overShoulder) < 30.0f);
}

// (c) A modeled saddle (as tests/quiver_place_selftest.cpp's: the seat 11 cm under the hip joint,
// the rear arch 14 over it and 36 wide, the horse's back and barrel), in the hips' frame, the rider
// in the riding pose: the chest 31 over the hips, leaning -10 (back) to 25 deg (forward) and turned
// up to 45 deg either way from the pelvis (the spine follow: the 14:02 ride of 2026-12-16 had the
// chest 19 to 44 deg from the pelvis).
const Box kSaddle[] = {
    {{-24.0f, -18.0f, -40.0f}, {-9.0f, 18.0f, 3.0f}},    // the rear arch
    {{-90.0f, -24.0f, -60.0f}, {-9.0f, 24.0f, -11.0f}},  // the horse's back and rump
    {{-40.0f, -32.0f, -90.0f}, {40.0f, 32.0f, -20.0f}},  // its barrel under the thighs
};

// The rider's body: the hips at the origin, the chest turned `twist` about up, then leaning `lean`.
tg::Body Rider(float lean, float twist) {
    const float w = twist * 0.0174533f, a = lean * 0.0174533f;
    const float f1[3] = {std::cos(w), std::sin(w), 0.0f}, l1[3] = {-std::sin(w), std::cos(w), 0.0f},
                u1[3] = {0.0f, 0.0f, 1.0f};
    const auto pitch = [&](const float v[3], float out[3]) {
        out[0] = v[0] * std::cos(a) + v[2] * std::sin(a);
        out[1] = v[1];
        out[2] = -v[0] * std::sin(a) + v[2] * std::cos(a);
    };
    tg::Body b;
    pitch(f1, b.forward);
    pitch(l1, b.left);
    pitch(u1, b.up);
    for (int k = 0; k < 3; ++k) {
        b.hips[k] = 0.0f;
        b.chest[k] = 31.0f * b.up[k];
    }
    return b;
}

float SaddleRoom(const bp::Settings& s, float saddle, char* worst, size_t size) {
    float least = 1e9f;
    for (const float lean : {-10.0f, 0.0f, 10.0f, 25.0f}) {
        for (const float twist : {-45.0f, -20.0f, 0.0f, 20.0f, 45.0f}) {
            const bp::Place p = FootPlace(Rider(lean, twist), s, saddle);
            Along(p, [&](const float q[3]) {
                for (const Box& b : kSaddle) {
                    const float room = BoxDistance(q, b) - bp::kRadius;
                    if (room < least) {
                        least = room;
                        std::snprintf(worst, size, "lean %.0f, turn %.0f", lean, twist);
                    }
                }
            });
        }
    }
    return least;
}

void TestSaddle() {
    char worst[64] = "";
    char name[200];
    const bp::Settings s;
    const float sad = SaddleRoom(s, 1.0f, worst, sizeof(worst));
    std::snprintf(name, sizeof(name), "saddle: clear of it by 5 cm or more in the riding pose (%.1f, %s)", sad, worst);
    Check(name, sad >= 5.0f);
    std::printf("%s\n", name);
    const float foot = SaddleRoom(s, 0.0f, worst, sizeof(worst));
    std::snprintf(name, sizeof(name), "saddle: the foot's place would come to the rear arch (%.1f, %s): raised there",
                  foot, worst);
    Check(name, foot < 1.0f && sad > foot + 5.0f);
    std::printf("%s\n", name);
    const float half = SaddleRoom(s, 0.5f, worst, sizeof(worst));
    std::snprintf(name, sizeof(name), "saddle: half way through the ease, clear (%.1f, %s)", half, worst);
    Check(name, half > 0.0f);
    // The log's lowest point: over the hip joint, upright.
    const tg::Body upright = Rider(0.0f, 0.0f);
    const bp::Place p = FootPlace(upright, s, 1.0f);
    const float lowest = bp::LowestOver(p, kUp, upright.hips);
    std::snprintf(name, sizeof(name), "saddle: its lowest point over the rear arch (3 cm over the hip joint): %.1f", lowest);
    Check(name, lowest > 3.0f + 5.0f);
    Check("saddle: higher than on foot", lowest > bp::LowestOver(FootPlace(upright, s, 0.0f), kUp, upright.hips) + 8.0f);
}

// ---------------------------------------------------------------------------------------------
// (d) The grab spot on its grip.

void TestSpot() {
    const bp::Settings s;
    Check("spot: kBowSpot is the default grip, on the chest",
          grips::kBowSpot.anchor == tg::Anchor::Chest && Near3(grips::kBowSpot.offset, s.offset, 0.0f));
    const tg::Body rest = tg::RestBody();
    float spot[3];
    grips::SpotPoint(rest, grips::kBowSpot, spot);
    const bp::Place p = FootPlace(rest, s);
    Check("spot: on the bow's grip as it sits", Dist(spot, p.grip) < 1e-3f);
    // The owner's reaches over the shoulder (2026-12-16, chest frame): the four presses of 13:14
    // and the take of 14:00 ("gadget spot: LG pressed at chest {-4.3, 12.6, 53.3}"), within the
    // grab system's 35 cm of the grip.
    const float presses[][3] = {{-2.6f, 9.8f, 59.1f}, {-4.1f, 7.6f, 57.4f}, {-2.2f, 25.2f, 54.1f}, {5.6f, 16.0f, 59.9f}};
    const auto at = [&](const float c[3], float out[3]) { tg::AnchorPoint(rest, tg::Anchor::Chest, c, out); };
    float most = 0.0f;
    for (const auto& c : presses) {
        float g[3];
        at(c, g);
        most = std::fmax(most, Dist(g, spot));
    }
    char name[160];
    std::snprintf(name, sizeof(name), "spot: the 13:14 presses within 27 cm of the grip (%.1f)", most);
    Check(name, most < 27.0f);
    const float took[3] = {-4.3f, 12.6f, 53.3f};
    float t[3];
    at(took, t);
    std::snprintf(name, sizeof(name), "spot: the 14:00 take within 15 cm (%.1f)", Dist(t, spot));
    Check(name, Dist(t, spot) < 15.0f);
    // The floor under it: 30 for the default grip and the saddle's; lower with a lower grip.
    Check("floor: the default grip keeps kBowAbove", Near(grips::BowFloor(s.offset[2]), grips::kBowAbove));
    Check("floor: the saddle's grip keeps kBowAbove", Near(grips::BowFloor(s.saddleOffset[2]), grips::kBowAbove));
    Check("floor: a grip 30 over the chest joint, 13", Near(grips::BowFloor(30.0f), 13.0f));
    Check("floor: not known, kBowAbove", Near(grips::BowFloor(NAN), grips::kBowAbove));
    Check("floor: over the chest", Near(grips::OverChest(rest, spot), s.offset[2], 1e-3f));
    // The low takes of 13:14 to 13:18 (4 to 7 over the chest joint) stay under it.
    const float low[][3] = {{-29.4f, -8.3f, 7.0f}, {-22.0f, 30.4f, 6.2f}, {6.8f, 20.3f, 4.3f}};
    int under = 0;
    for (const auto& c : low) {
        float g[3];
        at(c, g);
        under += grips::BelowShoulder(rest, g, grips::BowFloor(s.offset[2])) ? 1 : 0;
    }
    Check("floor: the low takes are under it", under == 3);
    // The back slot's neighbour: the bow where it sits, when given.
    tsv::backslot::Rival r[tsv::backslot::kMostRivals];
    const float there[3] = {spot[0] + 1.0f, spot[1], spot[2]};
    const float elsewhere[3] = {0.0f, 0.0f, 0.0f};
    const int n = tsv::backslot::Rivals(rest, there, grips::Quiver::None, 30.0f, 25.0f, r, nullptr, elsewhere);
    Check("back slot: the bow's rival where it sits", n == 1 && Near(r[0].cm, Dist(there, elsewhere), 1e-3f));
    const int m = tsv::backslot::Rivals(rest, there, grips::Quiver::None, 30.0f, 25.0f, r);
    Check("back slot: without it, kBowSpot", m == 1 && Near(r[0].cm, 1.0f, 1e-3f));
}

// ---------------------------------------------------------------------------------------------
// (e) The keeper: put back only what is still the mod's.

void TestKeeper() {
    tsv::quivermesh::Keeper k;
    const float own[3] = {-11.5f, 17.0f, -18.2f}, ownTurn[4] = {0, 0, 0, 1};
    const uintptr_t item = 0x1234;
    k.Seen(item, own, ownTurn);
    const float mine[3] = {30.0f, -10.0f, 60.0f}, mineTurn[4] = {0.2f, 0.1f, 0.3f, 0.92f};
    Check("keeper: nothing written, nothing ours", !k.Ours(item, own, ownTurn));
    k.Wrote(mine, mineTurn);
    Check("keeper: what it wrote is ours", k.Ours(item, mine, mineTurn));
    const float hand[3] = {2.0f, 1.0f, 0.5f};
    Check("keeper: the game's place for the hand is not", !k.Ours(item, hand, mineTurn));
    const float handTurn[4] = {0.7f, 0, 0, 0.7f};
    Check("keeper: the game's turn for the hand is not", !k.Ours(item, mine, handTurn));
    Check("keeper: another thing is not", !k.Ours(0x5678, mine, mineTurn));
    Check("keeper: no turn read is not", !k.Ours(item, mine, nullptr));
    k.Forget();
    Check("keeper: forgotten, nothing ours", !k.Ours(item, mine, mineTurn));
}

}  // namespace

int main() {
    TestParse();
    TestWear();
    TestAxes();
    TestPlan();
    TestWorld();
    TestShape();
    TestGameOwn();
    TestOnBody();
    TestView();
    TestSaddle();
    TestSpot();
    TestKeeper();
    std::printf("bow_place_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures == 0 ? 0 : 1;
}
