#pragma once

// The fallen samurai's ragdoll (docs/SPIRIT-CREATOR.md 6.3; the owner, 2026-12-18: "You should ragdoll it so
// it lays down correctly"): a one-time settle on the CPU of Jin's main bones, so the body the spirit creator
// draws lies as a body that fell there, on the real ground, and not laid out straight.
//
//   - The bones: 25 points on Jin's own joints (game/Appearance.h kRoles numbers: the hips, the spine, the
//     chest, the neck and the head, the shoulders, elbows, wrists and hands, the hips' sockets, knees, ankles
//     and toes) and a few points beside them that give the pelvis, the chest and the head their thickness.
//     The pelvis, the chest and the head are rigid sets (every pair a stick); they share a point with the next
//     (the spine between the pelvis and the chest, the neck between the chest and the head: ball joints). The
//     limbs are sticks from joint to joint.
//   - The limits: cones at the spine, the neck, the shoulders, the hips, the wrists and the ankles; the knees
//     one-way hinges (they bend back only, a little play sideways); the elbows bend at most 145 degrees and
//     not backwards.
//   - Verlet with position-based constraints (each step: gravity, then the sticks, the limits, the limbs out
//     of the torso and of the other leg, the ground), at 120 steps a second, until nothing moves (at most 5 s).
//   - The ground: a height field in the body's frame, from the game's rays (DeadSamuraiGame.cpp: a grid of
//     rays straight down around the place), each point resting on it by its radius, with friction.
//   - The start: standing at the place, arms down (HeroBody.h DeadPose), tipped back a little with a push
//     (both seeded per body): it crumples and falls, mostly onto its back, sometimes its side. Run twice: the
//     second start moved so the fallen body's middle lies at the place.
//   - Back to the skeleton: each rigid set's turn from its three points, each limb's from its bone (the least
//     turn from its parent's, with the upper arm and thigh twisted so the elbow and knee bend the way they
//     do); every one of the 655 joints follows its bone rigidly (fingers, armour, cloth), the spine and neck
//     joints and the shoulder helpers blended between the two bones they join.
//
// The body's frame: X across the way the samurai looks (the body lies along it), Y away from the samurai,
// Z up; cm. Pure: no game, Windows or D3D code (fallen_ragdoll_selftest, hero_body_selftest --install).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/HeroBody.h"

namespace tsv::fallen {

namespace hb = tsv::herobody;

// --- Small vectors and turns --------------------------------------------------------------------------------

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline V3 Norm(V3 a, V3 fallback = {0.0f, 0.0f, 1.0f}) {
    const float l = Len(a);
    return l > 1.0e-6f ? a * (1.0f / l) : fallback;
}
// A unit vector at right angles to `a`.
inline V3 Perp(V3 a) { return Norm(std::fabs(a.x) < 0.8f ? Cross(a, V3{1, 0, 0}) : Cross(a, V3{0, 1, 0})); }

// A turn: m[row][col], applied to column vectors.
struct R3 {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
};
inline V3 operator*(const R3& r, V3 v) {
    return {r.m[0][0] * v.x + r.m[0][1] * v.y + r.m[0][2] * v.z, r.m[1][0] * v.x + r.m[1][1] * v.y + r.m[1][2] * v.z,
            r.m[2][0] * v.x + r.m[2][1] * v.y + r.m[2][2] * v.z};
}
inline R3 operator*(const R3& a, const R3& b) {
    R3 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    }
    return r;
}
inline R3 Transpose(const R3& a) {
    R3 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[j][i];
    }
    return r;
}
inline R3 Columns(V3 a, V3 b, V3 c) {
    R3 r;
    const V3 col[3] = {a, b, c};
    for (int j = 0; j < 3; ++j) {
        r.m[0][j] = col[j].x;
        r.m[1][j] = col[j].y;
        r.m[2][j] = col[j].z;
    }
    return r;
}
// `angle` radians about the unit `axis`.
inline R3 AxisAngle(V3 axis, float angle) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const float x = axis.x, y = axis.y, z = axis.z;
    R3 r;
    r.m[0][0] = t * x * x + c;
    r.m[0][1] = t * x * y - s * z;
    r.m[0][2] = t * x * z + s * y;
    r.m[1][0] = t * x * y + s * z;
    r.m[1][1] = t * y * y + c;
    r.m[1][2] = t * y * z - s * x;
    r.m[2][0] = t * x * z - s * y;
    r.m[2][1] = t * y * z + s * x;
    r.m[2][2] = t * z * z + c;
    return r;
}
// The least turn taking the unit `from` to the unit `to`.
inline R3 Swing(V3 from, V3 to) {
    const float c = std::max(-1.0f, std::min(1.0f, Dot(from, to)));
    const V3 axis = Cross(from, to);
    const float s = Len(axis);
    if (s < 1.0e-6f) return c > 0.0f ? R3{} : AxisAngle(Perp(from), 3.14159265f);
    return AxisAngle(axis * (1.0f / s), std::atan2(s, c));
}
// A frame from a forward-ish and an up: columns forward, left, up (the model's x, y, z).
inline R3 FrameFU(V3 forward, V3 up) {
    const V3 u = Norm(up);
    const V3 f = Norm(forward - u * Dot(forward, u), Perp(u));
    return Columns(f, Cross(u, f), u);
}
// The same from a left-ish and an up.
inline R3 FrameLU(V3 left, V3 up) {
    const V3 u = Norm(up);
    const V3 l = Norm(left - u * Dot(left, u), Perp(u));
    return Columns(Cross(l, u), l, u);
}

// Quaternions, for blending two turns (x y z w).
struct Q4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};
inline Q4 ToQuat(const R3& r) {
    const auto& m = r.m;
    Q4 q;
    const float tr = m[0][0] + m[1][1] + m[2][2];
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m[2][1] - m[1][2]) / s;
        q.y = (m[0][2] - m[2][0]) / s;
        q.z = (m[1][0] - m[0][1]) / s;
    } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        const float s = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;
        q.w = (m[2][1] - m[1][2]) / s;
        q.x = 0.25f * s;
        q.y = (m[0][1] + m[1][0]) / s;
        q.z = (m[0][2] + m[2][0]) / s;
    } else if (m[1][1] > m[2][2]) {
        const float s = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;
        q.w = (m[0][2] - m[2][0]) / s;
        q.x = (m[0][1] + m[1][0]) / s;
        q.y = 0.25f * s;
        q.z = (m[1][2] + m[2][1]) / s;
    } else {
        const float s = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;
        q.w = (m[1][0] - m[0][1]) / s;
        q.x = (m[0][2] + m[2][0]) / s;
        q.y = (m[1][2] + m[2][1]) / s;
        q.z = 0.25f * s;
    }
    return q;
}
inline R3 FromQuat(Q4 q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l > 1.0e-6f) {
        q.x /= l;
        q.y /= l;
        q.z /= l;
        q.w /= l;
    }
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    R3 r;
    r.m[0][0] = 1 - 2 * (y * y + z * z);
    r.m[0][1] = 2 * (x * y - z * w);
    r.m[0][2] = 2 * (x * z + y * w);
    r.m[1][0] = 2 * (x * y + z * w);
    r.m[1][1] = 1 - 2 * (x * x + z * z);
    r.m[1][2] = 2 * (y * z - x * w);
    r.m[2][0] = 2 * (x * z - y * w);
    r.m[2][1] = 2 * (y * z + x * w);
    r.m[2][2] = 1 - 2 * (x * x + y * y);
    return r;
}
// Normalised linear blend (the turns are close: one bone's neighbours).
inline R3 Blend(const R3& a, const R3& b, float t) {
    const Q4 qa = ToQuat(a);
    Q4 qb = ToQuat(b);
    if (qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w < 0.0f) qb = {-qb.x, -qb.y, -qb.z, -qb.w};
    return FromQuat({qa.x + (qb.x - qa.x) * t, qa.y + (qb.y - qa.y) * t, qa.z + (qb.z - qa.z) * t,
                     qa.w + (qb.w - qa.w) * t});
}

