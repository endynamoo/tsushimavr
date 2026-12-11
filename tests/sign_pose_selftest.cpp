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
    Check("the beta table still reads clean", Parse(true, handsigns::kBetaTable).badLines == 0);
}

}  // namespace

int main() {
    Shapes();
    Table();
    States();
    Snaps();
    PalmMath();
    Config();
    std::printf("sign_pose_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
