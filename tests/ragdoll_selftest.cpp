// Offline checks for the ragdoll's core (src/game/Ragdoll.h, src/game/RagdollRig.h,
// docs/RAGDOLL.md phase B2, 2026-12-07):
// 1. The maths: rotations, bases, angles, segment distances, blends.
// 2. Init: the pose comes back exactly; velocities from the pose before; bad poses refused.
// 3. Full drives and the root drive hold a standing pose.
// 4. A limp body dropped from 1 m settles on the ground without exploding, its energy never
//    grows and falls to rest, its joints stay together and inside their limits, and it sleeps.
// 5. Random hits for 2 s: the knees and elbows never bend backwards; cones and twists hold.
// 6. A killing blow at the chest topples the body backwards (forwards from behind), harder blows
//    throw it further, and the cap holds; a blow at the head turns it the right way.
// 7. Stable at 1/45 to 1/144 s and through a 0.25 s hitch; the same everywhere it should be.
// 8. A 20 degree slope, a step in a height field, a ground callback.
// 9. Deterministic to the bit; a pause (dt 0) changes nothing; sleep and wake.
// 10. The rigs: Jin's map, the unmapped enemy rigs, mapping by hash, and the reader from the pose
//     hook's buffers (model x world, cm to m).
// 11. Self-collision: a forearm thrown across the body stays outside the trunk.
// 12. The time per body at 8 substeps (printed).

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "game/Ragdoll.h"
#include "game/RagdollRig.h"

using namespace tsv::ragdoll;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }
bool NearV(Vec3 a, Vec3 b, float tolerance) { return Length(a - b) <= tolerance; }
bool SameRot(Quat a, Quat b, float tolerance = 1e-4f) { return 1.0f - std::fabs(QDot(a, b)) <= tolerance; }

// A man standing at the origin, facing +X (left is +Y), in metres. Each joint has its own odd
// rotation: the solver must not care how a rig's bone axes point.
Pose Standing() {
    const Vec3 at[kRoles] = {
        V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
        V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
        V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
        V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f), V3(0.01f, -0.09f, 0.52f),
        V3(0, -0.09f, 0.09f)};
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r];
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

// The pose turned by `q` about `pivot`, then moved by `move`.
Pose Moved(const Pose& in, Quat q, Vec3 pivot, Vec3 move) {
    Pose p = in;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = pivot + Rotate(q, in.bone[r].p - pivot) + move;
        p.bone[r].q = Normalized(q * in.bone[r].q);
    }
    return p;
}

Config Limp() {
    Config c;
    c.limp = 0.0f;  // no drives from the start
    return c;
}

// The worst limit overshoot now (degrees), over every joint.
float LimitOvershoot(const Ragdoll& r) {
    float worst = 0.0f;
    for (int i = 1; i < kBodies; ++i) {
        const BodyDef& d = kBodyDefs[i];
        float over = 0.0f;
        if (d.kind == Kind::Hinge) {
            const float a = r.JointAngle(i);
            over = a < d.hingeMin ? d.hingeMin - a : (a > d.hingeMax ? a - d.hingeMax : 0.0f);
        } else {
            const float a = r.JointAngle(i);
            const float t = r.JointTwist(i);
            over = a > d.cone ? a - d.cone : 0.0f;
            const float to = t < d.twistMin ? d.twistMin - t : (t > d.twistMax ? t - d.twistMax : 0.0f);
            if (to > over) over = to;
        }
        if (over > worst) worst = over;
    }
    return worst;
}

float MostSpeed(const Ragdoll& r) {
    float m = 0.0f;
    for (int i = 0; i < kBodies; ++i) {
        const float s = Length(r.body(i).v);
        if (s > m) m = s;
    }
    return m;
}

// The lowest point of any capsule above the plane z = 0 (negative: inside it).
float Lowest(const Ragdoll& r) {
    float low = 1e9f;
    for (int i = 0; i < kBodies; ++i) {
        Vec3 a, b;
        r.Capsule(i, &a, &b);
        const float z = (a.z < b.z ? a.z : b.z) - r.body(i).radius;
        if (z < low) low = z;
    }
    return low;
}

Vec3 RolePlace(const Ragdoll& r, Role role) {
    Pose p;
    r.GetPose(&p);
    return p.bone[role].p;
}

void TestMaths() {
    const Quat q = AxisAngle(V3(1, 2, 3), 1.1f);
    const Vec3 v = V3(0.3f, -2.0f, 5.0f);
    Check("maths: rotate, unrotate", NearV(Unrotate(q, Rotate(q, v)), v, 1e-5f));
    Check("maths: rotation vector", NearV(RotationVector(q), Unit(V3(1, 2, 3)) * 1.1f, 1e-5f));
    Check("maths: rotation vector, identity", NearV(RotationVector(Quat{}), Vec3{}, 1e-7f));
    const Vec3 X = Rotate(q, V3(1, 0, 0)), Y = Rotate(q, V3(0, 1, 0)), Z = Rotate(q, V3(0, 0, 1));
    Check("maths: from basis", SameRot(FromBasis(X, Y, Z), q, 1e-6f));
    const Quat flip = AxisAngle(V3(0, 1, 0), kPi);
    Check("maths: from basis, 180 deg", SameRot(FromBasis(Rotate(flip, V3(1, 0, 0)), Rotate(flip, V3(0, 1, 0)),
                                                          Rotate(flip, V3(0, 0, 1))),
                                                flip, 1e-6f));
    Check("maths: angle about, positive", Near(AngleAbout(V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1)), kPi / 2, 1e-5f));
    Check("maths: angle about, negative", Near(AngleAbout(V3(0, 1, 0), V3(1, 0, 0), V3(0, 0, 1)), -kPi / 2, 1e-5f));
    float s, t;
    ClosestSegments(V3(0, 0, 0), V3(2, 0, 0), V3(1, -1, 1), V3(1, 1, 1), &s, &t);
    Check("maths: closest segments, crossing", Near(s, 0.5f, 1e-5f) && Near(t, 0.5f, 1e-5f));
    ClosestSegments(V3(0, 0, 0), V3(1, 0, 0), V3(3, 0, 0), V3(4, 0, 0), &s, &t);
    Check("maths: closest segments, in line", Near(s, 1.0f, 1e-5f) && Near(t, 0.0f, 1e-5f));
    ClosestSegments(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), V3(1, 1, 0), &s, &t);
    Check("maths: closest segments, parallel", Near(Length(V3(s, 0, 0) - V3(t, 1, 0)), 1.0f, 1e-5f));
    Check("maths: nlerp ends", SameRot(Nlerp(Quat{}, q, 0.0f), Quat{}) && SameRot(Nlerp(Quat{}, q, 1.0f), q));
    Check("maths: nlerp takes the short way",
          SameRot(Nlerp(Quat{}, Quat{-q.w, -q.x, -q.y, -q.z}, 0.5f), Nlerp(Quat{}, q, 0.5f)));
    int sum = 0;
    for (const BodyDef& d : kBodyDefs) sum += static_cast<int>(d.share * 1000.0f + 0.5f);
    Check("bodies: the mass shares add to 99%", sum == 990);
    for (int i = 1; i < kBodies; ++i) Check("bodies: parents come first", kBodyDefs[i].parent < i);
}