// --- The ground ----------------------------------------------------------------------------------------------

// Heights over a grid in the body's frame (cm, over the body's origin), from rays straight down. Outside the
// grid: its nearest edge.
struct Field {
    int nx = 0, ny = 0;
    float x0 = 0.0f, y0 = 0.0f, dx = 1.0f, dy = 1.0f;
    std::vector<float> h;
    std::vector<uint8_t> has;  // the ray met ground there
    float At(float x, float y) const {
        if (nx <= 0 || ny <= 0 || h.size() < static_cast<size_t>(nx) * ny) return 0.0f;
        const float fx = std::max(0.0f, std::min(static_cast<float>(nx - 1), (x - x0) / dx));
        const float fy = std::max(0.0f, std::min(static_cast<float>(ny - 1), (y - y0) / dy));
        const int i = std::min(nx - 2 < 0 ? 0 : nx - 2, static_cast<int>(fx));
        const int j = std::min(ny - 2 < 0 ? 0 : ny - 2, static_cast<int>(fy));
        const float tx = nx > 1 ? fx - static_cast<float>(i) : 0.0f, ty = ny > 1 ? fy - static_cast<float>(j) : 0.0f;
        const int i1 = std::min(nx - 1, i + 1), j1 = std::min(ny - 1, j + 1);
        const float a = h[j * nx + i] + (h[j * nx + i1] - h[j * nx + i]) * tx;
        const float b = h[j1 * nx + i] + (h[j1 * nx + i1] - h[j1 * nx + i]) * tx;
        return a + (b - a) * ty;
    }
    // The ground's up (unit) there, from the heights a few cm either way.
    V3 Up(float x, float y) const {
        const float e = 5.0f;
        const float gx = (At(x + e, y) - At(x - e, y)) / (2.0f * e), gy = (At(x, y + e) - At(x, y - e)) / (2.0f * e);
        return Norm(V3{-gx, -gy, 1.0f});
    }
};

// The game's grid (DeadSamuraiGame.cpp): 7 x 5 rays, 2.64 m along the body and 1.6 m across it, more of it
// toward the samurai (where the blades are laid).
inline constexpr int kFieldNx = 7, kFieldNy = 5;
inline constexpr float kFieldX0 = -132.0f, kFieldDx = 44.0f, kFieldY0 = -100.0f, kFieldDy = 40.0f;
inline constexpr float kFieldMostFromMiddleCm = 80.0f;  // a ray farther above or below the middle's: not ground
inline constexpr float kFieldSpikeCm = 45.0f;           // a ray this far above all its neighbours: a bush or branch
inline constexpr float kFieldLeastShare = 0.7f;         // at least this share of the rays must answer

inline Field GameGrid() {
    Field f;
    f.nx = kFieldNx;
    f.ny = kFieldNy;
    f.x0 = kFieldX0;
    f.dx = kFieldDx;
    f.y0 = kFieldY0;
    f.dy = kFieldDy;
    f.h.assign(static_cast<size_t>(f.nx) * f.ny, 0.0f);
    f.has.assign(f.h.size(), 0);
    return f;
}
// The grid point `k`'s place in the body's frame.
inline void Spot(const Field& f, int k, float* x, float* y) {
    *x = f.x0 + static_cast<float>(k % f.nx) * f.dx;
    *y = f.y0 + static_cast<float>(k / f.nx) * f.dy;
}

// The rays' answers made whole: a height too far from the middle's or a spike over all its neighbours is
// dropped, then each missing one takes its answered neighbours' mean. `middle`: the place's own height (the
// body's frame). False (`why`) when too few answered.
inline bool Complete(Field* f, float middle, int* answered, const char** why) {
    const int n = f->nx * f->ny;
    *answered = 0;
    if (n <= 0 || static_cast<int>(f->h.size()) < n || static_cast<int>(f->has.size()) < n) {
        return (*why = "no grid", false);
    }
    for (int k = 0; k < n; ++k) {
        if (f->has[k] && (!std::isfinite(f->h[k]) || std::fabs(f->h[k] - middle) > kFieldMostFromMiddleCm)) f->has[k] = 0;
    }
    std::vector<uint8_t> spike(n, 0);
    for (int k = 0; k < n; ++k) {
        if (!f->has[k]) continue;
        const int i = k % f->nx, j = k / f->nx;
        int around = 0;
        bool above = true;
        for (int d = 0; d < 4; ++d) {
            const int a = i + (d == 0) - (d == 1), b = j + (d == 2) - (d == 3);
            if (a < 0 || b < 0 || a >= f->nx || b >= f->ny || !f->has[b * f->nx + a]) continue;
            ++around;
            above = above && f->h[k] - f->h[b * f->nx + a] > kFieldSpikeCm;
        }
        spike[k] = around >= 2 && above;
    }
    for (int k = 0; k < n; ++k) {
        if (spike[k]) f->has[k] = 0;
        *answered += f->has[k] != 0;
    }
    if (*answered < static_cast<int>(std::ceil(kFieldLeastShare * static_cast<float>(n)))) {
        return (*why = "too few of the ground's rays met ground", false);
    }
    std::vector<uint8_t> known(f->has.begin(), f->has.begin() + n);
    for (int pass = 0; pass < n; ++pass) {
        bool any = false;
        std::vector<uint8_t> next = known;
        for (int k = 0; k < n; ++k) {
            if (known[k]) continue;
            const int i = k % f->nx, j = k / f->nx;
            float sum = 0.0f;
            int c = 0;
            for (int d = 0; d < 4; ++d) {
                const int a = i + (d == 0) - (d == 1), b = j + (d == 2) - (d == 3);
                if (a < 0 || b < 0 || a >= f->nx || b >= f->ny || !known[b * f->nx + a]) continue;
                sum += f->h[b * f->nx + a];
                ++c;
            }
            if (c) {
                f->h[k] = sum / static_cast<float>(c);
                next[k] = 1;
                any = true;
            }
        }
        known.swap(next);
        if (!any) break;
    }
    *why = "";
    return true;
}

