// Offline checks for Jin's hands in the seal stance (SignPose.h): the shape table, its mirroring,
// the snaps and the palms. Run:
//   build\bin\sign_pose_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/SignPose.h"

using namespace tsv;
using namespace tsv::signpose;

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

bool Near(float a, float b, float within) { return std::fabs(a - b) <= within; }

bool SameBends(Shape a, Shape b) {
    return std::memcmp(kBends[static_cast<int>(a)], kBends[static_cast<int>(b)],
                       sizeof(kBends[0])) == 0;
}

void Shapes() {
    // Every joint within the hand's reach (FingerPose.h).
    bool within = true;
    for (int s = 0; s < kShapes; ++s) {
        for (int f = 0; f < fingers::kFingers; ++f) {
            const int kind = f == fingers::kThumb ? 1 : 0;
            for (int k = 0; k < 3; ++k) {
                const float rad = kBends[s][f][k] * fingers::kDegree;
                within = within && rad <= fingers::kMostBend[kind][k] + 1.0e-4f &&
                         rad >= -fingers::kMostBack[kind][k] - 1.0e-4f;
            }
        }
    }
    Check("every shape within kMostBend and kMostBack", within);
    // Every shape its own.
    bool distinct = true;
    for (int a = 0; a < kShapes; ++a) {
        for (int b = a + 1; b < kShapes; ++b) {
            distinct = distinct && !SameBends(static_cast<Shape>(a), static_cast<Shape>(b));
        }
    }
    Check("no two shapes alike", distinct);
    for (int s = 0; s < kShapes; ++s) {
        Check("each shape has a name", std::strcmp(ShapeName(static_cast<Shape>(s)), "?") != 0);
    }
}

void Table() {
    // The stance: both clasped.
    const Pair stance = ShapesFor(0, 0);
    Check("the stance clasps both hands",
          stance.left == Shape::Clasp && stance.right == Shape::Clasp);
    // The single-hand signs: the moving hand's shape is its own; the other a wall.
    const Pair ghost = ShapesFor(0, 1), chi = ShapesFor(1, 0), kemuri = ShapesFor(0, -1),
               guide = ShapesFor(-1, 0);
    Check("Ghost Host (R+90): right blade, left wall",
          ghost.right == Shape::Blade && ghost.left == Shape::Wall);
    Check("Chi-Homura (L+90): left ring, right wall",
          chi.left == Shape::Ring && chi.right == Shape::Wall);
    Check("Kemuri (R-90): right veil, left wall",
          kemuri.right == Shape::Veil && kemuri.left == Shape::Wall);
    Check("the guide (L-90): left lantern, right wall",
          guide.left == Shape::Lantern && guide.right == Shape::Wall);
    const Shape moving[4] = {ghost.right, chi.left, kemuri.right, guide.left};
    bool own = true;
    for (int a = 0; a < 4; ++a) {
        for (int b = a + 1; b < 4; ++b) own = own && moving[a] != moving[b];
        own = own && moving[a] != Shape::Wall && moving[a] != Shape::Clasp;
    }
    Check("the four single-hand signs each have their own shape", own);
    // The both-hand signs: the same shape on both hands (mirror images of each other).
    const Pair fury = ShapesFor(-1, -1), gen = ShapesFor(1, 1), dog = ShapesFor(-1, 1),
               dogMirror = ShapesFor(1, -1);
    Check("Hachiman's first (L-90R-90): both fang",
          fury.left == Shape::Fang && fury.right == Shape::Fang);
    Check("Genjutsu / Hachiman's second (L+90R+90): both hook",
          gen.left == Shape::Hook && gen.right == Shape::Hook);
    Check("the Spirit Dog (L-90R+90): both muzzle",
          dog.left == Shape::Muzzle && dog.right == Shape::Muzzle);
    Check("the Spirit Dog's mirror (L+90R-90): both muzzle",
          dogMirror.left == Shape::Muzzle && dogMirror.right == Shape::Muzzle);
    Check("the three both-hand shapes differ",
          fury.left != gen.left && gen.left != dog.left && fury.left != dog.left);
    // Mirroring: whenever both hands tip the same way, or one forward and one back, the hands
    // match; and swapping the hands (l, r) -> (r, l) never changes a both-hand sign's shapes.
    for (int l = -1; l <= 1; ++l) {
        for (int r = -1; r <= 1; ++r) {
            const Pair p = ShapesFor(l, r), q = ShapesFor(r, l);
            if (l != 0 && r != 0) {
                Check("a both-hand sign: one shape on both hands", p.left == p.right);
                Check("a both-hand sign: mirrored hands, the same shapes",
                      p.left == q.right && p.right == q.left);
            }
            if ((l == 0) != (r == 0)) {
                Check("a single-hand sign: the still hand is a wall",
                      (l == 0 ? p.left : p.right) == Shape::Wall);
            }
        }
    }
    // Out-of-range states are clamped.
    Check("states clamp", ShapesFor(5, -7).left == ShapesFor(1, -1).left);
}