void TestBlend() {
    Check("blend: 0 at the start", BlendWeight(0.0f, 120.0f) == 0.0f);
    Check("blend: 1 at the end and after", BlendWeight(0.12f, 120.0f) == 1.0f && BlendWeight(5.0f, 120.0f) == 1.0f);
    Check("blend: a half at half way", Near(BlendWeight(0.06f, 120.0f), 0.5f, 1e-5f));
    Check("blend: 0 ms is the ragdoll at once", BlendWeight(0.0f, 0.0f) == 1.0f);
    float last = -1.0f;
    bool rising = true;
    for (int i = 0; i <= 100; ++i) {
        const float w = BlendWeight(i * 0.002f, 150.0f);
        if (w < last) rising = false;
        last = w;
    }
    Check("blend: never falls", rising);
    const Pose a = Standing();
    const Pose b = Moved(a, AxisAngle(V3(0, 0, 1), 0.5f), V3(0, 0, 0), V3(1, 0, 0));
    Pose o;
    BlendPose(a, b, 0.0f, &o);
    Check("blend: w 0 is the animation", NearV(o.bone[kChest].p, a.bone[kChest].p, 1e-6f) &&
                                             SameRot(o.bone[kChest].q, a.bone[kChest].q));
    BlendPose(a, b, 1.0f, &o);
    Check("blend: w 1 is the ragdoll", NearV(o.bone[kChest].p, b.bone[kChest].p, 1e-6f) &&
                                           SameRot(o.bone[kChest].q, b.bone[kChest].q));
    BlendPose(a, b, 0.5f, &o);
    Check("blend: half way", NearV(o.bone[kPelvis].p, (a.bone[kPelvis].p + b.bone[kPelvis].p) * 0.5f, 1e-5f) &&
                                 o.valid == kAllRoles);
    Pose part = b;
    part.valid = 1u << kPelvis;
    BlendPose(a, part, 1.0f, &o);
    Check("blend: a role only the animation has is kept",
          o.valid == kAllRoles && NearV(o.bone[kHandL].p, a.bone[kHandL].p, 1e-6f));
}

void TestInit() {
    const Pose s = Standing();
    Ragdoll r;
    Check("init: a standing pose", r.Init(s, nullptr, 0.0f));
    Pose out;
    r.GetPose(&out);
    float worstP = 0.0f, worstQ = 0.0f;
    for (int i = 0; i < kRoles; ++i) {
        const float dp = Length(out.bone[i].p - s.bone[i].p);
        const float dq = 1.0f - std::fabs(QDot(out.bone[i].q, s.bone[i].q));
        if (dp > worstP) worstP = dp;
        if (dq > worstQ) worstQ = dq;
    }
    Check("init: every role comes back where it was", out.valid == kAllRoles && worstP < 1e-5f && worstQ < 1e-5f);
    Check("init: the joints are closed", r.stats().jointGap == 0.0f);
    Check("init: the standing pose is inside every limit", LimitOvershoot(r) < 0.5f);
    Check("init: knees and elbows straight", Near(r.JointAngle(kBShinL), 0.0f, 3.0f) &&
                                                 Near(r.JointAngle(kBForearmR), 0.0f, 3.0f));

    Pose missing = s;
    missing.valid &= ~(1u << kShinR);
    Check("init: a missing role is refused", !r.Init(missing, nullptr, 0.0f) && !r.ready());
    Pose bad = s;
    bad.bone[kChest].p.z = NAN;
    Check("init: a NaN is refused", !r.Init(bad, nullptr, 0.0f));
    Pose notMissing = s;
    notMissing.valid &= ~(1u << kHead);
    notMissing.bone[kHead].p = V3(NAN, 0, 0);
    Check("init: the skull is needed (the head's capsule end)", !r.Init(notMissing, nullptr, 0.0f));

    // Velocities from the pose before: a slide and a turn.
    const float dt = 1.0f / 60.0f;
    const Vec3 vel = V3(0.8f, -0.3f, 0.1f);
    const Pose before = Moved(s, Quat{}, Vec3{}, vel * -dt);
    Check("init: with the pose before", r.Init(s, &before, dt));
    bool same = true;
    for (int i = 0; i < kBodies; ++i) {
        if (!NearV(r.body(i).v, vel, 1e-3f) || !NearV(r.body(i).w, Vec3{}, 1e-3f)) same = false;
    }
    Check("init: a slide gives every body its velocity", same);
    const float spin = 1.5f;
    const Pose turned = Moved(s, AxisAngle(V3(0, 0, 1), -spin * dt), V3(0, 0, 1), Vec3{});
    r.Init(s, &turned, dt);
    bool spins = true;
    for (int i = 0; i < kBodies; ++i) {
        if (!NearV(r.body(i).w, V3(0, 0, spin), 2e-3f)) spins = false;
        // The chord, not the tangent: off by about r w^2 dt / 2 toward the axis.
        const Vec3 arm = r.body(i).x - V3(0, 0, 1);
        if (!NearV(r.body(i).v, Cross(V3(0, 0, spin), arm), 0.01f)) spins = false;
    }
    Check("init: a turn gives every body its spin and swing", spins);
    const Pose far = Moved(s, Quat{}, Vec3{}, V3(-50, 0, 0));
    r.Init(s, &far, dt);
    Check("init: a teleport is capped", MostSpeed(r) <= r.config().maxSpeed + 1e-3f);
}