// The ground's slope (degrees) from the plane that fits the grid best.
inline float SlopeDegrees(const Field& f) {
    double sx = 0, sy = 0, sz = 0, sxx = 0, syy = 0, sxy = 0, sxz = 0, syz = 0;
    const int n = f.nx * f.ny;
    if (n < 3 || static_cast<int>(f.h.size()) < n) return 0.0f;
    for (int k = 0; k < n; ++k) {
        float x, y;
        Spot(f, k, &x, &y);
        const double z = f.h[k];
        sx += x;
        sy += y;
        sz += z;
        sxx += double(x) * x;
        syy += double(y) * y;
        sxy += double(x) * y;
        sxz += x * z;
        syz += y * z;
    }
    // Centred normal equations for z = a x + b y + c.
    const double mx = sx / n, my = sy / n, mz = sz / n;
    const double cxx = sxx / n - mx * mx, cyy = syy / n - my * my, cxy = sxy / n - mx * my;
    const double cxz = sxz / n - mx * mz, cyz = syz / n - my * mz;
    const double det = cxx * cyy - cxy * cxy;
    if (std::fabs(det) < 1.0e-9) return 0.0f;
    const double a = (cxz * cyy - cyz * cxy) / det, b = (cyz * cxx - cxz * cxy) / det;
    return static_cast<float>(std::atan(std::sqrt(a * a + b * b)) * 57.29578);
}

// --- The ragdoll ---------------------------------------------------------------------------------------------

enum Point {
    kHips, kLHip, kRHip, kPFront, kSpine, kChest, kNeck, kLSh, kRSh, kCFront, kHead, kCrown, kFace, kLEar, kREar,
    kLElbow, kLWrist, kLHand, kRElbow, kRWrist, kRHand, kLKnee, kLAnkle, kLToe, kRKnee, kRAnkle, kRToe,
    kPoints
};

struct PointDef {
    int joint;       // Jin's joint (Appearance.h kRoles)
    float off[3];    // from the joint in the rest pose (the model's: forward x, left y, up z)
    float mass;      // kg
    float radius;    // cm: the body's thickness there, on the ground
};
// The thicknesses from the default look's mesh (the torso's back 14-23 cm behind the spine's joints with its
// armour, 18-25 cm in front; the head 9 cm behind its joint).
inline constexpr PointDef kPointDefs[kPoints] = {
    {3, {0, 0, 0}, 10.0f, 18.0f},     // hips
    {595, {0, 0, 0}, 5.0f, 13.0f},    // left hip socket
    {616, {0, 0, 0}, 5.0f, 13.0f},    // right hip socket
    {3, {12, 0, -6}, 3.0f, 12.0f},    // the belly's front
    {7, {0, 0, 0}, 8.0f, 20.0f},      // spine (spine2): the waist's ball joint
    {10, {0, 0, 0}, 8.0f, 19.0f},     // chest
    {12, {0, 0, 0}, 2.0f, 7.0f},      // neck: the head's ball joint
    {499, {0, 0, 0}, 3.0f, 8.0f},     // left shoulder (upper arm)
    {546, {0, 0, 0}, 3.0f, 8.0f},     // right shoulder
    {10, {10, 0, 2}, 3.0f, 9.0f},     // the chest's front
    {17, {0, 0, 0}, 3.0f, 9.0f},      // head (the skull's joint)
    {17, {0, 0, 12}, 1.0f, 7.0f},     // the crown
    {17, {10, 0, 1}, 1.0f, 6.0f},     // the face
    {17, {0, 7, 2}, 0.5f, 6.0f},      // the left ear
    {17, {0, -7, 2}, 0.5f, 6.0f},     // the right ear
    {505, {0, 0, 0}, 2.0f, 5.0f},     // left elbow
    {513, {0, 0, 0}, 1.2f, 4.0f},     // left wrist
    {521, {0, 0, 0}, 0.5f, 3.0f},     // left hand (the middle finger's base)
    {553, {0, 0, 0}, 2.0f, 5.0f},     // right elbow
    {561, {0, 0, 0}, 1.2f, 4.0f},     // right wrist
    {569, {0, 0, 0}, 0.5f, 3.0f},     // right hand
    {596, {0, 0, 0}, 5.0f, 7.0f},     // left knee
    {597, {0, 0, 0}, 3.0f, 6.0f},     // left ankle
    {598, {0, 0, 0}, 0.8f, 4.0f},     // left toe (ball)
    {617, {0, 0, 0}, 5.0f, 7.0f},     // right knee
    {618, {0, 0, 0}, 3.0f, 6.0f},     // right ankle
    {619, {0, 0, 0}, 0.8f, 4.0f},     // right toe
};

// The rigid sets (every pair a stick), the limbs' sticks.
inline constexpr int kPelvisSet[] = {kHips, kLHip, kRHip, kPFront, kSpine};
inline constexpr int kChestSet[] = {kSpine, kChest, kNeck, kLSh, kRSh, kCFront};
inline constexpr int kHeadSet[] = {kNeck, kHead, kCrown, kFace, kLEar, kREar};
inline constexpr int kLimbSticks[][2] = {{kLSh, kLElbow},  {kLElbow, kLWrist}, {kLWrist, kLHand}, {kRSh, kRElbow},
                                         {kRElbow, kRWrist}, {kRWrist, kRHand}, {kLHip, kLKnee},  {kLKnee, kLAnkle},
                                         {kLAnkle, kLToe},   {kRHip, kRKnee},   {kRKnee, kRAnkle}, {kRAnkle, kRToe}};

// Each joint's parent chain the ragdoll needs (a skeleton that is not Jin's is refused): joint, ancestor.
inline constexpr int kChains[][2] = {{7, 3},     {10, 7},     {12, 10},    {17, 12},    {499, 10},   {505, 499},
                                     {513, 505}, {521, 513},  {546, 10},   {553, 546},  {561, 553},  {569, 561},
                                     {595, 3},   {596, 595},  {597, 596},  {598, 597},  {616, 3},    {617, 616},
                                     {618, 617}, {619, 618}};

// The bones the joints follow.
enum Bone {
    kPelvisB, kChestB, kHeadB, kLUpper, kLFore, kLHandB, kRUpper, kRFore, kRHandB,
    kLThigh, kLShin, kLFoot, kRThigh, kRShin, kRFoot, kBones
};
struct BoneDef {
    int joint;   // the joint that starts it (its subtree follows, but for the next bones')
    int anchor;  // its point at the joint
    int end;     // its far point (limbs), -1 for the rigid sets
    int parent;  // the bone it hangs from, -1 none
};
inline constexpr BoneDef kBoneDefs[kBones] = {
    {3, kHips, -1, -1},          {7, kSpine, -1, kPelvisB},       {17, kNeck, -1, kChestB},
    {499, kLSh, kLElbow, kChestB}, {505, kLElbow, kLWrist, kLUpper}, {513, kLWrist, kLHand, kLFore},
    {546, kRSh, kRElbow, kChestB}, {553, kRElbow, kRWrist, kRUpper}, {561, kRWrist, kRHand, kRFore},
    {595, kLHip, kLKnee, kPelvisB}, {596, kLKnee, kLAnkle, kLThigh}, {597, kLAnkle, kLToe, kLShin},
    {616, kRHip, kRKnee, kPelvisB}, {617, kRKnee, kRAnkle, kRThigh}, {618, kRAnkle, kRToe, kRShin},
};
// Joints between two bones: their turn and place blended (the spine's, the neck's, the shoulders' helpers).
struct BlendDef {
    int joint, a, b;
    float t;
};
inline constexpr BlendDef kBlends[] = {
    {4, kPelvisB, kChestB, 0.3f},   {5, kPelvisB, kChestB, 0.65f},  {12, kChestB, kHeadB, 0.1f},
    {13, kChestB, kHeadB, 0.3f},    {14, kChestB, kHeadB, 0.5f},    {15, kChestB, kHeadB, 0.7f},
    {16, kChestB, kHeadB, 0.85f},   {538, kChestB, kLUpper, 0.5f},  {539, kChestB, kLUpper, 0.5f},
    {540, kChestB, kLUpper, 0.5f},  {541, kChestB, kLUpper, 0.25f}, {542, kChestB, kLUpper, 0.25f},
    {586, kChestB, kRUpper, 0.5f},  {587, kChestB, kRUpper, 0.5f},  {588, kChestB, kRUpper, 0.5f},
    {589, kChestB, kRUpper, 0.25f}, {590, kChestB, kRUpper, 0.25f},
};

