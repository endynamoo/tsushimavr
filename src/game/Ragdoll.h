#pragma once

// The ragdoll's core (docs/RAGDOLL.md, phase B2, 2026-12-07): a header-only XPBD rigid-body
// solver for 12 bodies (pelvis, abdomen, chest, head, upper arms, forearms, thighs, shins). It is
// pure: no game memory, no threads, no clocks, no allocation, no globals. The same inputs give
// the same bits.
//
// Units: metres, kilograms, seconds, radians; the world is Z up (the game's axes; the game's cm
// are turned into metres by RagdollRig.h's reader).
//
// The method is Mueller et al., "Detailed Rigid Body Simulation with Extended Position Based
// Dynamics" (2020): substeps with one solve each, positional joints, angle limits (a cone and a
// twist, or a hinge), drives as compliant angular constraints, ground contacts with static and
// dynamic friction, then a velocity pass for friction, restitution and damping.
//
// How a death uses it (B3):
//   Pose now, before;                  // RagdollRig.h ReadPose, from the pose hook's buffers
//   Ragdoll r;  r.Init(now, &before, frameDt, cfg, ground);
//   r.ApplyHit(at, bladeVelocity, power, hitTuning);       // the killing blow
//   every pose job: r.SetTargets(animPose); r.Step(worldDt); r.GetPose(&out);
//                   BlendPose(anim, out, BlendWeight(r.Time(), 120), &shown);
// The drives pull each joint toward the death clip's pose and fade (k0 * exp(-t / tau)), so the
// body tries to hold itself, then gives way: legs first, the trunk, the neck last.

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::ragdoll {

// --- Maths ---------------------------------------------------------------------------------------

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline Vec3 V3(float x, float y, float z) { return Vec3{x, y, z}; }
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, Vec3 a) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) { return a = a + b; }
inline Vec3& operator-=(Vec3& a, Vec3 b) { return a = a - b; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
// `a` made 1 long, or `fallback` when it is (nearly) 0 long.
inline Vec3 Unit(Vec3 a, Vec3 fallback = Vec3{1.0f, 0.0f, 0.0f}) {
    const float l = Length(a);
    return l > 1e-9f ? a * (1.0f / l) : fallback;
}
inline bool Finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
// Any unit vector at right angles to the unit vector `a`.
inline Vec3 Perpendicular(Vec3 a) {
    return Unit(std::fabs(a.x) < 0.6f ? Cross(a, V3(1, 0, 0)) : Cross(a, V3(0, 1, 0)));
}
// `v` without its part along the unit vector `n`.
inline Vec3 Flatten(Vec3 v, Vec3 n) { return v - n * Dot(v, n); }

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

struct Quat {
    float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
};
inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
inline Quat Conj(Quat q) { return {q.w, -q.x, -q.y, -q.z}; }
inline float QDot(Quat a, Quat b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }
inline Quat Normalized(Quat q) {
    const float l = std::sqrt(QDot(q, q));
    if (!(l > 1e-12f) || !std::isfinite(l)) return Quat{};
    const float s = 1.0f / l;
    return {q.w * s, q.x * s, q.y * s, q.z * s};
}
inline bool Finite(Quat q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}
inline Vec3 Rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = Cross(u, v) * 2.0f;
    return v + t * q.w + Cross(u, t);
}
inline Vec3 Unrotate(Quat q, Vec3 v) { return Rotate(Conj(q), v); }
inline Quat AxisAngle(Vec3 axis, float angle) {
    const Vec3 a = Unit(axis);
    const float s = std::sin(angle * 0.5f);
    return {std::cos(angle * 0.5f), a.x * s, a.y * s, a.z * s};
}
// The rotation vector (axis times angle, -pi..pi) of `q`.
inline Vec3 RotationVector(Quat q) {
    if (q.w < 0.0f) q = {-q.w, -q.x, -q.y, -q.z};
    const Vec3 u{q.x, q.y, q.z};
    const float s = Length(u);
    if (s < 1e-7f) return u * 2.0f;
    return u * (2.0f * std::atan2(s, q.w) / s);
}
// The rotation whose matrix has the columns X, Y, Z (a right-handed orthonormal basis).
inline Quat FromBasis(Vec3 X, Vec3 Y, Vec3 Z) {
    const float m00 = X.x, m01 = Y.x, m02 = Z.x;
    const float m10 = X.y, m11 = Y.y, m12 = Z.y;
    const float m20 = X.z, m21 = Y.z, m22 = Z.z;
    const float tr = m00 + m11 + m22;
    Quat q;
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q = {0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s};
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q = {(m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s};
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q = {(m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s};
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s};
    }
    return Normalized(q);
}
// The shorter way from `a` to `b`, normalised (nlerp; fine for blending poses).
inline Quat Nlerp(Quat a, Quat b, float t) {
    if (QDot(a, b) < 0.0f) b = {-b.w, -b.x, -b.y, -b.z};
    return Normalized({a.w + (b.w - a.w) * t, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                       a.z + (b.z - a.z) * t});
}
// The signed angle from `a` to `b` about the unit axis `n` (both flattened onto its plane).
inline float AngleAbout(Vec3 a, Vec3 b, Vec3 n) {
    a = Flatten(a, n);
    b = Flatten(b, n);
    return std::atan2(Dot(Cross(a, b), n), Dot(a, b));
}

// Closest points of the segments p1-q1 and p2-q2: the fractions along each (Ericson 5.1.9).
inline void ClosestSegments(Vec3 p1, Vec3 q1, Vec3 p2, Vec3 q2, float* s, float* t) {
    const Vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    constexpr float kEps = 1e-10f;
    if (a <= kEps && e <= kEps) {
        *s = *t = 0.0f;
        return;
    }
    if (a <= kEps) {
        *s = 0.0f;
        *t = Clamp(f / e, 0.0f, 1.0f);
        return;
    }
    const float c = Dot(d1, r);
    if (e <= kEps) {
        *t = 0.0f;
        *s = Clamp(-c / a, 0.0f, 1.0f);
        return;
    }
    const float b = Dot(d1, d2);
    const float denom = a * e - b * b;
    *s = denom > kEps ? Clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
    *t = (b * *s + f) / e;
    if (*t < 0.0f) {
        *t = 0.0f;
        *s = Clamp(-c / a, 0.0f, 1.0f);
    } else if (*t > 1.0f) {
        *t = 1.0f;
        *s = Clamp((b - c) / a, 0.0f, 1.0f);
    }
}

// --- Roles: the joints a rig must name -----------------------------------------------------------
// A body's joint is the joint it drives; the others are capsule ends and carried tips.
enum Role : int {
    kPelvis,
    kAbdomen,
    kChest,
    kNeck,
    kHead,
    kUpperArmL,
    kForearmL,
    kHandL,
    kUpperArmR,
    kForearmR,
    kHandR,
    kThighL,
    kShinL,
    kFootL,
    kThighR,
    kShinR,
    kFootR,
    kRoles
};
inline constexpr const char* kRoleNames[kRoles] = {
    "pelvis",       "abdomen",   "chest",   "neck",  "head",  "left upper arm", "left forearm", "left hand",
    "right upper arm", "right forearm", "right hand", "left thigh", "left shin", "left foot",
    "right thigh",  "right shin", "right foot"};

// A joint's world transform: its place and rotation.
struct Bone {
    Vec3 p;
    Quat q;
};
// A whole pose in the world, by role; `valid` has bit (1 << role) for each role that was read.
struct Pose {
    Bone bone[kRoles];
    uint32_t valid = 0;
};
inline constexpr uint32_t kAllRoles = (1u << kRoles) - 1u;