void TestStand() {
    Config c;
    c.fade = false;  // a living body: the drives do not fade
    c.rootStiffness = 2e5f;
    c.rootTurnStiffness = 2e4f;
    Ragdoll r;
    const Pose s = Standing();
    r.Init(s, nullptr, 0.0f, c);
    float worstPelvis = 0.0f, worstHead = 0.0f, worstHand = 0.0f;
    for (int i = 0; i < 270; ++i) {
        r.SetTargets(s);
        r.Step(1.0f / 90.0f);
        Pose p;
        r.GetPose(&p);
        worstPelvis = std::fmax(worstPelvis, Length(p.bone[kPelvis].p - s.bone[kPelvis].p));
        worstHead = std::fmax(worstHead, Length(p.bone[kHead].p - s.bone[kHead].p));
        worstHand = std::fmax(std::fmax(worstHand, Length(p.bone[kHandL].p - s.bone[kHandL].p)),
                              Length(p.bone[kHandR].p - s.bone[kHandR].p));
    }
    std::printf("stand: 3 s held, pelvis %.1f cm, head %.1f cm, hands %.1f cm at most\n", worstPelvis * 100,
                worstHead * 100, worstHand * 100);
    Check("stand: full drives hold the pelvis", worstPelvis < 0.02f);
    Check("stand: full drives hold the head", worstHead < 0.04f);
    Check("stand: full drives hold the hands", worstHand < 0.06f);
    Check("stand: not asleep while driven", !r.asleep());

    // The drives follow a moving target: the clip bends the knees, the ragdoll follows.
    Pose crouch = s;
    const Quat bend = AxisAngle(V3(0, 1, 0), 60.0f * kDeg);  // a turn about left: the shin back
    for (Role leg : {kShinL, kShinR}) {
        const Role foot = leg == kShinL ? kFootL : kFootR;
        crouch.bone[leg].q = Normalized(bend * s.bone[leg].q);
        crouch.bone[foot].p = crouch.bone[leg].p + Rotate(bend, s.bone[foot].p - s.bone[leg].p);
        crouch.bone[foot].q = Normalized(bend * s.bone[foot].q);
    }
    for (int i = 0; i < 180; ++i) {
        r.SetTargets(crouch);
        r.Step(1.0f / 90.0f);
    }
    std::printf("stand: the knees follow the clip to %.0f and %.0f deg (60 wanted)\n", r.JointAngle(kBShinL),
                r.JointAngle(kBShinR));
    Check("stand: the knees follow the clip's bend", Near(r.JointAngle(kBShinL), 60.0f, 8.0f) &&
                                                         Near(r.JointAngle(kBShinR), 60.0f, 8.0f));
}

struct DropResult {
    bool ok = true;
    float startEnergy = 0, mostEnergy = 0, endEnergy = 0, windowRise = 0;
    float lowest = 1e9f, worstGap = 0, worstLimit = 0, endSpeed = 0;
    float sleptAt = -1;
    Pose end;
};

// A limp body from `start` for `seconds` at `dt`; energy and limits each step.
DropResult Drop(const Pose& start, const Config& c, const Ground& g, float dt, float seconds,
                Vec3 hitAt = Vec3{}, Vec3 blade = Vec3{}) {
    DropResult d;
    Ragdoll r;
    if (!r.Init(start, nullptr, 0.0f, c, g)) {
        d.ok = false;
        return d;
    }
    if (Length(blade) > 0.0f) r.ApplyHit(hitAt, blade, 1.0f);
    d.startEnergy = d.mostEnergy = r.Energy();
    const int steps = static_cast<int>(seconds / dt + 0.5f);
    const int window = static_cast<int>(0.25f / dt);
    float windowMax = -1e30f, prevWindowMax = 1e30f;
    for (int i = 0; i < steps; ++i) {
        if (!r.Step(dt)) d.ok = false;
        const float e = r.Energy();
        d.mostEnergy = std::fmax(d.mostEnergy, e);
        windowMax = std::fmax(windowMax, e);
        if ((i + 1) % window == 0) {
            d.windowRise = std::fmax(d.windowRise, windowMax - prevWindowMax);
            prevWindowMax = windowMax;
            windowMax = -1e30f;
        }
        if (r.Time() > 0.05f) {
            d.worstGap = std::fmax(d.worstGap, r.stats().jointGap);
            d.worstLimit = std::fmax(d.worstLimit, LimitOvershoot(r));
        }
        if (g.kind == Ground::Kind::Plane && g.normal.z == 1.0f) d.lowest = std::fmin(d.lowest, Lowest(r));
        if (r.asleep() && d.sleptAt < 0) d.sleptAt = r.Time();
    }
    d.endEnergy = r.Energy();
    d.endSpeed = MostSpeed(r);
    r.GetPose(&d.end);
    return d;
}

void TestDrop() {
    const Pose s = Standing();
    // Lifted 1 m and tipped 25 degrees forward and 10 to the side.
    const Pose start = Moved(s, AxisAngle(V3(0.2f, 1.0f, 0.0f), 25.0f * kDeg), V3(0, 0, 1), V3(0, 0, 1.0f));
    const DropResult d = Drop(start, Limp(), Ground::Flat(0.0f), 1.0f / 90.0f, 6.0f);
    std::printf("drop: energy %.0f J -> most %.1f J above the start -> %.0f J; deepest %.1f cm; joint gap %.2f cm; "
                "limits +%.2f deg; asleep at %.2f s\n",
                d.startEnergy, d.mostEnergy - d.startEnergy, d.endEnergy, -d.lowest * 100, d.worstGap * 100,
                d.worstLimit, d.sleptAt);
    Check("drop: no failure", d.ok);
    Check("drop: the energy never grows past the start", d.mostEnergy <= d.startEnergy + 0.5f);
    Check("drop: no quarter second gains energy over the last", d.windowRise <= 0.5f);
    Check("drop: the energy falls by most of the drop", d.endEnergy < d.startEnergy - 0.8f * 85.0f * 9.81f);
    Check("drop: nothing sinks into the ground", d.lowest > -0.025f);
    Check("drop: the joints stay together", d.worstGap < 0.01f);
    Check("drop: the limits hold", d.worstLimit < 3.0f);
    Check("drop: asleep within 6 s", d.sleptAt > 0.0f && d.sleptAt < 6.0f);
    Check("drop: still at the end", d.endSpeed < 0.06f);
    Check("drop: lying down", d.end.bone[kHead].p.z < 0.4f && d.end.bone[kPelvis].p.z < 0.35f);
}