void States() {
    Check("0 is upright", StateOf(0.0f) == 0);
    Check("44 is upright", StateOf(44.0f) == 0);
    Check("45 is forward", StateOf(45.0f) == 1);
    Check("90 is forward", StateOf(90.0f) == 1);
    Check("-90 is back", StateOf(-90.0f) == -1);
    Check("180 is upright (turned round)", StateOf(180.0f) == 0);
    Check("NAN is upright", StateOf(std::nanf("")) == 0);
}

void Snaps() {
    Snap snap;
    snap.Reset();
    float v = 0.0f, last = 0.0f;
    bool monotonic = true;
    for (int i = 0; i < 8; ++i) {
        v = snap.Update(90.0f, 0.01f);
        monotonic = monotonic && v >= last;
        last = v;
    }
    Check("the snap reaches 90 in 80 ms", Near(v, 90.0f, 0.01f));
    Check("the snap rises steadily", monotonic);
    snap.Reset();
    const float early = snap.Update(90.0f, 0.02f);
    Check("the snap is eased (slow at first)", early > 0.0f && early < 90.0f * 0.25f);
    // A new target mid-way starts from where it is: no jump.
    snap.Reset();
    snap.Update(90.0f, 0.04f);
    const float mid = snap.value();
    const float after = snap.Update(-90.0f, 0.0f);
    Check("a new target starts from where it was", Near(after, mid, 0.01f));

    Palms palms;
    const int none[2] = {0, 0}, right[2] = {0, 1};
    PalmsOut out = palms.Update(true, true, none, 90.0f, 0.04f);
    Check("palms fade in", out.active && out.weight > 0.0f && out.weight < 1.0f);
    out = palms.Update(true, true, none, 90.0f, 0.05f);
    Check("palms fully held after 80 ms", Near(out.weight, 1.0f, 1.0e-5f));
    out = palms.Update(true, true, right, 90.0f, 0.1f);
    Check("the right palm snaps to +90", Near(out.shown[1], 90.0f, 0.01f) && out.state[1] == 1);
    Check("the left palm stays", Near(out.shown[0], 0.0f, 0.01f) && out.state[0] == 0);
    out = palms.Update(false, true, right, 90.0f, 0.1f);
    Check("palms let go when the stance ends", !out.active);
    out = palms.Update(true, false, right, 90.0f, 0.1f);
    Check("poses off: nothing held", !out.active);

    Fingers hand;
    float bends[fingers::kFingers][3];
    float w = hand.Update(true, Shape::Clasp, 0.1f, bends);
    Check("fingers: the clasp at once on entry", Near(w, 1.0f, 1.0e-5f) &&
                                                   Near(bends[0][0], kBends[0][0][0], 1.0e-4f));
    hand.Update(true, Shape::Blade, 0.04f, bends);
    const float half = bends[2][0];
    Check("fingers: a change is eased",
          half > kBends[0][2][0] && half < kBends[static_cast<int>(Shape::Blade)][2][0]);
    hand.Update(true, Shape::Blade, 0.05f, bends);
    Check("fingers: the blade after 80 ms",
          Near(bends[2][0], kBends[static_cast<int>(Shape::Blade)][2][0], 1.0e-3f));
    w = hand.Update(false, Shape::Blade, 0.1f, bends);
    Check("fingers: out after the stance", !(w > 0.0f));
}