// --- The bodies and joints -----------------------------------------------------------------------

inline constexpr int kBodies = 12;
inline constexpr int kJoints = kBodies - 1;
enum BodyId : int {
    kBPelvis,
    kBAbdomen,
    kBChest,
    kBHead,
    kBUpperArmL,
    kBForearmL,
    kBUpperArmR,
    kBForearmR,
    kBThighL,
    kBShinL,
    kBThighR,
    kBShinR
};

// Each body's local frame is anatomical, built from the joints' places at Init (not from the
// rig's bone axes, which differ per rig): the trunk and head have X up the spine, Y forward and
// Z to the left; a limb has X from its joint to the next (down the limb) and Z on its hinge
// (the knee's or elbow's axis, so bending is a positive turn about Z).
enum class Frame : uint8_t { Trunk, Leg, Arm };
enum class Kind : uint8_t { Root, Cone, Hinge };
enum class Group : uint8_t { Trunk, Neck, Arms, Legs };

struct BodyDef {
    const char* name;
    Role joint;    // the joint this body drives
    Role a, b;     // its capsule runs from a to b (b pushed `extend` further along a->b)
    float extend;  // m
    float radius;  // m
    float share;   // of the whole mass (Dempster-like; sums to 0.99)
    int parent;    // body, -1 for the root
    Frame frame;
    Kind kind;
    // The joint to the parent: the cone's centre and the twist's zero as turns of the child's
    // standing (neutral) frame within the parent's frame, about local Z then Y (degrees).
    float tiltZ, tiltY;
    float cone;                   // half angle, degrees (Cone)
    float twistMin, twistMax;     // degrees (Cone)
    float hingeMin, hingeMax;     // degrees about Z (Hinge; bending is positive)
    float stiffness;              // the drive's k0, N m/rad for an 85 kg man
    float damping;                // joint damping, 1/s
    Group group;                  // the drive's fade group
};

// Masses: research B.4 (d). Limits: knees 0-150, elbows 0-145, hips a 70 deg cone tilted 45
// forward (so 115 forward, 25 back), shoulders a 95 deg cone tilted out and forward, neck 50,
// each spine joint 30.
inline constexpr BodyDef kBodyDefs[kBodies] = {
    {"pelvis", kPelvis, kThighR, kThighL, 0.0f, 0.11f, 0.14f, -1, Frame::Trunk, Kind::Root,
     0, 0, 0, 0, 0, 0, 0, 0, 0, Group::Trunk},
    {"abdomen", kAbdomen, kAbdomen, kChest, 0.0f, 0.12f, 0.14f, kBPelvis, Frame::Trunk, Kind::Cone,
     10, 0, 30, -20, 20, 0, 0, 1500, 6, Group::Trunk},
    {"chest", kChest, kChest, kNeck, 0.0f, 0.14f, 0.22f, kBAbdomen, Frame::Trunk, Kind::Cone,
     10, 0, 30, -20, 20, 0, 0, 1200, 6, Group::Trunk},
    {"head", kNeck, kNeck, kHead, 0.08f, 0.10f, 0.07f, kBChest, Frame::Trunk, Kind::Cone,
     10, 0, 50, -60, 60, 0, 0, 120, 4, Group::Neck},
    {"left upper arm", kUpperArmL, kUpperArmL, kForearmL, 0.0f, 0.05f, 0.028f, kBChest, Frame::Arm,
     Kind::Cone, 20, 40, 95, -70, 70, 0, 0, 120, 2, Group::Arms},
    {"left forearm", kForearmL, kForearmL, kHandL, 0.08f, 0.045f, 0.022f, kBUpperArmL, Frame::Arm,
     Kind::Hinge, 0, 0, 0, 0, 0, -3, 145, 60, 2, Group::Arms},
    {"right upper arm", kUpperArmR, kUpperArmR, kForearmR, 0.0f, 0.05f, 0.028f, kBChest, Frame::Arm,
     Kind::Cone, 20, -40, 95, -70, 70, 0, 0, 120, 2, Group::Arms},
    {"right forearm", kForearmR, kForearmR, kHandR, 0.08f, 0.045f, 0.022f, kBUpperArmR, Frame::Arm,
     Kind::Hinge, 0, 0, 0, 0, 0, -3, 145, 60, 2, Group::Arms},
    {"left thigh", kThighL, kThighL, kShinL, 0.0f, 0.075f, 0.10f, kBPelvis, Frame::Leg, Kind::Cone,
     -45, -10, 70, -35, 35, 0, 0, 1500, 3, Group::Legs},
    {"left shin", kShinL, kShinL, kFootL, 0.03f, 0.055f, 0.06f, kBThighL, Frame::Leg, Kind::Hinge,
     0, 0, 0, 0, 0, -3, 150, 1000, 3, Group::Legs},
    {"right thigh", kThighR, kThighR, kShinR, 0.0f, 0.075f, 0.10f, kBPelvis, Frame::Leg, Kind::Cone,
     -45, 10, 70, -35, 35, 0, 0, 1500, 3, Group::Legs},
    {"right shin", kShinR, kShinR, kFootR, 0.03f, 0.055f, 0.06f, kBThighR, Frame::Leg, Kind::Hinge,
     0, 0, 0, 0, 0, -3, 150, 1000, 3, Group::Legs},
};

// The roles carried rigidly by a body (they are not bodies): the skull by the head, the hands
// by the forearms, the feet by the shins.
struct Carried {
    Role role;
    int body;
};
inline constexpr Carried kCarried[] = {
    {kHead, kBHead}, {kHandL, kBForearmL}, {kHandR, kBForearmR}, {kFootL, kBShinL}, {kFootR, kBShinR}};
inline constexpr int kCarriedCount = static_cast<int>(sizeof(kCarried) / sizeof(kCarried[0]));

// The roles Init needs: every body's joint and capsule ends.
inline constexpr uint32_t NeededRoles() {
    uint32_t m = 0;
    for (const BodyDef& d : kBodyDefs) m |= (1u << d.joint) | (1u << d.a) | (1u << d.b);
    return m;
}

// The standing (neutral) frame of a child in its parent's frame, before the tilts: a leg hangs
// from the trunk (180 deg about Z), an arm hangs from the chest (180 deg about Y), the spine and
// a limb's lower half continue their parent.
inline Quat NeutralOf(const BodyDef& d) {
    const BodyDef& p = kBodyDefs[d.parent];
    Quat base;
    if (p.frame == Frame::Trunk && d.frame == Frame::Leg) base = AxisAngle(V3(0, 0, 1), kPi);
    if (p.frame == Frame::Trunk && d.frame == Frame::Arm) base = AxisAngle(V3(0, 1, 0), kPi);
    return base * AxisAngle(V3(0, 0, 1), d.tiltZ * kDeg) * AxisAngle(V3(0, 1, 0), d.tiltY * kDeg);
}

// --- The ground ----------------------------------------------------------------------------------
// A plane, a small height field (B3: a 3x3 grid of rays around the pelvis, refreshed under the
// lowest bodies), or a callback. Heights are world Z; the normal points up out of the ground.
struct Ground {
    enum class Kind : uint8_t { None, Plane, Field, Callback } kind = Kind::Plane;
    // Plane: through `point`, with the up normal `normal` (normal.z > 0.1).
    Vec3 point{0.0f, 0.0f, 0.0f};
    Vec3 normal{0.0f, 0.0f, 1.0f};
    // Field: nx by ny heights, row-major (y rows), at originX + i * cell, originY + j * cell;
    // outside it the edge heights go on.
    static constexpr int kMost = 8;
    int nx = 0, ny = 0;
    float originX = 0.0f, originY = 0.0f, cell = 1.0f;
    float height[kMost * kMost] = {};
    // Callback: returns the height under (x, y) and writes its up normal.
    float (*fn)(void* user, float x, float y, Vec3* normal) = nullptr;
    void* user = nullptr;