inline constexpr float kStep = 1.0f / 120.0f;
inline constexpr int kMostSteps = 480;          // the fall: 4 s at most
inline constexpr int kIterations = 20;
inline constexpr float kGravity = 981.0f;       // cm/s^2
inline constexpr float kDamping = 0.995f;       // a step's velocity kept in the fall (the first second)...
inline constexpr float kSettleDamping = 0.97f;  // ...in the next...
inline constexpr float kStillDamping = 0.9f;    // ...in the next half...
inline constexpr float kLastDamping = 0.6f;     // ...and after (the body comes to rest)
inline constexpr int kLastStep = 360;           // (from this step on)
inline constexpr int kRelaxStep = 200;          // then the knees fall outward a little (a dead body's legs)
inline constexpr float kStirAllCm = 0.25f;      // and until kLastStep every point is stirred this much a step at
                                                // most (seeded): nothing stays propped on a limb like a strut
inline constexpr float kRelaxCm = 0.8f;         // at this much a step...
inline constexpr float kKneeUpCm = 12.0f;       // ...and for 1 s more while a knee stands this far over its hip and ankle
inline constexpr float kMostSpeedCm = 5.0f;     // the most a point moves in a step (6 m/s: a fall's)
inline constexpr float kLimitShare = 0.5f;      // of a limit's correction taken each pass (a softer solve)
inline constexpr float kFriction = 0.7f;        // of a step's sliding taken away on the ground...
inline constexpr float kStickCm = 0.05f;        // ...all of it when less than this (it holds on a slope)
inline constexpr float kFootFriction = 0.25f;   // the feet slide (a raised knee falls, the leg straightens)
inline constexpr float kMostMoveCm = 6.0f;      // the most a point moves in a step, its corrections included
inline constexpr float kRestCm = 0.02f;         // no point moved more than this in a step...
inline constexpr int kRestSteps = 40;           // ...this many steps in a row: at rest (else the whole time)
inline constexpr float kStirCm = 3.0f;          // a point still moving this much a step at the end: not settled
inline constexpr int kTries = 3;                // falls tried
inline constexpr int kMostRestSteps = 120;      // moved to the place: 1 s to rest there
inline constexpr double kTouching = 0.04;       // the share of the mesh's vertices that touch the ground
inline constexpr float kMostShiftCm = 15.0f;    // OnGround moves the mesh at most this far

enum Lying { kOnBack, kOnSide, kOnFront };
inline const char* LyingName(int l) { return l == kOnBack ? "back" : l == kOnSide ? "side" : "front"; }

struct Result {
    bool ok = false;
    const char* why = "";
    int steps = 0;               // the steps of the run kept, to rest
    int tries = 0;               // falls run (a fall that does not come to rest is run again, another seed's)
    int lying = kOnBack;
    float hipsAbove = 0.0f;      // the hips' joint over the ground under it (cm)
    V3 p[kPoints];               // the points settled (the body's frame)
    float lo[2] = {}, hi[2] = {};  // the points' footprint (x, y), their radii included
    std::vector<hb::M4> skin;    // each joint: from the rest model into the body's frame
};

// A small seeded random (xorshift32).
struct Random {
    uint32_t s;
    explicit Random(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    float Next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s >> 8) / 16777216.0f;
    }
    float Range(float a, float b) { return a + (b - a) * Next(); }
};

namespace detail {

inline V3 RestOf(const hb::M4& m) { return {m.m[0][3], m.m[1][3], m.m[2][3]}; }
inline V3 ApplyM(const hb::M4& m, V3 p) {
    float in[3] = {p.x, p.y, p.z}, out[3];
    hb::Apply(m, in, 1.0f, out);
    return {out[0], out[1], out[2]};
}

struct Sim {
    V3 x[kPoints], prev[kPoints], q[kPoints];  // now, a step ago, the rest (the model's)
    float w[kPoints] = {}, r[kPoints] = {};
    uint32_t stir = 1;  // the seeded stirring's state
    struct Stick {
        int a, b;
        float rest;
    };
    std::vector<Stick> sticks;
    bool touching[kPoints] = {};
    const Field* field = nullptr;

