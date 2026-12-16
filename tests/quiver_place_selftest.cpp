// Offline checks for the game's quiver across the lower back (src/game/QuiverPlace.h,
// back_slot.txt's quiver_* words): the words, the joint's axes matched to his body, the place
// rigid on the joint, the face kept from the game's own, the local place and turn in the game's
// joint (and back), +0x110's two ways, the watch on whether the game draws the turn, the arrow
// that waits in the quiver, and where it sits against his body, the grips, the gadgets and a
// modeled saddle (the old place clipped it). Run: build\bin\quiver_place_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BackSlot.h"
#include "game/BowGrips.h"
#include "game/Grab.h"
#include "game/NativeDraw.h"
#include "game/QuiverMesh.h"
#include "game/QuiverPlace.h"
#include "game/TorsoGadgets.h"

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

// A joint matrix: rows X, Y, Z and the place.
void Joint(const float x[3], const float y[3], const float z[3], const float at[3], float out[16]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = at[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// Turns a matrix's rows (not its place) about a unit axis through its place.
void TurnRows(float m[16], const float axis[3], float deg) {
    for (int r = 0; r < 3; ++r) qp::TurnAbout(axis, deg, m + r * 4, m + r * 4);
}

// The spine's convention (joint 10, NativeSpine.h ReadTorso): +X up, +Y his right, +Z forward.
void SpineJoint(const float at[3], float out[16]) {
    const float x[3] = {0, 0, 1}, y[3] = {0, -1, 0}, z[3] = {1, 0, 0};
    Joint(x, y, z, at, out);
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

const float kForward[3] = {1, 0, 0}, kLeft[3] = {0, 1, 0}, kUp[3] = {0, 0, 1};

void TestParse() {
    const qp::Settings d = qp::Parse("");
    Check("parse: no words: the lower back", d.lowerBack);
    Check("parse: no words: joint 3 (the hips)", d.joint == 3);
    Check("parse: no words: on foot the mouth 20 back, 30 right, 28 up of the hip joint",
          d.offset[0] == -20.0f && d.offset[1] == -30.0f && d.offset[2] == 28.0f);
    Check("parse: no words: on foot up, leaning back", d.turn[0] == 75.0f && d.turn[1] == 90.0f && d.turn[2] == 0.0f);
    Check("parse: no words: in the saddle the mouth 21 back, 24 right, 14 up",
          d.saddleOffset[0] == -21.0f && d.saddleOffset[1] == -24.0f && d.saddleOffset[2] == 14.0f);
    Check("parse: no words: in the saddle level, straight across",
          d.saddleTurn[0] == 0.0f && d.saddleTurn[1] == 0.0f && d.saddleTurn[2] == 0.0f);
    const qp::Settings sad = qp::Parse("quiver_saddle_offset -25 -20 16\nquiver_saddle_turn 5 -10 20\n");
    Check("parse: quiver_saddle_offset and quiver_saddle_turn",
          sad.saddleOffset[0] == -25.0f && sad.saddleOffset[1] == -20.0f && sad.saddleOffset[2] == 16.0f &&
              sad.saddleTurn[0] == 5.0f && sad.saddleTurn[1] == -10.0f && sad.saddleTurn[2] == 20.0f &&
              sad.offset[0] == -20.0f && sad.turn[0] == 75.0f);
    Check("parse: the saddle's words leave the foot's", qp::Parse("quiver_turn 60\n").saddleTurn[0] == 0.0f &&
                                                            qp::Parse("quiver_turn 60\n").turn[0] == 60.0f);
    Check("parse: Worn picks the way", qp::Worn(d, true).offset == d.saddleOffset && qp::Worn(d, false).turn == d.turn);

    const qp::Settings s = qp::Parse("quiver_joint 5\nquiver_offset -18 -20 10\nquiver_turn 15 10 -30\n");
    Check("parse: quiver_joint", s.joint == 5);
    Check("parse: quiver_offset", s.offset[0] == -18.0f && s.offset[1] == -20.0f && s.offset[2] == 10.0f);
    Check("parse: quiver_turn, three", s.turn[0] == 15.0f && s.turn[1] == 10.0f && s.turn[2] == -30.0f);
    const qp::Settings one = qp::Parse("QUIVER_TURN 20   # the rise only\n");
    Check("parse: quiver_turn, one (any case, a comment after)", one.turn[0] == 20.0f && one.turn[1] == 0.0f && one.turn[2] == 0.0f);
    Check("parse: quiver_lower_back 0", !qp::Parse("quiver_lower_back 0\n").lowerBack);
    Check("parse: quiver_lower_back 1", qp::Parse("quiver_lower_back 1\n").lowerBack);
    Check("parse: two numbers for the offset: left", qp::Parse("quiver_offset 1 2\n").offset[0] == -20.0f);
    Check("parse: an offset past 60 cm: left", qp::Parse("quiver_offset 100 0 0\n").offset[0] == -20.0f);
    Check("parse: a joint not whole: left", qp::Parse("quiver_joint 3.5\n").joint == 3);
    Check("parse: a joint below 0: left", qp::Parse("quiver_joint -1\n").joint == 3);
    Check("parse: a rise past 90: left", qp::Parse("quiver_turn 120\n").turn[0] == 75.0f);
    Check("parse: a commented word: left", qp::Parse("# quiver_joint 9\n").joint == 3);
    Check("parse: a word with no number: left", qp::Parse("quiver_joint\n").joint == 3);
    Check("parse: Same", qp::Same(qp::Parse(""), qp::Settings()) && !qp::Same(s, qp::Settings()));

    // The back slot's own words and these share back_slot.txt; neither reads the other's.
    const std::string both = "off\nreach 20\nquiver_joint 5\nquiver_offset -21 -24 14\nquiver_turn 10\n";
    const tsv::backslot::Config slot = tsv::backslot::Parse(both);
    Check("back_slot.txt: the back slot's words are its own", !slot.on && slot.reach == 20.0f && slot.slow == 450.0f);
    Check("back_slot.txt: the quiver's words beside them", qp::Parse(both).joint == 5 && qp::Parse(both).turn[0] == 10.0f);
    const tsv::backslot::Config onlyQuiver =
        tsv::backslot::Parse("quiver_joint 5\nquiver_offset -21 -24 14\nquiver_turn 10 5 30\n");
    Check("back_slot.txt: the quiver's words leave the back slot as it is",
          onlyQuiver.on && onlyQuiver.reach == 32.0f && onlyQuiver.slow == 450.0f);
}

void TestSnap() {
    const float hips[3] = {7, 0, 98};
    float spine[16];
    SpineJoint(hips, spine);
    qp::Axes a;
    Check("snap: the spine's convention", qp::SnapAxes(spine, kForward, kLeft, kUp, qp::kSnapLeast, &a));
    Check("snap: forward +Z, left -Y, up +X", a.known && a.index[0] == 2 && a.sign[0] > 0 && a.index[1] == 1 &&
                                                   a.sign[1] < 0 && a.index[2] == 0 && a.sign[2] > 0);
    char name[3];
    qp::AxisName(a, 1, name);
    Check("snap: its name for the log", std::strcmp(name, "-Y") == 0);

    // Another convention (X his left, Y up, Z forward): matched as well.
    float other[16];
    const float ox[3] = {0, 1, 0}, oy[3] = {0, 0, 1}, oz[3] = {1, 0, 0};
    Joint(ox, oy, oz, hips, other);
    qp::Axes b;
    Check("snap: another joint's axes", qp::SnapAxes(other, kForward, kLeft, kUp, qp::kSnapLeast, &b) &&
                                            b.index[0] == 2 && b.index[1] == 0 && b.index[2] == 1);

    // The chest twisted 30 deg from the joint: still matched; 50: not now.
    float twisted[16];
    std::memcpy(twisted, spine, sizeof(twisted));
    TurnRows(twisted, kUp, 30.0f);
    qp::Axes c;
    Check("snap: a 30 deg twist is matched", qp::SnapAxes(twisted, kForward, kLeft, kUp, qp::kSnapLeast, &c) &&
                                                 c.index[0] == 2 && c.index[1] == 1 && c.index[2] == 0);
    std::memcpy(twisted, spine, sizeof(twisted));
    TurnRows(twisted, kUp, 50.0f);
    qp::Axes untouched;
    Check("snap: a 50 deg twist is not (tried again later)",
          !qp::SnapAxes(twisted, kForward, kLeft, kUp, qp::kSnapLeast, &untouched) && !untouched.known);

    // A mirror (X up, Y left, Z forward: left-handed) is never taken for a turn.
    float mirror[16];
    const float mx[3] = {0, 0, 1}, my[3] = {0, 1, 0}, mz[3] = {1, 0, 0};
    Joint(mx, my, mz, hips, mirror);
    qp::Axes m;
    Check("snap: a mirror is refused", !qp::SnapAxes(mirror, kForward, kLeft, kUp, qp::kSnapLeast, &m));
    // Rows of no length.
    float zero[16] = {};
    Check("snap: rows of no length are refused", !qp::SnapAxes(zero, kForward, kLeft, kUp, qp::kSnapLeast, &m));
}

// The rest pose's place with the defaults (joint 3 in the spine's convention).
qp::Place RestPlace(const qp::Settings& s, const qp::Own& own, float hipsAt[3] = nullptr, float lean = 0.0f,
                    float twist = 0.0f) {
    const float hips[3] = {7, 0, 98};
    float j[16];
    SpineJoint(hips, j);
    qp::Axes a;
    qp::SnapAxes(j, kForward, kLeft, kUp, qp::kSnapLeast, &a);
    if (lean != 0.0f) TurnRows(j, kLeft, lean);  // + leans forward (his up toward his forward)
    if (twist != 0.0f) TurnRows(j, kUp, twist);
    qp::Frame f;
    qp::JointFrame(j, a, &f);
    qp::Place p;
    qp::Plan(f, qp::Worn(s, true), 17.0f, own, &p);  // the saddle's way, rigid on joint 3
    if (hipsAt) std::memcpy(hipsAt, hips, sizeof(hips));
    return p;
}

void TestPlan() {
    const qp::Settings s;
    const qp::Own none;
    const qp::Place p = RestPlace(s, none);
    const float mouth[3] = {-14, -24, 112};
    Check("plan: the mouth 21 behind the hips, 24 to the right, 14 up", Near3(p.mouth, mouth));
    const float right[3] = {0, -1, 0};
    Check("plan: its length level, out to his right", Near3(p.rows + 8, right, 1e-4f));
    const float origin[3] = {-14, -7, 112};
    Check("plan: its origin 17 cm back along it from the mouth", Near3(p.rows + 12, origin));
    Check("plan: its rows a turn", Orthonormal(p.rows));
    const float back[3] = {-1, 0, 0};
    Check("plan: without the game's own, its X to his back", Near3(p.rows, back, 1e-4f));

    // The game's own: hanging, its Z up and its X to his back; laid across, its X stays back.
    qp::Frame rest;
    {
        float j[16];
        const float hips[3] = {7, 0, 98};
        SpineJoint(hips, j);
        qp::Axes a;
        qp::SnapAxes(j, kForward, kLeft, kUp, qp::kSnapLeast, &a);
        qp::JointFrame(j, a, &rest);
    }
    float drawn[16];
    const float dx[3] = {-1, 0, 0}, dy[3] = {0, -1, 0}, dz[3] = {0, 0, 1}, dat[3] = {-17, -6, 94};
    Joint(dx, dy, dz, dat, drawn);
    qp::Own own;
    Check("own: the game's own in his body's terms", qp::OwnInBody(rest, drawn, &own) && Near3(own.z, kUp, 1e-4f));
    const qp::Place q = RestPlace(s, own);
    Check("own: turned the short way, its face kept (X to his back)", Near3(q.rows, back, 1e-4f));
    Check("own: the same mouth and length", Near3(q.mouth, mouth) && Near3(q.rows + 8, right, 1e-4f));
    // A game's own leaning 20 deg forward: the face still about his back after the turn.
    float leaning[16];
    std::memcpy(leaning, drawn, sizeof(leaning));
    TurnRows(leaning, kLeft, -20.0f);
    qp::Own own2;
    qp::OwnInBody(rest, leaning, &own2);
    const qp::Place q2 = RestPlace(s, own2);
    Check("own: a leaning own still gives a level length", Near3(q2.rows + 8, right, 1e-4f) && Orthonormal(q2.rows));
    Check("own: its face within 25 deg of his back", qp::AngleDeg(q2.rows, back) <= 25.0f);

    // quiver_turn: the rise, the sweep, the roll.
    qp::Settings t;
    t.saddleTurn[0] = 30.0f;
    const qp::Place r = RestPlace(t, none);
    const float risen[3] = {0, -std::cos(0.5235988f), std::sin(0.5235988f)};
    Check("turn: a 30 deg rise", Near3(r.rows + 8, risen, 1e-4f) && Near3(r.mouth, mouth));
    t.saddleTurn[0] = 0.0f;
    t.saddleTurn[1] = 20.0f;
    const qp::Place sw = RestPlace(t, none);
    Check("turn: a 20 deg sweep points the mouth back", sw.rows[8] < -0.3f && sw.rows[9] < -0.9f && Near(sw.rows[10], 0.0f, 1e-4f));
    t.saddleTurn[1] = 0.0f;
    t.saddleTurn[2] = 90.0f;
    const qp::Place rl = RestPlace(t, none);
    Check("turn: a 90 deg roll turns its face, not its length",
          Near3(rl.rows + 8, right, 1e-4f) && Near(qp::AngleDeg(rl.rows, back), 90.0f, 0.1f) && Orthonormal(rl.rows));

    // Rigid on the joint: leaning and twisting him moves it with the hips, the same in their frame.
    float hips[3];
    for (const float lean : {-15.0f, 20.0f}) {
        for (const float twist : {-40.0f, 25.0f}) {
            const qp::Place m = RestPlace(s, none, hips, lean, twist);
            float j[16];
            SpineJoint(hips, j);
            TurnRows(j, kLeft, lean);
            TurnRows(j, kUp, twist);
            // The mouth in the joint's own axes: (up, right, forward) = (14, 24, -21).
            const float d[3] = {m.mouth[0] - hips[0], m.mouth[1] - hips[1], m.mouth[2] - hips[2]};
            const float inJoint[3] = {qp::Dot(d, j), qp::Dot(d, j + 4), qp::Dot(d, j + 8)};
            const float want[3] = {14, 24, -21};
            Check("plan: rigid on the joint as it leans and turns", Near3(inJoint, want, 0.01f));
        }
    }
    // A joint not matched gives no frame.
    float j[16];
    SpineJoint(hips, j);
    qp::Frame f;
    Check("plan: no frame without the match", !qp::JointFrame(j, qp::Axes(), &f));
}

void TestLocal() {
    // The game's joint 5 (the lower spine): above the hips, twisted and leaning a little.
    const float at[3] = {6, -1, 108};
    float j5[16];
    SpineJoint(at, j5);
    const float tilt[3] = {0.3f, 0.9f, 0.1f};
    float axis[3] = {tilt[0], tilt[1], tilt[2]};
    qp::Unit(axis);
    TurnRows(j5, axis, 23.0f);
    TurnRows(j5, kUp, -12.0f);
    const qp::Place p = RestPlace(qp::Settings(), qp::Own());
    float local[3], rows[16];
    Check("local: solved in the game's joint", qp::LocalIn(j5, p.rows, local, rows));
    Check("local: its turn is a turn", Orthonormal(rows));
    Check("local: within reach of the joint", qp::LocalOk(local));
    float world[16], origin[3];
    qp::WorldOf(j5, rows, world);
    tsv::nativedraw::ToModel(local, j5, origin);
    Check("local: back out, the same rows", Near3(world, p.rows, 1e-4f) && Near3(world + 4, p.rows + 4, 1e-4f) &&
                                                Near3(world + 8, p.rows + 8, 1e-4f));
    Check("local: back out, the same origin", Near3(origin, p.rows + 12, 0.001f));
    const float far[3] = {50, 50, 0};
    Check("local: 70 cm from the joint is a bad read", !qp::LocalOk(far));
    const float bad[3] = {NAN, 0, 0};
    Check("local: not finite is a bad read", !qp::LocalOk(bad));
    float flat[16] = {};
    Check("local: a joint of no rows cannot be solved", !qp::LocalIn(flat, p.rows, local, rows));
}

void TestQuaternion() {
    // A few turns: as ToQuaternion has them (+1) and the conjugate (-1), there and back.
    const float axes[3][3] = {{0.2f, 0.9f, 0.4f}, {-0.7f, 0.1f, 0.7f}, {0.0f, 0.0f, 1.0f}};
    const float degs[3] = {37.0f, 151.0f, -88.0f};
    for (int i = 0; i < 3; ++i) {
        float m[16];
        const float at[3] = {0, 0, 0};
        Joint(kForward, kLeft, kUp, at, m);
        float a[3] = {axes[i][0], axes[i][1], axes[i][2]};
        qp::Unit(a);
        TurnRows(m, a, degs[i]);
        for (const int way : {1, -1}) {
            float q[4], back[16];
            qp::QuatFromRows(way, m, q);
            Check("quaternion: unit, w not below 0",
                  Near(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], 1.0f, 1e-4f) && q[3] >= 0.0f);
            Check("quaternion: there and back", qp::RowsFromQuat(way, q, back) && Near3(back, m, 1e-4f) &&
                                                    Near3(back + 4, m + 4, 1e-4f) && Near3(back + 8, m + 8, 1e-4f));
            Check("quaternion: its way told", qp::TurnWay(q, m, qp::kWayLeast) == way);
        }
        float q[4], g[4];
        qp::QuatFromRows(1, m, q);
        tsv::nativedraw::ToQuaternion(m, g);
        const float d = q[0] * g[0] + q[1] * g[1] + q[2] * g[2] + q[3] * g[3];
        Check("quaternion: +1 is nativedraw::ToQuaternion's (as the weapons' +0x110 read)", Near(std::fabs(d), 1.0f, 1e-4f));
    }
    // A turn too small to tell the two ways apart.
    float m[16];
    const float at[3] = {0, 0, 0};
    Joint(kForward, kLeft, kUp, at, m);
    TurnRows(m, kUp, 1.0f);
    float q[4];
    qp::QuatFromRows(1, m, q);
    Check("quaternion: a tiny turn's way is not told", qp::TurnWay(q, m, qp::kWayLeast) == 0);
    const float nothing[4] = {0, 0, 0, 0};
    float rows[16];
    Check("quaternion: none is not a turn", !qp::RowsFromQuat(1, nothing, rows) && qp::TurnWay(nothing, m, 0.99f) == 0);

    // The keeper keeps the game's own turn, and sees the game set it again.
    tsv::quivermesh::Keeper k;
    const float own[3] = {-11.5f, 17.0f, -18.2f}, ownTurn[4] = {0.1f, 0.2f, 0.3f, 0.927f};
    Check("keeper: the first sight takes the own turn", k.Seen(0x1000, own, ownTurn) && k.turnKnown() &&
                                                           tsv::quivermesh::Keeper::SameTurn(k.ownTurn(), ownTurn));
    const float mine[3] = {1, 2, 3}, mineTurn[4] = {0.0f, 0.0f, 0.7071f, 0.7071f};
    k.Wrote(mine, mineTurn);
    Check("keeper: its own written is still there", !k.Seen(0x1000, mine, mineTurn) && k.wroteTurn());
    const float flipped[4] = {-mineTurn[0], -mineTurn[1], -mineTurn[2], -mineTurn[3]};
    Check("keeper: q and -q are one turn", !k.Seen(0x1000, mine, flipped) && k.wroteTurn());
    // The game set its own turn again (each image, say) but not the place: the turn's own is
    // taken again, not changed from the first; the place stays the mod's, its own kept.
    Check("keeper: the game's own turn again", !k.Seen(0x1000, mine, ownTurn) && k.wrote() && !k.wroteTurn() &&
                                                  tsv::quivermesh::Keeper::SameTurn(k.ownTurn(), ownTurn) &&
                                                  Near3(k.own(), own));
    const float newTurn[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Check("keeper: a new own turn is a change", k.Seen(0x1000, mine, newTurn));
    // Both set again (a load): both taken.
    const float loaded[3] = {-10.0f, 16.0f, -18.0f};
    Check("keeper: a load's new place is a change", k.Seen(0x1000, loaded, newTurn) && Near3(k.own(), loaded) && !k.wrote());
    // The place-only use (quiver_lower_back 0) is as before.
    tsv::quivermesh::Keeper old;
    old.Seen(0x2000, own);
    old.Wrote(mine);
    Check("keeper: the place only, as before", !old.Seen(0x2000, mine) && old.wrote() && !old.wroteTurn() && !old.turnKnown());
}

void TestWatch() {
    qp::TurnWatch w;
    qp::TurnWatch::Say say = qp::TurnWatch::Say::Nothing;
    for (int i = 0; i < qp::TurnWatch::kTookImages; ++i) say = w.Add(3.0f, 0.5f);
    Check("watch: drawn as written", say == qp::TurnWatch::Say::Took && w.took());
    say = w.Add(3.0f, 0.5f);
    Check("watch: said once", say == qp::TurnWatch::Say::Nothing);
    // The place not followed (a jump, a load): those images do not count.
    for (int i = 0; i < 200; ++i) say = w.Add(90.0f, 20.0f);
    Check("watch: only where the place followed", say == qp::TurnWatch::Say::Nothing && !w.flipped());
    for (int i = 0; i < qp::TurnWatch::kBadImages - 1; ++i) say = w.Add(80.0f, 1.0f);
    Check("watch: not yet", say == qp::TurnWatch::Say::Nothing);
    say = w.Add(80.0f, 1.0f);
    Check("watch: half a second off: the other way", say == qp::TurnWatch::Say::Flip && w.flipped() && !w.took());
    for (int i = 0; i < qp::TurnWatch::kBadImages; ++i) say = w.Add(80.0f, 1.0f);
    Check("watch: off the other way too: the game keeps its own", say == qp::TurnWatch::Say::Kept && w.kept());
    Check("watch: then nothing more", w.Add(1.0f, 0.1f) == qp::TurnWatch::Say::Nothing);
    w.Reset();
    Check("watch: reset", !w.kept() && !w.flipped() && !w.took());
    // A near miss between the two: neither good nor bad.
    for (int i = 0; i < 500; ++i) say = w.Add(20.0f, 1.0f);
    Check("watch: between 12 and 30 deg says nothing", say == qp::TurnWatch::Say::Nothing && !w.flipped() && !w.took());
}

void TestWaitingArrow() {
    const qp::Place p = RestPlace(qp::Settings(), qp::Own());
    float held[16];
    const float hx[3] = {0, 0, -1}, hy[3] = {1, 0, 0}, hz[3] = {0, -1, 0}, hat[3] = {30, -20, 120};
    Joint(hx, hy, hz, hat, held);
    float arrow[16];
    Check("waiting arrow: laid in the quiver", qp::WaitingArrow(held, p.mouth, p.rows + 8, qp::kNockOut, arrow));
    const float into[3] = {-p.rows[8], -p.rows[9], -p.rows[10]};
    Check("waiting arrow: its tip down the quiver", Near3(arrow, into, 1e-4f));
    Check("waiting arrow: a turn", Orthonormal(arrow));
    Check("waiting arrow: its nock 4 cm out of the mouth", Near(Dist(arrow + 12, p.mouth), qp::kNockOut, 1e-3f) &&
                                                             qp::Dot(p.rows + 8, arrow + 12) > qp::Dot(p.rows + 8, p.mouth));
    // A hand whose Y lies along the quiver: its Z is used.
    const float ax[3] = {1, 0, 0}, ay[3] = {0, -1, 0}, az[3] = {0, 0, -1};
    Joint(ax, ay, az, hat, held);
    Check("waiting arrow: a hand along the quiver still gives a turn",
          qp::WaitingArrow(held, p.mouth, p.rows + 8, qp::kNockOut, arrow) && Orthonormal(arrow));
    const float none[3] = {0, 0, 0};
    Check("waiting arrow: no way, no place", !qp::WaitingArrow(held, p.mouth, none, qp::kNockOut, arrow));
    // 12:19 of 2026-12-16: its joint 4 cm out of the mouth put its front (72 cm ahead) out of the
    // closed end, by the left hip and the bow hand. Now its front stops at the closed end.
    const float front = 72.0f;  // ArrowNock.h kArrowReach
    const float out = qp::WaitingOut(front, 17.0f);
    Check("waiting arrow: its joint 27 cm out of the mouth", Near(out, 72.0f - 17.0f - qp::kBodyBelowOrigin, 1e-3f));
    Check("waiting arrow: never less than the least", Near(qp::WaitingOut(30.0f, 17.0f), qp::kNockOut) &&
                                                          Near(qp::WaitingOut(NAN, 17.0f), qp::kNockOut));
    qp::WaitingArrow(held, p.mouth, p.rows + 8, out, arrow);
    float tip[3], closed[3];
    for (int k = 0; k < 3; ++k) tip[k] = arrow[12 + k] + front * arrow[k];
    qp::ClosedEnd(p, qp::kBodyBelowOrigin, closed);
    Check("waiting arrow: its front at the closed end, not past it", Dist(tip, closed) < 0.01f);
    float oldTip[3];
    qp::WaitingArrow(held, p.mouth, p.rows + 8, qp::kNockOut, arrow);
    for (int k = 0; k < 3; ++k) oldTip[k] = arrow[12 + k] + front * arrow[k];
    Check("waiting arrow: at 4 cm out its front was 23 cm past the closed end, on his left",
          Near(Dist(oldTip, closed), 23.0f, 0.01f) && oldTip[1] > 40.0f);
}

// --- Against his body, the grips and the gadgets, at rest -------------------------------------
float SegmentDistance(const float p[3], const float a[3], const float b[3]) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float l2 = qp::Dot(ab, ab);
    const float t = l2 > 0.0f ? std::fmax(0.0f, std::fmin(1.0f, qp::Dot(ap, ab) / l2)) : 0.0f;
    const float c[3] = {a[0] + t * ab[0], a[1] + t * ab[1], a[2] + t * ab[2]};
    return Dist(p, c);
}

// On foot: his hips along his chest's level heading (the belt's gadgets' frame), his root the
// world's (so model space is the world).
const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
qp::Place FootPlace(const tg::Body& body, const qp::Settings& s = qp::Settings()) {
    qp::Frame f;
    qp::Place p;
    if (!qp::BeltFrameWorld(body, kIdentity, &f) || !qp::Plan(f, qp::Worn(s, false), 17.0f, qp::Own(), &p)) {
        Check("foot: planned", false);
    }
    return p;
}

void TestOnFoot() {
    // The owner, 12:35 of 2026-12-16: "the quiver needs to be BOTTOM-RIGHT — right now it feels
    // like bottom-left/centre" (laid across the back on his pelvis, which the bow's stance turns).
    const tg::Body rest = tg::RestBody();
    const qp::Place p = FootPlace(rest);
    const float mouth[3] = {7.0f - 20.0f, -30.0f, 98.0f + 28.0f};
    Check("foot: the mouth 20 behind, 30 right of, 28 over the hip joint", Near3(p.mouth, mouth));
    float closed[3];
    qp::ClosedEnd(p, qp::kBodyBelowOrigin, closed);
    bool right = true;
    for (int i = 0; i <= 10; ++i) {
        const float t = i / 10.0f;
        right = right && closed[1] + (p.mouth[1] - closed[1]) * t <= -24.0f;
    }
    Check("foot: all of it right of his middle, past his hip (24 cm)", right);
    Check("foot: all of it behind his hip joint", p.mouth[0] < rest.hips[0] - 15.0f && closed[0] < rest.hips[0] - 5.0f);
    Check("foot: bottom: the mouth under his chest joint, the closed end under his hip joint",
          p.mouth[2] < rest.chest[2] && closed[2] < rest.hips[2]);
    Check("foot: its mouth up, leaning back 15 deg", p.rows[10] > 0.95f && p.rows[8] < -0.2f);
    // Top-left against bottom-right: the bow's spot over the left shoulder.
    float bow[3];
    grips::SpotPoint(rest, grips::kBowSpot, bow);
    Check("foot: the bow's spot top-left, the quiver's mouth bottom-right",
          bow[1] > 10.0f && p.mouth[1] < -20.0f && bow[2] - p.mouth[2] > 20.0f);
    Check("bow: over the left shoulder: behind the chest joint, left of it, above it",
          bow[0] < rest.chest[0] - 10.0f && bow[1] > 15.0f && bow[2] > rest.chest[2] + 20.0f);
    // It turns with his chest's heading (not his pelvis): turned to his left, still on his right.
    tg::Body turned = rest;
    turned.forward[0] = 0.0f;
    turned.forward[1] = 1.0f;
    turned.left[0] = -1.0f;
    turned.left[1] = 0.0f;
    const qp::Place q = FootPlace(turned);
    Check("foot: turned 90 deg left, the mouth on his right (+X) and behind (-Y)",
          Near(q.mouth[0], 7.0f + 30.0f, 0.01f) && Near(q.mouth[1], -20.0f, 0.01f));
    // Leaning forward 30 deg: the belt frame stays level (as the gadgets on the belt).
    tg::Body lean = rest;
    const float s30 = std::sin(0.5236f), c30 = std::cos(0.5236f);
    lean.forward[0] = c30;
    lean.forward[2] = -s30;
    lean.up[0] = s30;
    lean.up[2] = c30;
    Check("foot: leaning, it stays level", Near3(FootPlace(lean).mouth, p.mouth, 0.01f));
    // A world root moved and turned: the frame follows it.
    float root[16];
    std::memcpy(root, kIdentity, sizeof(root));
    root[0] = 0.0f;  // forward along world +Y, left along world -X
    root[1] = 1.0f;
    root[4] = -1.0f;
    root[5] = 0.0f;
    root[12] = 1000.0f;
    root[13] = -500.0f;
    root[14] = 20.0f;
    qp::Frame wf;
    qp::Place w;
    Check("foot: through his root", qp::BeltFrameWorld(rest, root, &wf) && qp::Plan(wf, qp::Worn(qp::Settings(), false), 17.0f, qp::Own(), &w));
    const float worldMouth[3] = {1000.0f - mouth[1], -500.0f + mouth[0], 20.0f + mouth[2]};
    Check("foot: in the world where his model space puts it", Near3(w.mouth, worldMouth, 0.01f));
}

void TestOnHim() {
    const tg::Body rest = tg::RestBody();
    const qp::Place p = FootPlace(rest);
    float closed[3];
    qp::ClosedEnd(p, qp::kBodyBelowOrigin, closed);
    // (b) Seen: past his right hip's outline (18 cm), behind him, outside the body's occluder.
    Check("seen: the mouth out past his right hip", p.mouth[1] < -18.0f);
    Check("seen: the mouth behind his back", p.mouth[0] < rest.hips[0] - 15.0f);
    bool clear = true;
    for (int i = 0; i <= 20; ++i) {
        const float t = i / 20.0f;
        const float q[3] = {closed[0] + (p.mouth[0] - closed[0]) * t, closed[1] + (p.mouth[1] - closed[1]) * t,
                            closed[2] + (p.mouth[2] - closed[2]) * t};
        clear = clear && SegmentDistance(q, rest.hips, rest.chest) >= 11.0f + qp::kRadius;
    }
    Check("seen: the quiver outside his body's occluder (hips to chest, 11 cm), as the gadget meshes draw it", clear);
    // The arrows drawn in its mouth (quiver_mesh.txt): the shafts from 16 cm in to 9 cm out.
    bool shafts = true;
    for (int i = 0; i < 6; ++i) {
        tsv::quivermesh::Arrow arrow;
        const float side[3] = {1, 0, 0};
        if (!tsv::quivermesh::ArrowAt(i, 6, p.mouth, p.rows + 8, side, 0.0f, &arrow)) {
            shafts = false;
            break;
        }
        float tip[3];
        for (int k = 0; k < 3; ++k) tip[k] = arrow.at[k] + tsv::quivermesh::kShaftTop * arrow.z[k];
        shafts = shafts && SegmentDistance(arrow.at, rest.hips, rest.chest) > 11.0f &&
                 SegmentDistance(tip, rest.hips, rest.chest) > 11.0f;
    }
    Check("seen: the drawn arrows stand out of its mouth, clear of the occluder", shafts);

    // (c) The reach: a right grip at the mouth is behind him (not "in front"), in the quiver's reach.
    Check("reach: a grip at the mouth is behind him", !grips::InFront(rest, grips::kHipQuiver, p.mouth, false));
    float wrist[3] = {p.mouth[0] + 3.0f, p.mouth[1] - 8.0f, p.mouth[2] - 2.0f};
    const grips::Reach r = grips::Measure(wrist, true, p.mouth, true, p.mouth, grips::Config().quiverReach);
    Check("reach: the wrist by the mouth is in reach", r.in && r.object < 10.0f);
    // The old hip spot (the owner's habit) is near the new mouth: a reach there still finds it.
    float oldSpot[3];
    grips::SpotPoint(rest, grips::kHipQuiver, oldSpot);
    Check("reach: within the quiver's reach of the old hip spot", Dist(oldSpot, p.mouth) < grips::Config().quiverReach);
    // The gadgets on the belt (the gourd, the smoke and sticky bombs) are not on it.
    for (const tg::Place& place : tg::kPlaces) {
        if (!tg::OnBelt(place.item)) continue;
        for (const float lift : {0.0f, 10.0f, 21.0f}) {
            tg::Body b = rest;
            b.beltLift = lift;
            float at[3];
            tg::PlacePoint(b, place, at);
            Check("gadgets: the belt's gadgets 20 cm or more from the mouth", Dist(at, p.mouth) >= 20.0f);
            Check("gadgets: the belt's gadgets clear of the quiver's body",
                  SegmentDistance(at, closed, p.mouth) >= qp::kRadius + 4.0f);
        }
    }
    // The back slot behind the right shoulder: the mouth is not in its zone.
    const float zone = tsv::backslot::ZoneDistance(rest, p.mouth);
    Check("back slot: the mouth is outside its zone", zone < 0.0f || zone > tsv::backslot::Config().reach);
    // Its neighbours measure the quiver where its handle is (the mouth), when given.
    const grips::Config bg;
    tsv::backslot::Rival rivals[tsv::backslot::kMostRivals];
    const int n = tsv::backslot::Rivals(rest, p.mouth, grips::Quiver::Hip, bg.bowReach, bg.quiverReach, rivals, p.mouth);
    Check("back slot: the quiver's neighbour is its handle", n == 2 && std::strcmp(rivals[1].name, "quiver") == 0 &&
                                                                 Near(rivals[1].cm, 0.0f, 1e-4f));
    const int m = tsv::backslot::Rivals(rest, p.mouth, grips::Quiver::Hip, bg.bowReach, bg.quiverReach, rivals);
    Check("back slot: without it, the hip spot as before", m == 2 && Near(rivals[1].cm, Dist(oldSpot, p.mouth), 1e-3f));
    const float bad[3] = {NAN, 0, 0};
    const int k = tsv::backslot::Rivals(rest, p.mouth, grips::Quiver::Hip, bg.bowReach, bg.quiverReach, rivals, bad);
    Check("back slot: a handle not finite is the hip spot", k == 2 && Near(rivals[1].cm, Dist(oldSpot, p.mouth), 1e-3f));
    Check("back slot: no quiver, no neighbour there",
          tsv::backslot::Rivals(rest, p.mouth, grips::Quiver::None, bg.bowReach, bg.quiverReach, rivals, p.mouth) == 1);
}

void TestGrabHandle() {
    // The grab system's quiver handle takes either facing (reached behind the hip any way round:
    // 12:19 of 2026-12-16, facing -0.71 to -0.98); the bow's grip keeps its one way.
    float at[16];
    const float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1}, place[3] = {-14, -24, 112};
    Joint(x, y, z, place, at);
    const tsv::grabsys::Item quiver = tsv::grabsys::AtPlace(tsv::grabsys::kQuiver, at, tsv::grabsys::State::InSlot,
                                                            tsv::grabsys::Body::Hips, 26.0f, 0.0f);
    const tsv::grabsys::Item bow = tsv::grabsys::AtPlace(tsv::grabsys::kBow, at, tsv::grabsys::State::InSlot,
                                                         tsv::grabsys::Body::Back, 35.0f, 0.3f, tsv::grabsys::kLeftHand);
    Check("grab: the quiver's arrows take either facing", quiver.handles[0].anyFacing);
    Check("grab: the bow's grip does not", !bow.handles[0].anyFacing);
    tsv::grabsys::Measure m;
    m.ok = true;
    m.distance = 8.0f;
    m.facing = -0.9f;
    const tsv::grabsys::Weights w;
    tsv::grabsys::Measure faced = m;
    faced.facing = 0.9f;
    Check("grab: a palm turned away scores as one facing it", Near(tsv::grabsys::Score(m, quiver.handles[0], w),
                                                                   tsv::grabsys::Score(faced, quiver.handles[0], w), 1e-5f));
}

void TestJointLike() {
    float j[16];
    const float at[3] = {-150276.8f, -401123.1f, 1342.3f};  // a world place from the 12-16 log
    SpineJoint(at, j);
    Check("joint like: a joint's matrix", qp::JointLike(j));
    float scaled[16];
    std::memcpy(scaled, j, sizeof(scaled));
    for (int k = 0; k < 3; ++k) scaled[k] *= 1.2f;
    Check("joint like: a little scale is still one", qp::JointLike(scaled));
    float zero[16] = {};
    Check("joint like: zeros are not", !qp::JointLike(zero));
    float skew[16];
    std::memcpy(skew, j, sizeof(skew));
    skew[4] = 0.0f;
    skew[5] = 0.0f;
    skew[6] = 1.0f;  // Y along X
    Check("joint like: rows not square are not", !qp::JointLike(skew));
    float far[16];
    std::memcpy(far, j, sizeof(far));
    far[12] = 3.0e8f;
    Check("joint like: a place past the world is not", !qp::JointLike(far));
}

// --- (a) A modeled saddle -----------------------------------------------------------------------
// Not measured from the game (the saddle's shape is not known to the mod): a Japanese saddle's
// tall rear arch and the horse's back, in the hips' frame (cm: forward, left, up from joint 3, the
// rider upright): the seat 11 cm under the hip joint; the rear arch behind the seat, 14 cm over it,
// 36 wide; the horse's back behind it at the seat's height, 48 wide; its barrel under the thighs,
// 64 wide (a horse's is about 60 to 70 cm).
struct Box {
    float lo[3], hi[3];
};
const Box kSaddle[] = {
    {{-24.0f, -18.0f, -40.0f}, {-9.0f, 18.0f, 3.0f}},     // the rear arch
    {{-90.0f, -24.0f, -60.0f}, {-9.0f, 24.0f, -11.0f}},   // the horse's back and rump
    {{-40.0f, -32.0f, -90.0f}, {40.0f, 32.0f, -20.0f}},   // its barrel under the thighs
};

float BoxDistance(const float p[3], const Box& b) {
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float v = p[k] < b.lo[k] ? b.lo[k] - p[k] : p[k] > b.hi[k] ? p[k] - b.hi[k] : 0.0f;
        d2 += v * v;
    }
    return std::sqrt(d2);
}