    static Ground Flat(float z) {
        Ground g;
        g.point = V3(0, 0, z);
        return g;
    }
    static Ground Sloped(Vec3 point, Vec3 normal) {
        Ground g;
        g.point = point;
        g.normal = Unit(normal, V3(0, 0, 1));
        return g;
    }

    float FieldAt(int i, int j) const {
        i = i < 0 ? 0 : (i >= nx ? nx - 1 : i);
        j = j < 0 ? 0 : (j >= ny ? ny - 1 : j);
        return height[j * nx + i];
    }

    // The height under (x, y) and its up normal; false when there is no ground there.
    bool At(float x, float y, float* h, Vec3* n) const {
        switch (kind) {
            case Kind::Plane: {
                if (!(normal.z > 0.1f)) return false;
                *h = point.z - (normal.x * (x - point.x) + normal.y * (y - point.y)) / normal.z;
                *n = normal;
                return true;
            }
            case Kind::Field: {
                if (nx < 1 || ny < 1 || nx > kMost || ny > kMost || !(cell > 0.0f)) return false;
                const float fx = (x - originX) / cell, fy = (y - originY) / cell;
                const float cx = Clamp(fx, 0.0f, static_cast<float>(nx - 1));
                const float cy = Clamp(fy, 0.0f, static_cast<float>(ny - 1));
                int i = static_cast<int>(std::floor(cx)), j = static_cast<int>(std::floor(cy));
                if (i >= nx - 1) i = nx > 1 ? nx - 2 : 0;
                if (j >= ny - 1) j = ny > 1 ? ny - 2 : 0;
                const float u = nx > 1 ? cx - static_cast<float>(i) : 0.0f;
                const float v = ny > 1 ? cy - static_cast<float>(j) : 0.0f;
                const float h00 = FieldAt(i, j), h10 = FieldAt(i + 1, j);
                const float h01 = FieldAt(i, j + 1), h11 = FieldAt(i + 1, j + 1);
                *h = (h00 * (1 - u) + h10 * u) * (1 - v) + (h01 * (1 - u) + h11 * u) * v;
                // The slope inside the cell (flat outside the field's edges).
                const bool inX = fx > 0.0f && fx < static_cast<float>(nx - 1);
                const bool inY = fy > 0.0f && fy < static_cast<float>(ny - 1);
                const float dx = inX ? ((h10 - h00) * (1 - v) + (h11 - h01) * v) / cell : 0.0f;
                const float dy = inY ? ((h01 - h00) * (1 - u) + (h11 - h10) * u) / cell : 0.0f;
                *n = Unit(V3(-dx, -dy, 1.0f), V3(0, 0, 1));
                return true;
            }
            case Kind::Callback: {
                if (!fn) return false;
                Vec3 nn{0.0f, 0.0f, 1.0f};
                const float hh = fn(user, x, y, &nn);
                if (!std::isfinite(hh) || !Finite(nn)) return false;
                *h = hh;
                *n = Unit(nn, V3(0, 0, 1));
                return n->z > 0.05f;
            }
            default:
                return false;
        }
    }
};

// --- Tuning --------------------------------------------------------------------------------------

struct Config {
    int substeps = 8;
    float maxStep = 1.0f / 20.0f;  // s; a longer frame is cut to this (no catch-up after a hitch)
    Vec3 gravity{0.0f, 0.0f, -9.81f};
    float mass = 85.0f;  // kg: a 75 kg man and about 10 kg of armour

    // Drives toward the death clip's pose: k = k0 * strength * exp(-t / tau), off after `limp`.
    float strength = 1.0f;
    float tauTrunk = 0.25f, tauNeck = 0.35f, tauArms = 0.20f, tauLegs = 0.15f;
    float limp = 0.8f;      // s; drives are off from here (and the body may sleep)
    bool fade = true;       // false: drives keep k0 (a living body; tests)
    // The pelvis pulled to the clip's world place (N/m) and turn (N m/rad), fading with
    // `rootTau`. 0 is off: the body falls from the start.
    float rootStiffness = 0.0f, rootTurnStiffness = 0.0f, rootTau = 0.1f;

    float damping = 0.05f;      // linear air damping, 1/s
    float turnDamping = 0.3f;   // angular air damping, 1/s
    float jointDamping = 1.0f;  // times each joint's own damping
    float staticFriction = 0.9f, dynamicFriction = 0.7f, restitution = 0.05f;
    bool selfCollision = true;  // capsule against capsule, not between neighbours

    // Safety caps (m/s, rad/s), on every body after every substep. 25 and 40 until 2026-12-11, and
    // only on impulses: the live test then had a corpse slide at 7 m/s and one rise 1 m, both from
    // the ground's push-out (below). The throw is at most 6 m/s (+1.5 up), so 9 stays above it.
    float maxSpeed = 9.0f, maxSpin = 30.0f;
    // The most speed the ground may give a body pushing it out (m/s). An unbounded push-out turns
    // a deep contact (a ground grid that jumped under him: a ray on another man's shoulder) into
    // depth / substep: 1 m in 1/720 s is 720 m/s, "flew off into space".
    float maxPushOut = 2.0f;
    // The most speed a body starts with from the clip's two first poses (m/s): a game move that
    // snapped him between them is not a velocity.
    float initMostSpeed = 4.0f;
    // Sleep: every body under these for `sleepTime` (and the drives off).
    float sleepSpeed = 0.05f, sleepSpin = 0.5f, sleepTime = 0.5f;
};

// The killing blow: J = bladeVelocity * bladeMass * share * power, at most `most` N s. `spread`
// of it pushes the whole body (by mass), the rest goes in at the hit point on the struck body.
struct HitTuning {
    float bladeMass = 4.0f;  // kg: the sword and the arm behind it
    float share = 0.6f;
    float most = 200.0f;     // N s (about 2.4 m/s on 85 kg)
    float spread = 0.3f;
};
inline Vec3 KillImpulse(Vec3 bladeVelocity, float power, const HitTuning& t = {}) {
    if (!Finite(bladeVelocity) || !std::isfinite(power) || power <= 0.0f) return Vec3{};
    Vec3 j = bladeVelocity * (t.bladeMass * t.share * power);
    const float l = Length(j);
    if (l > t.most) j = j * (t.most / l);
    return j;
}