    void AddSet(const int* set, int n) {
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) sticks.push_back({set[i], set[j], Len(q[set[i]] - q[set[j]])});
        }
    }
    void Sticks() {
        for (const Stick& s : sticks) {
            const V3 d = x[s.b] - x[s.a];
            const float l = Len(d), ws = w[s.a] + w[s.b];
            if (l < 1.0e-6f || ws <= 0.0f) continue;
            const V3 c = d * ((l - s.rest) / (l * ws));
            x[s.a] = x[s.a] + c * w[s.a];
            x[s.b] = x[s.b] - c * w[s.b];
        }
    }
    // The rest frames' turns now.
    R3 Pelvis() const {
        return FrameLU(x[kLHip] - x[kRHip], x[kSpine] - x[kHips]) *
               Transpose(FrameLU(q[kLHip] - q[kRHip], q[kSpine] - q[kHips]));
    }
    R3 Chest() const {
        return FrameLU(x[kLSh] - x[kRSh], x[kNeck] - x[kSpine]) *
               Transpose(FrameLU(q[kLSh] - q[kRSh], q[kNeck] - q[kSpine]));
    }
    R3 Head() const {
        return FrameFU(x[kFace] - x[kHead], x[kCrown] - x[kHead]) *
               Transpose(FrameFU(q[kFace] - q[kHead], q[kCrown] - q[kHead]));
    }
    // A limb bone's turn: the least from its parent's, `parent` the parent's turn now.
    R3 Limb(const R3& parent, int a, int b) const {
        const V3 rest = Norm(q[b] - q[a]), now = Norm(x[b] - x[a]);
        return Swing(Norm(parent * rest), now) * parent;
    }
    // A limit's move of a point: never into the ground (a limit the ground does not allow stays unmet, so
    // the two do not push the point to and fro).
    void Move(int i, V3 by) {
        V3 to = x[i] + by;
        const float floor = field->At(to.x, to.y) + r[i];
        if (to.z < floor) to.z = std::max(floor, std::min(x[i].z, floor));
        x[i] = to;
    }
    // The child point kept within `most` radians of `axis` about the pivot.
    void Cone(int pivot, int child, V3 axis, float most) {
        const V3 d = x[child] - x[pivot];
        const float l = Len(d);
        if (l < 1.0e-6f) return;
        const V3 dn = d * (1.0f / l);
        const float angle = std::acos(std::max(-1.0f, std::min(1.0f, Dot(dn, axis))));
        if (angle <= most) return;
        V3 k = Cross(dn, axis);
        k = Len(k) < 1.0e-6f ? Perp(dn) : Norm(k);
        const V3 target = x[pivot] + (AxisAngle(k, angle - most) * dn) * l;
        const float ws = w[child] + w[pivot];
        if (ws <= 0.0f) return;
        const V3 c = (target - x[child]) * kLimitShare;
        Move(child, c * (w[child] / ws));
        Move(pivot, c * -(w[pivot] / ws));
    }
    // A one-way hinge with play: the child bone (b->c), once bent, bends within `most` radians of `back` (the
    // parent bone's backward, unit, across it) about the parent bone (`along`): the hip's twist gives the knee
    // that much play, and it never bends forward.
    void Hinge(int b, int c, V3 along, V3 back, float most) {
        const V3 s = x[c] - x[b];
        const float l = Len(s);
        if (l < 1.0e-6f) return;
        const V3 sn = s * (1.0f / l);
        const float a = Dot(sn, along);
        const V3 p = sn - along * a;
        const float pl = Len(p);
        if (pl < 0.17f) return;  // nearly straight: any way
        const V3 side = Cross(along, back);
        const float phi = std::atan2(Dot(p, side), Dot(p, back));
        if (std::fabs(phi) <= most) return;
        const float to = phi > 0.0f ? most : -most;
        const V3 want = (along * a + (back * std::cos(to) + side * std::sin(to)) * pl) * l;
        Move(c, (want - s) * kLimitShare);
    }
    // The child bone (b->c) leans at least `least` along `f`.
    void AtLeast(int b, int c, V3 f, float least) {
        const V3 s = x[c] - x[b];
        const float l = Len(s);
        if (l < 1.0e-6f) return;
        const float fc = Dot(s * (1.0f / l), f);
        if (fc < least) Move(c, f * ((least - fc) * l * kLimitShare));
    }
    void Limits() {
        const R3 rp = Pelvis(), rc = Chest();
        constexpr float kDeg = 3.14159265f / 180.0f;
        // The waist and the neck.
        Cone(kSpine, kNeck, Norm(rp * (q[kNeck] - q[kSpine])), 40.0f * kDeg);
        Cone(kSpine, kCFront, Norm(rp * (q[kCFront] - q[kSpine])), 40.0f * kDeg);
        Cone(kNeck, kCrown, Norm(rc * (q[kCrown] - q[kNeck])), 45.0f * kDeg);
        Cone(kNeck, kFace, Norm(rc * (q[kFace] - q[kNeck])), 60.0f * kDeg);
        // The shoulders: about out, down and forward of the T-pose's straight out.
        const V3 forward = {1, 0, 0};
        Cone(kLSh, kLElbow, Norm(rc * Norm(V3{0.45f, 0.55f, -0.7f})), 110.0f * kDeg);
        Cone(kRSh, kRElbow, Norm(rc * Norm(V3{0.45f, -0.55f, -0.7f})), 110.0f * kDeg);
        // The elbows: at most 145 degrees, not backwards.
        for (int side = 0; side < 2; ++side) {
            const int sh = side ? kRSh : kLSh, el = side ? kRElbow : kLElbow, wr = side ? kRWrist : kLWrist;
            const int hand = side ? kRHand : kLHand;
            const R3 upper = Limb(rc, sh, el);
            const V3 along = Norm(x[el] - x[sh]);
            Cone(el, wr, along, 145.0f * kDeg);
            AtLeast(el, wr, Norm(upper * forward), -0.3f);
            Cone(wr, hand, Norm(x[wr] - x[el]), 70.0f * kDeg);
        }
        // The hips, the knees (one way), the ankles.
        Cone(kLHip, kLKnee, Norm(rp * Norm(V3{0.35f, 0.2f, -0.91f})), 55.0f * kDeg);
        Cone(kRHip, kRKnee, Norm(rp * Norm(V3{0.35f, -0.2f, -0.91f})), 55.0f * kDeg);
        for (int side = 0; side < 2; ++side) {
            const int hip = side ? kRHip : kLHip, knee = side ? kRKnee : kLKnee, ankle = side ? kRAnkle : kLAnkle;
            const int toe = side ? kRToe : kLToe;
            const R3 thigh = Limb(rp, hip, knee);
            const V3 along = Norm(x[knee] - x[hip]);
            V3 f = thigh * forward;
            f = Norm(f - along * Dot(f, along), Perp(along));
            Hinge(knee, ankle, along, f * -1.0f, 75.0f * kDeg);
            Cone(knee, ankle, along, 125.0f * kDeg);
            const R3 shin = Limb(thigh, knee, ankle);
#ifndef FALLEN_NO_ANKLE
            Cone(ankle, toe, Norm(shin * (q[toe] - q[ankle])), 35.0f * kDeg);
#endif
        }
    }
    // A point pushed out of a capsule (a..b, radius `cr`).
    // Both sides move, by their masses (the capsule's ends by where along it).
    void OutOf(int p, int a, int b, float cr) {
        const V3 ab = x[b] - x[a];
        const float l2 = Dot(ab, ab);
        const float t = l2 > 1.0e-6f ? std::max(0.0f, std::min(1.0f, Dot(x[p] - x[a], ab) / l2)) : 0.0f;
        const V3 c = x[a] + ab * t;
        const V3 d = x[p] - c;
        const float l = Len(d), most = cr + r[p];
        if (l >= most) return;
        const V3 n = l > 1.0e-4f ? d * (1.0f / l) : Perp(ab);
        const float wc = w[a] * (1.0f - t) * (1.0f - t) + w[b] * t * t, ws = w[p] + wc;
        if (ws <= 0.0f) return;
        const float push = most - l;
        x[p] = x[p] + n * (push * w[p] / ws);
        const float back = push * wc / ws;
        if (wc > 0.0f) {
            x[a] = x[a] - n * (back * w[a] * (1.0f - t) / wc);
            x[b] = x[b] - n * (back * w[b] * t / wc);
        }
    }
    void Bodies() {
        static constexpr int kArms[] = {kLElbow, kLWrist, kLHand, kRElbow, kRWrist, kRHand};
        for (const int p : kArms) {
            OutOf(p, kHips, kSpine, 12.0f);
            OutOf(p, kSpine, kChest, 12.0f);
            OutOf(p, kChest, kNeck, 9.0f);
            OutOf(p, kHead, kCrown, 8.0f);
            OutOf(p, kLHip, kLKnee, 8.0f);
            OutOf(p, kRHip, kRKnee, 8.0f);
        }
        static constexpr int kLeft[] = {kLKnee, kLAnkle, kLToe}, kRight[] = {kRKnee, kRAnkle, kRToe};
#ifndef FALLEN_NO_LEGS
        for (int k = 0; k < 3; ++k) {
            OutOf(kLeft[k], kRHip, kRKnee, 8.0f);
            OutOf(kLeft[k], kRKnee, kRAnkle, 5.0f);
            OutOf(kRight[k], kLHip, kLKnee, 8.0f);
            OutOf(kRight[k], kLKnee, kLAnkle, 5.0f);
        }
#endif
    }
    // Each point out of the ground along the ground's up (its radius over the ground's plane there).
    void Ground() {
        for (int i = 0; i < kPoints; ++i) {
            const V3 up = field->Up(x[i].x, x[i].y);
            const float gap = (x[i].z - field->At(x[i].x, x[i].y)) * up.z - r[i];
            if (gap < 0.0f) {
                x[i] = x[i] - up * gap;
                touching[i] = true;
            }
        }
    }
    // One step; the most any point moved.
    float Step(int n) {
        const float damping = n < 120 ? kDamping : n < 240 ? kSettleDamping : n < kLastStep ? kStillDamping : kLastDamping;
        if (n >= kRelaxStep && n < kLastStep) {
            // A body propped on a limb is not at rest: stirred a little, it falls the rest of the way.
            Random rnd(stir);
            for (int i = 0; i < kPoints; ++i) {
                prev[i] = prev[i] - V3{rnd.Range(-1.0f, 1.0f), rnd.Range(-1.0f, 1.0f), rnd.Range(-1.0f, 0.5f)} * kStirAllCm;
            }
            stir = rnd.s;
        }
        if (n >= kRelaxStep && n < kRelaxStep + 120) {
            // A knee still standing up falls outward (no muscle holds it).
            const V3 left = Pelvis() * V3{0, 1, 0};
            for (int side = 0; side < 2; ++side) {
                const int hip = side ? kRHip : kLHip, knee = side ? kRKnee : kLKnee, ankle = side ? kRAnkle : kLAnkle;
                const float up = x[knee].z - std::max(x[hip].z, x[ankle].z);
                if (up > kKneeUpCm) prev[knee] = prev[knee] - left * ((side ? -1.0f : 1.0f) * kRelaxCm);
            }
        }
        for (int i = 0; i < kPoints; ++i) {
            V3 v = (x[i] - prev[i]) * damping;
            const float speed = Len(v);
            if (speed > kMostSpeedCm) v = v * (kMostSpeedCm / speed);
            prev[i] = x[i];
            x[i] = x[i] + v;
            x[i].z -= kGravity * kStep * kStep;
            touching[i] = false;
        }
        for (int it = 0; it < kIterations; ++it) {
            Limits();
            Bodies();
            Ground();
            Sticks();
        }
        Ground();
        float most = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            if (touching[i]) {
                // Friction: a little sliding along the ground stopped, more of it slowed.
                const V3 up = field->Up(x[i].x, x[i].y);
                const V3 d = x[i] - prev[i];
                const V3 slide = d - up * Dot(d, up);
                const float l = Len(slide);
                const bool foot = i == kLAnkle || i == kLToe || i == kRAnkle || i == kRToe;
                x[i] = x[i] - (l < kStickCm && !foot ? slide : slide * (foot ? kFootFriction : kFriction));
            }
            V3 d = x[i] - prev[i];
            const float l = Len(d);
            if (l > kMostMoveCm) {
                // A correction this large would throw the body: the rest of it at the next steps.
                x[i] = prev[i] + d * (kMostMoveCm / l);
            }
            most = std::max(most, std::min(l, kMostMoveCm));
        }
        return most;
    }
};