// The least room between a capsule (a to b, `radius`) and the saddle's boxes (negative: inside).
float Room(const float a[3], const float b[3], float radius) {
    float least = 1.0e9f;
    for (int i = 0; i <= 100; ++i) {
        const float t = i / 100.0f;
        const float q[3] = {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
        for (const Box& box : kSaddle) least = std::fmin(least, BoxDistance(q, box) - radius);
    }
    return least;
}

// The quiver on the hips at the origin (the rider's frame), leaning `lean` deg (+ forward).
float RoomInSaddle(const qp::Settings& s, float lean, float twist = 0.0f) {
    const float hips[3] = {0, 0, 0};
    float j[16];
    SpineJoint(hips, j);
    qp::Axes a;
    qp::SnapAxes(j, kForward, kLeft, kUp, qp::kSnapLeast, &a);
    TurnRows(j, kLeft, lean);
    TurnRows(j, kUp, twist);
    qp::Frame f;
    qp::JointFrame(j, a, &f);
    qp::Place p;
    qp::Plan(f, qp::Worn(s, true), 17.0f, qp::Own(), &p);
    float closed[3], tips[3];
    qp::ClosedEnd(p, qp::kBodyBelowOrigin, closed);
    for (int k = 0; k < 3; ++k) tips[k] = p.mouth[k] + 10.0f * p.rows[8 + k];  // the fletchings out of it
    return std::fmin(Room(closed, p.mouth, qp::kRadius), Room(p.mouth, tips, 2.0f));
}

void TestSaddle() {
    const qp::Settings s;
    for (const float lean : {-10.0f, 0.0f, 10.0f, 25.0f}) {
        for (const float twist : {-15.0f, 0.0f, 15.0f}) {
            char name[128];
            std::snprintf(name, sizeof(name), "saddle: the lower back clears it (lean %.0f, turn %.0f): %.1f cm",
                          lean, twist, RoomInSaddle(s, lean, twist));
            Check(name, RoomInSaddle(s, lean, twist) > 0.0f);
        }
    }
    // The lowest point over the hip joint (the log's number in the saddle).
    {
        const float hips[3] = {0, 0, 0};
        float j[16];
        SpineJoint(hips, j);
        qp::Axes a;
        qp::SnapAxes(j, kForward, kLeft, kUp, qp::kSnapLeast, &a);
        qp::Frame f;
        qp::JointFrame(j, a, &f);
        qp::Place p;
        qp::Plan(f, qp::Worn(s, true), 17.0f, qp::Own(), &p);
        Check("saddle: its lowest point 8.5 cm over the hip joint", Near(qp::LowestOver(p, kUp, hips), 14.0f - qp::kRadius, 0.01f));
        const float none[3] = {0, 0, 0};
        Check("saddle: no up, no height", std::isnan(qp::LowestOver(p, none, hips)));
    }
    // What clipped: the game's own place (its origin 24 behind the hips, 6 right, 4 down, hanging
    // up its Z from there, its body below), and the mod's mouth on the belt's spot swung by the
    // chest in the 08:38 ride (30 cm to his left; bout logs of 2026-12-16).
    {
        const float origin[3] = {-24, -6, -4}, z[3] = {0.23f, 0.0f, 0.97f};
        float closed[3], mouth[3];
        for (int k = 0; k < 3; ++k) {
            closed[k] = origin[k] - qp::kBodyBelowOrigin * z[k];
            mouth[k] = origin[k] + 17.0f * z[k];
        }
        Check("saddle: the game's own hanging place clips it", Room(closed, mouth, qp::kRadius) < 0.0f);
        const float swungMouth[3] = {-20, 35, 0};
        for (int k = 0; k < 3; ++k) {
            closed[k] = swungMouth[k] - (17.0f + qp::kBodyBelowOrigin) * z[k];
        }
        Check("saddle: the mouth on the swung belt spot clips it", Room(closed, swungMouth, qp::kRadius) < 0.0f);
    }
    // A 30 deg rise drops its closed end into the rear arch: the default is level for that.
    qp::Settings steep;
    steep.saddleTurn[0] = 30.0f;
    Check("saddle: a 30 deg rise would reach the rear arch", RoomInSaddle(steep, -10.0f) < 0.0f);
}

}  // namespace

int main() {
    TestParse();
    TestSnap();
    TestPlan();
    TestLocal();
    TestQuaternion();
    TestWatch();
    TestWaitingArrow();
    TestOnFoot();
    TestOnHim();
    TestJointLike();
    TestGrabHandle();
    TestSaddle();
    std::printf("quiver_place_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures == 0 ? 0 : 1;
}