// Random hits for 2 s: the limits hold all the way.
void TestLimits() {
    Ragdoll r;
    r.Init(Moved(Standing(), Quat{}, Vec3{}, V3(0, 0, 0.5f)), nullptr, 0.0f, Limp());
    uint32_t seed = 12345;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    };
    float worstHinge = 0.0f, worstCone = 0.0f, worstTwist = 0.0f, worstKnee = 0.0f, worstGap = 0.0f;
    for (int i = 0; i < 180; ++i) {
        if (i % 6 == 0) {
            const int b = static_cast<int>(rnd() * kBodies) % kBodies;
            Vec3 a, e;
            r.Capsule(b, &a, &e);
            const Vec3 at = a + (e - a) * rnd();
            const Vec3 j = V3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * 60.0f;
            r.ApplyImpulse(at, j, b);
        }
        r.Step(1.0f / 90.0f);
        worstGap = std::fmax(worstGap, r.stats().jointGap);
        for (int c = 1; c < kBodies; ++c) {
            const BodyDef& d = kBodyDefs[c];
            if (d.kind == Kind::Hinge) {
                const float a = r.JointAngle(c);
                worstHinge = std::fmax(worstHinge, std::fmax(d.hingeMin - a, a - d.hingeMax));
                worstKnee = std::fmin(worstKnee, a);
            } else {
                worstCone = std::fmax(worstCone, r.JointAngle(c) - d.cone);
                const float t = r.JointTwist(c);
                worstTwist = std::fmax(worstTwist, std::fmax(d.twistMin - t, t - d.twistMax));
            }
        }
    }
    std::printf("limits: 30 random hits of up to 52 N s: hinges +%.2f, cones +%.2f, twists +%.2f deg over; "
                "least bend %.2f deg; joint gap %.2f cm\n",
                worstHinge, worstCone, worstTwist, worstKnee, worstGap * 100);
    Check("limits: no failure", !r.failed());
    Check("limits: knees and elbows never bend backwards (beyond -3 deg by 3)", worstKnee > -6.0f);
    Check("limits: hinges in range", worstHinge < 3.0f);
    Check("limits: cones hold", worstCone < 3.0f);
    Check("limits: twists hold", worstTwist < 3.0f);
    Check("limits: joints stay together under hits", worstGap < 0.03f);
}

struct Fall {
    Vec3 head, pelvis;
    float peakSpeed = 0.0f;
    bool ok = true;
};
// A standing man killed (the default death config) by a blade of `blade` m/s at `at`.
Fall Kill(Vec3 at, Vec3 blade, float power, float dt = 1.0f / 90.0f, float seconds = 4.0f) {
    Fall f;
    Ragdoll r;
    const Pose s = Standing();
    r.Init(s, nullptr, 0.0f, Config{}, Ground::Flat(0.0f));
    if (power > 0.0f) r.ApplyHit(at, blade, power);
    f.peakSpeed = Length(r.body(kBPelvis).v);
    const int steps = static_cast<int>(seconds / dt + 0.5f);
    for (int i = 0; i < steps; ++i) {
        r.SetTargets(s);  // the clip's pose (held still here)
        if (!r.Step(dt)) f.ok = false;
    }
    f.head = RolePlace(r, kHead);
    f.pelvis = RolePlace(r, kPelvis);
    return f;
}

void TestKill() {
    const Vec3 chest = V3(0.12f, 0, 1.38f);
    const Fall none = Kill(chest, Vec3{}, 0.0f);
    const Fall back = Kill(chest, V3(-25, 0, 0), 1.0f);
    const Fall front = Kill(V3(-0.12f, 0, 1.38f), V3(25, 0, 0), 1.0f);
    std::printf("kill: no blow: head at x %.2f z %.2f; from the front: head x %.2f z %.2f, pelvis x %.2f; "
                "from behind: head x %.2f z %.2f\n",
                none.head.x, none.head.z, back.head.x, back.head.z, back.pelvis.x, front.head.x, front.head.z);
    Check("kill: no failure", none.ok && back.ok && front.ok);
    Check("kill: a blow at the chest topples him backwards", back.head.x < -0.8f && back.head.z < 0.45f);
    Check("kill: further back than with no blow", back.head.x < none.head.x - 0.5f);
    Check("kill: a blow from behind topples him forwards", front.head.x > 0.8f && front.head.z < 0.45f);
    Check("kill: he ends lying down", back.pelvis.z < 0.35f && front.pelvis.z < 0.35f);
    const Fall soft = Kill(chest, V3(-25, 0, 0), 0.5f);
    const Fall hard = Kill(chest, V3(-25, 0, 0), 2.0f);
    std::printf("kill: power 0.5 / 1 / 2: pelvis kicked to %.2f / %.2f / %.2f m/s, head at x %.2f / %.2f / %.2f\n",
                soft.peakSpeed, back.peakSpeed, hard.peakSpeed, soft.head.x, back.head.x, hard.head.x);
    Check("kill: a harder blow kicks harder", soft.peakSpeed < back.peakSpeed && back.peakSpeed < hard.peakSpeed);
    Check("kill: a harder blow throws him further", hard.head.x < soft.head.x);
    const Fall huge = Kill(chest, V3(-1000, 0, 0), 5.0f);
    std::printf("kill: a 1000 m/s blade at power 5: pelvis %.2f m/s, head at x %.2f\n", huge.peakSpeed, huge.head.x);
    Check("kill: the cap keeps him from flying", huge.ok && huge.peakSpeed < 4.0f && huge.head.x > -4.0f);
    Check("kill: impulse capped and aimed", Near(Length(KillImpulse(V3(-1000, 0, 0), 5.0f)), HitTuning{}.most, 1e-2f) &&
                                                KillImpulse(V3(-1000, 0, 0), 5.0f).x < 0.0f);
    Check("kill: no impulse without power", Length(KillImpulse(V3(10, 0, 0), 0.0f)) == 0.0f &&
                                                Length(KillImpulse(V3(NAN, 0, 0), 1.0f)) == 0.0f);

    // A cut at the head to the left: the head moves left and turns about -X (up crossed with left).
    Ragdoll r;
    r.Init(Standing(), nullptr, 0.0f, Limp());
    const Vec3 headStart = RolePlace(r, kHead);
    r.ApplyImpulse(V3(0, 0, 1.70f), V3(0, 6, 0));
    Check("kill: a head cut picks the head", r.body(kBHead).v.y > 1.0f);
    Check("kill: a head cut turns it the right way", r.body(kBHead).w.x < -5.0f);
    for (int i = 0; i < 20; ++i) r.Step(1.0f / 90.0f);
    Check("kill: the head goes the way it was cut", RolePlace(r, kHead).y > headStart.y + 0.05f);
}