// The run from a start at `start` (the body's frame, xy) facing `facing` (radians), tipped toward `fall`.
struct Start {
    float at[2];
    float facing, fall, tip, spin;
    float arms[2][3];  // each arm flung (cm a step: out, up, forward of the body)
    float knees[2];    // each knee given way forward (cm a step)
    float yaw;         // the body turning about the up through its hips (radians a second)
};

// `q`: the points in the dead pose (the start, and every bone's reference).
inline bool Run(const V3 q[kPoints], const Field& field, const Start& s, Sim* sim, int* steps, const char** why) {
    sim->field = &field;
    sim->stir = static_cast<uint32_t>(std::fabs(s.yaw) * 1.0e6f) + 1u;
    for (int i = 0; i < kPoints; ++i) {
        sim->q[i] = q[i];
        sim->w[i] = 1.0f / kPointDefs[i].mass;
        sim->r[i] = kPointDefs[i].radius;
    }
    sim->sticks.clear();
    sim->AddSet(kPelvisSet, static_cast<int>(sizeof(kPelvisSet) / sizeof(int)));
    sim->AddSet(kChestSet, static_cast<int>(sizeof(kChestSet) / sizeof(int)));
    sim->AddSet(kHeadSet, static_cast<int>(sizeof(kHeadSet) / sizeof(int)));
    for (const auto& l : kLimbSticks) sim->sticks.push_back({l[0], l[1], Len(q[l[0]] - q[l[1]])});
    // Standing at the start, facing `facing`, its soles on the ground there; tipped by `tip` toward `fall`
    // about the feet, turning that way at `spin` radians a second.
    const V3 up{0, 0, 1};
    const R3 face = AxisAngle(up, s.facing);
    const V3 fall = {std::cos(s.fall), std::sin(s.fall), 0.0f};
    const V3 axis = Cross(up, fall);
    const R3 tip = AxisAngle(axis, s.tip);
    const V3 feet = {s.at[0], s.at[1], field.At(s.at[0], s.at[1]) + 0.5f};
    const V3 feetModel = (q[kLAnkle] + q[kRAnkle]) * 0.5f;
    for (int i = 0; i < kPoints; ++i) {
        V3 d = q[i] - V3{feetModel.x, feetModel.y, 0.0f};
        d = tip * (face * d);
        sim->x[i] = feet + d;
        const V3 v = Cross(axis * s.spin, sim->x[i] - feet);
        sim->prev[i] = sim->x[i] - v * kStep;
    }
    // A fall is not a plank's: the arms flung, the knees giving way, the body turning as it goes.
    const V3 forward = face * V3{1, 0, 0}, left = face * V3{0, 1, 0};
    const V3 hips = sim->x[kHips];
    for (int i = 0; i < kPoints; ++i) {
        const V3 v = Cross(up * (s.yaw * kStep), sim->x[i] - hips);
        sim->prev[i] = sim->prev[i] - v;
    }
    static constexpr int kArm[2][3] = {{kLElbow, kLWrist, kLHand}, {kRElbow, kRWrist, kRHand}};
    static constexpr float kShare[3] = {0.5f, 0.9f, 1.0f};
    for (int side = 0; side < 2; ++side) {
        const V3 out = side ? left * -1.0f : left;
        const V3 v = out * s.arms[side][0] + up * s.arms[side][1] + forward * s.arms[side][2];
        for (int k = 0; k < 3; ++k) sim->prev[kArm[side][k]] = sim->prev[kArm[side][k]] - v * kShare[k];
    }
    sim->prev[kLKnee] = sim->prev[kLKnee] - forward * s.knees[0];
    sim->prev[kRKnee] = sim->prev[kRKnee] - forward * s.knees[1];
    int still = 0;
    float most = 1.0e30f;
    int n = 0;
    for (; n < kMostSteps; ++n) {
        most = sim->Step(n);
        for (int i = 0; i < kPoints; ++i) {
            if (!std::isfinite(sim->x[i].x) || !std::isfinite(sim->x[i].y) || !std::isfinite(sim->x[i].z)) {
                return (*why = "the simulation blew up (not a number)", false);
            }
        }
        still = most < kRestCm ? still + 1 : 0;
        if (n > 240 && still >= kRestSteps) break;
    }
    *steps = n < kMostSteps ? n + 1 : n;
    if (most > kStirCm) return (*why = "still moving after 3.5 s", false);
    // The sticks made exact, the ground kept.
    for (int it = 0; it < 60; ++it) {
        sim->Sticks();
        sim->Ground();
    }
    sim->Sticks();
    return true;
}