// The animation-to-ragdoll weight `seconds` after the start, over `blendMs` (smoothstep).
inline float BlendWeight(float seconds, float blendMs) {
    if (!(blendMs > 0.0f)) return 1.0f;
    const float t = Clamp(seconds * 1000.0f / blendMs, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// anim (w = 0) to ragdoll (w = 1), role by role; a role only one side has is taken from it.
inline void BlendPose(const Pose& anim, const Pose& rag, float w, Pose* out) {
    w = Clamp(std::isfinite(w) ? w : 1.0f, 0.0f, 1.0f);
    Pose r;
    for (int i = 0; i < kRoles; ++i) {
        const bool a = (anim.valid >> i) & 1u, g = (rag.valid >> i) & 1u;
        if (a && g) {
            r.bone[i].p = anim.bone[i].p + (rag.bone[i].p - anim.bone[i].p) * w;
            r.bone[i].q = Nlerp(anim.bone[i].q, rag.bone[i].q, w);
        } else if (a || g) {
            r.bone[i] = a ? anim.bone[i] : rag.bone[i];
        } else {
            continue;
        }
        r.valid |= 1u << i;
    }
    *out = r;
}

// --- The solver ----------------------------------------------------------------------------------

class Ragdoll {
public:
    struct Body {
        Vec3 x, xPrev, v, vPre;  // the centre of mass, world
        Quat q, qPrev;           // the anatomical frame, world
        Vec3 w, wPre;            // angular velocity, world
        float mass = 0.0f, invMass = 0.0f;
        Vec3 axis;               // the capsule's axis, local
        float invIp = 0.0f, invIa = 0.0f;  // inverse inertia across and along the axis
        Vec3 aLocal, bLocal;     // the capsule's ends, local
        float radius = 0.0f;
        Vec3 jointLocal;         // the driven joint's place, local
        Quat qOff;               // frame = jointRotation * qOff
    };
    struct Joint {
        int parent = -1, child = -1;
        Vec3 anchorP, anchorC;  // the joint's place in each body
        Quat neutral;           // the child's neutral frame in the parent's frame
        Quat target;            // the clip's child frame in the parent's frame
    };
    struct Stats {
        float jointGap = 0.0f;     // the widest joint opening after the last step, m
        float penetration = 0.0f;  // the deepest ground penetration, m
        int contacts = 0;
        int steps = 0;
    };

    // Starts from `now` (world, metres). With `before` (the pose `dt` seconds earlier) the bodies
    // take its velocities. False when a needed role is missing or a place is not finite.
    bool Init(const Pose& now, const Pose* before, float dt, const Config& cfg = {},
              const Ground& ground = {}) {
        *this = Ragdoll{};
        cfg_ = cfg;
        if (cfg_.substeps < 1) cfg_.substeps = 1;
        if (cfg_.substeps > 64) cfg_.substeps = 64;
        if (!(cfg_.mass > 1.0f)) cfg_.mass = 85.0f;
        ground_ = ground;
        if ((now.valid & NeededRoles()) != NeededRoles() || !PoseFinite(now)) return false;

        Vec3 frame[kBodies][3];
        Frames(now, frame);
        for (int i = 0; i < kBodies; ++i) {
            const BodyDef& d = kBodyDefs[i];
            Body& b = body_[i];
            b.q = FromBasis(frame[i][0], frame[i][1], frame[i][2]);
            const Vec3 a = now.bone[d.a].p;
            Vec3 tip = now.bone[d.b].p;
            tip += Unit(tip - a, frame[i][0]) * d.extend;
            b.x = (a + tip) * 0.5f;
            b.aLocal = Unrotate(b.q, a - b.x);
            b.bLocal = Unrotate(b.q, tip - b.x);
            b.radius = d.radius;
            b.mass = cfg_.mass * d.share;
            b.invMass = 1.0f / b.mass;
            // A capsule as a solid cylinder of its whole length; the spin along it kept at least
            // a third of the spin across it (thin limbs otherwise twist too freely).
            const float len = Length(b.bLocal - b.aLocal) + 2.0f * b.radius;
            b.axis = Unit(b.bLocal - b.aLocal, V3(1, 0, 0));
            const float ia = 0.5f * b.mass * b.radius * b.radius;
            const float ip = b.mass * (3.0f * b.radius * b.radius + len * len) / 12.0f;
            b.invIp = 1.0f / ip;
            b.invIa = 1.0f / (ia > ip / 3.0f ? ia : ip / 3.0f);
            const Bone& j = now.bone[d.joint];
            b.jointLocal = Unrotate(b.q, j.p - b.x);
            b.qOff = Normalized(Conj(j.q) * b.q);
            b.xPrev = b.x;
            b.qPrev = b.q;
        }
        for (int c = 0; c < kCarriedCount; ++c) {
            const Body& b = body_[kCarried[c].body];
            const Bone& r = now.bone[kCarried[c].role];
            carriedPos_[c] = Unrotate(b.q, r.p - b.x);
            carriedRot_[c] = Normalized(Conj(b.q) * r.q);
        }
        for (int i = 1; i < kBodies; ++i) {
            Joint& jt = joint_[i - 1];
            jt.parent = kBodyDefs[i].parent;
            jt.child = i;
            const Vec3 at = now.bone[kBodyDefs[i].joint].p;
            jt.anchorP = Unrotate(body_[jt.parent].q, at - body_[jt.parent].x);
            jt.anchorC = body_[i].jointLocal;
            jt.neutral = NeutralOf(kBodyDefs[i]);
            jt.target = Normalized(Conj(body_[jt.parent].q) * body_[i].q);
        }
        rootTargetX_ = body_[kBPelvis].x;
        rootTargetQ_ = body_[kBPelvis].q;

        // Velocities from the pose before, carried through each body's joint.
        if (before && dt > 1e-4f && std::isfinite(dt) && (before->valid & NeededRoles()) == NeededRoles() &&
            PoseFinite(*before)) {
            for (int i = 0; i < kBodies; ++i) {
                Body& b = body_[i];
                const Bone& j = before->bone[kBodyDefs[i].joint];
                const Quat q0 = Normalized(j.q * b.qOff);
                const Vec3 x0 = j.p - Rotate(q0, b.jointLocal);
                b.v = (b.x - x0) * (1.0f / dt);
                Quat dq = b.q * Conj(q0);
                b.w = RotationVector(dq) * (1.0f / dt);
                CapVelocity(b);
                const float sp = Length(b.v);
                if (sp > cfg_.initMostSpeed) b.v = b.v * (cfg_.initMostSpeed / sp);
            }
        }
        BuildPairs();
        ready_ = true;
        return true;
    }

    // The game's current (animated) pose: the drives' targets. Only the bodies' joints are used.
    void SetTargets(const Pose& anim) {
        if (!ready_ || (anim.valid & NeededRoles()) != NeededRoles() || !PoseFinite(anim)) return;
        Quat q[kBodies];
        for (int i = 0; i < kBodies; ++i) q[i] = Normalized(anim.bone[kBodyDefs[i].joint].q * body_[i].qOff);
        for (Joint& jt : joint_) jt.target = Normalized(Conj(q[jt.parent]) * q[jt.child]);
        rootTargetQ_ = q[kBPelvis];
        rootTargetX_ = anim.bone[kPelvis].p - Rotate(q[kBPelvis], body_[kBPelvis].jointLocal);
    }

    void SetGround(const Ground& g) {
        ground_ = g;
        Wake();
    }

    // An impulse (N s) at a world point, into `bodyIndex` (-1: the body nearest the point).
    // `spread` of it pushes every body by its mass share instead.
    bool ApplyImpulse(Vec3 at, Vec3 impulse, int bodyIndex = -1, float spread = 0.0f) {
        if (!ready_ || !Finite(at) || !Finite(impulse)) return false;
        if (bodyIndex < 0 || bodyIndex >= kBodies) bodyIndex = Nearest(at);
        spread = Clamp(spread, 0.0f, 1.0f);
        const Vec3 share = impulse * (spread / cfg_.mass);
        for (Body& b : body_) b.v += share;
        Body& b = body_[bodyIndex];
        const Vec3 j = impulse * (1.0f - spread);
        b.v += j * b.invMass;
        b.w += InvInertia(b, Cross(at - b.x, j));
        for (Body& o : body_) CapVelocity(o);
        Wake();
        return true;
    }
    // A turn of the whole body (2026-12-18, the dramatic death): every body gets the velocity of a rigid
    // turn `omega` (rad/s) about `centre`, and the spin itself, capped as any impulse.
    bool ApplySpin(Vec3 omega, Vec3 centre) {
        if (!ready_ || !Finite(omega) || !Finite(centre)) return false;
        for (Body& b : body_) {
            b.v += Cross(omega, b.x - centre);
            b.w += omega;
            CapVelocity(b);
        }
        Wake();
        return true;
    }
    // The killing blow: KillImpulse at `at`, with the tuning's spread. Returns the impulse.
    Vec3 ApplyHit(Vec3 at, Vec3 bladeVelocity, float power, const HitTuning& t = {}) {
        const Vec3 j = KillImpulse(bladeVelocity, power, t);
        if (Length(j) > 0.0f) ApplyImpulse(at, j, -1, t.spread);
        return j;
    }

    // The leash (2026-12-11): when the pelvis is over `radius` (m, along the ground) from `centre`
    // (the clip's pelvis), every body's speed away from it is taken out and the rest kept by
    // `keep`. A sanity check that calms instead of giving the body back. True when it pulled.
    bool Leash(Vec3 centre, float radius, float keep) {
        if (!ready_ || !Finite(centre) || !(radius > 0.0f)) return false;
        const Vec3 d = body_[kBPelvis].x - centre;
        const Vec3 flat = V3(d.x, d.y, 0.0f);
        const float l = Length(flat);
        if (!(l > radius)) return false;
        const Vec3 out = flat * (1.0f / l);
        keep = Clamp(keep, 0.0f, 1.0f);
        for (Body& b : body_) {
            const float away = Dot(b.v, out);
            if (away > 0.0f) b.v -= out * away;
            b.v = b.v * keep;
            b.w = b.w * keep;
        }
        return true;
    }

    // Advances by `dt` of the world's clock (Mushin's slow time included). Call it only when the
    // body got a pose job: nothing moves without one. dt <= 0 does nothing; a long dt is cut to
    // cfg.maxStep. False once the state went bad (it is then kept from before that step).
    bool Step(float dt) {
        if (!ready_ || failed_) return false;
        if (!(dt > 0.0f) || !std::isfinite(dt)) return true;
        if (dt > cfg_.maxStep) dt = cfg_.maxStep;
        time_ += dt;
        if (asleep_) return true;
        Body saved[kBodies];
        std::memcpy(saved, body_, sizeof(body_));
        const float h = dt / static_cast<float>(cfg_.substeps);
        for (int s = 0; s < cfg_.substeps; ++s) Substep(h);
        for (const Body& b : body_) {
            if (!Finite(b.x) || !Finite(b.q) || !Finite(b.v) || !Finite(b.w)) {
                std::memcpy(body_, saved, sizeof(body_));
                failed_ = true;
                return false;
            }
        }
        ++stats_.steps;
        Measure();
        UpdateSleep(dt);
        return true;
    }

    // The pose now: every body's joint, and the carried skull, hands and feet.
    void GetPose(Pose* out) const {
        Pose p;
        if (!ready_) {
            *out = p;
            return;
        }
        for (int i = 0; i < kBodies; ++i) {
            const Body& b = body_[i];
            Bone& j = p.bone[kBodyDefs[i].joint];
            j.q = Normalized(b.q * Conj(b.qOff));
            j.p = b.x + Rotate(b.q, b.jointLocal);
            p.valid |= 1u << kBodyDefs[i].joint;
        }
        for (int c = 0; c < kCarriedCount; ++c) {
            const Body& b = body_[kCarried[c].body];
            Bone& r = p.bone[kCarried[c].role];
            r.p = b.x + Rotate(b.q, carriedPos_[c]);
            r.q = Normalized(b.q * carriedRot_[c]);
            p.valid |= 1u << kCarried[c].role;
        }
        *out = p;
    }

    // Kinetic plus potential energy (J), for the tests.
    float Energy() const {
        float e = 0.0f;
        for (const Body& b : body_) {
            e += 0.5f * b.mass * Dot(b.v, b.v) - b.mass * Dot(cfg_.gravity, b.x);
            const Vec3 wl = Unrotate(b.q, b.w);
            const float along = Dot(wl, b.axis);
            const Vec3 across = wl - b.axis * along;
            e += 0.5f * (Dot(across, across) / b.invIp + along * along / b.invIa);
        }
        return e;
    }

    // The joint's bend now (degrees): a hinge's angle, or a cone joint's swing from its centre.
    float JointAngle(int child) const {
        const Joint& jt = joint_[child - 1];
        const Quat qp = body_[jt.parent].q * jt.neutral;
        const Quat qc = body_[jt.child].q;
        if (kBodyDefs[child].kind == Kind::Hinge) {
            return AngleAbout(Rotate(qp, V3(1, 0, 0)), Rotate(qc, V3(1, 0, 0)), Rotate(qp, V3(0, 0, 1))) / kDeg;
        }
        return std::acos(Clamp(Dot(Rotate(qp, V3(1, 0, 0)), Rotate(qc, V3(1, 0, 0))), -1.0f, 1.0f)) / kDeg;
    }
    // A cone joint's twist (degrees).
    float JointTwist(int child) const {
        const Joint& jt = joint_[child - 1];
        const Quat qp = body_[jt.parent].q * jt.neutral;
        const Quat qc = body_[jt.child].q;
        const Vec3 n = Unit(Rotate(qp, V3(1, 0, 0)) + Rotate(qc, V3(1, 0, 0)), Rotate(qc, V3(1, 0, 0)));
        return AngleAbout(Rotate(qp, V3(0, 1, 0)), Rotate(qc, V3(0, 1, 0)), n) / kDeg;
    }

    // The capsule's ends in the world.
    void Capsule(int i, Vec3* a, Vec3* b) const {
        *a = body_[i].x + Rotate(body_[i].q, body_[i].aLocal);
        *b = body_[i].x + Rotate(body_[i].q, body_[i].bLocal);
    }

    const Body& body(int i) const { return body_[i]; }
    Body& body(int i) { return body_[i]; }
    const Stats& stats() const { return stats_; }
    const Config& config() const { return cfg_; }
    bool ready() const { return ready_; }
    bool failed() const { return failed_; }
    bool asleep() const { return asleep_; }
    float Time() const { return time_; }
    void Wake() {
        asleep_ = false;
        still_ = 0.0f;
    }
    // The drives' strength now, 0..1 of k0, for `group`.
    float DriveScale(Group g) const {
        if (!cfg_.fade) return cfg_.strength;
        if (time_ >= cfg_.limp) return 0.0f;
        const float tau = g == Group::Trunk ? cfg_.tauTrunk
                          : g == Group::Neck ? cfg_.tauNeck
                          : g == Group::Arms ? cfg_.tauArms
                                             : cfg_.tauLegs;
        return tau > 0.0f ? cfg_.strength * std::exp(-time_ / tau) : 0.0f;
    }

private:
    struct Contact {
        int body;
        Vec3 local;  // the sphere's centre, local
        Vec3 n;
        float lambda;
    };
    static constexpr int kMostContacts = kBodies * 3;
    static constexpr int kMostPairs = kBodies * (kBodies - 1) / 2;

    static bool PoseFinite(const Pose& p) {
        for (int i = 0; i < kRoles; ++i) {
            if (!((p.valid >> i) & 1u)) continue;
            if (!Finite(p.bone[i].p) || !Finite(p.bone[i].q) || QDot(p.bone[i].q, p.bone[i].q) < 0.5f) return false;
        }
        return true;
    }

    // The anatomical frames (X, Y, Z per body) from the joints' places.
    static void Frames(const Pose& pose, Vec3 out[kBodies][3]) {
        auto P = [&](Role r) { return pose.bone[r].p; };
        const Vec3 hipsMid = (P(kThighL) + P(kThighR)) * 0.5f;
        const Vec3 hipLeft = Unit(P(kThighL) - P(kThighR), V3(0, 1, 0));
        const Vec3 shoulderLeft = Unit(P(kUpperArmL) - P(kUpperArmR), hipLeft);
        auto trunk = [&](int i, Vec3 up, Vec3 left) {
            const Vec3 X = Unit(up, V3(0, 0, 1));
            Vec3 Z = Unit(Flatten(left, X), Perpendicular(X));
            out[i][0] = X;
            out[i][1] = Cross(Z, X);
            out[i][2] = Z;
        };
        trunk(kBPelvis, P(kAbdomen) - hipsMid, hipLeft);
        trunk(kBAbdomen, P(kChest) - P(kAbdomen), hipLeft + shoulderLeft);
        trunk(kBChest, P(kNeck) - P(kChest), shoulderLeft);
        trunk(kBHead, P(kHead) - P(kNeck), shoulderLeft);
        const Vec3 forward = out[kBChest][1];
        // A limb: upper and lower share Z, the hinge. When bent, Z is the bend's own axis
        // (upper x lower); straight or bent the wrong way only a little, it is the guess.
        auto limb = [&](int upper, int lower, Role a, Role b, Role c, Vec3 guess) {
            const Vec3 xu = Unit(P(b) - P(a), V3(0, 0, -1));
            const Vec3 xl = Unit(P(c) - P(b), xu);
            const Vec3 bend = Cross(xu, xl);
            const float s = Length(bend);
            const float angle = std::atan2(s, Dot(xu, xl));
            Vec3 Z;
            if (angle > 10.0f * kDeg && (Dot(bend, guess) > 0.0f || angle > 30.0f * kDeg)) {
                Z = bend * (1.0f / s);
            } else {
                Z = Unit(Flatten(guess, xu), Perpendicular(xu));
            }
            const Vec3 zu = Z;
            const Vec3 zl = Unit(Flatten(Z, xl), Perpendicular(xl));
            out[upper][0] = xu;
            out[upper][1] = Cross(zu, xu);
            out[upper][2] = zu;
            out[lower][0] = xl;
            out[lower][1] = Cross(zl, xl);
            out[lower][2] = zl;
        };
        // Knees bend backwards: their axis is the hips' left. Elbows bend forwards: their axis is
        // the arm crossed with forward (the right side when the arm hangs).
        limb(kBThighL, kBShinL, kThighL, kShinL, kFootL, hipLeft);
        limb(kBThighR, kBShinR, kThighR, kShinR, kFootR, hipLeft);
        auto armGuess = [&](Role a, Role b) {
            const Vec3 x = Unit(P(b) - P(a), V3(0, 0, -1));
            const Vec3 g = Cross(x, forward);
            return Length(g) > 0.3f ? g : -shoulderLeft;
        };
        limb(kBUpperArmL, kBForearmL, kUpperArmL, kForearmL, kHandL, armGuess(kUpperArmL, kForearmL));
        limb(kBUpperArmR, kBForearmR, kUpperArmR, kForearmR, kHandR, armGuess(kUpperArmR, kForearmR));
    }

    // The body nearest a world point (the surface of its capsule).
    int Nearest(Vec3 at) const {
        int best = kBChest;
        float bestD = 1e30f;
        for (int i = 0; i < kBodies; ++i) {
            Vec3 a, b;
            Capsule(i, &a, &b);
            const Vec3 ab = b - a;
            const float l2 = Dot(ab, ab);
            const float t = l2 > 1e-12f ? Clamp(Dot(at - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
            const float d = Length(at - (a + ab * t)) - body_[i].radius;
            if (d < bestD) {
                bestD = d;
                best = i;
            }
        }
        return best;
    }

    // Pairs that collide: not a body and its parent, and not two children of one parent. A pair
    // already touching in the first pose may stay as deep as it was, never deeper, and the
    // allowance shrinks as it comes apart (no pop from the first pose).
    void BuildPairs() {
        pairs_ = 0;
        if (!cfg_.selfCollision) return;
        for (int i = 0; i < kBodies; ++i) {
            for (int j = i + 1; j < kBodies; ++j) {
                const int pi = kBodyDefs[i].parent, pj = kBodyDefs[j].parent;
                if (pi == j || pj == i || (pi >= 0 && pi == pj)) continue;
                pairA_[pairs_] = static_cast<uint8_t>(i);
                pairB_[pairs_] = static_cast<uint8_t>(j);
                const float g = PairGap(i, j);
                pairSlack_[pairs_] = g < 0.0f ? g : 0.0f;
                ++pairs_;
            }
        }
    }
    float PairGap(int i, int j) const {
        Vec3 a1, b1, a2, b2;
        Capsule(i, &a1, &b1);
        Capsule(j, &a2, &b2);
        float s, t;
        ClosestSegments(a1, b1, a2, b2, &s, &t);
        return Length((a1 + (b1 - a1) * s) - (a2 + (b2 - a2) * t)) - body_[i].radius - body_[j].radius;
    }

    Vec3 InvInertia(const Body& b, Vec3 v) const {
        const Vec3 l = Unrotate(b.q, v);
        const float along = Dot(l, b.axis);
        const Vec3 r = (l - b.axis * along) * b.invIp + b.axis * (along * b.invIa);
        return Rotate(b.q, r);
    }
    // The inverse mass felt along `n` at the lever `r`.
    float PointWeight(const Body& b, Vec3 r, Vec3 n) const {
        const Vec3 rn = Cross(r, n);
        return b.invMass + Dot(rn, InvInertia(b, rn));
    }
    static void Turn(Body& b, Vec3 dw) {
        const Quat d{0.0f, dw.x, dw.y, dw.z};
        const Quat t = d * b.q;
        b.q = Normalized({b.q.w + 0.5f * t.w, b.q.x + 0.5f * t.x, b.q.y + 0.5f * t.y, b.q.z + 0.5f * t.z});
    }
    float h_ = 0.0f;  // the substep now (GroundContacts' push-out cap)
    static constexpr float kRestingSlop = 0.02f;  // m

    void CapVelocity(Body& b) const {
        const float v = Length(b.v), w = Length(b.w);
        if (v > cfg_.maxSpeed) b.v = b.v * (cfg_.maxSpeed / v);
        if (w > cfg_.maxSpin) b.w = b.w * (cfg_.maxSpin / w);
    }

    // Moves body 1's point (lever r1) by `d` against body 2's (lever r2; b2 null: the world),
    // with the compliance alpha / h^2. Returns the multiplier (the positional impulse, kg m).
    float Positional(Body* b1, Vec3 r1, Body* b2, Vec3 r2, Vec3 d, float alphaTilde) {
        const float c = Length(d);
        if (c < 1e-9f) return 0.0f;
        const Vec3 n = d * (1.0f / c);
        const float w = PointWeight(*b1, r1, n) + (b2 ? PointWeight(*b2, r2, n) : 0.0f);
        if (!(w + alphaTilde > 1e-12f)) return 0.0f;
        const float lambda = c / (w + alphaTilde);
        const Vec3 p = n * lambda;
        b1->x += p * b1->invMass;
        Turn(*b1, InvInertia(*b1, Cross(r1, p)));
        if (b2) {
            b2->x -= p * b2->invMass;
            Turn(*b2, -InvInertia(*b2, Cross(r2, p)));
        }
        return lambda;
    }
    // Turns body 1 by the rotation vector `rot` against body 2.
    void Angular(Body* b1, Body* b2, Vec3 rot, float alphaTilde) {
        const float theta = Length(rot);
        if (theta < 1e-9f) return;
        const Vec3 n = rot * (1.0f / theta);
        const float w = Dot(n, InvInertia(*b1, n)) + (b2 ? Dot(n, InvInertia(*b2, n)) : 0.0f);
        if (!(w + alphaTilde > 1e-12f)) return;
        const Vec3 p = n * (theta / (w + alphaTilde));
        Turn(*b1, InvInertia(*b1, p));
        if (b2) Turn(*b2, -InvInertia(*b2, p));
    }

    void Substep(float h) {
        h_ = h;
        const float h2 = h * h;
        // Integrate.
        for (Body& b : body_) {
            b.xPrev = b.x;
            b.qPrev = b.q;
            b.v += cfg_.gravity * h;
            b.vPre = b.v;
            b.wPre = b.w;
            b.x += b.v * h;
            Turn(b, b.w * h);
        }
        // Joints: together at their anchors, then the limits, then the drives.
        JoinAll();
        for (int i = 1; i < kBodies; ++i) Limit(i);
        for (int i = 1; i < kBodies; ++i) {
            const BodyDef& d = kBodyDefs[i];
            const float k = d.stiffness * (cfg_.mass / 85.0f) * DriveScale(d.group);
            if (!(k > 1e-3f)) continue;
            const Joint& jt = joint_[i - 1];
            Body& p = body_[jt.parent];
            Body& c = body_[jt.child];
            const Quat want = p.q * jt.target;
            Angular(&c, &p, RotationVector(want * Conj(c.q)), 1.0f / (k * h2));
        }
        RootDrive(h2);
        // Capsules against each other.
        for (int k = 0; k < pairs_; ++k) Pair(k);
        // The ground, with static friction.
        contacts_ = 0;
        if (ground_.kind != Ground::Kind::None) {
            for (int i = 0; i < kBodies; ++i) GroundContacts(i);
        }
        // The joints once more, so a hard landing or hit does not leave them open.
        JoinAll();
        // Velocities from the moves.
        const float inv = 1.0f / h;
        for (Body& b : body_) {
            b.v = (b.x - b.xPrev) * inv;
            Quat dq = b.q * Conj(b.qPrev);
            if (dq.w < 0.0f) dq = {-dq.w, -dq.x, -dq.y, -dq.z};
            b.w = V3(dq.x, dq.y, dq.z) * (2.0f * inv);
        }
        VelocityPass(h);
        for (Body& b : body_) CapVelocity(b);
    }

    void JoinAll() {
        for (Joint& jt : joint_) {
            Body& p = body_[jt.parent];
            Body& c = body_[jt.child];
            const Vec3 rp = Rotate(p.q, jt.anchorP), rc = Rotate(c.q, jt.anchorC);
            Positional(&c, rc, &p, rp, (p.x + rp) - (c.x + rc), 0.0f);
        }
    }

    void Limit(int i) {
        const BodyDef& d = kBodyDefs[i];
        const Joint& jt = joint_[i - 1];
        Body& p = body_[jt.parent];
        Body& c = body_[jt.child];
        if (d.kind == Kind::Hinge) {
            // The axes line up, then the bend stays in range.
            const Quat qp = p.q * jt.neutral;
            const Vec3 az = Rotate(qp, V3(0, 0, 1)), bz = Rotate(c.q, V3(0, 0, 1));
            const Vec3 axis = Cross(bz, az);
            const float s = Length(axis);
            if (s > 1e-6f) Angular(&c, &p, axis * (std::atan2(s, Dot(az, bz)) / s), 0.0f);
            const Quat qp2 = p.q * jt.neutral;
            const Vec3 n = Rotate(qp2, V3(0, 0, 1));
            const float a = AngleAbout(Rotate(qp2, V3(1, 0, 0)), Rotate(c.q, V3(1, 0, 0)), n);
            const float lo = d.hingeMin * kDeg, hi = d.hingeMax * kDeg;
            if (a < lo) Angular(&c, &p, n * (lo - a), 0.0f);
            if (a > hi) Angular(&c, &p, n * (hi - a), 0.0f);
            return;
        }
        // The cone: the child's axis within `cone` of the centre.
        {
            const Quat qp = p.q * jt.neutral;
            const Vec3 a = Rotate(qp, V3(1, 0, 0)), b = Rotate(c.q, V3(1, 0, 0));
            const float angle = std::acos(Clamp(Dot(a, b), -1.0f, 1.0f));
            const float most = d.cone * kDeg;
            if (angle > most) {
                Vec3 n = Cross(a, b);
                const float s = Length(n);
                n = s > 1e-6f ? n * (1.0f / s) : Perpendicular(a);
                Angular(&c, &p, n * (most - angle), 0.0f);
            }
        }
        // The twist about the mean axis.
        {
            const Quat qp = p.q * jt.neutral;
            const Vec3 a1 = Rotate(qp, V3(1, 0, 0)), b1 = Rotate(c.q, V3(1, 0, 0));
            const Vec3 sum = a1 + b1;
            const float l = Length(sum);
            if (l < 1e-3f) return;
            const Vec3 n = sum * (1.0f / l);
            const float t = AngleAbout(Rotate(qp, V3(0, 1, 0)), Rotate(c.q, V3(0, 1, 0)), n);
            const float lo = d.twistMin * kDeg, hi = d.twistMax * kDeg;
            if (t < lo) Angular(&c, &p, n * (lo - t), 0.0f);
            if (t > hi) Angular(&c, &p, n * (hi - t), 0.0f);
        }
    }

    void RootDrive(float h2) {
        if (cfg_.rootStiffness <= 0.0f && cfg_.rootTurnStiffness <= 0.0f) return;
        const float fade = cfg_.fade ? (cfg_.rootTau > 0.0f ? std::exp(-time_ / cfg_.rootTau) : 0.0f) : 1.0f;
        Body& b = body_[kBPelvis];
        const float k = cfg_.rootStiffness * fade, kt = cfg_.rootTurnStiffness * fade;
        if (k > 1e-3f) Positional(&b, Vec3{}, nullptr, Vec3{}, rootTargetX_ - b.x, 1.0f / (k * h2));
        if (kt > 1e-3f) Angular(&b, nullptr, RotationVector(rootTargetQ_ * Conj(b.q)), 1.0f / (kt * h2));
    }

    void Pair(int k) {
        const int i = pairA_[k], j = pairB_[k];
        Body& b1 = body_[i];
        Body& b2 = body_[j];
        // A cheap reject by bounding spheres.
        const float reach1 = 0.5f * Length(b1.bLocal - b1.aLocal) + b1.radius;
        const float reach2 = 0.5f * Length(b2.bLocal - b2.aLocal) + b2.radius;
        const Vec3 dc = b1.x - b2.x;
        if (Dot(dc, dc) > (reach1 + reach2) * (reach1 + reach2)) {
            pairSlack_[k] = 0.0f;
            return;
        }
        Vec3 a1, e1, a2, e2;
        Capsule(i, &a1, &e1);
        Capsule(j, &a2, &e2);
        float s, t;
        ClosestSegments(a1, e1, a2, e2, &s, &t);
        const Vec3 c1 = a1 + (e1 - a1) * s, c2 = a2 + (e2 - a2) * t;
        const Vec3 d = c1 - c2;
        const float dist = Length(d);
        const float gap = dist - b1.radius - b2.radius;
        if (gap > pairSlack_[k]) pairSlack_[k] = gap < 0.0f ? gap : 0.0f;
        if (gap >= pairSlack_[k]) return;
        const Vec3 n = dist > 1e-6f ? d * (1.0f / dist) : V3(0, 0, 1);
        Positional(&b1, (c1 - n * b1.radius) - b1.x, &b2, (c2 + n * b2.radius) - b2.x, n * (pairSlack_[k] - gap),
                   0.0f);
    }

    void GroundContacts(int i) {
        Body& b = body_[i];
        const Vec3 local[3] = {b.aLocal, (b.aLocal + b.bLocal) * 0.5f, b.bLocal};
        for (const Vec3& l : local) {
            const Vec3 p = b.x + Rotate(b.q, l);
            float h;
            Vec3 n;
            if (!ground_.At(p.x, p.y, &h, &n)) continue;
            const float dist = Dot(p - V3(p.x, p.y, h), n);
            float pen = b.radius - dist;
            if (pen <= 0.0f) continue;
            // This substep's own sink is undone whole (a landing); what was already deep before it
            // (the ground changed under him) comes out at most maxPushOut, over several substeps,
            // never as a launch.
            if (h_ > 0.0f) {
                const Vec3 pb = b.xPrev + Rotate(b.qPrev, l);
                float hb;
                Vec3 nb;
                float before = 0.0f;
                if (ground_.At(pb.x, pb.y, &hb, &nb)) before = b.radius - Dot(pb - V3(pb.x, pb.y, hb), nb);
                const float deep = before > kRestingSlop ? before : 0.0f;  // a resting contact's mm come out whole
                const float most = pen - (deep > 0.0f ? deep : 0.0f) + cfg_.maxPushOut * h_;
                if (pen > most) pen = most > 0.0f ? most : 0.0f;
                if (pen <= 0.0f) continue;
            }
            const Vec3 r = Rotate(b.q, l) - n * b.radius;
            const float lambda = Positional(&b, r, nullptr, Vec3{}, n * pen, 0.0f);
            // Static friction: undo the contact point's slide this substep while the needed
            // push stays inside the friction cone.
            const Vec3 r2 = Rotate(b.q, l) - n * b.radius;
            const Vec3 now = b.x + r2;
            const Vec3 before = b.xPrev + Rotate(b.qPrev, l) - n * b.radius;
            const Vec3 slide = Flatten(now - before, n);
            const float sl = Length(slide);
            if (sl > 1e-9f) {
                const float wt = PointWeight(b, r2, slide * (1.0f / sl));
                if (sl / wt < cfg_.staticFriction * lambda) Positional(&b, r2, nullptr, Vec3{}, -slide, 0.0f);
            }
            if (contacts_ < kMostContacts) contact_[contacts_++] = {i, l, n, lambda};
        }
    }

    void VelocityPass(float h) {
        // Contacts: dynamic friction, restitution (none for slow hits, so bodies rest).
        for (int k = 0; k < contacts_; ++k) {
            const Contact& ct = contact_[k];
            Body& b = body_[ct.body];
            const Vec3 r = Rotate(b.q, ct.local) - ct.n * b.radius;
            const Vec3 vc = b.v + Cross(b.w, r);
            const float vn = Dot(ct.n, vc);
            const Vec3 vt = vc - ct.n * vn;
            const float vtl = Length(vt);
            if (vtl > 1e-6f) {
                const Vec3 dir = vt * (-1.0f / vtl);
                const float stop = vtl / PointWeight(b, r, dir);
                float j = cfg_.dynamicFriction * ct.lambda / h;
                if (j > stop) j = stop;
                const Vec3 p = dir * j;
                b.v += p * b.invMass;
                b.w += InvInertia(b, Cross(r, p));
            }
            const Vec3 vcPre = b.vPre + Cross(b.wPre, r);
            const float vnPre = Dot(ct.n, vcPre);
            const float vn2 = Dot(ct.n, b.v + Cross(b.w, r));
            const float e = std::fabs(vnPre) > 2.0f * Length(cfg_.gravity) * h ? cfg_.restitution : 0.0f;
            float want = -e * vnPre;
            if (want < 0.0f) want = 0.0f;
            const float dv = want - vn2;
            if (std::fabs(dv) > 1e-6f) {
                const Vec3 p = ct.n * (dv / PointWeight(b, r, ct.n));
                b.v += p * b.invMass;
                b.w += InvInertia(b, Cross(r, p));
            }
        }
        // Joints: damping of the turn between parent and child.
        for (int i = 1; i < kBodies; ++i) {
            const float rate = kBodyDefs[i].damping * cfg_.jointDamping * h;
            if (!(rate > 0.0f)) continue;
            const Joint& jt = joint_[i - 1];
            Body& p = body_[jt.parent];
            Body& c = body_[jt.child];
            const Vec3 rel = c.w - p.w;
            const float m = Length(rel);
            if (m < 1e-6f) continue;
            const Vec3 n = rel * (1.0f / m);
            const float w = Dot(n, InvInertia(c, n)) + Dot(n, InvInertia(p, n));
            const float imp = -m * (rate < 1.0f ? rate : 1.0f) / w;
            c.w += InvInertia(c, n * imp);
            p.w -= InvInertia(p, n * imp);
        }
        const float lin = 1.0f / (1.0f + h * cfg_.damping), ang = 1.0f / (1.0f + h * cfg_.turnDamping);
        for (Body& b : body_) {
            b.v = b.v * lin;
            b.w = b.w * ang;
            CapVelocity(b);
        }
    }

    void Measure() {
        float gap = 0.0f;
        for (const Joint& jt : joint_) {
            const Body& p = body_[jt.parent];
            const Body& c = body_[jt.child];
            const float g = Length((p.x + Rotate(p.q, jt.anchorP)) - (c.x + Rotate(c.q, jt.anchorC)));
            if (g > gap) gap = g;
        }
        stats_.jointGap = gap;
        float pen = 0.0f;
        for (int i = 0; i < kBodies && ground_.kind != Ground::Kind::None; ++i) {
            const Body& b = body_[i];
            const Vec3 local[3] = {b.aLocal, (b.aLocal + b.bLocal) * 0.5f, b.bLocal};
            for (const Vec3& l : local) {
                const Vec3 pt = b.x + Rotate(b.q, l);
                float h;
                Vec3 n;
                if (!ground_.At(pt.x, pt.y, &h, &n)) continue;
                const float d = b.radius - Dot(pt - V3(pt.x, pt.y, h), n);
                if (d > pen) pen = d;
            }
        }
        stats_.penetration = pen;
        stats_.contacts = contacts_;
    }

    void UpdateSleep(float dt) {
        const bool drives = !cfg_.fade || time_ < cfg_.limp;
        bool still = !drives;
        for (const Body& b : body_) {
            if (Length(b.v) > cfg_.sleepSpeed || Length(b.w) > cfg_.sleepSpin) still = false;
        }
        still_ = still ? still_ + dt : 0.0f;
        if (still_ >= cfg_.sleepTime) {
            asleep_ = true;
            for (Body& b : body_) b.v = b.w = Vec3{};
        }
    }

    Config cfg_;
    Ground ground_;
    Body body_[kBodies];
    Joint joint_[kJoints];
    Vec3 carriedPos_[kCarriedCount];
    Quat carriedRot_[kCarriedCount];
    Vec3 rootTargetX_;
    Quat rootTargetQ_;
    Contact contact_[kMostContacts] = {};
    int contacts_ = 0;
    uint8_t pairA_[kMostPairs] = {}, pairB_[kMostPairs] = {};
    float pairSlack_[kMostPairs] = {};  // the depth a pair may keep (<= 0), from the first pose
    int pairs_ = 0;
    Stats stats_;
    float time_ = 0.0f;
    float still_ = 0.0f;
    bool ready_ = false, failed_ = false, asleep_ = false;
};

}  // namespace tsv::ragdoll