void TestTimesteps() {
    const float rates[] = {45, 60, 72, 90, 120, 144};
    float pelvisZ[6];
    int k = 0;
    for (float hz : rates) {
        const float dt = 1.0f / hz;
        DropResult d = Drop(Standing(), Config{}, Ground::Flat(0.0f), dt, 6.0f, V3(0.12f, 0, 1.38f), V3(-25, 0, 0));
        char name[96];
        std::printf("rate %3.0f Hz: energy %.0f -> %.0f J (most +%.2f); deepest %.1f cm; gap %.2f cm; limits +%.2f; "
                    "asleep at %.2f s; head x %.2f\n",
                    hz, d.startEnergy, d.endEnergy, d.mostEnergy - d.startEnergy, -d.lowest * 100, d.worstGap * 100,
                    d.worstLimit, d.sleptAt, d.end.bone[kHead].p.x);
        std::snprintf(name, sizeof(name), "rate %.0f Hz: stable (no failure, no energy gain)", hz);
        Check(name, d.ok && d.mostEnergy <= d.startEnergy + 1.0f && d.windowRise <= 1.0f);
        std::snprintf(name, sizeof(name), "rate %.0f Hz: on the ground, joints together, limits held", hz);
        Check(name, d.lowest > -0.03f && d.worstGap < 0.015f && d.worstLimit < 3.0f);
        std::snprintf(name, sizeof(name), "rate %.0f Hz: settled", hz);
        Check(name, d.endSpeed < 0.06f && d.sleptAt > 0.0f);
        std::snprintf(name, sizeof(name), "rate %.0f Hz: fell backwards", hz);
        Check(name, d.end.bone[kHead].p.x < -0.8f);
        pelvisZ[k++] = d.end.bone[kPelvis].p.z;
    }
    float lo = 1e9f, hi = -1e9f;
    for (float z : pelvisZ) {
        lo = std::fmin(lo, z);
        hi = std::fmax(hi, z);
    }
    Check("rates: the pelvis rests at the same height at every rate (2 cm)", hi - lo < 0.02f);

    // A hitch: one 0.25 s frame in the fall, then on.
    Ragdoll r;
    r.Init(Standing(), nullptr, 0.0f, Config{}, Ground::Flat(0.0f));
    r.ApplyHit(V3(0.12f, 0, 1.38f), V3(-25, 0, 0), 1.0f);
    bool ok = true;
    for (int i = 0; i < 40; ++i) ok = r.Step(1.0f / 90.0f) && ok;
    const float t = r.Time();
    ok = r.Step(0.25f) && ok;
    Check("hitch: a 0.25 s frame is cut to the most step", Near(r.Time() - t, r.config().maxStep, 1e-6f));
    for (int i = 0; i < 400; ++i) ok = r.Step(1.0f / 90.0f) && ok;
    Check("hitch: no failure, joints together, on the ground",
          ok && r.stats().jointGap < 0.015f && Lowest(r) > -0.03f && MostSpeed(r) < 0.1f);
    // Every frame a hitch: 4 fps for 6 s.
    Ragdoll slow;
    slow.Init(Standing(), nullptr, 0.0f, Config{}, Ground::Flat(0.0f));
    slow.ApplyHit(V3(0.12f, 0, 1.38f), V3(-25, 0, 0), 1.0f);
    ok = true;
    for (int i = 0; i < 24; ++i) ok = slow.Step(0.25f) && ok;
    Check("hitch: 4 fps stays sane", ok && slow.stats().jointGap < 0.02f && Lowest(slow) > -0.03f);
}

float SlopeHeight(void*, float x, float, Vec3* n) {
    *n = V3(0, 0, 1);
    return 0.0f * x;
}