// The fallen body moved by `by` (xy), lifted clear of the ground there, and let rest (from still).
inline bool Rest(const Field& field, V3 by, Sim* sim, int* steps, const char** why) {
    float lift = 0.0f;
    for (int i = 0; i < kPoints; ++i) {
        sim->x[i] = sim->x[i] + by;
        lift = std::max(lift, field.At(sim->x[i].x, sim->x[i].y) + sim->r[i] - sim->x[i].z);
    }
    for (int i = 0; i < kPoints; ++i) {
        sim->x[i].z += lift;
        sim->prev[i] = sim->x[i];
    }
    int still = 0, n = 0;
    float most = 0.0f;
    for (; n < kMostRestSteps; ++n) {
        most = sim->Step(kMostSteps + n);
        still = most < kRestCm ? still + 1 : 0;
        if (still >= kRestSteps) break;
    }
    *steps = n < kMostRestSteps ? n + 1 : n;
    if (most > kStirCm) return (*why = "not at rest where it was moved to", false);
    for (int it = 0; it < 60; ++it) {
        sim->Sticks();
        sim->Ground();
    }
    sim->Sticks();
    return true;
}

}  // namespace detail

// Jin's skeleton is the one this code knows: 655 joints, the parent chains it needs.
inline bool KnowsSkeleton(const std::vector<hb::Joint>& joints, const char** why) {
    if (joints.size() != 655) return (*why = "the skeleton is not the grown Jin's (655 joints)", false);
    for (const auto& c : kChains) {
        int j = c[0], guard = 0;
        while (j >= 0 && j != c[1] && guard++ < 1024) j = joints[j].parent;
        if (j != c[1]) return (*why = "the skeleton's chains are not Jin's", false);
    }
    return true;
}