// q for a turn of `degrees` about an axis.
void AxisQ(float x, float y, float z, float degrees, float q[4]) {
    const float n = std::sqrt(x * x + y * y + z * z);
    const float h = 0.5f * degrees / handsigns::kDegrees;
    q[0] = x / n * std::sin(h);
    q[1] = y / n * std::sin(h);
    q[2] = z / n * std::sin(h);
    q[3] = std::cos(h);
}

void PalmMath() {
    float q0[4];
    AxisQ(0.3f, 1.0f, -0.2f, 40.0f, q0);  // some baseline
    // The controller tipped 70 deg forward with a sloppy 20 deg swing.
    float tip[4], swing[4], d[4], q[4];
    AxisQ(1.0f, 0.0f, 0.0f, -70.0f, tip);  // + angle is a negative twist
    AxisQ(0.0f, 0.6f, 0.8f, 20.0f, swing);
    handsigns::Multiply(swing, tip, d);
    handsigns::Multiply(q0, d, q);
    float angle = 0.0f, off = 0.0f;
    handsigns::Angle(q0, q, &angle, &off);
    Check("the controller reads about 70 forward", angle > 55.0f && angle < 85.0f && off > 10.0f);
    float held[4];
    Check("a palm is made", Palm(q0, q, 90.0f, 1.0f, held));
    handsigns::Angle(q0, held, &angle, &off);
    Check("held: exactly +90 from the baseline", Near(angle, 90.0f, 0.05f));
    Check("held: no swing", off < 0.2f);
    Palm(q0, q, -90.0f, 1.0f, held);
    handsigns::Angle(q0, held, &angle, &off);
    Check("held: exactly -90", Near(angle, -90.0f, 0.05f) && off < 0.2f);
    Palm(q0, q, 0.0f, 1.0f, held);
    float dot = 0.0f;
    for (int i = 0; i < 4; ++i) dot += held[i] * q0[i];
    Check("held at 0: the baseline itself", std::fabs(dot) > 0.99999f);
    Palm(q0, q, 90.0f, 0.0f, held);
    dot = 0.0f;
    for (int i = 0; i < 4; ++i) dot += held[i] * q[i];
    Check("weight 0: the controller's own", std::fabs(dot) > 0.99999f);
    Palm(q0, q, 90.0f, 0.5f, held);
    handsigns::Angle(q0, held, &angle, &off);
    Check("weight 0.5: between", angle > 70.0f - 15.0f && angle < 90.0f);
    const float bad[4] = {0, 0, 0, 0};
    Check("no baseline: no palm", !Palm(bad, q, 90.0f, 1.0f, held));
    // The left hand's and the right's: the same math, so a tip forward on each is the same
    // turn in its own frame (mirror images in the world, the palms still together).
    float l0[4], r0[4], lq[4], rq[4], lh[4], rh[4], la, ra, ls, rs;
    AxisQ(0.0f, 1.0f, 0.0f, 90.0f, l0);
    AxisQ(0.0f, 1.0f, 0.0f, -90.0f, r0);
    std::memcpy(lq, l0, sizeof(lq));
    std::memcpy(rq, r0, sizeof(rq));
    Palm(l0, lq, 90.0f, 1.0f, lh);
    Palm(r0, rq, 90.0f, 1.0f, rh);
    handsigns::Angle(l0, lh, &la, &ls);
    handsigns::Angle(r0, rh, &ra, &rs);
    Check("both hands tip the same in their own frames", Near(la, ra, 0.05f) && Near(la, 90.0f, 0.05f));
}

void Config() {
    using handsigns::Parse;
    Check("poses default on", Parse(true, "spell a R+90\n").poses);
    Check("poses off", !Parse(true, "spell a R+90\nposes off\n").poses);
    Check("poses on", Parse(true, "spell a R+90\nposes on\n").poses);
    Check("poses other: not understood", Parse(true, "spell a R+90\nposes maybe\n").badLines == 1);
    Check("character poses by default", Parse(true, "spell a R+90\n").characterPoses);
    const handsigns::Config classic = Parse(true, "spell a R+90\nposes classic\n");
    Check("poses classic: poses, without the character ones",
          classic.poses && !classic.characterPoses && classic.badLines == 0);
    const handsigns::Config back = Parse(true, "spell a R+90\nposes classic\nposes on\n");
    Check("poses on after classic: the character poses again", back.poses && back.characterPoses);
    Check("the beta table still reads clean", Parse(true, handsigns::kBetaTable).badLines == 0);
}