void TestGrounds() {
    // A 20 degree slope rising toward +X.
    const float a = 20.0f * kDeg;
    const Ground slope = Ground::Sloped(V3(0, 0, 0), V3(-std::sin(a), 0, std::cos(a)));
    Ragdoll r;
    r.Init(Moved(Standing(), AxisAngle(V3(0, 1, 0), -80.0f * kDeg), V3(0, 0, 1), V3(0, 0, 0.6f)), nullptr, 0.0f,
           Limp(), slope);
    for (int i = 0; i < 720; ++i) r.Step(1.0f / 90.0f);
    const Vec3 rest = RolePlace(r, kPelvis);
    const bool slept = r.asleep();
    r.Wake();
    for (int i = 0; i < 180; ++i) r.Step(1.0f / 90.0f);
    const Vec3 later = RolePlace(r, kPelvis);
    float worstBelow = 0.0f;
    for (int i = 0; i < kBodies; ++i) {
        Vec3 e[2];
        r.Capsule(i, &e[0], &e[1]);
        for (const Vec3& p : e) {
            float h;
            Vec3 n;
            slope.At(p.x, p.y, &h, &n);
            worstBelow = std::fmax(worstBelow, r.body(i).radius - Dot(p - V3(p.x, p.y, h), n));
        }
    }
    std::printf("slope 20 deg: asleep %d; the pelvis slid %.2f cm in 2 s more; deepest %.1f cm\n", slept,
                Length(later - rest) * 100, worstBelow * 100);
    Check("slope: settles on 20 degrees", slept && !r.failed());
    Check("slope: stays put (friction holds)", Length(later - rest) < 0.02f);
    Check("slope: on the slope, not in it", worstBelow < 0.025f);

    // A step 30 cm high at x = 1.5 in a height field; he falls across it.
    Ground field;
    field.kind = Ground::Kind::Field;
    field.nx = field.ny = 4;
    field.originX = 0.0f;
    field.originY = -1.5f;
    field.cell = 1.0f;
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 4; ++i) field.height[j * 4 + i] = i <= 1 ? 0.3f : 0.0f;
    }
    float h;
    Vec3 n;
    field.At(0.5f, 0.0f, &h, &n);
    Check("field: height on the top", Near(h, 0.3f, 1e-6f) && Near(n.z, 1.0f, 1e-6f));
    field.At(1.5f, 0.0f, &h, &n);
    Check("field: the step's middle and its slope", Near(h, 0.15f, 1e-6f) && n.x > 0.2f);
    field.At(-5.0f, 9.0f, &h, &n);
    Check("field: the edge goes on outside", Near(h, 0.3f, 1e-6f) && Near(n.z, 1.0f, 1e-6f));
    Ragdoll f;
    f.Init(Moved(Standing(), AxisAngle(V3(0, 1, 0), -70.0f * kDeg), V3(0, 0, 1), V3(1.0f, 0, 0.5f)), nullptr, 0.0f,
           Limp(), field);
    for (int i = 0; i < 720; ++i) f.Step(1.0f / 90.0f);
    Check("field: settles on the step", !f.failed() && MostSpeed(f) < 0.06f && f.stats().penetration < 0.03f);

    // A callback with the same plane as Plane gives the same fall.
    Ground cb;
    cb.kind = Ground::Kind::Callback;
    cb.fn = &SlopeHeight;
    const DropResult viaPlane = Drop(Moved(Standing(), Quat{}, Vec3{}, V3(0, 0, 0.5f)), Limp(), Ground::Flat(0.0f),
                                     1.0f / 90.0f, 3.0f, V3(0.12f, 0, 1.88f), V3(-20, 0, 0));
    const DropResult viaCallback = Drop(Moved(Standing(), Quat{}, Vec3{}, V3(0, 0, 0.5f)), Limp(), cb, 1.0f / 90.0f,
                                        3.0f, V3(0.12f, 0, 1.88f), V3(-20, 0, 0));
    Check("callback: the same fall as the plane",
          NearV(viaPlane.end.bone[kHead].p, viaCallback.end.bone[kHead].p, 1e-3f));
    Ground none;
    none.kind = Ground::Kind::None;
    Ragdoll fall;
    fall.Init(Standing(), nullptr, 0.0f, Limp(), none);
    for (int i = 0; i < 45; ++i) fall.Step(1.0f / 90.0f);
    Check("no ground: it falls freely (about g t^2 / 2 in 0.5 s)",
          Near(RolePlace(fall, kPelvis).z, 1.0f - 0.5f * 9.81f * 0.25f, 0.06f));
}

void TestDeterminism() {
    auto run = [](Pose* out, Ragdoll* other) {
        Ragdoll r;
        const Pose s = Standing();
        const Pose before = Moved(s, AxisAngle(V3(0, 0, 1), 0.02f), V3(0, 0, 1), V3(-0.01f, 0, 0));
        r.Init(s, &before, 1.0f / 90.0f, Config{}, Ground::Flat(0.0f));
        r.ApplyHit(V3(0.1f, 0.05f, 1.6f), V3(-20, 8, 3), 1.3f);
        for (int i = 0; i < 300; ++i) {
            r.SetTargets(s);
            r.Step(i % 7 == 3 ? 1.0f / 60.0f : 1.0f / 90.0f);
            if (other) other->Step(1.0f / 72.0f);
        }
        r.GetPose(out);
    };
    Pose a, b;
    run(&a, nullptr);
    Ragdoll noise;
    noise.Init(Standing(), nullptr, 0.0f, Limp());
    run(&b, &noise);
    Check("determinism: the same inputs give the same bits", std::memcmp(&a, &b, sizeof(Pose)) == 0);

    // A pause changes nothing.
    Ragdoll r;
    r.Init(Standing(), nullptr, 0.0f, Config{}, Ground::Flat(0.0f));
    r.ApplyHit(V3(0.12f, 0, 1.38f), V3(-25, 0, 0), 1.0f);
    for (int i = 0; i < 30; ++i) r.Step(1.0f / 90.0f);
    Pose p0, p1;
    r.GetPose(&p0);
    const float t = r.Time();
    r.Step(0.0f);
    r.Step(-1.0f);
    r.Step(NAN);
    r.Step(INFINITY);
    r.GetPose(&p1);
    Check("pause: dt 0, negative or not finite changes nothing",
          std::memcmp(&p0, &p1, sizeof(Pose)) == 0 && r.Time() == t && !r.failed());

    // Sleep and wake.
    for (int i = 0; i < 600; ++i) r.Step(1.0f / 90.0f);
    Check("sleep: asleep once still", r.asleep());
    r.GetPose(&p0);
    r.Step(1.0f / 90.0f);
    r.GetPose(&p1);
    Check("sleep: asleep, the pose is kept exactly", std::memcmp(&p0, &p1, sizeof(Pose)) == 0);
    r.ApplyImpulse(RolePlace(r, kChest), V3(0, 0, 60));
    Check("sleep: a hit wakes it", !r.asleep());
    r.Step(1.0f / 90.0f);
    r.GetPose(&p1);
    Check("sleep: and it moves", Length(p1.bone[kChest].p - p0.bone[kChest].p) > 1e-3f);

    // A bad state is refused and kept from before.
    Ragdoll bad;
    bad.Init(Standing(), nullptr, 0.0f, Limp());
    bad.Step(1.0f / 90.0f);
    Pose before;
    bad.GetPose(&before);
    bad.body(kBChest).v = V3(NAN, 0, 0);
    Check("failure: a NaN fails the step", !bad.Step(1.0f / 90.0f) && bad.failed());
    Pose after;
    bad.GetPose(&after);
    Check("failure: the pose from before is kept", NearV(after.bone[kPelvis].p, before.bone[kPelvis].p, 1e-6f));
    Check("failure: it stays failed", !bad.Step(1.0f / 90.0f));
}