// The settle. `rest` (HeroBody.h RestPose) and `dead` (DeadPose: the arms down, the start) of `joints`;
// `field` the ground in the body's frame; `seed` this body's own. Into `out`: the settled points, the skin of
// every joint (from the rest model into the body's frame), how it lies. False (`out->why`): DeadPose stays.
inline bool Settle(const std::vector<hb::Joint>& joints, const std::vector<hb::M4>& rest,
                   const std::vector<hb::M4>& dead, const Field& field, uint32_t seed, Result* out) {
    *out = Result{};
    if (!KnowsSkeleton(joints, &out->why)) return false;
    if (rest.size() != joints.size() || dead.size() != joints.size()) return (out->why = "the poses' sizes", false);
    if (field.nx < 1 || field.ny < 1) return (out->why = "no ground", false);
    // The dead pose (the arms down) is the reference: every bone's turn is from it (no limb near a half
    // turn from it, where the least turn would flip), and each joint's skin is its turn after the dead pose's.
    std::vector<hb::M4> deadSkin(joints.size());
    for (size_t j = 0; j < joints.size(); ++j) deadSkin[j] = hb::Mul(dead[j], hb::Inverse(rest[j]));
    V3 q[kPoints];
    for (int i = 0; i < kPoints; ++i) {
        const PointDef& p = kPointDefs[i];
        q[i] = detail::ApplyM(deadSkin[p.joint], detail::RestOf(rest[p.joint]) + V3{p.off[0], p.off[1], p.off[2]});
    }
    constexpr float kPi = 3.14159265f;
    detail::Sim sim;
    int fell = 0, rested = 0;
    const auto footprint = [&](float lo[2], float hi[2]) {
        lo[0] = lo[1] = 1e30f;
        hi[0] = hi[1] = -1e30f;
        for (int i = 0; i < kPoints; ++i) {
            lo[0] = std::min(lo[0], sim.x[i].x - sim.r[i]);
            hi[0] = std::max(hi[0], sim.x[i].x + sim.r[i]);
            lo[1] = std::min(lo[1], sim.x[i].y - sim.r[i]);
            hi[1] = std::max(hi[1], sim.x[i].y + sim.r[i]);
        }
    };
    // A fall that does not come to rest (a rare tangle of limits and ground) is fallen again with the next seed.
    bool settled = false;
    for (out->tries = 1; out->tries <= kTries && !settled; ++out->tries) {
        Random rnd(seed + static_cast<uint32_t>(out->tries - 1) * 0x9E3779B9u);
        detail::Start s;
        // Facing along the body's X either way; falling back, up to 40 degrees to a side (a side landing then).
        s.facing = rnd.Next() < 0.5f ? 0.0f : kPi;
        s.fall = s.facing + kPi + rnd.Range(-40.0f, 40.0f) * kPi / 180.0f;
        s.tip = rnd.Range(25.0f, 45.0f) * kPi / 180.0f;
        s.spin = rnd.Range(1.5f, 2.5f);
        for (int side = 0; side < 2; ++side) {
            s.arms[side][0] = rnd.Range(0.3f, 1.6f);
            s.arms[side][1] = rnd.Range(0.0f, 1.4f);
            s.arms[side][2] = rnd.Range(-0.6f, 0.6f);
            s.knees[side] = rnd.Range(0.0f, 0.3f);
        }
        s.yaw = rnd.Range(-1.2f, 1.2f);
        // The fall from where a fall back of this length ends about the middle; then the fallen body moved so
        // its middle is the place, and let rest on the ground there.
        const float reach = 85.0f;
        s.at[0] = -std::cos(s.fall) * reach;
        s.at[1] = -std::sin(s.fall) * reach;
        if (!detail::Run(q, field, s, &sim, &fell, &out->why)) continue;
        float lo[2], hi[2];
        footprint(lo, hi);
        settled = detail::Rest(field, V3{-0.5f * (lo[0] + hi[0]), -0.5f * (lo[1] + hi[1]), 0.0f}, &sim, &rested, &out->why);
    }
    --out->tries;
    if (!settled) return false;
    footprint(out->lo, out->hi);
    out->steps = fell + rested;
    for (int i = 0; i < kPoints; ++i) out->p[i] = sim.x[i];
    // Every point on or over the ground.
    for (int i = 0; i < kPoints; ++i) {
        if (sim.x[i].z - sim.r[i] < field.At(sim.x[i].x, sim.x[i].y) - 1.0f) return (out->why = "a bone under the ground", false);
    }
    // The bones' turns.
    R3 turn[kBones];
    turn[kPelvisB] = sim.Pelvis();
    turn[kChestB] = sim.Chest();
    turn[kHeadB] = sim.Head();
    constexpr float kDeg = kPi / 180.0f;
    for (int b = kLUpper; b < kBones; ++b) {
        const BoneDef& d = kBoneDefs[b];
        turn[b] = sim.Limb(turn[d.parent], d.anchor, d.end);
        // The upper arm and the thigh twisted so the elbow and the knee bend their own way (a bent limb).
        const bool upper = b == kLUpper || b == kRUpper, thigh = b == kLThigh || b == kRThigh;
        if (!upper && !thigh) continue;
        const int next = d.end, last = kBoneDefs[b + 1].end;
        const V3 along = Norm(sim.x[next] - sim.x[d.anchor]), lower = Norm(sim.x[last] - sim.x[next]);
        const float bend = std::acos(std::max(-1.0f, std::min(1.0f, Dot(along, lower))));
        const float weight = std::max(0.0f, std::min(1.0f, (bend - 8.0f * kDeg) / (17.0f * kDeg)));
        if (weight <= 0.0f) continue;
        const V3 restAlong = Norm(sim.q[next] - sim.q[d.anchor]);
        const V3 restHinge = Norm(Cross(restAlong, upper ? V3{1, 0, 0} : V3{-1, 0, 0}));
        const V3 hinge = Norm(Cross(along, lower));
        V3 hs = turn[b] * restHinge;
        hs = Norm(hs - along * Dot(hs, along));
        const float phi = std::atan2(Dot(Cross(hs, hinge), along), Dot(hs, hinge));
        turn[b] = AxisAngle(along, weight * phi) * turn[b];
    }
    // Each bone carries its joints: x -> turn (x - its anchor in the dead pose) + its anchor now.
    const auto place = [&](int b, V3 restAt) { return turn[b] * (restAt - sim.q[kBoneDefs[b].anchor]) + sim.x[kBoneDefs[b].anchor]; };
    const size_t n = joints.size();
    std::vector<int> blend(n, -1);
    for (int k = 0; k < static_cast<int>(sizeof(kBlends) / sizeof(kBlends[0])); ++k) blend[kBlends[k].joint] = k;
    std::vector<int> start(n, -1);  // the bone or blend that starts at each joint (-1: its parent's)
    for (int b = 0; b < kBones; ++b) start[kBoneDefs[b].joint] = b;
    out->skin.assign(n, hb::M4{});
    std::vector<R3> jr(n);
    std::vector<V3> jt(n);  // each joint's skin: x -> jr x + jt
    for (size_t j = 0; j < n; ++j) {
        const int parent = joints[j].parent;
        if (blend[j] >= 0) {
            const BlendDef& bd = kBlends[blend[j]];
            const V3 at = detail::RestOf(dead[j]);
            const V3 pa = place(bd.a, at), pb = place(bd.b, at);
            jr[j] = Blend(turn[bd.a], turn[bd.b], bd.t);
            jt[j] = pa + (pb - pa) * bd.t - jr[j] * at;
        } else if (start[j] >= 0) {
            const int b = start[j];
            jr[j] = turn[b];
            jt[j] = sim.x[kBoneDefs[b].anchor] - turn[b] * sim.q[kBoneDefs[b].anchor];
        } else if (parent >= 0) {
            jr[j] = jr[parent];
            jt[j] = jt[parent];
        } else {
            jr[j] = turn[kPelvisB];
            jt[j] = sim.x[kHips] - turn[kPelvisB] * sim.q[kHips];
        }
        hb::M4 m;
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k) m.m[i][k] = jr[j].m[i][k];
        }
        m.m[0][3] = jt[j].x;
        m.m[1][3] = jt[j].y;
        m.m[2][3] = jt[j].z;
        out->skin[j] = hb::Mul(m, deadSkin[j]);
    }
    // How it lies: the chest's forward (the model's x) up, down or to a side.
    const float faceUp = (turn[kChestB] * V3{1, 0, 0}).z;
    out->lying = faceUp > 0.5f ? kOnBack : faceUp < -0.5f ? kOnFront : kOnSide;
    out->hipsAbove = sim.x[kHips].z - field.At(sim.x[kHips].x, sim.x[kHips].y);
    out->ok = true;
    out->why = "";
    return true;
}

// The skin for HeroBody.h SkinMesh, which lays what it skins down (Lay: the model's x y z to z x y): the
// body's frame turned back so that laying it gives the body's frame again.
inline std::vector<hb::M4> ForSkinMesh(const std::vector<hb::M4>& skin) {
    hb::M4 unlay;  // (X, Y, Z) -> (Z, X, Y)
    unlay.m[0][0] = 0;
    unlay.m[0][2] = 1;
    unlay.m[1][0] = 1;
    unlay.m[1][1] = 0;
    unlay.m[2][1] = 1;
    unlay.m[2][2] = 0;
    std::vector<hb::M4> out(skin.size());
    for (size_t j = 0; j < skin.size(); ++j) out[j] = hb::Mul(unlay, skin[j]);
    return out;
}

// The skinned body on the ground: every vertex lifted or lowered together so the lowest few (kTouching of
// them: the back or side that lies on it) sit `sink` cm into the field; a strap or plate that pokes deeper
// stays under it (the game's depth hides it), the body does not float on it. Into `shift` the move, into `under` the share of
// vertices more than 3 cm under the ground after it, `extent` the box (x, y, z over the ground's lowest).
inline void OnGround(std::vector<hb::Part>* parts, const Field& field, float sink, float* shift, float* under,
                     float extent[3]) {
    std::vector<float> gap;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (const hb::Part& p : *parts) {
        for (const auto& v : p.vertices) gap.push_back(v.p[2] - field.At(v.p[0], v.p[1]));
    }
    *shift = 0.0f;
    *under = 0.0f;
    if (gap.empty()) {
        extent[0] = extent[1] = extent[2] = 0.0f;
        return;
    }
    const size_t k = std::min(gap.size() - 1, static_cast<size_t>(static_cast<double>(gap.size()) * kTouching));
    std::nth_element(gap.begin(), gap.begin() + static_cast<std::ptrdiff_t>(k), gap.end());
    *shift = std::max(-kMostShiftCm, std::min(kMostShiftCm, -sink - gap[k]));
    size_t below = 0;
    for (hb::Part& p : *parts) {
        for (auto& v : p.vertices) {
            v.p[2] += *shift;
            below += v.p[2] - field.At(v.p[0], v.p[1]) < -3.0f;
            for (int c = 0; c < 3; ++c) {
                lo[c] = std::min(lo[c], v.p[c]);
                hi[c] = std::max(hi[c], v.p[c]);
            }
        }
    }
    *under = static_cast<float>(below) / static_cast<float>(gap.size());
    for (int c = 0; c < 3; ++c) extent[c] = hi[c] - lo[c];
}

}  // namespace tsv::fallen