// The character poses (2026-12-18): clap, neutral, out, in, the one-hand seal.
void Character() {
    // The 12-11 shapes are not character poses; the five new ones are.
    for (int s = 0; s < kShapes; ++s) {
        const bool fresh = s >= static_cast<int>(Shape::Gassho);
        Check("IsCharacter: the 12-18 shapes only", IsCharacter(static_cast<Shape>(s)) == fresh);
    }
    Check("the 12-11 shapes keep their numbers", static_cast<int>(Shape::Muzzle) == 8 &&
                                                     static_cast<int>(Shape::Gassho) == 9);
    // Characterful: each new shape far from every other (some joint at least 15 deg apart).
    bool far = true;
    for (int a = static_cast<int>(Shape::Gassho); a < kShapes; ++a) {
        for (int b = 0; b < kShapes; ++b) {
            if (a == b) continue;
            float most = 0.0f;
            for (int f = 0; f < fingers::kFingers; ++f) {
                for (int k = 0; k < 3; ++k) most = std::fmax(most, std::fabs(kBends[a][f][k] - kBends[b][f][k]));
            }
            if (most < 15.0f) {
                far = false;
                std::printf("  %s and %s are too alike (%.0f deg)\n", ShapeName(static_cast<Shape>(a)),
                            ShapeName(static_cast<Shape>(b)), most);
            }
        }
    }
    Check("each character pose differs from every shape by 15 deg somewhere", far);
    // Their silhouettes: the clap pressed flat with the fingers arched back, neutral's index up
    // out of interlaced fingers, out's thumb stretched back, in's every joint curled.
    const float(&gassho)[fingers::kFingers][3] = kBends[static_cast<int>(Shape::Gassho)];
    const float(&spire)[fingers::kFingers][3] = kBends[static_cast<int>(Shape::Spire)];
    const float(&wing)[fingers::kFingers][3] = kBends[static_cast<int>(Shape::Wing)];
    const float(&talon)[fingers::kFingers][3] = kBends[static_cast<int>(Shape::Talon)];
    const float(&candle)[fingers::kFingers][3] = kBends[static_cast<int>(Shape::Candle)];
    Check("gassho: the fingers arched back, the thumb across",
          gassho[0][0] < 0.0f && gassho[1][0] < 0.0f && gassho[fingers::kThumb][0] >= 20.0f);
    Check("spire: the index straight, the rest wrapped",
          spire[0][0] == 0.0f && spire[1][0] >= 45.0f && spire[3][0] >= 45.0f);
    Check("wing: fanned (each finger curled more than the last), the thumb back",
          wing[0][0] < wing[1][0] && wing[1][0] < wing[2][0] && wing[2][0] < wing[3][0] &&
              wing[fingers::kThumb][0] < 0.0f);
    bool claw = true;
    for (int f = 0; f < fingers::kThumb; ++f) {
        for (int k = 0; k < 3; ++k) claw = claw && talon[f][k] >= 30.0f && talon[f][k] <= 65.0f;
    }
    Check("talon: every finger joint half curled", claw);
    Check("candle: the index out of the fist", candle[0][0] == 0.0f && candle[1][1] >= 85.0f &&
                                                   candle[2][1] >= 85.0f && candle[3][1] >= 85.0f);

    // The clap: forming and its beat GASSHO, then SPIRE; the 12-11 signs unchanged; tips per hand.
    ClapView v;
    v.forming = true;
    Pair p = StanceShapes(v, false, true);
    Check("the clap forming: gassho", p.left == Shape::Gassho && p.right == Shape::Gassho);
    v.forming = false;
    v.stance = true;
    p = StanceShapes(v, true, true);
    Check("the clap's beat: gassho", p.left == Shape::Gassho && p.right == Shape::Gassho);
    p = StanceShapes(v, false, true);
    Check("neutral: spire", p.left == Shape::Spire && p.right == Shape::Spire);
    for (int l = -1; l <= 1; ++l) {
        for (int r = -1; r <= 1; ++r) {
            if (l == 0 && r == 0) continue;
            ClapView sign = v;
            sign.state[0] = l;
            sign.state[1] = r;
            const Pair a = StanceShapes(sign, false, true), b = ShapesFor(l, r);
            Check("forward and back: the 12-11 shapes", a.left == b.left && a.right == b.right);
        }
    }
    ClapView tip = v;
    tip.tip[0] = tip.tip[1] = 1;
    p = StanceShapes(tip, false, true);
    Check("out: both wing", p.left == Shape::Wing && p.right == Shape::Wing);
    tip.tip[0] = tip.tip[1] = -1;
    p = StanceShapes(tip, true, true);
    Check("in: both talon (over the beat)", p.left == Shape::Talon && p.right == Shape::Talon);
    tip.tip[0] = 1;
    tip.tip[1] = 0;
    p = StanceShapes(tip, false, true);
    Check("one hand out: that hand wing, the other spire", p.left == Shape::Wing && p.right == Shape::Spire);
    Check("the clap's four shapes all differ",
          Shape::Gassho != Shape::Spire && !SameBends(Shape::Wing, Shape::Talon) &&
              !SameBends(Shape::Gassho, Shape::Wall) && !SameBends(Shape::Spire, Shape::Clasp));
    // Classic: exactly the 12-11 table, whatever the tips and the beat.
    bool same = true;
    for (int l = -1; l <= 1; ++l) {
        for (int r = -1; r <= 1; ++r) {
            for (int t = -1; t <= 1; ++t) {
                ClapView c = v;
                c.state[0] = l;
                c.state[1] = r;
                c.tip[0] = c.tip[1] = t;
                const Pair a = StanceShapes(c, true, false), b = ShapesFor(l, r);
                same = same && a.left == b.left && a.right == b.right;
            }
        }
    }
    Check("classic: the 12-11 shapes only", same);

    // The beat over time.
    ClapPoses clap;
    ClapView now;
    ClapPoses::Out o = clap.Update(now, true, 0.01f);
    Check("no clap: not active", !o.active);
    now.forming = true;
    o = clap.Update(now, true, 0.1f);
    Check("forming: active, gassho", o.active && o.pair.left == Shape::Gassho);
    o = clap.Update(now, false, 0.1f);
    Check("forming, classic: not active (as on 12-11)", !o.active);
    now.forming = false;
    now.stance = true;
    o = clap.Update(now, true, 0.1f);
    Check("the stance's first 0.1 s: gassho", o.active && o.pair.left == Shape::Gassho);
    o = clap.Update(now, true, 0.2f);
    Check("0.3 s: still gassho", o.pair.right == Shape::Gassho);
    o = clap.Update(now, true, 0.1f);
    Check("after the beat: spire", o.pair.left == Shape::Spire && o.pair.right == Shape::Spire);
    clap.Update(ClapView(), true, 0.1f);
    o = clap.Update(now, true, 0.05f);
    Check("a new stance: the beat again", o.pair.left == Shape::Gassho);
    now.chain = 1;
    o = clap.Update(now, true, 0.01f);
    Check("back upright after a sign: spire, not gassho", o.pair.left == Shape::Spire);
    o = clap.Update(now, true, std::nanf(""));
    Check("a NAN frame: no harm", o.active && o.pair.left == Shape::Spire);

    // The one-hand seal.
    Check("seal: forward blade", SealShape(onehandseal::Tip::Forward) == Shape::Blade);
    Check("seal: back veil", SealShape(onehandseal::Tip::Back) == Shape::Veil);
    Check("seal: out wing", SealShape(onehandseal::Tip::Out) == Shape::Wing);
    Check("seal: in talon", SealShape(onehandseal::Tip::In) == Shape::Talon);
    Check("seal: held candle", SealShape(onehandseal::Tip::None) == Shape::Candle);
    SealPoses seal;
    SealView sv;
    SealPoses::Out so = seal.Update(sv, true);
    Check("no seal: neither hand", !so.active[0] && !so.active[1]);
    sv.seal = true;
    sv.side = 1;
    so = seal.Update(sv, true);
    Check("the right hand's seal: the right only, candle",
          so.active[1] && !so.active[0] && so.shape[1] == Shape::Candle);
    sv.fwd = 88.0f;
    so = seal.Update(sv, true);
    Check("tipped forward: blade", so.shape[1] == Shape::Blade);
    sv.fwd = 50.0f;  // on the way back: neither a tip nor upright
    so = seal.Update(sv, true);
    Check("between: kept", so.shape[1] == Shape::Blade);
    sv.fwd = 10.0f;
    so = seal.Update(sv, true);
    Check("upright again: candle", so.shape[1] == Shape::Candle);
    sv.fwd = 0.0f;
    sv.sideDeg = 90.0f;  // the right hand's fingertips to the player's right: out
    so = seal.Update(sv, true);
    Check("right hand to the right: out, wing", so.shape[1] == Shape::Wing);
    sv.sideDeg = -90.0f;
    so = seal.Update(sv, true);
    Check("right hand to the left: in, talon", so.shape[1] == Shape::Talon);
    sv.side = 0;
    sv.sideDeg = -90.0f;  // the left hand to the player's left: out
    so = seal.Update(sv, true);
    Check("left hand to the left: out, wing", so.active[0] && !so.active[1] && so.shape[0] == Shape::Wing);
    sv.sideDeg = 90.0f;
    so = seal.Update(sv, true);
    Check("left hand to the right: in, talon", so.shape[0] == Shape::Talon);
    sv.fist = true;
    sv.side = 1;
    sv.sideDeg = 0.0f;
    so = seal.Update(sv, true);
    Check("the fist seal: both hands, candle", so.active[0] && so.active[1] &&
                                                 so.shape[0] == Shape::Candle && so.shape[1] == Shape::Candle);
    sv.fwd = -90.0f;
    so = seal.Update(sv, true);
    Check("the fist seal back: both veil", so.shape[0] == Shape::Veil && so.shape[1] == Shape::Veil);
    so = seal.Update(sv, false);
    Check("classic: no seal poses", !so.active[0] && !so.active[1]);
    sv.fwd = 50.0f;
    so = seal.Update(sv, true);
    Check("classic forgets the tip: candle between", so.shape[1] == Shape::Candle);
    sv.seal = false;
    so = seal.Update(sv, true);
    Check("the seal over: neither hand", !so.active[0] && !so.active[1]);
    sv.seal = true;
    sv.side = 2;
    so = seal.Update(sv, true);
    Check("a bad side: neither hand", !so.active[0] && !so.active[1]);
    sv.fwd = std::nanf("");
    sv.side = 0;
    so = seal.Update(sv, true);
    Check("NAN: candle", so.active[0] && so.shape[0] == Shape::Candle);
    const Shape oneHand[5] = {Shape::Candle, Shape::Blade, Shape::Veil, Shape::Wing, Shape::Talon};
    bool apart = true;
    for (int a = 0; a < 5; ++a) {
        for (int b = a + 1; b < 5; ++b) apart = apart && !SameBends(oneHand[a], oneHand[b]);
    }
    Check("the one-hand seal's five shapes all differ", apart);

    // The first time each.
    FirstSeen seen;
    Check("first: said", seen.Note(Shape::Wing));
    Check("second: not", !seen.Note(Shape::Wing));
    Check("another: said", seen.Note(Shape::Talon));
    Check("out of range: not", !seen.Note(Shape::Count));

    // The palms let go to the controllers while a tip is wanted.
    Palms palms;
    const int none[2] = {0, 0};
    const bool let[2] = {true, false};
    PalmsOut out = palms.Update(true, true, none, 90.0f, 0.1f);
    Check("no release: hold is the weight", Near(out.hold[0], out.weight, 1.0e-6f) &&
                                              Near(out.hold[1], out.weight, 1.0e-6f));
    out = palms.Update(true, true, none, 90.0f, 0.04f, let);
    Check("release: easing", out.hold[0] > 0.0f && out.hold[0] < out.weight);
    out = palms.Update(true, true, none, 90.0f, 0.05f, let);
    Check("released after 80 ms: the left free, the right held",
          Near(out.hold[0], 0.0f, 1.0e-6f) && Near(out.hold[1], 1.0f, 1.0e-6f) && out.active);
    out = palms.Update(true, true, none, 90.0f, 0.1f);
    Check("held again after", Near(out.hold[0], 1.0f, 1.0e-6f));
}

}  // namespace

int main() {
    Shapes();
    Table();
    States();
    Snaps();
    PalmMath();
    Config();
    Character();
    std::printf("sign_pose_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