// The pose hook's buffers for Jin's rig: `count` joints of 16 floats (cm), the job's world matrix.
struct Buffers {
    std::vector<float> joints;
    float world[16];
};
void Rows(Quat q, Vec3 p, float m[16]) {
    const Vec3 X = Rotate(q, V3(1, 0, 0)), Y = Rotate(q, V3(0, 1, 0)), Z = Rotate(q, V3(0, 0, 1));
    const float r[16] = {X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0, p.x, p.y, p.z, 1};
    std::memcpy(m, r, sizeof(r));
}
Buffers JinBuffers(const Pose& model, Quat worldQ, Vec3 worldCm, float scale = 1.0f) {
    Buffers b;
    b.joints.assign(static_cast<size_t>(kJinRig.joints) * 16, 0.0f);
    for (uint32_t j = 0; j < kJinRig.joints; ++j) Rows(Quat{}, V3(0, 0, 0), &b.joints[j * 16]);
    for (int r = 0; r < kRoles; ++r) Rows(model.bone[r].q, model.bone[r].p * 100.0f, &b.joints[kJinRig.role[r] * 16]);
    Rows(worldQ, worldCm, b.world);
    for (int i = 0; i < 12; ++i) b.world[i] *= scale;
    return b;
}

void TestRigs() {
    Check("rigs: Jin's is complete", Complete(kJinRig) && FindRig(655) == &kJinRig);
    Check("rigs: the enemy rigs wait for B3", !FindRig(653) && !FindRig(637) && !FindRig(641) && !FindRig(100));
    bool distinct = true;
    for (int a = 0; a < kRoles; ++a) {
        for (int b = a + 1; b < kRoles; ++b) distinct = distinct && kJinRig.role[a] != kJinRig.role[b];
    }
    Check("rigs: Jin's roles are distinct joints", distinct);
    Check("rigs: Jin's bodies match Dismember's bones",
          kJinRig.role[kNeck] == 12 && kJinRig.role[kHead] == 17 && kJinRig.role[kUpperArmL] == 499 &&
              kJinRig.role[kForearmL] == 505 && kJinRig.role[kHandL] == 513 && kJinRig.role[kUpperArmR] == 546 &&
              kJinRig.role[kForearmR] == 553 && kJinRig.role[kHandR] == 561 && kJinRig.role[kThighL] == 595 &&
              kJinRig.role[kShinL] == 596 && kJinRig.role[kFootL] == 597 && kJinRig.role[kThighR] == 616 &&
              kJinRig.role[kShinR] == 617 && kJinRig.role[kFootR] == 618);

    // Mapping by hash: a fake rig whose joints are shuffled.
    std::vector<uint64_t> hashes(641);
    for (uint32_t j = 0; j < 641; ++j) hashes[j] = 0xA000000000000000ull + j * 7919u;
    uint64_t roleHash[kRoles];
    int16_t want[kRoles];
    for (int r = 0; r < kRoles; ++r) {
        want[r] = static_cast<int16_t>(600 - r * 31);
        roleHash[r] = hashes[want[r]];
    }
    RigMap m{};
    Check("hash: every role found", MapByHash(hashes.data(), 641, roleHash, "test", &m));
    bool same = m.joints == 641;
    for (int r = 0; r < kRoles; ++r) same = same && m.role[r] == want[r];
    Check("hash: at the right joints", same);
    hashes[5] = roleHash[kChest];  // twice: no longer sure
    Check("hash: a hash found twice is not used", !MapByHash(hashes.data(), 641, roleHash, "test", &m) &&
                                                      m.role[kChest] == -1);
    Check("hash: an empty table maps nothing", !MapByHash(hashes.data(), 641, kRoleHash, "test", &m));

    // The reader: model x world, cm to m, a scaled world matrix.
    const Pose model = Standing();
    const Quat yaw = AxisAngle(V3(0, 0, 1), 30.0f * kDeg);
    const Vec3 move = V3(1200.0f, -300.0f, 50.0f);
    const Buffers b = JinBuffers(model, yaw, move);
    Pose read;
    Check("reader: reads Jin's rig", ReadPose(b.joints.data(), 655, b.world, kJinRig, 0.01f, &read));
    float worstP = 0.0f, worstQ = 0.0f;
    for (int r = 0; r < kRoles; ++r) {
        const Vec3 p = Rotate(yaw, model.bone[r].p) + move * 0.01f;
        const Quat q = Normalized(yaw * model.bone[r].q);
        worstP = std::fmax(worstP, Length(read.bone[r].p - p));
        worstQ = std::fmax(worstQ, 1.0f - std::fabs(QDot(read.bone[r].q, q)));
    }
    Check("reader: every role at model x world, in metres", read.valid == kAllRoles && worstP < 1e-4f && worstQ < 1e-5f);
    const Buffers scaled = JinBuffers(model, yaw, move, 1.1f);
    Pose readScaled;
    Check("reader: a scaled world matrix still gives unit rotations",
          ReadPose(scaled.joints.data(), 655, scaled.world, kJinRig, 0.01f, &readScaled) &&
              SameRot(readScaled.bone[kChest].q, read.bone[kChest].q, 1e-5f));
    Ragdoll r;
    Check("reader: its pose starts the ragdoll", r.Init(read, nullptr, 0.0f));
    Check("reader: the wrong joint count is refused", !ReadPose(b.joints.data(), 653, b.world, kJinRig, 0.01f, &read));
    Check("reader: an unmapped rig is refused", !ReadPose(b.joints.data(), 653, b.world, kRig653, 0.01f, &read));
    Buffers nan = b;
    nan.joints[kJinRig.role[kShinL] * 16 + 13] = NAN;
    Check("reader: a NaN is refused", !ReadPose(nan.joints.data(), 655, nan.world, kJinRig, 0.01f, &read));
    Buffers mirror = b;
    for (int i = 8; i < 11; ++i) mirror.world[i] = -mirror.world[i];
    Check("reader: a mirrored matrix is refused",
          !ReadPose(mirror.joints.data(), 655, mirror.world, kJinRig, 0.01f, &read));
    Check("reader: null buffers are refused", !ReadPose(nullptr, 655, b.world, kJinRig, 0.01f, &read) &&
                                                  !ReadPose(b.joints.data(), 655, nullptr, kJinRig, 0.01f, &read));
    // Two frames give the velocities: the second moved 2 cm along +X.
    const Buffers b2 = JinBuffers(model, yaw, move + V3(2.0f, 0, 0));
    Pose next;
    ReadPose(b2.joints.data(), 655, b2.world, kJinRig, 0.01f, &next);
    r.Init(next, &read, 1.0f / 100.0f);
    Check("reader: two frames give the velocity", NearV(r.body(kBChest).v, V3(2.0f, 0, 0), 1e-2f));
}

// How deep `body` gets into any of `others` in 1.3 s after an impulse at its middle.
float Deepest(int body, Vec3 impulse, std::initializer_list<int> others, bool self, float* pelvisStart = nullptr,
              float* pelvisWorst = nullptr) {
    Config c = Limp();
    c.selfCollision = self;
    Ragdoll r;
    r.Init(Standing(), nullptr, 0.0f, c, Ground::Flat(0.0f));
    auto gap = [&r](int i, int t) {
        Vec3 a1, b1, a2, b2;
        r.Capsule(i, &a1, &b1);
        r.Capsule(t, &a2, &b2);
        float s, u;
        ClosestSegments(a1, b1, a2, b2, &s, &u);
        return Length((a1 + (b1 - a1) * s) - (a2 + (b2 - a2) * u)) - r.body(i).radius - r.body(t).radius;
    };
    if (pelvisStart) *pelvisStart = *pelvisWorst = gap(body, kBPelvis);
    Vec3 a, b;
    r.Capsule(body, &a, &b);
    r.ApplyImpulse((a + b) * 0.5f, impulse, body);
    float worst = 1e9f;
    for (int i = 0; i < 120; ++i) {
        r.Step(1.0f / 90.0f);
        for (int t : others) worst = std::fmin(worst, gap(body, t));
        if (pelvisWorst) *pelvisWorst = std::fmin(*pelvisWorst, gap(body, kBPelvis));
    }
    return worst;
}

void TestSelfCollision() {
    // The left shin kicked across the right leg; the left forearm thrown across the belly.
    const float legsOff = Deepest(kBShinL, V3(0, -20, 0), {kBShinR, kBThighR}, false);
    const float legsOn = Deepest(kBShinL, V3(0, -20, 0), {kBShinR, kBThighR}, true);
    // The hanging forearm starts inside the pelvis's capsule (the hips are wide): that pair may
    // keep its first depth but never get deeper.
    float pelvisStart = 0.0f, pelvisWorst = 0.0f;
    const float armOff = Deepest(kBForearmL, V3(-3, -10, 3), {kBAbdomen, kBChest}, false);
    const float armOn = Deepest(kBForearmL, V3(-3, -10, 3), {kBAbdomen, kBChest}, true, &pelvisStart, &pelvisWorst);
    std::printf("self-collision: a shin across the other leg %.1f cm deep without, %.1f cm with; a forearm across "
                "the belly %.1f cm without, %.1f cm with; the pelvis pair started %.1f cm deep, %.1f cm at most\n",
                -legsOff * 100, -legsOn * 100, -armOff * 100, -armOn * 100, -pelvisStart * 100, -pelvisWorst * 100);
    Check("self-collision: the cases do cross without it", legsOff < -0.05f && armOff < -0.05f);
    Check("self-collision: a shin stays out of the other leg", legsOn > -0.02f);
    Check("self-collision: a forearm stays out of the trunk", armOn > -0.02f);
    Check("self-collision: a pair touching at the start gets no deeper",
          pelvisStart < 0.0f && pelvisWorst >= pelvisStart - 0.005f);
}

// The time per awake Step, us, for a ragdoll falling from a blow again and again at 90 Hz.
double TimeSteps(const Config& c, int frames) {
    Ragdoll r;
    const Pose s = Standing();
    double busy = 0.0;
    int stepped = 0;
    for (int f = 0; f < frames; ++f) {
        if (f % 300 == 0) {
            r.Init(s, nullptr, 0.0f, c, Ground::Flat(0.0f));
            r.ApplyHit(V3(0.12f, 0, 1.38f), V3(-25, 5, 0), 1.0f);
        }
        r.SetTargets(s);
        const auto t0 = std::chrono::steady_clock::now();
        r.Step(1.0f / 90.0f);
        const auto t1 = std::chrono::steady_clock::now();
        if (!r.asleep()) {
            busy += std::chrono::duration<double, std::micro>(t1 - t0).count();
            ++stepped;
        }
    }
    return stepped ? busy / stepped : 1e9;
}

void TestPerformance() {
    const double full = TimeSteps(Config{}, 3000);
    std::printf("performance: %.1f us per awake step of %d bodies at %d substeps, self-collision on = %.2f us per "
                "body; 6 live ragdolls: %.0f us a frame\n",
                full, kBodies, Config{}.substeps, full / kBodies, full * 6.0);
    Config noSelf;
    noSelf.selfCollision = false;
    Config four;
    four.substeps = 4;
    const double a = TimeSteps(noSelf, 1500), b = TimeSteps(four, 1500);
    std::printf("performance: 8 substeps without self-collision %.2f us per body; 4 substeps with it %.2f us per "
                "body\n",
                a / kBodies, b / kBodies);
    Check("performance: under 50 us per body per step", full / kBodies < 50.0);
}

// Mushin's x0.10 world: ten pose jobs of a tenth of the time move him as one job does.
void TestSlowWorld() {
    auto fall = [](float dt, int steps) {
        Ragdoll r;
        r.Init(Standing(), nullptr, 0.0f, Config{}, Ground::Flat(0.0f));
        r.ApplyHit(V3(0.12f, 0, 1.38f), V3(-25, 0, 0), 1.0f);
        for (int i = 0; i < steps; ++i) {
            r.SetTargets(Standing());
            r.Step(dt);
        }
        return RolePlace(r, kHead);
    };
    const Vec3 start = Standing().bone[kHead].p;
    const Vec3 normal = fall(1.0f / 90.0f, 45), slow = fall(1.0f / 900.0f, 450);
    const float travel = Length(normal - start), apart = Length(normal - slow);
    std::printf("slow world: in 0.5 s of game time the head travels %.1f cm; ten times the jobs at a tenth of the "
                "time put it %.1f cm from there (finer substeps)\n",
                travel * 100, apart * 100);
    Check("slow world: the world's clock sets the motion, not the frame count",
          travel > 0.2f && apart < 0.15f * travel);
}

}  // namespace

int main() {
    TestMaths();
    TestBlend();
    TestInit();
    TestStand();
    TestDrop();
    TestLimits();
    TestKill();
    TestTimesteps();
    TestGrounds();
    TestDeterminism();
    TestSlowWorld();
    TestRigs();
    TestSelfCollision();
    TestPerformance();
    std::printf("ragdoll_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
