#pragma once

// A dead man cut into pieces: the physics (docs/BODY-PIECES.md, 2026-12-22). The owner: "It's time to
// start working complete mesh slicing ... triggers on kill and stays live until rag doll and mesh is
// freed, allowing to bambo slice enemies into other little meshes."
//
// Pure: no game or Windows code, no threads, no clocks, no allocation, no globals
// (body_pieces_selftest). Units as Ragdoll.h: metres, kilograms, seconds, Z up, near the origin (the
// game side shifts the world, as RagdollGame.cpp does). Nothing calls it in the game yet.
//
// Three parts:
//   StrokeReader  the blade's images (hilt and tip, 72-90 a second) read into a cut: did it go THROUGH,
//                 and along which plane.
//   Sliced        one dead man. Whole, he follows the ragdoll (Ragdoll.h). The first cut takes him over:
//                 each of the 12 bodies is a closed convex solid, a cut divides those it passes through,
//                 and every connected set becomes a piece with its own joints, pose, contacts and sleep.
//   LetGo, RateFor the budget over several bodies.
//
// One rule carries the split: a convex solid has at most one part on each side of a plane, so inside one
// piece each of the 12 bodies is there at most once. A piece can therefore always be posed by the same 17
// roles, and both halves of a cut thigh have a thigh.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <xmmintrin.h>

#include "game/Ragdoll.h"

// windows.h's two empty macros of the 16-bit days, out of the way for this file alone.
#pragma push_macro("near")
#pragma push_macro("far")
#undef near
#undef far

namespace tsv::pieces {

using ragdoll::AngleAbout;
using ragdoll::AxisAngle;
using ragdoll::Bone;
using ragdoll::Clamp;
using ragdoll::Conj;
using ragdoll::Cross;
using ragdoll::Dot;
using ragdoll::Finite;
using ragdoll::Flatten;
using ragdoll::Ground;
using ragdoll::kBodies;
using ragdoll::kBodyDefs;
using ragdoll::kDeg;
using ragdoll::kPi;
using ragdoll::kRoles;
using ragdoll::Length;
using ragdoll::Normalized;
using ragdoll::Perpendicular;
using ragdoll::Pose;
using ragdoll::Quat;
using ragdoll::Ragdoll;
using ragdoll::Rotate;
using ragdoll::RotationVector;
using ragdoll::Unit;
using ragdoll::Unrotate;
using ragdoll::V3;
using ragdoll::Vec3;

// --- The table -------------------------------------------------------------------------------------------

struct Tuning {
    // Reading a stroke.
    float speed = 2.5f;       // m/s: the blade's mean speed across its length while it is in him
    float cover = 0.6f;       // of a cross-section the blade must have swept to have cut it through
    float coverNow = 0.9f;    // swept this far, the cut happens before the blade is out
    float flat = 50.0f;       // deg: the blade's edge may lie this far off its own way (when it is known)
    float straight = 0.7f;    // how much of the swept surface must lie in one plane
    float tipGrace = 0.03f;   // m: the blade counts this much longer
    float lock = 0.35f;       // s: at most this long the same stroke leaves its own pieces alone
    // The split.
    float leastPart = 0.10f;  // of a whole body: a smaller shaving stays with the rest
    float leastPiece = 0.20f; // kg: no piece smaller than this is made
    float lump = 3.0f;        // kg: a lighter piece is one solid
    // The motion at the cut.
    float push = 1.2f;        // kg: the blade's weight behind the push along its way
    float pushMost = 2.2f;    // m/s: the most that gives a piece
    float swing = 0.3f;       // of the blade's own speed, to a piece that comes away: a hand all of it, half a man a quarter
    float swingMost = 7.0f;   // m/s
    float lift = 2.5f;        // m/s up, at 15 m/s of the blade; a rising stroke up to twice that, one straight down none
    float swingFar = 3.5f;    // m: how far that may carry it before it lands (what is far from his body may not be drawn)
    float apart = 0.35f;      // m/s: the two sides part along the plane's normal
    float slip = 0.9f;        // m/s: they slide past each other along the blade's way
    float spinMost = 6.0f;    // rad/s
    float lying = 0.2f;       // the share of the push, slip and spin for a piece that lies on the ground
    float part = 0.7f;        // m/s: two that lie move apart along the ground, enough to show the cut
    float topple = 0.35f;     // m/s at the cut, for the piece still on its feet
    float stand = 0.45f;      // s: how fast the standing piece's joints give way
    float hold = 0.10f;       // s: how fast any other piece's do
    // The bodies.
    float gravity = 13.0f;    // m/s2 (ragdoll.txt's own value goes here)
    float friction = 0.7f;
    float wet = 0.12f;        // a fresh cut face against another, for `wetFor` s
    float wetFor = 1.2f;      // s
    float maxSpeed = 9.0f;    // m/s
    float maxSpin = 25.0f;    // rad/s
    float pushOut = 1.0f;     // m/s: the most speed an overlap may turn into
    // Rest.
    float stillFor = 0.3f;    // s without moving `stillBy`: asleep
    float stillBy = 0.004f;   // m
    float calmAfter = 1.5f;   // s awake: from here a piece that touches something is slowed
    float restBy = 5.0f;      // s awake: from here one that touches something and is slow sleeps
    float wake = 0.15f;       // m/s a push must give a sleeping piece
    // Limits.
    float rate = 540.0f;      // substeps a second of the world's clock
    int most = 32;            // pieces of one man
    int mostAll = 72;         // pieces of all of them
};

struct TuningRow {
    const char* name;
    float Tuning::*value;
    float least, most;
};
// Every number that is a feel, by name, with its bounds (for a switch file and live words).
inline constexpr TuningRow kTuningRows[] = {
    {"speed", &Tuning::speed, 0.5f, 10.0f},        {"cover", &Tuning::cover, 0.2f, 1.0f},
    {"cover_now", &Tuning::coverNow, 0.5f, 1.0f},  {"flat", &Tuning::flat, 5.0f, 90.0f},
    {"straight", &Tuning::straight, 0.0f, 1.0f},   {"tip_grace", &Tuning::tipGrace, 0.0f, 0.2f},
    {"lock", &Tuning::lock, 0.05f, 1.0f},          {"least_part", &Tuning::leastPart, 0.02f, 0.4f},
    {"least_piece", &Tuning::leastPiece, 0.05f, 5.0f}, {"lump", &Tuning::lump, 0.0f, 20.0f},
    {"push", &Tuning::push, 0.0f, 10.0f},          {"push_most", &Tuning::pushMost, 0.0f, 6.0f},
    {"swing", &Tuning::swing, 0.0f, 1.0f},         {"swing_most", &Tuning::swingMost, 0.0f, 12.0f},
    {"lift", &Tuning::lift, 0.0f, 6.0f},           {"swing_far", &Tuning::swingFar, 0.5f, 10.0f},
    {"apart", &Tuning::apart, 0.0f, 3.0f},         {"slip", &Tuning::slip, 0.0f, 3.0f},
    {"spin_most", &Tuning::spinMost, 0.0f, 20.0f}, {"lying", &Tuning::lying, 0.0f, 1.0f},
    {"part", &Tuning::part, 0.0f, 3.0f},           {"topple", &Tuning::topple, 0.0f, 3.0f},       {"stand", &Tuning::stand, 0.0f, 3.0f},
    {"hold", &Tuning::hold, 0.0f, 3.0f},           {"gravity", &Tuning::gravity, 1.0f, 30.0f},
    {"friction", &Tuning::friction, 0.0f, 1.5f},   {"wet", &Tuning::wet, 0.0f, 1.5f},
    {"wet_for", &Tuning::wetFor, 0.0f, 10.0f},     {"max_speed", &Tuning::maxSpeed, 2.0f, 20.0f},
    {"max_spin", &Tuning::maxSpin, 2.0f, 40.0f},   {"push_out", &Tuning::pushOut, 0.1f, 5.0f},
    {"still_for", &Tuning::stillFor, 0.1f, 2.0f},  {"still_by", &Tuning::stillBy, 0.001f, 0.02f},
    {"calm_after", &Tuning::calmAfter, 0.2f, 20.0f}, {"rest_by", &Tuning::restBy, 1.0f, 60.0f},
    {"wake", &Tuning::wake, 0.0f, 3.0f},           {"rate", &Tuning::rate, 120.0f, 1440.0f},
};
inline void Bound(Tuning* t) {
    const Tuning d;
    for (const TuningRow& r : kTuningRows) {
        float& v = t->*r.value;
        v = std::isfinite(v) ? Clamp(v, r.least, r.most) : d.*r.value;
    }
}

// --- A convex solid -------------------------------------------------------------------------------------

struct Section {  // a plane through a solid
    static constexpr int kMost = 24;
    Vec3 p[kMost];
    int n = 0;
    float area = 0.0f;
    Vec3 centre;
};

struct Hull {
    static constexpr int kVerts = 48, kFaces = 40, kIndex = 250;
    Vec3 v[kVerts];
    Vec3 normal[kFaces];  // outward; a point x is inside while normal . x <= d for every face
    float d[kFaces];
    uint8_t first[kFaces + 1] = {};
    uint8_t index[kIndex];
    uint64_t cut = 0;  // bit f: face f is a cut face
    int verts = 0, faces = 0;
};

struct Solid {  // of a hull at density 1
    float volume = 0.0f;
    Vec3 centre;
    float i[6] = {};  // about the centre: xx yy zz xy xz yz
};

// Faces as triangles from one of its own vertices (Eberly's sums; doubles, as the parts get small).
inline Solid SolidOf(const Hull& h) {
    Solid s;
    if (h.verts < 4) return s;
    const Vec3 o = h.v[0];
    double vol = 0, c[3] = {}, m[6] = {};
    for (int f = 0; f < h.faces; ++f) {
        const int b = h.first[f], n = h.first[f + 1] - b;
        const Vec3 p = h.v[h.index[b]] - o;
        for (int k = 1; k + 1 < n; ++k) {
            const Vec3 q = h.v[h.index[b + k]] - o, r = h.v[h.index[b + k + 1]] - o;
            const double det = Dot(p, Cross(q, r));
            const double S[3] = {double(p.x) + q.x + r.x, double(p.y) + q.y + r.y, double(p.z) + q.z + r.z};
            vol += det / 6.0;
            for (int a = 0; a < 3; ++a) c[a] += det / 24.0 * S[a];
            const double P[3] = {p.x, p.y, p.z}, Q[3] = {q.x, q.y, q.z}, R[3] = {r.x, r.y, r.z};
            static constexpr int A[6] = {0, 1, 2, 0, 0, 1}, B[6] = {0, 1, 2, 1, 2, 2};
            for (int e = 0; e < 6; ++e) {
                m[e] += det / 120.0 * (S[A[e]] * S[B[e]] + P[A[e]] * P[B[e]] + Q[A[e]] * Q[B[e]] + R[A[e]] * R[B[e]]);
            }
        }
    }
    if (!(vol > 1e-12)) return s;
    for (double& a : c) a /= vol;
    static constexpr int A[6] = {0, 1, 2, 0, 0, 1}, B[6] = {0, 1, 2, 1, 2, 2};
    for (int e = 0; e < 6; ++e) m[e] -= vol * c[A[e]] * c[B[e]];
    s.volume = static_cast<float>(vol);
    s.centre = o + V3(static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2]));
    s.i[0] = static_cast<float>(m[1] + m[2]);
    s.i[1] = static_cast<float>(m[0] + m[2]);
    s.i[2] = static_cast<float>(m[0] + m[1]);
    for (int e = 3; e < 6; ++e) s.i[e] = static_cast<float>(-m[e]);
    return s;
}

// A capsule from `a` to `b` as a solid: two rings and two tips, every point on or inside the capsule.
inline void CapsuleHull(Vec3 a, Vec3 b, float radius, int sides, Hull* out) {
    Hull h;
    const Vec3 axis = Unit(b - a, V3(1, 0, 0)), u = Perpendicular(axis), w = Cross(axis, u);
    for (int k = 0; k < sides; ++k) {
        const float t = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(sides);
        const Vec3 r = u * (radius * std::cos(t)) + w * (radius * std::sin(t));
        h.v[k] = a + r;
        h.v[sides + k] = b + r;
    }
    h.v[2 * sides] = a - axis * radius;
    h.v[2 * sides + 1] = b + axis * radius;
    h.verts = 2 * sides + 2;
    int at = 0;
    const auto face = [&](int i0, int i1, int i2, int i3) {
        h.first[h.faces] = static_cast<uint8_t>(at);
        h.index[at++] = static_cast<uint8_t>(i0);
        h.index[at++] = static_cast<uint8_t>(i1);
        h.index[at++] = static_cast<uint8_t>(i2);
        if (i3 >= 0) h.index[at++] = static_cast<uint8_t>(i3);
        const Vec3 n = Unit(Cross(h.v[i1] - h.v[i0], h.v[i2] - h.v[i0]));
        h.normal[h.faces] = n;
        h.d[h.faces] = Dot(n, h.v[i0]);
        h.first[++h.faces] = static_cast<uint8_t>(at);
    };
    for (int k = 0; k < sides; ++k) {
        const int n = (k + 1) % sides;
        face(k, n, sides + n, sides + k);
        face(2 * sides, n, k, -1);
        face(2 * sides + 1, sides + k, sides + n, -1);
    }
    *out = h;
}

// The part of `in` with n . x >= d (keep 1) or <= d (keep -1), closed by a cut face. False when nothing
// closed is left, or it has more points than a hull holds.
inline bool ClipHull(const Hull& in, Vec3 n, float d, float keep, Hull* out, Section* section) {
    constexpr float kWeld = 2e-4f, kOn = 1e-5f;
    float dist[Hull::kVerts];
    for (int i = 0; i < in.verts; ++i) {
        dist[i] = keep * (Dot(n, in.v[i]) - d);
        if (std::fabs(dist[i]) < kOn) dist[i] = 0.0f;
    }
    Hull h;
    bool onPlane[Hull::kVerts] = {};
    bool full = false;
    const auto add = [&](Vec3 p, bool on) {
        for (int k = 0; k < h.verts; ++k) {
            const Vec3 e = h.v[k] - p;
            if (Dot(e, e) < kWeld * kWeld) {
                onPlane[k] = onPlane[k] || on;
                return k;
            }
        }
        if (h.verts >= Hull::kVerts) {
            full = true;
            return 0;
        }
        h.v[h.verts] = p;
        onPlane[h.verts] = on;
        return h.verts++;
    };
    int at = 0;
    for (int f = 0; f < in.faces; ++f) {
        const int b = in.first[f], count = in.first[f + 1] - b;
        uint8_t poly[2 * Section::kMost + 4];
        int m = 0;
        const auto put = [&](int k) {
            if (m && poly[m - 1] == k) return;
            if (m < static_cast<int>(sizeof(poly))) poly[m++] = static_cast<uint8_t>(k);
            else full = true;
        };
        for (int k = 0; k < count; ++k) {
            const int i = in.index[b + k], j = in.index[b + (k + 1) % count];
            if (dist[i] >= 0.0f) put(add(in.v[i], dist[i] == 0.0f));
            if ((dist[i] > 0.0f && dist[j] < 0.0f) || (dist[i] < 0.0f && dist[j] > 0.0f)) {
                // From the kept end always, so two faces find the same point on their shared edge.
                const int p = dist[i] > 0.0f ? i : j, q = dist[i] > 0.0f ? j : i;
                put(add(in.v[p] + (in.v[q] - in.v[p]) * (dist[p] / (dist[p] - dist[q])), true));
            }
        }
        while (m > 1 && poly[m - 1] == poly[0]) --m;
        if (m < 3) continue;
        bool flatOn = true;  // a face that lies in the plane: the cut face takes its place
        for (int k = 0; k < m; ++k) flatOn = flatOn && onPlane[poly[k]];
        if (flatOn) continue;
        if (h.faces >= Hull::kFaces || at + m > Hull::kIndex) return false;
        h.first[h.faces] = static_cast<uint8_t>(at);
        for (int k = 0; k < m; ++k) h.index[at++] = poly[k];
        h.normal[h.faces] = in.normal[f];
        h.d[h.faces] = in.d[f];
        if ((in.cut >> f) & 1u) h.cut |= 1ull << h.faces;
        h.first[++h.faces] = static_cast<uint8_t>(at);
    }
    if (full || h.verts < 4 || h.faces < 3) return false;
    // The cut face: convex, so its points in order of their angle.
    uint8_t cap[Hull::kVerts];
    int caps = 0;
    Vec3 mid;
    for (int k = 0; k < h.verts; ++k) {
        if (!onPlane[k]) continue;
        cap[caps++] = static_cast<uint8_t>(k);
        mid += h.v[k];
    }
    if (caps < 3 || caps > Section::kMost || h.faces >= Hull::kFaces || at + caps > Hull::kIndex) return false;
    mid = mid * (1.0f / static_cast<float>(caps));
    const Vec3 way = n * -keep, u = Perpendicular(way), w = Cross(way, u);
    float angle[Section::kMost];
    for (int k = 0; k < caps; ++k) angle[k] = std::atan2(Dot(h.v[cap[k]] - mid, w), Dot(h.v[cap[k]] - mid, u));
    for (int k = 1; k < caps; ++k) {
        for (int j = k; j > 0 && angle[j] < angle[j - 1]; --j) {
            const float t = angle[j];
            angle[j] = angle[j - 1];
            angle[j - 1] = t;
            const uint8_t c = cap[j];
            cap[j] = cap[j - 1];
            cap[j - 1] = c;
        }
    }
    h.first[h.faces] = static_cast<uint8_t>(at);
    for (int k = 0; k < caps; ++k) h.index[at++] = cap[k];
    h.normal[h.faces] = way;
    h.d[h.faces] = -keep * d;
    h.cut |= 1ull << h.faces;
    h.first[++h.faces] = static_cast<uint8_t>(at);
    if (section) {
        section->n = caps;
        float area = 0.0f;
        Vec3 c;
        for (int k = 0; k < caps; ++k) {
            const Vec3 p = h.v[cap[k]], q = h.v[cap[(k + 1) % caps]];
            section->p[k] = p;
            const float a = 0.5f * Length(Cross(p - mid, q - mid));
            area += a;
            c += (p + q + mid) * (a / 3.0f);
        }
        section->area = area;
        section->centre = area > 1e-9f ? c * (1.0f / area) : mid;
    }
    *out = h;
    return true;
}

// Where the line a..b is inside the solid: the fractions along it. False when it misses.
inline bool SegmentIn(const Hull& h, Vec3 a, Vec3 b, float* s0, float* s1) {
    float lo = 0.0f, hi = 1.0f;
    const Vec3 way = b - a;
    for (int f = 0; f < h.faces; ++f) {
        const float at = Dot(h.normal[f], a) - h.d[f], by = Dot(h.normal[f], way);
        if (std::fabs(by) < 1e-9f) {
            if (at > 0.0f) return false;
            continue;
        }
        const float t = -at / by;
        if (by > 0.0f) hi = t < hi ? t : hi;
        else lo = t > lo ? t : lo;
        if (lo > hi) return false;
    }
    *s0 = lo;
    *s1 = hi;
    return true;
}

// The eigenvalues' spread of a body's inertia held within `ratio`: a thin limb otherwise spins about its
// own length too freely for the joints. Writes the inverse. (Jacobi's rotations.)
inline void InverseInertia(const float in[6], float ratio, float out[6]) {
    double a[3][3] = {{in[0], in[3], in[4]}, {in[3], in[1], in[5]}, {in[4], in[5], in[2]}};
    double r[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int sweep = 0; sweep < 12; ++sweep) {
        for (int p = 0; p < 2; ++p) {
            for (int q = p + 1; q < 3; ++q) {
                if (std::fabs(a[p][q]) < 1e-14) continue;
                const double t0 = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                const double t = (t0 >= 0 ? 1.0 : -1.0) / (std::fabs(t0) + std::sqrt(t0 * t0 + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                for (int k = 0; k < 3; ++k) {
                    const double x = a[k][p], y = a[k][q];
                    a[k][p] = c * x - s * y;
                    a[k][q] = s * x + c * y;
                }
                for (int k = 0; k < 3; ++k) {
                    const double x = a[p][k], y = a[q][k];
                    a[p][k] = c * x - s * y;
                    a[q][k] = s * x + c * y;
                }
                for (int k = 0; k < 3; ++k) {
                    const double x = r[k][p], y = r[k][q];
                    r[k][p] = c * x - s * y;
                    r[k][q] = s * x + c * y;
                }
            }
        }
    }
    const double big = std::fmax(a[0][0], std::fmax(a[1][1], a[2][2]));
    double e[3];
    for (int k = 0; k < 3; ++k) e[k] = 1.0 / std::fmax(std::fmax(a[k][k], big * ratio), 1e-7);
    static constexpr int A[6] = {0, 1, 2, 0, 0, 1}, B[6] = {0, 1, 2, 1, 2, 2};
    for (int m = 0; m < 6; ++m) {
        double v = 0;
        for (int k = 0; k < 3; ++k) v += r[A[m]][k] * e[k] * r[B[m]][k];
        out[m] = static_cast<float>(v);
    }
}
inline Vec3 SymMul(const float m[6], Vec3 v) {
    return {m[0] * v.x + m[3] * v.y + m[4] * v.z, m[3] * v.x + m[1] * v.y + m[5] * v.z,
            m[4] * v.x + m[5] * v.y + m[2] * v.z};
}
// m turned by q: R m R^T.
inline void SymTurn(const float m[6], Quat q, float out[6]) {
    const Vec3 X = Rotate(q, V3(1, 0, 0)), Y = Rotate(q, V3(0, 1, 0)), Z = Rotate(q, V3(0, 0, 1));
    const Vec3 a = X * m[0] + Y * m[3] + Z * m[4], b = X * m[3] + Y * m[1] + Z * m[5], c = X * m[4] + Y * m[5] + Z * m[2];
    out[0] = a.x * X.x + b.x * Y.x + c.x * Z.x;
    out[1] = a.y * X.y + b.y * Y.y + c.y * Z.y;
    out[2] = a.z * X.z + b.z * Y.z + c.z * Z.z;
    out[3] = a.x * X.y + b.x * Y.y + c.x * Z.y;
    out[4] = a.x * X.z + b.x * Y.z + c.x * Z.z;
    out[5] = a.y * X.z + b.y * Y.z + c.y * Z.z;
}
// To `m` (about its own centre) the share of a mass moved by `r` (the parallel axes).
inline void AddOffset(float m[6], float mass, Vec3 r) {
    m[0] += mass * (r.y * r.y + r.z * r.z);
    m[1] += mass * (r.x * r.x + r.z * r.z);
    m[2] += mass * (r.x * r.x + r.y * r.y);
    m[3] -= mass * r.x * r.y;
    m[4] -= mass * r.x * r.z;
    m[5] -= mass * r.y * r.z;
}

// --- Words ------------------------------------------------------------------------------------------------

inline constexpr int kBlades = 2;
inline constexpr int kMostPieces = 32, kMostCells = 72, kMostLinks = 72, kMostCuts = 32;

enum class Why : uint8_t {
    Cut,       // cut
    Poke,      // it swept nothing: a thrust
    Shallow,   // it did not go through (stopped inside, a scrape, the tip only)
    Slow,
    Flat,      // the side of the blade
    Crooked,   // no one plane
    Joined,    // through, but what it cut still hangs together
    Small,     // the parts would be too small
    Full,      // the limit of pieces
    Gone,      // no such piece, or not a plane
};
inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Cut: return "cut";
        case Why::Poke: return "a poke";
        case Why::Shallow: return "not through";
        case Why::Slow: return "too slow";
        case Why::Flat: return "the flat of the blade";
        case Why::Crooked: return "no one plane";
        case Why::Joined: return "what it cut still hangs together";
        case Why::Small: return "too small to cut";
        case Why::Full: return "the limit of pieces";
        case Why::Gone: return "no such piece";
    }
    return "?";
}

struct CutOrder {
    uint32_t piece = 0;  // its id
    Vec3 point, normal;  // the plane, in the world as he lies now
    Vec3 way;            // the blade's, 1 long
    float speed = 0.0f;  // m/s
    uint64_t cells[2] = {~0ull, ~0ull};  // the solids it swept through (others the plane meets stay whole)
    int blade = -1;
    uint32_t stroke = 0;
    double now = 0.0;    // real seconds
};

struct CutResult {
    Why why = Why::Gone;
    uint32_t cut = 0;                // the cut's id
    uint32_t parent = 0;
    int count = 0;
    uint32_t piece[kMostPieces] = {};  // the new pieces' ids, the heaviest first
    // The mesh's side: the skin at role r on side 0 (against the normal) or 1 (along it) goes with this
    // piece; `cutRoles` are the roles whose skin the plane divides (another role's is not divided, even
    // where the plane meets it: the arm beside the cut waist).
    uint32_t pieceOf[2][kRoles] = {};
    uint32_t cutRoles = 0;
    float area = 0.0f;               // m2 of flesh cut
};

// What was cut, kept: with the pose the plane was given in, so a mesh (another LOD) can be cut again.
struct CutRecord {
    uint32_t id = 0, parent = 0;
    Vec3 point, normal;
    uint32_t cutRoles = 0;
    uint32_t pieceOf[2][kRoles] = {};
    Pose pose;
    double at = 0.0;
};

// The geometry track's numbers for a piece (MeshCut.h), when it has them: at density 1, world axes, about
// `centre` in the world, as the piece lies now.
struct MeshSolid {
    float volume = 0.0f;  // m3
    Vec3 centre;
    float i[6] = {};      // xx yy zz xy xz yz, m5
};

// The blade at one image: from its guard to its tip. `edge`: from its back to its edge, or 0 (unknown:
// then its flat is not told). `t`: real seconds. The player's hands are not slowed by the world's clock.
struct BladeImage {
    Vec3 hilt, tip, edge;
    double t = 0.0;
    bool ok = false;
};

// A blade's way through one piece so far, about the piece's centre (so a falling piece does not bend it).
struct Pass {
    static constexpr int kMost = 24;
    struct Image {
        Vec3 hilt, tip, edge;
        float t;
        Vec3 base;  // the piece's centre then: his own fall is not the blade's speed
    };
    Image image[kMost];
    int count = 0;
    double from = 0.0;
    bool on = false, done = false;  // done: judged, until the blade is out
    bool old = false;               // begun in the piece this one was cut from
};

// --- One dead man -------------------------------------------------------------------------------------------

class Sliced {
public:
    struct Rigid {
        bool used = false;
        int piece = -1;
        Vec3 x, xPrev, v, vPre, w, wPre;
        Quat q, qPrev;
        float mass = 0.0f, invMass = 0.0f, bound = 0.0f;
        float invLocal[6] = {}, inv[6] = {};  // the inverse inertia: in its own frame, and in the world now
    };
    struct Cell {  // one convex solid of flesh, in its rigid's frame
        bool used = false;
        int rigid = -1, piece = -1;
        int body = -1;      // which of the 12 it is of
        float mass = 0.0f;
        float whole = 0.0f;  // that body's mass before any cut
        Vec3 centre;
        float bound = 0.0f;  // about `centre`
        Vec3 capA, capB;     // a capsule round all of it: what is outside that is not looked at
        float capR = 0.0f;
        uint32_t lockStroke[kBlades] = {};  // the stroke that cut it leaves its halves alone
        double lockUntil[kBlades] = {};     // real seconds
        Hull hull;
    };
    struct Link {  // two solids at a joint; inside one rigid it only says that they hold together
        bool used = false;
        int parent = -1, child = -1;  // cells
        int body = -1;                // the joint's: kBodyDefs[body]
        Vec3 anchorP, anchorC;
        Quat neutral, target;
        float radius = 0.0f;
    };
    struct RoleAt {
        int cell = -1;
        Vec3 p;   // in the cell's rigid
        Quat q;
        bool own = false;  // the piece has flesh of this joint; else it is only carried along
    };
    struct Piece {
        bool used = false, asleep = false, lump = false, standing = false;
        uint32_t id = 0, parent = 0;
        double born = 0.0;   // on the world's clock
        float mass = 0.0f, bound = 0.0f;
        Vec3 centre;
        RoleAt role[kRoles];
        // Rest.
        float awakeFor = 0.0f, stillFor = 0.0f, moved = 0.0f;
        bool touching = false;
        Pass pass[kBlades];
    };
    struct Stats {
        int pieces = 0, awake = 0, rigids = 0, awakeRigids = 0, contacts = 0, substeps = 0, frozen = 0;
        float gap = 0.0f;       // the widest joint, m
        float deepest = 0.0f;   // under the ground, m
    };

    // --- Life ---

    // At his death: whole, one piece, as the ragdoll has him. `r` must be ready.
    bool Begin(const Ragdoll& r, const Tuning& t = {}) {
        End();
        if (!r.ready() || r.failed()) return false;
        tune_ = t;
        Bound(&tune_);
        if (tune_.most > kMostPieces) tune_.most = kMostPieces;
        Piece& p = piece_[0];
        p.used = true;
        p.id = ++ids_;
        for (int i = 0; i < kBodies; ++i) {
            const Ragdoll::Body& b = r.body(i);
            Cell& c = cell_[i];
            c.used = true;
            c.rigid = i;
            c.piece = 0;
            c.body = i;
            c.mass = c.whole = b.mass;
            const bool limb = kBodyDefs[i].frame != ragdoll::Frame::Trunk;
            CapsuleHull(b.aLocal, b.bLocal, b.radius, limb ? 6 : 8, &c.hull);
            Rigid& g = rigid_[i];
            g.used = true;
            g.piece = 0;
            g.x = b.x;
            g.q = b.q;
        }
        for (int i = 0; i < kBodies; ++i) Weigh(i);
        Pose pose;
        r.GetPose(&pose);
        for (int k = 0; k < kRoles; ++k) {
            const int b = BodyOfRole(k);
            if (!((pose.valid >> k) & 1u)) {
                End();
                return false;
            }
            RoleAt& a = p.role[k];
            a.cell = b;
            a.own = true;
            a.p = Unrotate(rigid_[b].q, pose.bone[k].p - rigid_[b].x);
            a.q = Normalized(Conj(rigid_[b].q) * pose.bone[k].q);
        }
        // Both anchors at the child's joint as it is now: the millimetres it is open are not closed at
        // once, so nothing jumps when the solver takes over.
        for (int i = 1; i < kBodies; ++i) {
            const int pa = kBodyDefs[i].parent;
            Link& l = link_[i - 1];
            l.used = true;
            l.parent = pa;
            l.child = i;
            l.body = i;
            const Vec3 at = pose.bone[kBodyDefs[i].joint].p;
            l.anchorC = Unrotate(rigid_[i].q, at - rigid_[i].x);
            l.anchorP = Unrotate(rigid_[pa].q, at - rigid_[pa].x);
            l.neutral = ragdoll::NeutralOf(kBodyDefs[i]);
            l.target = Normalized(Conj(rigid_[pa].q) * rigid_[i].q);
            l.radius = std::fmin(kBodyDefs[i].radius, kBodyDefs[pa].radius);
        }
        begun_ = true;
        Follow(r);
        return true;
    }
    // Every image while he is whole: he is where the ragdoll has him. Nothing once he is cut.
    void Follow(const Ragdoll& r) {
        if (!begun_ || sliced_ || !r.ready() || r.failed()) return;
        for (int i = 0; i < kBodies; ++i) {
            const Ragdoll::Body& b = r.body(i);
            rigid_[i].x = b.x;
            rigid_[i].q = b.q;
            rigid_[i].v = b.v;
            rigid_[i].w = b.w;
        }
        piece_[0].asleep = r.asleep();
        Mark(r);
        Centre(0);
    }
    // He is cut, but the cut is not on the screen yet (his mesh is still being made): the ragdoll goes on having
    // him whole, and every piece stays where it is in him. What the cut gave each piece is kept on top of the
    // ragdoll's own motion. From the next Step on the pieces part, out of the very pose he was last drawn in.
    void Carry(const Ragdoll& r) {
        if (!begun_ || !r.ready() || r.failed()) return;
        if (!sliced_) return Follow(r);
        Pose pose;
        r.GetPose(&pose);
        for (int k = 0; k < kRoles; ++k) {
            if (!((pose.valid >> k) & 1u) || !Finite(pose.bone[k].p) || !Finite(pose.bone[k].q)) return;
        }
        for (int i = 0; i < kMostCells; ++i) {
            Rigid& g = rigid_[i];
            if (!g.used) continue;
            int heavy = -1;
            for (int c = 0; c < kMostCells; ++c) {
                if (cell_[c].used && cell_[c].rigid == i && (heavy < 0 || cell_[c].mass > cell_[heavy].mass)) heavy = c;
            }
            if (heavy < 0) continue;
            const Ragdoll::Body& b = r.body(cell_[heavy].body);
            const Marked& m = marked_[cell_[heavy].body];
            const Vec3 was = m.v + Cross(m.w, g.x - m.x);
            const Quat turn = Normalized(b.q * Conj(m.q));
            g.x = b.x + Rotate(turn, g.x - m.x);
            g.q = Normalized(turn * g.q);
            g.v += b.v + Cross(b.w, g.x - b.x) - was;
            g.w += b.w - m.w;
            Cap(g);
            g.xPrev = g.x;
            g.qPrev = g.q;
            SymTurn(g.invLocal, g.q, g.inv);
        }
        for (Link& l : link_) {
            if (!l.used) continue;
            const Rigid& rp = rigid_[cell_[l.parent].rigid];
            const Rigid& rc = rigid_[cell_[l.child].rigid];
            const Vec3 at = pose.bone[kBodyDefs[l.body].joint].p;
            l.anchorP = Unrotate(rp.q, at - rp.x);
            l.anchorC = Unrotate(rc.q, at - rc.x);
            l.target = Normalized(Conj(rp.q) * rc.q);
        }
        for (int i = 0; i < kMostPieces; ++i) {
            Piece& p = piece_[i];
            if (!p.used) continue;
            for (int k = 0; k < kRoles; ++k) {
                const Rigid& g = rigid_[cell_[p.role[k].cell].rigid];
                p.role[k].p = Unrotate(g.q, pose.bone[k].p - g.x);
                p.role[k].q = Normalized(Conj(g.q) * pose.bone[k].q);
            }
            Centre(i);
        }
        Mark(r);
    }
    // His ragdoll or mesh is let go: nothing of him is left here.
    void End() {
        begun_ = sliced_ = false;
        for (Piece& p : piece_) p = Piece{};
        for (Cell& c : cell_) c.used = false;
        for (Rigid& r : rigid_) r = Rigid{};
        for (Link& l : link_) l = Link{};
        for (CutRecord& c : record_) c = CutRecord{};
        ground_ = Ground{};
        selfs_ = records_ = 0;
        time_ = 0.0;
        pending_ = 0.0f;
        stats_ = Stats{};
        // `ids_` and `cuts_` go on, so an id is never used twice.
    }

    bool begun() const { return begun_; }
    bool sliced() const { return sliced_; }  // the ragdoll no longer has him: do not step it, write from here
    double Time() const { return time_; }
    const Tuning& tuning() const { return tune_; }
    void Tune(const Tuning& t) {
        tune_ = t;
        Bound(&tune_);
        if (tune_.most > kMostPieces) tune_.most = kMostPieces;
    }
    const Stats& stats() const { return stats_; }

    // --- The pieces ---

    int Pieces() const {
        int n = 0;
        for (const Piece& p : piece_) n += p.used ? 1 : 0;
        return n;
    }
    const Piece& at(int slot) const { return piece_[slot]; }  // slot 0..kMostPieces-1; look at `used`
    const Cell& cell(int i) const { return cell_[i]; }        // 0..kMostCells-1
    const Rigid& rigid(int i) const { return rigid_[i]; }     // 0..kMostCells-1
    int SlotOf(uint32_t id) const {
        for (int i = 0; i < kMostPieces; ++i) {
            if (piece_[i].used && piece_[i].id == id) return i;
        }
        return -1;
    }
    // All 17 roles of one piece, in the world. A joint the piece has no flesh of moves rigidly with the
    // part nearest it, so skin weighted across the cut never stretches.
    bool GetPose(uint32_t id, Pose* out) const {
        const int s = SlotOf(id);
        if (s < 0) return false;
        PoseOf(s, out);
        return true;
    }
    uint32_t OwnRoles(uint32_t id) const {
        const int s = SlotOf(id);
        uint32_t m = 0;
        for (int k = 0; s >= 0 && k < kRoles; ++k) m |= piece_[s].role[k].own ? 1u << k : 0u;
        return m;
    }
    int Records() const { return records_; }
    const CutRecord& record(int i) const { return record_[i]; }

    // A solid as a capsule in the world, with its ends' speeds (RagdollAlive.h's touches).
    bool Capsule(int cell, Vec3* a, Vec3* b, float* radius, Vec3* va, Vec3* vb) const {
        const Cell& c = cell_[cell];
        if (!c.used) return false;
        const Rigid& r = rigid_[c.rigid];
        const Vec3 way = Unit(LongAxis(c));
        float lo = 1e9f, hi = -1e9f, wide = 0.0f;
        for (int k = 0; k < c.hull.verts; ++k) {
            const Vec3 d = c.hull.v[k] - c.centre;
            const float s = Dot(d, way);
            lo = std::fmin(lo, s);
            hi = std::fmax(hi, s);
            wide = std::fmax(wide, Length(Flatten(d, way)));
        }
        const float in = std::fmin(wide, 0.5f * (hi - lo));
        const Vec3 la = c.centre + way * (lo + in), lb = c.centre + way * (hi - in);
        *a = r.x + Rotate(r.q, la);
        *b = r.x + Rotate(r.q, lb);
        *radius = in;
        *va = r.v + Cross(r.w, *a - r.x);
        *vb = r.v + Cross(r.w, *b - r.x);
        return true;
    }

    // --- The world ---

    // The ground under him. Unlike the ragdoll's, a new grid that is the old one does not wake him.
    // The player's eye, about his origin: nothing cut off flies into it. Not finite: not known.
    void SetEye(Vec3 eye) { eye_ = eye; }
    void SetGround(const Ground& g) {
        const Ground old = ground_;
        ground_ = g;
        if (!sliced_) return;
        for (int i = 0; i < kMostPieces; ++i) {
            Piece& p = piece_[i];
            if (!p.used || !p.asleep) continue;
            float a = 0, b = 0;
            Vec3 n;
            const bool was = old.At(p.centre.x, p.centre.y, &a, &n), is = g.At(p.centre.x, p.centre.y, &b, &n);
            if (is && (!was || std::fabs(a - b) > 0.02f)) WakePiece(i);
        }
    }
    // Where the ground is needed: the middle and the reach (m) of everything that is awake (or of all).
    bool GroundNeed(Vec3* centre, float* reach) const {
        for (int pass = 0; pass < 2; ++pass) {
            Vec3 lo = V3(1e9f, 1e9f, 1e9f), hi = -lo;
            bool any = false;
            for (const Piece& p : piece_) {
                if (!p.used || (pass == 0 && p.asleep)) continue;
                any = true;
                const Vec3 b = V3(p.bound, p.bound, p.bound), a = p.centre - b, c = p.centre + b;
                lo = V3(std::fmin(lo.x, a.x), std::fmin(lo.y, a.y), std::fmin(lo.z, a.z));
                hi = V3(std::fmax(hi.x, c.x), std::fmax(hi.y, c.y), std::fmax(hi.z, c.z));
            }
            if (!any) continue;
            *centre = (lo + hi) * 0.5f;
            *reach = 0.5f * std::fmax(hi.x - lo.x, hi.y - lo.y);
            return true;
        }
        return false;
    }
    // A push (N s) at a world point, by a foot, a hand, another body or a blade that did not cut. A
    // sleeping piece wakes only for a real one. True when it was taken.
    bool Push(uint32_t id, Vec3 at, Vec3 impulse) {
        const int s = SlotOf(id);
        if (!sliced_ || s < 0 || !Finite(at) || !Finite(impulse)) return false;
        Piece& p = piece_[s];
        const float dv = Length(impulse) / p.mass;
        if (!(dv > (p.asleep ? tune_.wake : 0.005f))) return false;
        if (dv > tune_.pushMost) impulse = impulse * (tune_.pushMost / dv);
        WakePiece(s);
        GiveRigid(s, impulse * (1.0f / p.mass), TurnFrom(s, at, impulse, tune_.spinMost), p.centre);
        return true;
    }

    // The geometry track's volume, centre and inertia for a piece. A solid piece takes them whole; a limp
    // one only its weight (the mesh does not say what each joint's share is). `density`: kg/m3 of him,
    // 85 kg over his whole mesh's volume.
    bool SetSolid(uint32_t id, const MeshSolid& m, float density) {
        const int s = SlotOf(id);
        const float mass = m.volume * density;
        if (!sliced_ || s < 0 || !(m.volume > 0.0f) || !std::isfinite(mass) || !Finite(m.centre)) return false;
        Piece& p = piece_[s];
        // A mesh with holes gives nonsense: only what is near what the solids say is believed.
        if (!(mass > 0.25f * p.mass && mass < 4.0f * p.mass) || Length(m.centre - p.centre) > 0.5f * p.bound) return false;
        const float k = mass / p.mass;
        for (Cell& c : cell_) {
            if (c.used && c.piece == s) c.mass *= k;
        }
        for (int i = 0; i < kMostCells; ++i) {
            Rigid& r = rigid_[i];
            if (!r.used || r.piece != s) continue;
            r.mass *= k;
            r.invMass = 1.0f / r.mass;
            for (float& e : r.invLocal) e /= k;
            if (!p.lump) continue;
            float world[6], local[6];
            for (int e = 0; e < 6; ++e) world[e] = m.i[e] * density;
            if (!(world[0] > 0.0f && world[1] > 0.0f && world[2] > 0.0f)) continue;
            SymTurn(world, Conj(r.q), local);
            InverseInertia(local, 1.0f / 6.0f, r.invLocal);
            MoveCentre(i, Unrotate(r.q, m.centre - r.x));
        }
        Centre(s);
        return true;
    }

    // --- The cut ---

    // A plane through piece `slot`: the solids it meets, of those whose sections touch at a joint the group nearest `at`
    // (as a stroke's reader groups them). `area`: theirs, m2. False: it meets nothing of that piece.
    bool Through(int slot, Vec3 at, Vec3 n, uint64_t cells[2], float* area) const {
        struct Sec {
            int cell, group;
            float area, off;
        } sec[kMostCells];
        int secs = 0;
        Hull scratch;
        Section section;
        for (int i = 0; i < kMostCells; ++i) {
            const Cell& c = cell_[i];
            if (!c.used || c.piece != slot) continue;
            Vec3 ln;
            float ld, lo = 1e9f, hi = -1e9f;
            LocalPlane(c, at, n, &ln, &ld);
            for (int k = 0; k < c.hull.verts; ++k) {
                const float e = Dot(ln, c.hull.v[k]) - ld;
                lo = std::fmin(lo, e);
                hi = std::fmax(hi, e);
            }
            if (lo > -0.002f || hi < 0.002f || !ClipHull(c.hull, ln, ld, 1.0f, &scratch, &section)) continue;
            const Rigid& r = rigid_[c.rigid];
            sec[secs] = {i, secs, section.area, Length(r.x + Rotate(r.q, section.centre) - at) - std::sqrt(section.area / 3.14159f)};
            ++secs;
        }
        for (const Link& l : link_) {
            if (!l.used || cell_[l.child].piece != slot || std::fabs(Dot(n, AnchorNow(l) - at)) > l.radius) continue;
            int a = -1, z = -1;
            for (int k = 0; k < secs; ++k) {
                if (sec[k].cell == l.parent) a = sec[k].group;
                if (sec[k].cell == l.child) z = sec[k].group;
            }
            for (int k = 0; k < secs && a >= 0 && z >= 0 && a != z; ++k) {
                if (sec[k].group == z) sec[k].group = a;
            }
        }
        int best = -1;
        for (int k = 0; k < secs; ++k) {
            if (best < 0 || sec[k].off < sec[best].off) best = k;
        }
        cells[0] = cells[1] = 0;
        *area = 0.0f;
        for (int k = 0; k < secs; ++k) {
            if (sec[k].group != sec[best].group) continue;
            cells[sec[k].cell >> 6] |= 1ull << (sec[k].cell & 63);
            *area += sec[k].area;
        }
        return secs > 0;
    }

    CutResult Cut(const CutOrder& o) {
        CutResult out;
        out.parent = o.piece;
        const int s = SlotOf(o.piece);
        const float nl = Length(o.normal);
        if (!begun_ || s < 0 || !Finite(o.point) || !Finite(o.normal) || !(nl > 0.5f)) return out;
        const Vec3 n = o.normal * (1.0f / nl);
        const Vec3 way = Finite(o.way) ? Unit(o.way, Perpendicular(n)) : Perpendicular(n);
        const float speed = std::isfinite(o.speed) ? Clamp(o.speed, 0.0f, 40.0f) : 0.0f;
        Piece& parent = piece_[s];
        if (parent.mass < 2.0f * tune_.leastPiece) {
            out.why = Why::Small;
            return out;
        }

        // 1. The solids it divides.
        struct Node {
            int cell = -1;
            bool split = false;
            bool has[2] = {};     // a part on side 0, 1 (a solid that stays whole has both: one node)
            bool on[2] = {};      // flesh on side 0, 1
            float mass[2] = {};
            float area = 0.0f;
            Vec3 face;
        };
        Node node[kMostCells];
        int nodeOf[kMostCells];
        int nodes = 0;
        bool crossed = false, halved = false;
        for (int i = 0; i < kMostCells; ++i) {
            nodeOf[i] = -1;
            const Cell& c = cell_[i];
            if (!c.used || c.piece != s) continue;
            nodeOf[i] = nodes;
            Node& nd = node[nodes++];
            nd.cell = i;
            nd.has[0] = nd.has[1] = true;
            nd.mass[0] = nd.mass[1] = c.mass;
            Vec3 ln;
            float ld;
            LocalPlane(c, o.point, n, &ln, &ld);
            float lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < c.hull.verts; ++k) {
                const float e = Dot(ln, c.hull.v[k]) - ld;
                lo = std::fmin(lo, e);
                hi = std::fmax(hi, e);
            }
            nd.on[0] = lo < -0.002f || hi < 0.002f;
            nd.on[1] = hi > 0.002f;
            if (!nd.on[0] || !nd.on[1] || !((o.cells[i >> 6] >> (i & 63)) & 1ull)) continue;
            Section sec;
            Solid part[2];
            bool good = true;
            for (int side = 0; side < 2 && good; ++side) {
                good = ClipHull(c.hull, ln, ld, side ? 1.0f : -1.0f, &scratch_, &sec);
                if (good) part[side] = SolidOf(scratch_);
            }
            const float all = part[0].volume + part[1].volume;
            if (!good || !(all > 1e-9f)) continue;  // it stays whole
            crossed = true;
            nd.split = true;
            nd.area = sec.area;
            const Rigid& r = rigid_[c.rigid];
            nd.face = r.x + Rotate(r.q, sec.centre);
            for (int side = 0; side < 2; ++side) {
                nd.mass[side] = c.mass * part[side].volume / all;
                nd.has[side] = nd.mass[side] >= std::fmin(tune_.leastPart * c.whole, 0.45f * c.mass);
            }
            // A shaving stays with the rest: its weight, and its skin with whatever is on its side.
            for (int side = 0; side < 2; ++side) {
                nd.on[side] = nd.has[side];
                if (nd.has[side]) continue;
                nd.mass[1 - side] = c.mass;
                nd.mass[side] = 0.0f;
            }
            halved = halved || (nd.has[0] && nd.has[1]);
        }
        if (!crossed) {
            out.why = Why::Shallow;
            return out;
        }

        // 2. What still holds together. A joint holds two solids on a side when both have flesh there and
        // the joint is not beyond the plane.
        int comp[2 * kMostCells];
        int comps = 0;
        float compMass[2 * kMostCells];
        for (int round = 0;; ++round) {
            int up[2 * kMostCells];
            for (int i = 0; i < 2 * nodes; ++i) up[i] = i;
            const auto find = [&](int i) {
                while (up[i] != i) i = up[i] = up[up[i]];
                return i;
            };
            for (int i = 0; i < nodes; ++i) {
                if (!node[i].split) up[find(2 * i + 1)] = find(2 * i);
            }
            for (const Link& l : link_) {
                if (!l.used || cell_[l.parent].piece != s) continue;
                const int a = nodeOf[l.parent], b = nodeOf[l.child];
                const float d = Dot(n, AnchorNow(l) - o.point);
                for (int side = 0; side < 2; ++side) {
                    const bool whole = !node[a].split && !node[b].split;
                    if (!whole && (!node[a].on[side] || !node[b].on[side] ||
                                   !((side ? d : -d) > -0.9f * l.radius))) {
                        continue;
                    }
                    up[find(2 * a + side)] = find(2 * b + side);
                }
            }
            comps = 0;
            for (int i = 0; i < 2 * nodes; ++i) comp[i] = -1;
            for (int i = 0; i < 2 * nodes; ++i) {
                if (!node[i / 2].has[i & 1]) continue;
                const int r = find(i);
                if (comp[r] < 0) {
                    compMass[comps] = 0.0f;
                    comp[r] = comps++;
                }
                comp[i] = comp[r];
                if (node[i / 2].split || !(i & 1)) compMass[comp[i]] += node[i / 2].mass[i & 1];
            }
            bool again = false;
            for (int i = 0; i < nodes; ++i) {
                Node& nd = node[i];
                if (!nd.split) continue;
                const int a = nd.has[0] ? comp[2 * i] : -1, b = nd.has[1] ? comp[2 * i + 1] : -1;
                // Both halves still hang together, or one belongs to a crumb: this solid is not divided.
                const bool same = a >= 0 && a == b;
                const bool crumb = (a >= 0 && b >= 0) && (compMass[a] < tune_.leastPiece || compMass[b] < tune_.leastPiece);
                if (!same && !crumb) continue;
                if (crumb) out.why = Why::Small;
                nd.split = false;
                nd.has[0] = nd.has[1] = nd.on[0] = nd.on[1] = true;
                nd.mass[0] = nd.mass[1] = cell_[nd.cell].mass;
                again = true;
            }
            if (!again || round > kMostCells) break;
        }
        if (comps < 2) {
            if (out.why != Why::Small) out.why = halved ? Why::Joined : Why::Small;  // Small: only a shaving
            return out;
        }
        int halves = 0, doubles = 0;
        for (int i = 0; i < nodes; ++i) halves += node[i].split && node[i].has[0] && node[i].has[1] ? 1 : 0;
        int cellsUsed = 0, linksUsed = 0;
        for (const Cell& c : cell_) cellsUsed += c.used ? 1 : 0;
        for (const Link& l : link_) {
            linksUsed += l.used ? 1 : 0;
            if (l.used && cell_[l.parent].piece == s) ++doubles;  // at most
        }
        if (Pieces() - 1 + comps > tune_.most || cellsUsed + halves > kMostCells || linksUsed + doubles > kMostLinks) {
            out.why = Why::Full;
            return out;
        }

        // 3. It happens. The old state of every solid is read from here on.
        sliced_ = true;
        out.why = Why::Cut;
        out.cut = ++cuts_;
        CutRecord& rec = record_[records_ < kMostCuts ? records_++ : kMostCuts - 1];
        rec = CutRecord{};
        rec.id = out.cut;
        rec.parent = parent.id;
        rec.point = o.point;
        rec.normal = n;
        rec.at = time_;
        PoseOf(s, &rec.pose);
        const Piece was = parent;
        const bool wasLump = parent.lump;
        Rigid* const old = old_;
        std::memcpy(old_, rigid_, sizeof(old_));
        int cellAt[2 * kMostCells];  // node side -> its cell now
        for (int i = 0; i < nodes; ++i) {
            Node& nd = node[i];
            cellAt[2 * i] = cellAt[2 * i + 1] = nd.cell;
            if (!nd.split) continue;
            const Cell whole = cell_[nd.cell];
            Vec3 ln;
            float ld;
            LocalPlane(whole, o.point, n, &ln, &ld);
            bool first = true;
            for (int side = 0; side < 2; ++side) {
                if (!nd.has[side]) {
                    cellAt[2 * i + side] = -1;
                    continue;
                }
                int slot = nd.cell;
                if (!first) {
                    for (slot = 0; cell_[slot].used; ++slot) {}
                    cell_[slot] = whole;
                }
                first = false;
                cellAt[2 * i + side] = slot;
                Cell& c = cell_[slot];
                ClipHull(whole.hull, ln, ld, side ? 1.0f : -1.0f, &c.hull, nullptr);
                c.mass = nd.mass[side];
                if (o.blade >= 0 && o.blade < kBlades) {
                    c.lockStroke[o.blade] = o.stroke;
                    c.lockUntil[o.blade] = o.now + tune_.lock;
                }
            }
            for (int k = 0; k < kRoles; ++k) {
                if (was.role[k].own && was.role[k].cell == nd.cell) out.cutRoles |= 1u << k;
            }
            out.area += nd.area;
        }

        // The pieces, the heaviest first; the heaviest takes the parent's slot.
        int order[2 * kMostCells], slotOf[2 * kMostCells];
        for (int i = 0; i < comps; ++i) order[i] = i;
        for (int i = 1; i < comps; ++i) {
            for (int j = i; j > 0 && compMass[order[j]] > compMass[order[j - 1]]; --j) {
                const int t = order[j];
                order[j] = order[j - 1];
                order[j - 1] = t;
            }
        }
        for (int i = 0; i < comps; ++i) {
            int slot = s;
            if (i) {
                for (slot = 0; piece_[slot].used; ++slot) {}
            }
            slotOf[order[i]] = slot;
            Piece& p = piece_[slot];
            p = Piece{};
            p.used = true;
            p.id = ++ids_;
            p.parent = was.id;
            p.born = time_;
            p.mass = compMass[order[i]];
            out.piece[out.count++] = p.id;
            int solids = 0;
            for (int k = 0; k < 2 * nodes; ++k) {
                if (comp[k] == order[i] && (node[k / 2].split || !(k & 1))) ++solids;
            }
            p.lump = wasLump || solids == 1 || p.mass < tune_.lump;
        }

        // Which solids hang on which: read before the links change.
        Steps(nodes, nodeOf);
        const auto& near = steps_;

        // The links: each side that held keeps one.
        Vec3 anchor[kMostLinks];
        bool mine[kMostLinks] = {};
        int wasA[kMostLinks], wasB[kMostLinks];
        for (int i = 0; i < kMostLinks; ++i) {
            const Link& l = link_[i];
            if (!l.used || nodeOf[l.parent] < 0) continue;
            mine[i] = true;
            wasA[i] = l.parent;
            wasB[i] = l.child;
            anchor[i] = AnchorOld(l, old);
        }
        // The rigids of the new pieces.
        for (int i = 0; i < kMostCells; ++i) {
            if (rigid_[i].used && rigid_[i].piece == s) rigid_[i].used = false;
        }
        int oldRigid[kMostCells];
        for (int i = 0; i < kMostCells; ++i) oldRigid[i] = cell_[i].used ? cell_[i].rigid : -1;
        for (int i = 0; i < comps; ++i) {
            const int slot = slotOf[i];
            int list[kMostCells], count = 0;
            for (int k = 0; k < 2 * nodes; ++k) {
                if (comp[k] != i || (!node[k / 2].split && (k & 1))) continue;
                list[count++] = cellAt[k];
                cell_[cellAt[k]].piece = slot;
            }
            if (piece_[slot].lump) {
                MakeRigid(slot, list, count, old, oldRigid);
            } else {
                for (int k = 0; k < count; ++k) MakeRigid(slot, &list[k], 1, old, oldRigid);
            }
        }
        for (int i = 0; i < kMostLinks; ++i) {
            if (!mine[i]) continue;
            const Link l = link_[i];
            link_[i].used = false;
            const int a = nodeOf[wasA[i]], b = nodeOf[wasB[i]];
            const float d = Dot(n, anchor[i] - o.point);
            int done = -1;
            for (int side = 0; side < 2; ++side) {
                if (!node[a].has[side] || !node[b].has[side] || comp[2 * a + side] != comp[2 * b + side]) continue;
                const bool whole = !node[a].split && !node[b].split;
                if (whole ? side == 1
                          : !node[a].on[side] || !node[b].on[side] || !((side ? d : -d) > -0.9f * l.radius)) {
                    continue;
                }
                int slot = i;
                if (done >= 0) {
                    for (slot = 0; slot < kMostLinks && (link_[slot].used || mine[slot]); ++slot) {}
                    if (slot >= kMostLinks) break;
                }
                done = slot;
                Link& k = link_[slot];
                k = l;
                k.used = true;
                k.parent = cellAt[2 * a + side];
                k.child = cellAt[2 * b + side];
                const Rigid& rp = rigid_[cell_[k.parent].rigid];
                const Rigid& rc = rigid_[cell_[k.child].rigid];
                // Each solid's own anchor (they may be a millimetre apart; both stay as they were).
                const Rigid& op = old[oldRigid[wasA[i]]];
                const Rigid& oc = old[oldRigid[wasB[i]]];
                k.anchorP = Unrotate(rp.q, op.x + Rotate(op.q, l.anchorP) - rp.x);
                k.anchorC = Unrotate(rc.q, oc.x + Rotate(oc.q, l.anchorC) - rc.x);
                k.target = Normalized(Conj(rp.q) * rc.q);
            }
        }

        // The roles: with their own solid where the piece has it, else with the nearest it has.
        for (int i = 0; i < comps; ++i) {
            Piece& p = piece_[slotOf[i]];
            for (int k = 0; k < kRoles; ++k) {
                const int home = nodeOf[was.role[k].cell];
                int best = -1, bestSteps = 1000;
                for (int e = 0; e < 2 * nodes; ++e) {
                    if (comp[e] != i || near[home][e / 2] >= bestSteps) continue;
                    bestSteps = near[home][e / 2];
                    best = e;
                }
                RoleAt& a = p.role[k];
                a.cell = cellAt[best];
                a.own = was.role[k].own && best / 2 == home;
                const Rigid& r = rigid_[cell_[a.cell].rigid];
                a.p = Unrotate(r.q, rec.pose.bone[k].p - r.x);
                a.q = Normalized(Conj(r.q) * rec.pose.bone[k].q);
            }
        }
        for (int side = 0; side < 2; ++side) {
            for (int k = 0; k < kRoles; ++k) {
                const int home = nodeOf[was.role[k].cell];
                int best = -1, bestSteps = 1000;
                for (int e = 0; e < nodes; ++e) {
                    if (!node[e].on[side] || near[home][e] >= bestSteps) continue;
                    bestSteps = near[home][e];
                    best = 2 * e + side;
                }
                if (best < 0) best = node[home].has[0] ? 2 * home : 2 * home + 1;
                out.pieceOf[side][k] = piece_[slotOf[comp[best]]].id;
            }
        }
        rec.cutRoles = out.cutRoles;
        std::memcpy(rec.pieceOf, out.pieceOf, sizeof(rec.pieceOf));

        // 4. The motion, and the strokes still under way.
        float sideMass[2] = {};
        int stance[2 * kMostCells];
        Vec3 feet[2 * kMostCells];
        for (int i = 0; i < comps; ++i) {
            Centre(slotOf[i]);
            sideMass[SideOf(slotOf[i], o.point, n)] += piece_[slotOf[i]].mass;
        }
        // A side that is held by the ground does not give: the other takes the whole of the parting.
        for (int i = 0; i < comps; ++i) {
            Vec3 foot;
            stance[i] = Stance(slotOf[i], &foot);
            feet[i] = foot;
            if (stance[i] == 1) sideMass[SideOf(slotOf[i], o.point, n)] += 1e4f;
        }
        const Vec3 along = Unit(Flatten(way, n), Perpendicular(n));
        for (int i = 0; i < comps; ++i) {
            const int slot = slotOf[i];
            Piece& p = piece_[slot];
            float area = 0.0f;
            Vec3 face;
            for (int k = 0; k < nodes; ++k) {
                if (!(node[k].area > 0.0f)) continue;
                if (comp[2 * k] != i && comp[2 * k + 1] != i) continue;
                area += node[k].area;
                face += node[k].face * node[k].area;
            }
            face = area > 0.0f ? face * (1.0f / area) : o.point;
            Start(slot, SideOf(slot, o.point, n), sideMass, stance[i], feet[i], n, along, face, speed, was.mass);
            for (int b = 0; b < kBlades; ++b) {
                if (b == o.blade) continue;
                p.pass[b] = was.pass[b];
                p.pass[b].old = true;
                for (int k = 0; k < p.pass[b].count; ++k) {
                    p.pass[b].image[k].hilt += was.centre - p.centre;
                    p.pass[b].image[k].tip += was.centre - p.centre;
                    p.pass[b].image[k].base -= was.centre - p.centre;
                }
            }
        }
        // What lay on him or against him may have lost its hold.
        for (int i = 0; i < kMostPieces; ++i) {
            const Piece& p = piece_[i];
            if (p.used && p.asleep && Length(p.centre - was.centre) < p.bound + was.bound + 0.02f) WakePiece(i);
        }
        BuildSelf();
        Count();
        return out;
    }

    // --- Time ---

    // `dt` of the world's clock (RagdollDrive.h Clock: nothing in a pause, a tenth in Mushin). `share`:
    // RateFor's, when many are awake.
    void Step(float dt, float share = 1.0f) {
        if (!sliced_ || !(dt > 0.0f) || !std::isfinite(dt)) return;
        if (dt > 0.05f) dt = 0.05f;
        time_ += dt;
        // In very slow time the steps are gathered: under half a millisecond a float has no speed left.
        pending_ += dt;
        if (pending_ < 0.0005f) return;
        dt = pending_;
        pending_ = 0.0f;
        bool any = false;
        for (const Piece& p : piece_) any = any || (p.used && !p.asleep);
        if (!any) {
            Count();
            return;
        }
        int n = static_cast<int>(std::ceil(dt * tune_.rate * Clamp(share, 0.25f, 1.0f) - 0.01f));
        n = n < 1 ? 1 : n > 24 ? 24 : n;
        const float h = dt / static_cast<float>(n);
        struct Saved {
            Vec3 x, v, w;
            Quat q;
        } saved[kMostCells];
        for (int i = 0; i < kMostCells; ++i) saved[i] = {rigid_[i].x, rigid_[i].v, rigid_[i].w, rigid_[i].q};
        for (Piece& p : piece_) p.touching = false;
        Lift(dt);
        FindGround(dt);  // first: whatever else there is no room for, nothing falls through it
        FindContacts(dt);
        for (int k = 0; k < n; ++k) Substep(h);
        for (int i = 0; i < kMostCells; ++i) {
            Rigid& r = rigid_[i];
            if (!r.used || (Finite(r.x) && Finite(r.q) && Finite(r.v) && Finite(r.w))) continue;
            // It went bad: the whole piece stays where it last was, for good. Nothing vanishes.
            const int s = r.piece;
            for (int k = 0; k < kMostCells; ++k) {
                if (!rigid_[k].used || rigid_[k].piece != s) continue;
                rigid_[k].x = saved[k].x;
                rigid_[k].q = saved[k].q;
                rigid_[k].v = rigid_[k].w = Vec3{};
            }
            piece_[s].asleep = true;
            ++stats_.frozen;
        }
        Rest(dt, saved);
        stats_.substeps = n;
        Count();
    }

    float Energy() const {  // J, for the tests
        double e = 0.0;
        for (const Rigid& r : rigid_) {
            if (!r.used) continue;
            e += 0.5 * r.mass * Dot(r.v, r.v) + r.mass * tune_.gravity * r.x.z + 0.5 * Dot(r.w, Spin(r));
        }
        return static_cast<float>(e);
    }
    Vec3 Momentum() const {
        Vec3 p;
        for (const Rigid& r : rigid_) {
            if (r.used) p += r.v * r.mass;
        }
        return p;
    }
    // A point's depth inside a piece's flesh is not needed: only whether a line meets it.
    bool Meets(int slot, Vec3 a, Vec3 b) const {
        if (!Near(slot, a, b, 0.0f)) return false;
        for (const Cell& c : cell_) {
            if (!c.used || c.piece != slot) continue;
            const Rigid& r = rigid_[c.rigid];
            float s0, s1;
            if (SegmentIn(c.hull, Unrotate(r.q, a - r.x), Unrotate(r.q, b - r.x), &s0, &s1)) return true;
        }
        return false;
    }

private:
    friend class StrokeReader;

    static int BodyOfRole(int role) {
        for (int i = 0; i < kBodies; ++i) {
            if (kBodyDefs[i].joint == role) return i;
        }
        for (const ragdoll::Carried& c : ragdoll::kCarried) {
            if (c.role == role) return c.body;
        }
        return 0;
    }
    static Vec3 LongAxis(const Cell& c) {
        return c.body == ragdoll::kBPelvis ? V3(0, 0, 1) : V3(1, 0, 0);
    }
    bool Near(int slot, Vec3 a, Vec3 b, float more) const {
        const Piece& p = piece_[slot];
        float s, t;
        ragdoll::ClosestSegments(a, b, p.centre, p.centre, &s, &t);
        return Length(a + (b - a) * s - p.centre) <= p.bound + more;
    }
    void LocalPlane(const Cell& c, Vec3 point, Vec3 n, Vec3* ln, float* ld) const {
        const Rigid& r = rigid_[c.rigid];
        *ln = Unrotate(r.q, n);
        *ld = Dot(n, point - r.x);
    }
    void PoseOf(int slot, Pose* out) const {
        Pose p;
        for (int k = 0; k < kRoles; ++k) {
            const RoleAt& a = piece_[slot].role[k];
            const Rigid& r = rigid_[cell_[a.cell].rigid];
            p.bone[k].p = r.x + Rotate(r.q, a.p);
            p.bone[k].q = Normalized(r.q * a.q);
            p.valid |= 1u << k;
        }
        *out = p;
    }
    Vec3 AnchorNow(const Link& l) const { return AnchorOld(l, rigid_); }
    Vec3 AnchorOld(const Link& l, const Rigid* rigids) const {
        const Rigid& r = rigids[cell_[l.child].rigid];
        return r.x + Rotate(r.q, l.anchorC);
    }
    Vec3 Spin(const Rigid& r) const {  // I w
        // The inverse of the inverse: solve by the adjugate (a symmetric 3x3).
        float m[6];
        SymTurn(r.invLocal, r.q, m);
        const double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5];
        const double det = a * (b * c - f * f) - d * (d * c - f * e) + e * (d * f - b * e);
        if (!(std::fabs(det) > 1e-30)) return Vec3{};
        const float i[6] = {static_cast<float>((b * c - f * f) / det), static_cast<float>((a * c - e * e) / det),
                            static_cast<float>((a * b - d * d) / det), static_cast<float>((e * f - d * c) / det),
                            static_cast<float>((d * f - b * e) / det), static_cast<float>((d * e - a * f) / det)};
        return SymMul(i, r.w);
    }

    // The rigid of a cell alone in it, weighed from its hull (Begin).
    void Weigh(int i) {
        Cell& c = cell_[i];
        const Solid s = SolidOf(c.hull);
        float in[6];
        for (int e = 0; e < 6; ++e) in[e] = s.i[e] * c.mass / s.volume;
        Rigid& r = rigid_[i];
        r.mass = c.mass;
        r.invMass = 1.0f / r.mass;
        InverseInertia(in, 1.0f / 3.0f, r.invLocal);
        c.centre = s.centre;
        MoveCentre(i, s.centre);
        Bounds(i);
    }
    // The rigid's origin to `by` (its own frame) without anything moving in the world.
    void MoveCentre(int i, Vec3 by) {
        Rigid& r = rigid_[i];
        r.v += Cross(r.w, Rotate(r.q, by));
        r.x += Rotate(r.q, by);
        for (Cell& c : cell_) {
            if (!c.used || c.rigid != i) continue;
            for (int k = 0; k < c.hull.verts; ++k) c.hull.v[k] -= by;
            for (int f = 0; f < c.hull.faces; ++f) c.hull.d[f] -= Dot(c.hull.normal[f], by);
            c.centre -= by;
        }
        for (Link& l : link_) {
            if (!l.used) continue;
            if (cell_[l.parent].rigid == i) l.anchorP -= by;
            if (cell_[l.child].rigid == i) l.anchorC -= by;
        }
        if (r.piece >= 0) {
            for (RoleAt& a : piece_[r.piece].role) {
                if (a.cell >= 0 && cell_[a.cell].rigid == i) a.p -= by;
            }
        }
        Bounds(i);
    }
    void Bounds(int i) {
        Rigid& r = rigid_[i];
        r.bound = 0.0f;
        for (Cell& c : cell_) {
            if (!c.used || c.rigid != i) continue;
            c.bound = 0.0f;
            for (int k = 0; k < c.hull.verts; ++k) {
                r.bound = std::fmax(r.bound, Length(c.hull.v[k]));
                c.bound = std::fmax(c.bound, Length(c.hull.v[k] - c.centre));
            }
            // Along its longest way.
            int far = 0;
            for (int k = 1; k < c.hull.verts; ++k) {
                if (Length(c.hull.v[k] - c.centre) > Length(c.hull.v[far] - c.centre)) far = k;
            }
            const Vec3 way = Unit(c.hull.v[far] - c.centre);
            float lo = 0.0f, hi = 0.0f;
            c.capR = 0.0f;
            for (int k = 0; k < c.hull.verts; ++k) {
                const Vec3 d = c.hull.v[k] - c.centre;
                lo = std::fmin(lo, Dot(d, way));
                hi = std::fmax(hi, Dot(d, way));
                c.capR = std::fmax(c.capR, Length(Flatten(d, way)));
            }
            c.capA = c.centre + way * lo;
            c.capB = c.centre + way * hi;
        }
    }
    // One rigid out of `count` cells, from where the old ones were and how they moved.
    void MakeRigid(int slot, const int* list, int count, const Rigid* old, const int* oldRigid) {
        int at = 0;
        while (rigid_[at].used) ++at;
        Rigid& r = rigid_[at];
        r = Rigid{};
        r.used = true;
        r.piece = slot;
        int heavy = list[0];
        for (int k = 1; k < count; ++k) heavy = cell_[list[k]].mass > cell_[heavy].mass ? list[k] : heavy;
        r.q = old[oldRigid[heavy]].q;
        // The middle, the way and the turn that keep the weight's own.
        Vec3 centre[kMostCells];
        float inertia[kMostCells][6];
        Vec3 mv;
        for (int k = 0; k < count; ++k) {
            Cell& c = cell_[list[k]];
            const Rigid& o = old[oldRigid[list[k]]];
            const Solid s = SolidOf(c.hull);
            float in[6];
            for (int e = 0; e < 6; ++e) in[e] = s.i[e] * c.mass / s.volume;
            SymTurn(in, o.q, inertia[k]);
            centre[k] = o.x + Rotate(o.q, s.centre);
            r.mass += c.mass;
            r.x += centre[k] * c.mass;
            mv += (o.v + Cross(o.w, centre[k] - o.x)) * c.mass;
        }
        r.invMass = 1.0f / r.mass;
        r.x = r.x * r.invMass;
        r.v = mv * r.invMass;
        float sum[6] = {};
        Vec3 turn;
        for (int k = 0; k < count; ++k) {
            const Cell& c = cell_[list[k]];
            const Rigid& o = old[oldRigid[list[k]]];
            turn += SymMul(inertia[k], o.w) + Cross(centre[k] - r.x, (o.v + Cross(o.w, centre[k] - o.x)) * c.mass);
            for (int e = 0; e < 6; ++e) sum[e] += inertia[k][e];
            AddOffset(sum, c.mass, centre[k] - r.x);
        }
        float local[6];
        SymTurn(sum, Conj(r.q), local);
        InverseInertia(local, count > 1 || piece_[slot].lump ? 1.0f / 6.0f : 1.0f / 3.0f, r.invLocal);
        if (count == 1) {
            r.w = old[oldRigid[list[0]]].w;
        } else {
            float world[6];
            SymTurn(r.invLocal, r.q, world);
            r.w = SymMul(world, turn);
        }
        for (int k = 0; k < count; ++k) {
            Cell& c = cell_[list[k]];
            const Rigid& o = old[oldRigid[list[k]]];
            const Quat q = Normalized(Conj(r.q) * o.q);
            const Vec3 t = Unrotate(r.q, o.x - r.x);
            for (int i = 0; i < c.hull.verts; ++i) c.hull.v[i] = t + Rotate(q, c.hull.v[i]);
            for (int f = 0; f < c.hull.faces; ++f) {
                c.hull.normal[f] = Rotate(q, c.hull.normal[f]);
                c.hull.d[f] += Dot(c.hull.normal[f], t);
            }
            c.centre = Unrotate(r.q, centre[k] - r.x);
            c.rigid = at;
        }
        r.xPrev = r.x;
        r.qPrev = r.q;
        Bounds(at);
    }
    // Steps along the joints between a piece's solids (0 itself, 200 not joined).
    void Steps(int nodes, const int* nodeOf) {
        auto& near = steps_;
        for (int i = 0; i < nodes; ++i) {
            for (int j = 0; j < nodes; ++j) near[i][j] = i == j ? 0 : 200;
        }
        for (const Link& l : link_) {
            if (!l.used || nodeOf[l.parent] < 0 || nodeOf[l.child] < 0) continue;
            near[nodeOf[l.parent]][nodeOf[l.child]] = near[nodeOf[l.child]][nodeOf[l.parent]] = 1;
        }
        for (int k = 0; k < nodes; ++k) {
            for (int i = 0; i < nodes; ++i) {
                for (int j = 0; j < nodes; ++j) {
                    const int d = near[i][k] + near[k][j];
                    if (d < near[i][j]) near[i][j] = static_cast<uint8_t>(d);
                }
            }
        }
    }
    void Mark(const Ragdoll& r) {
        for (int i = 0; i < kBodies; ++i) marked_[i] = {r.body(i).x, r.body(i).q, r.body(i).v, r.body(i).w};
    }
    int SideOf(int slot, Vec3 point, Vec3 n) const { return Dot(n, piece_[slot].centre - point) > 0.0f ? 1 : 0; }

    void Centre(int slot) {
        Piece& p = piece_[slot];
        p.mass = 0.0f;
        p.bound = 0.0f;
        p.centre = Vec3{};
        for (const Rigid& r : rigid_) {
            if (!r.used || r.piece != slot) continue;
            p.mass += r.mass;
            p.centre += r.x * r.mass;
        }
        if (!(p.mass > 0.0f)) return;
        p.centre = p.centre * (1.0f / p.mass);
        for (const Rigid& r : rigid_) {
            if (r.used && r.piece == slot) p.bound = std::fmax(p.bound, Length(r.x - p.centre) + r.bound);
        }
    }

    // How it stands: 0 free, 1 on its feet (its middle well above the ground), 2 lying.
    int Stance(int slot, Vec3* foot) const {
        const Piece& p = piece_[slot];
        float low = 1e9f;
        Vec3 sum;
        int count = 0;
        for (const Cell& c : cell_) {
            if (!c.used || c.piece != slot) continue;
            const Rigid& r = rigid_[c.rigid];
            for (int k = 0; k < c.hull.verts; ++k) {
                const Vec3 v = r.x + Rotate(r.q, c.hull.v[k]);
                float g;
                Vec3 n;
                if (!ground_.At(v.x, v.y, &g, &n)) continue;
                const float d = (v.z - g) * n.z;
                low = std::fmin(low, d);
                if (d < 0.04f) {
                    sum += v;
                    ++count;
                }
            }
        }
        if (low > 0.03f || !count) return 0;
        *foot = sum * (1.0f / static_cast<float>(count));
        return p.centre.z - foot->z > 0.3f ? 1 : 2;
    }
    void GiveRigid(int slot, Vec3 dv, Vec3 dw, Vec3 about) {
        for (Rigid& r : rigid_) {
            if (!r.used || r.piece != slot) continue;
            r.v += dv + Cross(dw, r.x - about);
            r.w += dw;
            Cap(r);
        }
    }
    // The turn an impulse at `at` gives the whole piece, as if it were one solid.
    Vec3 TurnFrom(int slot, Vec3 at, Vec3 j, float most) const {
        const Piece& p = piece_[slot];
        float sum[6] = {};
        for (const Rigid& r : rigid_) {
            if (!r.used || r.piece != slot) continue;
            // A sphere of its bound's third is near enough for its own share.
            const float own = r.mass * r.bound * r.bound * 0.15f;
            sum[0] += own;
            sum[1] += own;
            sum[2] += own;
            AddOffset(sum, r.mass, r.x - p.centre);
        }
        float inv[6];
        InverseInertia(sum, 0.1f, inv);
        const Vec3 w = SymMul(inv, Cross(at - p.centre, j));
        const float l = Length(w);
        return l > most ? w * (most / l) : w;
    }
    // The swing's own part of it, as a head that comes off gets it (Decap.h `head_push`, `head_lift`): the blade's way with a
    // share of its speed, and up. The lighter the piece is beside what it was cut from, or by itself, the more of it: a hand
    // flies, half a man goes over with it, what the rest is hardly moves. `out`: away from the other side.
    Vec3 Thrown(int slot, float whole, Vec3 out, Vec3 along, float speed) const {
        const Piece& p = piece_[slot];
        const float beside = Clamp(1.0f - p.mass / std::fmax(whole, 1e-3f), 0.0f, 1.0f), alone = Clamp(1.0f - p.mass / 10.0f, 0.0f, 1.0f);
        const float light = std::fmax(beside * beside, alone * alone);
        Vec3 v = along * (std::fmin(tune_.swing * speed, tune_.swingMost) * light);
        if (v.z < 0.0f) {
            // Struck down: half of that goes out from under the blade, along the ground.
            const Vec3 flat = V3(out.x, out.y, 0.0f);
            if (Length(flat) > 0.2f) v += Unit(flat) * (-0.5f * v.z);
            v.z *= 0.5f;
        }
        v.z += tune_.lift * Clamp(speed / 15.0f, 0.0f, 1.3f) * light * Clamp(1.0f + along.z, 0.0f, 2.0f);
        return v;
    }
    // Never farther than `swingFar` before it is down, and never at the player's face.
    Vec3 Kept(int slot, Vec3 v) const {
        const Vec3 c = piece_[slot].centre;
        float ground = 0.0f;
        Vec3 up;
        const float high = ground_.At(c.x, c.y, &ground, &up) ? std::fmax(c.z - ground, 0.0f) : 1.0f;
        const float t = (v.z + std::sqrt(v.z * v.z + 2.0f * tune_.gravity * high)) / std::fmax(tune_.gravity, 1.0f);
        const float far_ = std::hypot(v.x, v.y) * std::fmax(t, 0.0f);
        if (far_ > tune_.swingFar) v.x *= tune_.swingFar / far_, v.y *= tune_.swingFar / far_;
        const Vec3 to = V3(eye_.x - c.x, eye_.y - c.y, 0.0f);
        const float off = Length(to);
        if (Finite(eye_) && off > 1e-3f && off < 3.0f) {
            const Vec3 at = to * (1.0f / off);
            const float toward = Dot(v, at), beside = Length(Flatten(V3(v.x, v.y, 0.0f), at));
            if (toward > 0.0f && beside * off < 0.6f * toward) v -= at * toward;  // it would pass within 60 cm of him
        }
        return v;
    }
    // A new piece's first motion: what it had, the blade's push, the swing, and the parting. `whole`: kg of what it was cut from.
    void Start(int slot, int side, const float sideMass[2], int stance, Vec3 foot, Vec3 n, Vec3 along, Vec3 face,
               float speed, float whole) {
        Piece& p = piece_[slot];
        const float both = sideMass[0] + sideMass[1], other = sideMass[1 - side];
        const float sign = side ? 1.0f : -1.0f, share = both > 0.0f ? other / both : 0.5f;
        p.standing = stance == 1;
        if (stance == 1) {
            // It stays on its feet and goes over them, the blade's way: only a turn about where it stands.
            Vec3 flat = V3(along.x, along.y, 0.0f);
            if (Length(flat) < 0.3f) flat = V3(n.x, n.y, 0.0f) * sign;
            const float high = std::fmax(face.z - foot.z, 0.3f);
            if (Length(flat) > 1e-3f) {
                GiveRigid(slot, Vec3{}, Cross(V3(0, 0, 1), Unit(flat)) * (tune_.topple * Clamp(speed / 6.0f, 0.4f, 1.5f) / high),
                          foot);
            }
            return;
        }
        const float k = stance == 2 ? tune_.lying : 1.0f;
        Vec3 j = along * (tune_.push * speed);
        const float dv = Length(j) / p.mass;
        if (dv > tune_.pushMost) j = j * (tune_.pushMost / dv);
        j = j * k;
        Vec3 v = j * (1.0f / p.mass);
        // The lighter side (or the one the ground does not hold) goes the blade's way, the other against it.
        const bool leads = side ? sideMass[1] <= sideMass[0] : sideMass[0] < sideMass[1];
        v += along * ((leads ? 1.0f : -1.0f) * tune_.slip * share * k);
        v += n * (sign * tune_.apart * share * k);
        const Vec3 thrown = Thrown(slot, whole, n * sign, along, speed) * k;
        v += thrown;
        j += thrown * p.mass;  // and it turns as the blade met it, off its middle
        if (stance == 2) {
            v += V3(n.x, n.y, 0.0f) * (sign * tune_.part * share);
            if (v.z < 0.0f) v.z = 0.0f;  // nothing is pushed into the ground it lies on
        }
        if (Length(thrown) > 0.0f) v = Kept(slot, v);
        GiveRigid(slot, v, TurnFrom(slot, face, j, tune_.spinMost) * k, p.centre);
    }

    // --- The solver (as Ragdoll.h: Mueller et al. 2020, one solve a substep) ---

    struct Touch {
        int a = -1, b = -1;       // rigids: a carries the face, b the point; b -1 is the ground
        Vec3 normal, point;       // the face's in a's frame; the point in b's (ground: in a's, a the body)
        float d = 0.0f;
        float slack = 0.0f;       // the depth it may keep
        float friction = 0.0f;
        float lambda = 0.0f;
        Vec3 n;                   // in the world, when it last touched
    };
    static constexpr int kMostTouches = 8 * kMostCells + 320;
    static constexpr int kMostSelf = 80;
    struct Self {
        int a, b;     // cells of one piece that are not joined
        float slack;  // how deep they were when the piece was made
    };

    bool Moves(const Rigid& r) const { return r.used && !piece_[r.piece].asleep; }
    static void Turn(Rigid& b, Vec3 dw) {
        const Quat t = Quat{0.0f, dw.x, dw.y, dw.z} * b.q;
        b.q = Normalized({b.q.w + 0.5f * t.w, b.q.x + 0.5f * t.x, b.q.y + 0.5f * t.y, b.q.z + 0.5f * t.z});
    }
    void Cap(Rigid& b) const {
        const float v = Length(b.v), w = Length(b.w);
        if (v > tune_.maxSpeed) b.v = b.v * (tune_.maxSpeed / v);
        if (w > tune_.maxSpin) b.w = b.w * (tune_.maxSpin / w);
    }
    static float Weight(const Rigid& b, Vec3 r, Vec3 n) {
        const Vec3 rn = Cross(r, n);
        return b.invMass + Dot(rn, SymMul(b.inv, rn));
    }
    // Moves b1's point by `d` against b2's (either may be null: it does not move).
    static float Positional(Rigid* b1, Vec3 r1, Rigid* b2, Vec3 r2, Vec3 d) {
        const float c = Length(d);
        if (c < 1e-9f) return 0.0f;
        const Vec3 n = d * (1.0f / c);
        const float w = (b1 ? Weight(*b1, r1, n) : 0.0f) + (b2 ? Weight(*b2, r2, n) : 0.0f);
        if (!(w > 1e-9f)) return 0.0f;
        const Vec3 p = n * (c / w);
        if (b1) {
            b1->x += p * b1->invMass;
            Turn(*b1, SymMul(b1->inv, Cross(r1, p)));
        }
        if (b2) {
            b2->x -= p * b2->invMass;
            Turn(*b2, -SymMul(b2->inv, Cross(r2, p)));
        }
        return c / w;
    }
    static void Angular(Rigid& b1, Rigid& b2, Vec3 rot, float alpha) {
        const float theta = Length(rot);
        if (theta < 1e-9f) return;
        const Vec3 n = rot * (1.0f / theta);
        const float w = Dot(n, SymMul(b1.inv, n)) + Dot(n, SymMul(b2.inv, n));
        if (!(w + alpha > 1e-12f)) return;
        const Vec3 p = n * (theta / (w + alpha));
        Turn(b1, SymMul(b1.inv, p));
        Turn(b2, -SymMul(b2.inv, p));
    }

    void Substep(float h) {
        for (Rigid& b : rigid_) {
            if (!Moves(b)) continue;
            b.xPrev = b.x;
            b.qPrev = b.q;
            b.v.z -= tune_.gravity * h;
            b.vPre = b.v;
            b.wPre = b.w;
            b.x += b.v * h;
            Turn(b, b.w * h);
            SymTurn(b.invLocal, b.q, b.inv);
        }
        Join();
        for (const Link& l : link_) {
            if (Active(l)) Limit(l);
        }
        for (const Link& l : link_) {
            if (!Active(l)) continue;
            const Piece& p = piece_[cell_[l.child].piece];
            const float age = static_cast<float>(time_ - p.born), tau = p.standing ? tune_.stand : tune_.hold;
            if (!(tau > 0.0f) || age > 5.0f * tau) continue;
            const float k = kBodyDefs[l.body].stiffness * std::exp(-age / tau);
            Rigid& a = rigid_[cell_[l.parent].rigid];
            Rigid& c = rigid_[cell_[l.child].rigid];
            Angular(c, a, RotationVector(a.q * l.target * Conj(c.q)), 1.0f / (k * h * h));
        }
        for (int i = 0; i < touches_; ++i) touch_[i].lambda = 0.0f;
        for (int i = grounds_; i < touches_; ++i) SolveTouch(touch_[i], h);
        for (int i = 0; i < grounds_; ++i) SolveTouch(touch_[i], h);
        Join();
        // The ground once more: a joint may be open by millimetres, a body may not be pressed into it.
        for (int i = 0; i < grounds_; ++i) SolveTouch(touch_[i], h);
        const float inv = 1.0f / h;
        for (Rigid& b : rigid_) {
            if (!Moves(b)) continue;
            b.v = (b.x - b.xPrev) * inv;
            Quat dq = b.q * Conj(b.qPrev);
            if (dq.w < 0.0f) dq = {-dq.w, -dq.x, -dq.y, -dq.z};
            b.w = V3(dq.x, dq.y, dq.z) * (2.0f * inv);
        }
        for (int i = 0; i < touches_; ++i) SlowTouch(touch_[i], h);
        for (const Link& l : link_) {
            if (Active(l)) Damp(l, h);
        }
        for (Rigid& b : rigid_) {
            if (!Moves(b)) continue;
            const Piece& p = piece_[b.piece];
            float lin = 0.05f, ang = 0.3f;
            if (p.touching && p.awakeFor > tune_.calmAfter) {
                const float t = Clamp((p.awakeFor - tune_.calmAfter) / (tune_.restBy - tune_.calmAfter + 0.01f), 0.0f, 1.0f);
                lin += 1.0f + 5.0f * t;
                ang += 2.0f + 8.0f * t;
            }
            b.v = b.v * (1.0f / (1.0f + h * lin));
            b.w = b.w * (1.0f / (1.0f + h * ang));
            Cap(b);
        }
    }
    bool Active(const Link& l) const {
        return l.used && cell_[l.parent].rigid != cell_[l.child].rigid && !piece_[cell_[l.child].piece].asleep;
    }
    void Join() {
        for (const Link& l : link_) {
            if (!Active(l)) continue;
            Rigid& a = rigid_[cell_[l.parent].rigid];
            Rigid& c = rigid_[cell_[l.child].rigid];
            const Vec3 ra = Rotate(a.q, l.anchorP), rc = Rotate(c.q, l.anchorC);
            Positional(&c, rc, &a, ra, (a.x + ra) - (c.x + rc));
        }
    }
    void Limit(const Link& l) {
        const ragdoll::BodyDef& d = kBodyDefs[l.body];
        Rigid& p = rigid_[cell_[l.parent].rigid];
        Rigid& c = rigid_[cell_[l.child].rigid];
        if (d.kind == ragdoll::Kind::Hinge) {
            const Quat qp = p.q * l.neutral;
            const Vec3 az = Rotate(qp, V3(0, 0, 1)), bz = Rotate(c.q, V3(0, 0, 1)), axis = Cross(bz, az);
            const float s = Length(axis);
            if (s > 1e-6f) Angular(c, p, axis * (std::atan2(s, Dot(az, bz)) / s), 0.0f);
            const Quat q2 = p.q * l.neutral;
            const Vec3 n = Rotate(q2, V3(0, 0, 1));
            const float a = AngleAbout(Rotate(q2, V3(1, 0, 0)), Rotate(c.q, V3(1, 0, 0)), n);
            const float lo = d.hingeMin * kDeg, hi = d.hingeMax * kDeg;
            if (a < lo) Angular(c, p, n * (lo - a), 0.0f);
            if (a > hi) Angular(c, p, n * (hi - a), 0.0f);
            return;
        }
        {
            const Vec3 a = Rotate(p.q * l.neutral, V3(1, 0, 0)), b = Rotate(c.q, V3(1, 0, 0));
            const float angle = std::acos(Clamp(Dot(a, b), -1.0f, 1.0f)), most = d.cone * kDeg;
            if (angle > most) {
                Vec3 n = Cross(a, b);
                const float s = Length(n);
                n = s > 1e-6f ? n * (1.0f / s) : Perpendicular(a);
                Angular(c, p, n * (most - angle), 0.0f);
            }
        }
        const Quat qp = p.q * l.neutral;
        const Vec3 sum = Rotate(qp, V3(1, 0, 0)) + Rotate(c.q, V3(1, 0, 0));
        const float len = Length(sum);
        if (len < 1e-3f) return;
        const Vec3 n = sum * (1.0f / len);
        const float t = AngleAbout(Rotate(qp, V3(0, 1, 0)), Rotate(c.q, V3(0, 1, 0)), n);
        const float lo = d.twistMin * kDeg, hi = d.twistMax * kDeg;
        if (t < lo) Angular(c, p, n * (lo - t), 0.0f);
        if (t > hi) Angular(c, p, n * (hi - t), 0.0f);
    }
    void Damp(const Link& l, float h) {
        const float rate = kBodyDefs[l.body].damping * h;
        Rigid& p = rigid_[cell_[l.parent].rigid];
        Rigid& c = rigid_[cell_[l.child].rigid];
        const Vec3 rel = c.w - p.w;
        const float m = Length(rel);
        if (m < 1e-6f) return;
        const Vec3 n = rel * (1.0f / m);
        const float w = Dot(n, SymMul(c.inv, n)) + Dot(n, SymMul(p.inv, n));
        const float imp = -m * (rate < 1.0f ? rate : 1.0f) / w;
        c.w += SymMul(c.inv, n * imp);
        p.w -= SymMul(p.inv, n * imp);
    }

    // The depth of a touch with its bodies at x, q (now or before the substep), and its place and normal.
    float Depth(const Touch& t, bool before, Vec3* at, Vec3* n) const {
        const Rigid& a = rigid_[t.a];
        const Vec3 ax = before ? a.xPrev : a.x;
        const Quat aq = before ? a.qPrev : a.q;
        if (t.b < 0) {
            *at = ax + Rotate(aq, t.point);
            float g;
            if (!ground_.At(at->x, at->y, &g, n)) return -1.0f;
            return (g - at->z) * n->z;
        }
        const Rigid& b = rigid_[t.b];
        *at = (before ? b.xPrev : b.x) + Rotate(before ? b.qPrev : b.q, t.point);
        *n = Rotate(aq, t.normal);
        return t.d - Dot(*n, *at - ax);
    }
    void SolveTouch(Touch& t, float h) {
        Vec3 at, n;
        float deep = Depth(t, false, &at, &n) - t.slack;
        if (!(deep > 0.0f)) return;
        // What this substep sank comes out whole; two solids already deep in each other part only at
        // `pushOut` (Ragdoll.h: an unbounded push-out threw corpses into the sky, 2026-12-11). What was
        // already deep in the ground is Lift's.
        if (t.b >= 0) {
            Vec3 at0, n0;
            const float old = Depth(t, true, &at0, &n0) - t.slack;
            const float most = deep - (old > 0.0f ? old : 0.0f) + tune_.pushOut * h;
            if (deep > most) deep = most;
            if (!(deep > 0.0f)) return;
        }
        Rigid* a = Moves(rigid_[t.a]) ? &rigid_[t.a] : nullptr;
        Rigid* b = t.b >= 0 && Moves(rigid_[t.b]) ? &rigid_[t.b] : nullptr;
        t.n = n;
        if (t.b < 0) {
            t.lambda += Positional(a, at - a->x, nullptr, Vec3{}, n * deep);
        } else {
            t.lambda += Positional(b, at - rigid_[t.b].x, a, at - rigid_[t.a].x, n * deep);
        }
        // Static friction: the slide this substep is undone while it stays inside the cone.
        Rigid* f = t.b < 0 ? a : b;
        const Rigid& fr = t.b < 0 ? rigid_[t.a] : rigid_[t.b];
        const Vec3 p = fr.x + Rotate(fr.q, t.point);
        Vec3 slide = f ? p - (fr.xPrev + Rotate(fr.qPrev, t.point)) : Vec3{};
        if (t.b >= 0 && a) {
            const Vec3 local = Unrotate(a->q, p - a->x);
            slide -= p - (a->xPrev + Rotate(a->qPrev, local));
        }
        slide = Flatten(slide, n);
        const float sl = Length(slide);
        if (!(sl > 1e-9f)) return;
        const Vec3 dir = slide * (1.0f / sl);
        Rigid* g = t.b < 0 ? nullptr : a;
        const float w = (f ? Weight(*f, p - f->x, dir) : 0.0f) + (g ? Weight(*g, p - g->x, dir) : 0.0f);
        if (w > 1e-9f && sl / w < t.friction * 1.25f * t.lambda) {
            Positional(f, p - fr.x, g, g ? p - g->x : Vec3{}, -slide);
        }
    }
    void SlowTouch(const Touch& t, float h) {
        if (!(t.lambda > 0.0f)) return;
        Rigid* a = Moves(rigid_[t.a]) ? &rigid_[t.a] : nullptr;
        Rigid* b = t.b >= 0 && Moves(rigid_[t.b]) ? &rigid_[t.b] : nullptr;
        Rigid* f = t.b < 0 ? a : b;
        Rigid* g = t.b < 0 ? nullptr : a;
        if (f) piece_[f->piece].touching = true;
        if (g) piece_[g->piece].touching = true;
        const Rigid& fr = t.b < 0 ? rigid_[t.a] : rigid_[t.b];
        const Vec3 p = fr.x + Rotate(fr.q, t.point);
        const auto speed = [&] {
            Vec3 v = f ? f->v + Cross(f->w, p - f->x) : Vec3{};
            if (g) v -= g->v + Cross(g->w, p - g->x);
            return v;
        };
        const auto give = [&](Vec3 j) {
            if (f) {
                f->v += j * f->invMass;
                f->w += SymMul(f->inv, Cross(p - f->x, j));
            }
            if (g) {
                g->v -= j * g->invMass;
                g->w -= SymMul(g->inv, Cross(p - g->x, j));
            }
        };
        const auto weight = [&](Vec3 n) {
            return (f ? Weight(*f, p - f->x, n) : 0.0f) + (g ? Weight(*g, p - g->x, n) : 0.0f);
        };
        const Vec3 vt = Flatten(speed(), t.n);
        const float slide = Length(vt);
        if (slide > 1e-6f) {
            const Vec3 dir = vt * (-1.0f / slide);
            const float stop = slide / weight(dir), most = t.friction * t.lambda / h;
            give(dir * (stop < most ? stop : most));
        }
        // No bounce: the push-out's own speed is taken away again. Flesh does not spring.
        const float vn = Dot(speed(), t.n);
        if (vn > 0.0f) {
            Vec3 pre = f ? f->vPre + Cross(f->wPre, p - f->x) : Vec3{};
            if (g) pre -= g->vPre + Cross(g->wPre, p - g->x);
            const float had = Dot(pre, t.n), keep = had > 0.0f ? had : 0.0f;
            if (vn > keep) give(t.n * ((keep - vn) / weight(t.n)));
        }
    }

    // A piece deep in the ground (it was raised under it, a step's edge) is lifted out as it is, at
    // `pushOut` at most, and gets no speed from it: nothing is ever thrown by the ground.
    bool High(const Rigid& r, float reach) const {  // well above the ground (and any step beside it)
        float g;
        Vec3 up;
        return !ground_.At(r.x.x, r.x.y, &g, &up) || (r.x.z - g) * up.z > r.bound + reach + 0.3f;
    }
    void Lift(float dt) {
        for (int s = 0; s < kMostPieces; ++s) {
            if (!piece_[s].used || piece_[s].asleep) continue;
            float deep = 0.0f;
            for (const Cell& c : cell_) {
                if (!c.used || c.piece != s) continue;
                const Rigid& r = rigid_[c.rigid];
                if (High(r, 0.0f)) continue;
                for (int k = 0; k < c.hull.verts; ++k) {
                    const Vec3 p = r.x + Rotate(r.q, c.hull.v[k]);
                    float g;
                    Vec3 up;
                    if (ground_.At(p.x, p.y, &g, &up)) deep = std::fmax(deep, g - p.z);
                }
            }
            if (deep < 0.001f) continue;
            const float by = std::fmin(deep, tune_.pushOut * dt);
            for (Rigid& r : rigid_) {
                if (r.used && r.piece == s) r.x.z += by;
            }
        }
    }
    // The points of each solid that may meet the ground this step.
    void FindGround(float dt) {
        touches_ = grounds_ = 0;
        for (int i = 0; i < kMostCells; ++i) {
            const Rigid& r = rigid_[i];
            if (!Moves(r)) continue;
            const float reach = 0.03f + (Length(r.v) + tune_.gravity * dt) * dt + Length(r.w) * r.bound * dt;
            if (High(r, reach)) continue;
            constexpr int kMost = 8;
            float depth[kMost];
            Vec3 point[kMost];
            int n = 0;
            for (const Cell& c : cell_) {
                if (!c.used || c.rigid != i) continue;
                for (int k = 0; k < c.hull.verts; ++k) {
                    const Vec3 p = r.x + Rotate(r.q, c.hull.v[k]);
                    float g;
                    Vec3 up;
                    if (!ground_.At(p.x, p.y, &g, &up)) continue;
                    const float d = (p.z - g) * up.z;
                    if (d > reach) continue;
                    int at = n;
                    if (n == kMost) {
                        at = 0;
                        for (int e = 1; e < kMost; ++e) at = depth[e] > depth[at] ? e : at;
                        if (depth[at] <= d) continue;
                    } else {
                        ++n;
                    }
                    depth[at] = d;
                    point[at] = c.hull.v[k];
                }
            }
            for (int k = 0; k < n && touches_ < kMostTouches; ++k) {
                Touch& t = touch_[touches_++];
                t = Touch{};
                t.a = i;
                t.point = point[k];
                t.slack = depth[k] < 0.0f ? -depth[k] : 0.0f;  // as deep as Lift left it, no deeper
                t.friction = tune_.friction;
            }
        }
        grounds_ = touches_;
    }

    // Two solids: the face that parts them best, and the points of the other over that face.
    // Edges against edges are not looked for: two crossing limbs meet up to a centimetre early.
    struct Manifold {
        bool swap = false;  // the face is on the second
        int face = -1;
        float gap = 0.0f;
        int n = 0;
        Vec3 point[4];  // in the other's rigid
        float d[4];
    };
    bool Meet(const Cell& a, const Cell& b, float margin, Manifold* m) const {
        const Rigid& ra = rigid_[a.rigid];
        const Rigid& rb = rigid_[b.rigid];
        const Vec3 ca = ra.x + Rotate(ra.q, a.centre), cb = rb.x + Rotate(rb.q, b.centre);
        const Vec3 dc = ca - cb;
        const float reach = a.bound + b.bound + margin;
        if (Dot(dc, dc) > reach * reach) return false;
        {
            const Vec3 a0 = ra.x + Rotate(ra.q, a.capA), a1 = ra.x + Rotate(ra.q, a.capB);
            const Vec3 b0 = rb.x + Rotate(rb.q, b.capA), b1 = rb.x + Rotate(rb.q, b.capB);
            float s, t;
            ragdoll::ClosestSegments(a0, a1, b0, b1, &s, &t);
            const Vec3 d = a0 + (a1 - a0) * s - b0 - (b1 - b0) * t;
            const float r = a.capR + b.capR + margin;
            if (Dot(d, d) > r * r) return false;
        }
        float best = -1e9f;
        for (int way = 0; way < 2; ++way) {
            const Cell& f = way ? b : a;
            const Cell& o = way ? a : b;
            const Rigid& rf = way ? rb : ra;
            const Rigid& ro = way ? ra : rb;
            const Quat q = Conj(rf.q) * ro.q;
            const Vec3 t = Unrotate(rf.q, ro.x - rf.x);
            // Every face against every point: four points at a time (this is most of a crowded image).
            alignas(16) float x[Hull::kVerts], y[Hull::kVerts], z[Hull::kVerts];
            const int points = o.hull.verts, padded = (points + 3) & ~3;
            for (int k = 0; k < padded; ++k) {
                const Vec3 p = t + Rotate(q, o.hull.v[k < points ? k : points - 1]);
                x[k] = p.x;
                y[k] = p.y;
                z[k] = p.z;
            }
            for (int k = 0; k < f.hull.faces; ++k) {
                const Vec3 n = f.hull.normal[k];
                const __m128 nx = _mm_set1_ps(n.x), ny = _mm_set1_ps(n.y), nz = _mm_set1_ps(n.z);
                __m128 least = _mm_set1_ps(1e9f);
                for (int e = 0; e < padded; e += 4) {
                    const __m128 d = _mm_add_ps(_mm_add_ps(_mm_mul_ps(nx, _mm_load_ps(x + e)), _mm_mul_ps(ny, _mm_load_ps(y + e))),
                                                _mm_mul_ps(nz, _mm_load_ps(z + e)));
                    least = _mm_min_ps(least, d);
                }
                least = _mm_min_ps(least, _mm_movehl_ps(least, least));
                float low = _mm_cvtss_f32(_mm_min_ss(least, _mm_shuffle_ps(least, least, 1))) - f.hull.d[k];
                if (low > margin) return false;
                if (low > best + (way ? 0.001f : 0.0f)) {
                    best = low;
                    m->swap = way == 1;
                    m->face = k;
                }
            }
        }
        m->gap = best;
        m->n = 0;
        const Cell& f = m->swap ? b : a;
        const Cell& o = m->swap ? a : b;
        const Rigid& rf = m->swap ? rb : ra;
        const Rigid& ro = m->swap ? ra : rb;
        // The other's face that looks at it most, cut to this face's outline.
        const Vec3 n = f.hull.normal[m->face];
        const Vec3 no = Unrotate(ro.q, Rotate(rf.q, n));
        int inc = 0;
        for (int k = 1; k < o.hull.faces; ++k) inc = Dot(o.hull.normal[k], no) < Dot(o.hull.normal[inc], no) ? k : inc;
        const Quat q = Conj(rf.q) * ro.q;
        const Vec3 t = Unrotate(rf.q, ro.x - rf.x);
        constexpr int kPoly = 48;
        Vec3 poly[kPoly], next[kPoly];
        int count = 0;
        for (int k = o.hull.first[inc]; k < o.hull.first[inc + 1]; ++k) poly[count++] = t + Rotate(q, o.hull.v[o.hull.index[k]]);
        const int first = f.hull.first[m->face], sides = f.hull.first[m->face + 1] - first;
        for (int e = 0; e < sides && count; ++e) {
            const Vec3 p0 = f.hull.v[f.hull.index[first + e]], p1 = f.hull.v[f.hull.index[first + (e + 1) % sides]];
            const Vec3 out = Cross(p1 - p0, n);
            const float edge = Dot(out, p0);
            int c = 0;
            for (int k = 0; k < count && c + 2 < kPoly; ++k) {
                const Vec3 u = poly[k], v = poly[(k + 1) % count];
                const float du = Dot(out, u) - edge, dv = Dot(out, v) - edge;
                if (du <= 0.0f) next[c++] = u;
                if ((du < 0.0f && dv > 0.0f) || (du > 0.0f && dv < 0.0f)) next[c++] = u + (v - u) * (du / (du - dv));
            }
            count = c;
            std::memcpy(poly, next, sizeof(Vec3) * static_cast<size_t>(count));
        }
        // At most four: the deepest, and those that span the most.
        int pick[4];
        int picks = 0;
        const auto dist = [&](int k) { return Dot(n, poly[k]) - f.hull.d[m->face]; };
        for (int turn = 0; turn < 4; ++turn) {
            int at = -1;
            float score = turn == 0 ? 1e9f : 1e-4f;
            for (int k = 0; k < count; ++k) {
                if (dist(k) > margin) continue;
                if (turn == 0) {
                    if (dist(k) < score) {
                        score = dist(k);
                        at = k;
                    }
                    continue;
                }
                float nearest = 1e9f;
                for (int e = 0; e < picks; ++e) nearest = std::fmin(nearest, Dot(poly[k] - poly[pick[e]], poly[k] - poly[pick[e]]));
                if (nearest > score) {
                    score = nearest;
                    at = k;
                }
            }
            if (at < 0) break;
            pick[picks++] = at;
        }
        for (int k = 0; k < picks; ++k) {
            m->point[k] = Unrotate(q, poly[pick[k]] - t);
            m->d[k] = dist(pick[k]);
        }
        m->n = picks;
        return picks > 0;
    }
    void Touches(int ca, int cb, const Manifold& m, float slack) {
        const Cell& f = m.swap ? cell_[cb] : cell_[ca];
        const Cell& o = m.swap ? cell_[ca] : cell_[cb];
        const bool cutFace = (f.hull.cut >> m.face) & 1ull;
        const double young = std::fmin(time_ - piece_[f.piece].born, time_ - piece_[o.piece].born);
        for (int k = 0; k < m.n && touches_ < kMostTouches; ++k) {
            Touch& t = touch_[touches_++];
            t = Touch{};
            t.a = f.rigid;
            t.b = o.rigid;
            t.normal = f.hull.normal[m.face];
            t.d = f.hull.d[m.face];
            t.point = m.point[k];
            t.slack = slack;
            t.friction = cutFace && young < tune_.wetFor ? tune_.wet : tune_.friction;
        }
    }
    void FindContacts(float dt) {
        // Inside a piece: solids that are not joined, no deeper than they were.
        for (int i = 0; i < selfs_; ++i) {
            Self& s = self_[i];
            if (piece_[cell_[s.a].piece].asleep) continue;
            Manifold m;
            const bool met = Meet(cell_[s.a], cell_[s.b], 0.02f, &m);
            const float deep = met && m.gap < 0.0f ? -m.gap : 0.0f;
            if (deep < s.slack) s.slack = deep;
            if (met) Touches(s.a, s.b, m, s.slack);
        }
        // Piece against piece.
        int first[kMostPieces + 1] = {}, list[kMostCells], at = 0;
        for (int i = 0; i < kMostPieces; ++i) {
            first[i] = at;
            for (int a = 0; piece_[i].used && a < kMostCells; ++a) {
                if (cell_[a].used && cell_[a].piece == i) list[at++] = a;
            }
        }
        first[kMostPieces] = at;
        for (int i = 0; i < kMostPieces; ++i) {
            for (int j = i + 1; j < kMostPieces; ++j) {
                if (!piece_[i].used || !piece_[j].used || (piece_[i].asleep && piece_[j].asleep)) continue;
                const float margin = 0.01f + 2.0f * dt;
                if (Length(piece_[i].centre - piece_[j].centre) > piece_[i].bound + piece_[j].bound + margin) continue;
                const int before = touches_;
                for (int a = first[i]; a < first[i + 1]; ++a) {
                    for (int b = first[j]; b < first[j + 1]; ++b) {
                        Manifold m;
                        if (Meet(cell_[list[a]], cell_[list[b]], margin, &m)) Touches(list[a], list[b], m, 0.0f);
                    }
                }
                if (touches_ == before) continue;
                // A sleeper wakes when what it touches moves in earnest or has moved away under it.
                for (int k = 0; k < 2; ++k) {
                    const int s = k ? j : i, o = k ? i : j;
                    if (!piece_[s].asleep) continue;
                    const bool hit = Fastest(o) * piece_[o].mass > 0.6f * piece_[s].mass;
                    if (!hit && (piece_[o].moved < 0.015f || piece_[o].awakeFor > tune_.restBy)) continue;
                    // As long awake as the one that woke it: two that wake each other in turn do not begin
                    // again and again, so everything sleeps by `restBy` after the last push.
                    const float since = piece_[o].awakeFor;
                    WakePiece(s);
                    piece_[s].awakeFor = since;
                }
            }
        }
    }
    float Fastest(int slot) const {
        float v = 0.0f;
        for (const Rigid& r : rigid_) {
            if (r.used && r.piece == slot) v = std::fmax(v, Length(r.v));
        }
        return v;
    }
    void BuildSelf() {
        selfs_ = 0;
        for (int a = 0; a < kMostCells; ++a) {
            if (!cell_[a].used || piece_[cell_[a].piece].lump) continue;
            for (int b = a + 1; b < kMostCells && selfs_ < kMostSelf; ++b) {
                if (!cell_[b].used || cell_[b].piece != cell_[a].piece || Kin(cell_[a].body, cell_[b].body)) continue;
                Manifold m;
                const bool met = Meet(cell_[a], cell_[b], 0.0f, &m);
                self_[selfs_++] = {a, b, met && m.gap < 0.0f ? -m.gap : 0.0f};
            }
        }
    }
    static bool Kin(int a, int b) {
        const int pa = kBodyDefs[a].parent, pb = kBodyDefs[b].parent;
        return pa == b || pb == a || (pa >= 0 && pa == pb);
    }

    // --- Rest ---

    void WakePiece(int slot) {
        Piece& p = piece_[slot];
        if (p.asleep) p.moved = 0.0f;
        p.asleep = false;
        p.stillFor = p.awakeFor = 0.0f;
        for (int i = 0; i < kMostCells; ++i) {
            if (rigid_[i].used && rigid_[i].piece == slot) markX_[i] = rigid_[i].x, markQ_[i] = rigid_[i].q;
        }
    }
    template <typename S>
    void Rest(float dt, const S*) {
        for (int s = 0; s < kMostPieces; ++s) {
            Piece& p = piece_[s];
            if (!p.used || p.asleep) continue;
            Centre(s);
            p.awakeFor += dt;
            // Still is where it is, not how fast: a corpse that trembled in place never slept by its speed.
            float moved = 0.0f, fast = 0.0f;
            for (int i = 0; i < kMostCells; ++i) {
                const Rigid& r = rigid_[i];
                if (!r.used || r.piece != s) continue;
                const float turn = Length(RotationVector(r.q * Conj(markQ_[i]))) * r.bound;
                moved = std::fmax(moved, std::fmax(Length(r.x - markX_[i]), turn));
                fast = std::fmax(fast, Length(r.v));
            }
            const bool lost = p.centre.z < kLost;
            p.moved *= std::exp(-dt / 0.3f);  // lately: a creep does not wake a sleeper
            // The longer it lies awake the less still it must be.
            const float late = Clamp((p.awakeFor - tune_.calmAfter) / tune_.restBy, 0.0f, 1.0f);
            if (moved > tune_.stillBy * (1.0f + 2.0f * late)) {
                p.moved += moved;
                p.stillFor = 0.0f;
                for (int i = 0; i < kMostCells; ++i) {
                    if (rigid_[i].used && rigid_[i].piece == s) markX_[i] = rigid_[i].x, markQ_[i] = rigid_[i].q;
                }
            } else {
                p.stillFor += dt;
            }
            if ((p.stillFor >= tune_.stillFor && p.touching) || (p.touching && p.awakeFor > tune_.restBy && fast < 0.4f) ||
                (p.touching && p.awakeFor > 3.0f * tune_.restBy) || lost) {
                p.asleep = true;
                p.standing = false;
                p.moved = 0.0f;
                for (Rigid& r : rigid_) {
                    if (r.used && r.piece == s) r.v = r.w = Vec3{};
                }
            }
        }
    }
    void Count() {
        const int frozen = stats_.frozen, sub = stats_.substeps;
        stats_ = Stats{};
        stats_.frozen = frozen;
        stats_.substeps = sub;
        stats_.contacts = touches_;
        for (const Piece& p : piece_) {
            stats_.pieces += p.used ? 1 : 0;
            stats_.awake += p.used && !p.asleep ? 1 : 0;
        }
        for (const Rigid& r : rigid_) {
            stats_.rigids += r.used ? 1 : 0;
            stats_.awakeRigids += Moves(r) ? 1 : 0;
        }
        for (const Link& l : link_) {
            if (!Active(l)) continue;
            const Rigid& a = rigid_[cell_[l.parent].rigid];
            const Rigid& c = rigid_[cell_[l.child].rigid];
            stats_.gap = std::fmax(stats_.gap, Length(a.x + Rotate(a.q, l.anchorP) - c.x - Rotate(c.q, l.anchorC)));
        }
        for (int i = 0; i < touches_; ++i) {
            if (touch_[i].b >= 0 || !Moves(rigid_[touch_[i].a])) continue;
            Vec3 at, n;
            stats_.deepest = std::fmax(stats_.deepest, Depth(touch_[i], false, &at, &n));
        }
    }

    static constexpr float kLost = -60.0f;  // m: it fell through where there was no ground

    struct Marked {  // the ragdoll's body when the pieces were last where it had them (Follow, Carry)
        Vec3 x;
        Quat q;
        Vec3 v, w;
    };

    Tuning tune_;
    Marked marked_[kBodies];
    Piece piece_[kMostPieces];
    Cell cell_[kMostCells];
    Rigid rigid_[kMostCells];
    Link link_[kMostLinks];
    CutRecord record_[kMostCuts];
    int records_ = 0;
    Self self_[kMostSelf] = {};
    int selfs_ = 0;
    Touch touch_[kMostTouches];
    int touches_ = 0, grounds_ = 0;  // the ground's come first
    Vec3 markX_[kMostCells];
    Quat markQ_[kMostCells];
    Ground ground_;
    Vec3 eye_ = V3(NAN, NAN, NAN);
    Hull scratch_;
    Rigid old_[kMostCells];                    // Cut's own: too much for a game thread's stack
    uint8_t steps_[kMostCells][kMostCells] = {};
    Stats stats_;
    double time_ = 0.0;
    float pending_ = 0.0f;
    uint32_t ids_ = 0, cuts_ = 0;
    bool begun_ = false, sliced_ = false;
};

// --- Reading a stroke --------------------------------------------------------------------------------------

struct Verdict {
    Why why = Why::Gone;
    uint32_t piece = 0;
    float cover = 0.0f;   // of the cross-section it went through best
    float speed = 0.0f;   // m/s
    float flat = 0.0f;    // deg between the edge and its way (0 when the edge is not known)
    Vec3 at, way;         // for the corpse hit that a stroke that did not cut still is
    CutResult result;     // when it cut
};

// One reader for all bodies. Each image: Feed each blade, then Read each body with it.
class StrokeReader {
public:
    static constexpr int kKept = 32;

    void Feed(int blade, const BladeImage& in) {
        if (blade < 0 || blade >= kBlades) return;
        Blade& b = blade_[blade];
        const bool good = in.ok && Finite(in.hilt) && Finite(in.tip) && Length(in.tip - in.hilt) > 0.05f &&
                          Length(in.tip - in.hilt) < 4.0f && std::isfinite(in.t);
        if (!good) {
            b.count = 0;
            ++b.stroke;
            return;
        }
        if (b.count) {
            const BladeImage& last = b.image[b.count - 1];
            const float dt = static_cast<float>(in.t - last.t);
            if (dt <= 0.0f) return;  // the same image again
            const Vec3 move = in.tip - last.tip;
            const float far = Length(move);
            if (dt > kGap || far > kJump) {
                // Lost, or put somewhere else: what lies between was not swept.
                b.count = 0;
                ++b.stroke;
                b.way = Vec3{};
            } else {
                // A new stroke: it turned back for more than a hand's breadth, or it stopped.
                if (far > 1e-5f && Dot(move, b.way) < -0.2f * far * Length(b.way)) b.back += far;
                else b.back = 0.0f;
                b.slow = far / dt < 0.5f ? b.slow + dt : 0.0f;
                const float keep = std::exp(-far / 0.1f);
                b.way = b.way * keep + move * (1.0f - keep);
                if (b.back > 0.08f || b.slow > 0.08f) {
                    ++b.stroke;
                    b.back = b.slow = 0.0f;
                    b.way = move;
                }
            }
        }
        if (b.count == kKept) {
            std::memmove(b.image, b.image + 1, sizeof(BladeImage) * (kKept - 1));
            --b.count;
        }
        b.image[b.count++] = in;
    }
    uint32_t Stroke(int blade) const { return blade_[blade].stroke; }

    // The newest image of `blade` against every piece of `body`, cutting what it went through. Returns how
    // many verdicts were written (each pass ends with one).
    int Read(int blade, Sliced* body, Verdict* out, int most) {
        if (blade < 0 || blade >= kBlades || !body->begun() || blade_[blade].count < 2) return 0;
        const Blade& b = blade_[blade];
        return One(blade, b.image[b.count - 2], b.image[b.count - 1], body, out, most);
    }
    // At the kill: the stroke that killed him has been under way for some images, and may already be
    // through. Reads it again from its beginning against the body as it is now.
    int ReadKill(int blade, Sliced* body, Verdict* out, int most) {
        if (blade < 0 || blade >= kBlades || !body->begun()) return 0;
        const Blade& b = blade_[blade];
        int n = 0;
        for (int i = 1; i < b.count && n < most; ++i) {
            if (b.image[b.count - 1].t - b.image[i].t > kKillBack) continue;
            n += One(blade, b.image[i - 1], b.image[i], body, out + n, most - n);
        }
        return n;
    }
    static constexpr double kKillBack = 0.2;  // s

private:
    static constexpr float kGap = 0.1f;   // s without an image: tracking was lost
    static constexpr float kJump = 1.6f;  // m the tip went between two images
    static constexpr int kSteps = 24;     // looks between two images, at most

    struct Blade {
        BladeImage image[kKept];
        int count = 0;
        uint32_t stroke = 1;
        Vec3 way;
        float back = 0.0f, slow = 0.0f;
    };

    // The blade between two images: the hilt along its line, the blade turning at its own length.
    static void Between(const Pass::Image& a, const Pass::Image& b, float t, Vec3* hilt, Vec3* tip) {
        *hilt = a.hilt + (b.hilt - a.hilt) * t;
        const Vec3 da = a.tip - a.hilt, db = b.tip - b.hilt;
        const float len = Length(da) + (Length(db) - Length(da)) * t;
        *tip = *hilt + Unit(da + (db - da) * t, Unit(da)) * len;
    }
    static int LooksOf(const Pass::Image& a, const Pass::Image& b) {
        const float far = std::fmax(Length(b.tip - a.tip), Length(b.hilt - a.hilt));
        const int n = static_cast<int>(std::ceil(far / 0.025f));
        return n < 1 ? 1 : n > kSteps ? kSteps : n;
    }

    int One(int blade, const BladeImage& from, const BladeImage& to, Sliced* body, Verdict* out, int most) {
        const uint32_t stroke = blade_[blade].stroke;
        int n = 0;
        uint32_t ids[kMostPieces];
        int count = 0;
        for (int i = 0; i < kMostPieces; ++i) {
            if (body->piece_[i].used) ids[count++] = body->piece_[i].id;
        }
        for (int i = 0; i < count && n < most; ++i) {
            const int s = body->SlotOf(ids[i]);
            if (s < 0) continue;
            Sliced::Piece& p = body->piece_[s];
            Pass& pass = p.pass[blade];
            const float travel = std::fmax(Length(to.tip - from.tip), Length(to.hilt - from.hilt));
            const bool near = body->Near(s, to.hilt, to.tip, travel);
            if (!near && !pass.on) continue;
            Pass::Image a{from.hilt - p.centre, from.tip - p.centre, from.edge, 0.0f, p.centre};
            Pass::Image b{to.hilt - p.centre, to.tip - p.centre, to.edge, static_cast<float>(to.t - from.t), p.centre};
            bool met = false;
            if (near) {
                const int looks = LooksOf(a, b);
                for (int k = 0; k <= looks && !met; ++k) {
                    Vec3 h, t;
                    Between(a, b, static_cast<float>(k) / static_cast<float>(looks), &h, &t);
                    met = body->Meets(s, h + p.centre, t + p.centre);
                }
            }
            const bool in = met && body->Meets(s, to.hilt, to.tip);
            if (!pass.on) {
                if (!met) continue;
                pass = Pass{};
                pass.on = true;
                pass.from = from.t;
                pass.image[pass.count++] = a;
            }
            if (pass.done) {
                if (!in) pass.on = pass.done = false;
                continue;
            }
            if (met) {
                if (pass.count == Pass::kMost) {
                    // Too long in him to be a cut at any speed that counts: the oldest go.
                    std::memmove(pass.image, pass.image + 1, sizeof(Pass::Image) * (Pass::kMost - 1));
                    --pass.count;
                }
                b.t = static_cast<float>(to.t - pass.from);
                pass.image[pass.count++] = b;
            }
            const float now = travel / std::fmax(static_cast<float>(to.t - from.t), 1e-4f);
            const bool stopped = in && now < 1.0f;
            Verdict v;
            CutOrder o;
            bool partly = false;
            v.piece = p.id;
            const bool news = Judge(pass, *body, s, blade, stroke, to.t, &v, &o, &partly);
            if (in && !stopped && (v.why != Why::Cut || partly)) continue;  // it is still on its way
            pass.done = true;
            if (!in) pass.on = pass.done = false;
            if (v.why == Why::Cut) {
                o.piece = p.id;
                o.blade = blade;
                o.stroke = stroke;
                o.now = to.t;
                v.result = body->Cut(o);
                v.why = v.result.why;
            }
            if (news) out[n++] = v;
        }
        return n;
    }

    // What the pass so far is. `partly`: something is begun and not yet through, so wait.
    // False: nothing to tell (it only went on through what it has just cut).
    static bool Judge(const Pass& pass, const Sliced& body, int slot, int blade, uint32_t stroke, double now, Verdict* v,
                      CutOrder* o, bool* partly) {
        const Tuning& tune = body.tuning();
        const Sliced::Piece& p = body.piece_[slot];
        // 1. The surface the blade swept inside him: its area as a vector is the plane's normal, over the
        // whole pass. Going in and back out again cancels.
        Vec3 area, mid, way, edgeWay;
        float sum = 0.0f, path = 0.0f, weight = 0.0f, along = 0.0f;
        bool edges = false, open = false;
        const auto locked = [&](const Sliced::Cell& c) {
            return c.lockStroke[blade] == stroke && now < c.lockUntil[blade];
        };
        for (int i = 0; i + 1 < pass.count; ++i) {
            const Pass::Image& a = pass.image[i];
            const Pass::Image& b = pass.image[i + 1];
            const int looks = LooksOf(a, b);
            const float dt = (b.t - a.t) / static_cast<float>(looks);
            for (int k = 0; k < looks; ++k) {
                Vec3 h0, t0, h1, t1, hm, tm;
                const float u = 1.0f / static_cast<float>(looks);
                Between(a, b, k * u, &h0, &t0);
                Between(a, b, (k + 1) * u, &h1, &t1);
                Between(a, b, (k + 0.5f) * u, &hm, &tm);
                float lo = 2.0f, hi = -1.0f;
                for (const Sliced::Cell& c : body.cell_) {
                    if (!c.used || c.piece != slot) continue;
                    const Sliced::Rigid& r = body.rigid_[c.rigid];
                    float s0, s1;
                    if (!SegmentIn(c.hull, Unrotate(r.q, hm + p.centre - r.x), Unrotate(r.q, tm + p.centre - r.x), &s0, &s1)) {
                        continue;
                    }
                    lo = std::fmin(lo, s0);
                    hi = std::fmax(hi, s1);
                    open = open || !locked(c);
                }
                if (hi <= lo) continue;
                const float s = 0.5f * (lo + hi), chord = (hi - lo) * Length(tm - hm);
                const Vec3 steel = Unit(tm - hm);
                const Vec3 move = Flatten((h1 + (t1 - h1) * s) - (h0 + (t0 - h0) * s), steel);
                const Vec3 da = Cross(steel, move) * chord;
                const float w = Length(da);
                area += da;
                sum += w;
                mid += (hm + (tm - hm) * s) * w;
                way += move * chord;
                path += Length(move + Flatten((b.base - a.base) * u, steel)) * chord;
                weight += dt * chord;
                along += chord;
                if (Length(a.edge) > 0.5f) {
                    edges = true;
                    edgeWay += Flatten(a.edge, steel) * (chord * dt);
                }
            }
        }
        *partly = false;
        v->at = p.centre;
        if (along > 0.0f) v->speed = weight > 0.0f ? path / weight : 0.0f;
        v->way = Unit(way, V3(0, 0, -1));
        const float net = Length(area);
        if (!(sum > 1e-4f)) {
            v->why = Why::Poke;
            return open || !pass.old;
        }
        v->at = mid * (1.0f / sum) + p.centre;
        if (net < tune.straight * sum) {
            v->why = net < 0.35f * sum ? Why::Shallow : Why::Crooked;  // in and out again; or wrung
            return open;
        }
        const Vec3 n = area * (1.0f / net), at = v->at;

        // 2. How much of each cross-section it swept. Solids whose sections touch at a joint are one.
        struct Sec {
            int cell;
            float area, swept;
            int group;
        } sec[kMostCells];
        int secs = 0;
        Hull scratch;
        Section section;
        for (int i = 0; i < kMostCells; ++i) {
            const Sliced::Cell& c = body.cell_[i];
            if (!c.used || c.piece != slot || locked(c)) continue;
            Vec3 ln;
            float ld;
            body.LocalPlane(c, at, n, &ln, &ld);
            if (std::fabs(Dot(ln, c.centre) - ld) > c.bound) continue;
            float lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < c.hull.verts; ++k) {
                const float e = Dot(ln, c.hull.v[k]) - ld;
                lo = std::fmin(lo, e);
                hi = std::fmax(hi, e);
            }
            if (lo > -0.002f || hi < 0.002f || !ClipHull(c.hull, ln, ld, 1.0f, &scratch, &section)) continue;
            const Sliced::Rigid& r = body.rigid_[c.rigid];
            float swept = 0.0f, all = 0.0f;
            const auto look = [&](Vec3 q, float w) {
                all += w;
                if (Swept(pass, r.x + Rotate(r.q, q) - p.centre, n, tune.tipGrace)) swept += w;
            };
            look(section.centre, 0.1f);
            for (int k = 0; k < section.n; ++k) {
                const Vec3 e = section.p[k] - section.centre;
                const Vec3 nx = section.p[(k + 1) % section.n] - section.centre;
                const float w = Length(Cross(e, nx)) / std::fmax(2.0f * section.area, 1e-9f);
                look(section.centre + (e + nx) * 0.25f, 0.3f * w);
                look(section.centre + (e + nx) * 0.44f, 0.6f * w);
            }
            sec[secs] = {i, section.area, all > 0.0f ? swept / all : 0.0f, secs};
            ++secs;
        }
        for (const Sliced::Link& l : body.link_) {
            if (!l.used || body.cell_[l.child].piece != slot) continue;
            if (std::fabs(Dot(n, body.AnchorNow(l) - at)) > l.radius) continue;
            int a = -1, b = -1;
            for (int k = 0; k < secs; ++k) {
                if (sec[k].cell == l.parent) a = sec[k].group;
                if (sec[k].cell == l.child) b = sec[k].group;
            }
            if (a < 0 || b < 0 || a == b) continue;
            for (int k = 0; k < secs; ++k) {
                if (sec[k].group == b) sec[k].group = a;
            }
        }
        o->cells[0] = o->cells[1] = 0;
        float best = 0.0f;
        bool any = false;
        for (int g = 0; g < secs; ++g) {
            float all = 0.0f, swept = 0.0f;
            for (int k = 0; k < secs; ++k) {
                if (sec[k].group != g) continue;
                all += sec[k].area;
                swept += sec[k].area * sec[k].swept;
            }
            if (!(all > 0.0f)) continue;
            const float share = swept / all;
            best = std::fmax(best, share);
            if (share > 0.03f && share < tune.coverNow) *partly = true;
            for (int k = 0; k < secs; ++k) {
                if (sec[k].group != g || !(share >= tune.cover || sec[k].swept >= std::fmax(tune.cover, 0.8f))) continue;
                o->cells[sec[k].cell >> 6] |= 1ull << (sec[k].cell & 63);
                any = true;
            }
        }
        v->cover = best;
        if (edges) {
            const Vec3 e = Unit(edgeWay), m = Unit(way);
            v->flat = std::acos(Clamp(std::fabs(Dot(e, m)), 0.0f, 1.0f)) / kDeg;
        }
        o->point = at;
        o->normal = n;
        o->way = v->way;
        o->speed = v->speed;
        v->why = !any                      ? Why::Shallow
                 : v->speed < tune.speed   ? Why::Slow
                 : v->flat > tune.flat     ? Why::Flat
                                           : Why::Cut;
        return open;
    }

    // Whether the blade went over the point `q` of the plane: it passed from one side of it to the other,
    // along the blade's own length.
    static bool Swept(const Pass& pass, Vec3 q, Vec3 n, float grace) {
        bool any = false;
        for (int i = 0; i + 1 < pass.count; ++i) {
            const Pass::Image& a = pass.image[i];
            const Pass::Image& b = pass.image[i + 1];
            const int looks = std::fmax(Length(b.tip - a.tip), Length(b.hilt - a.hilt)) > 0.2f ? 4 : 1;
            Vec3 h0 = a.hilt, t0 = a.tip;
            for (int k = 1; k <= looks; ++k) {
                Vec3 h1, t1;
                Between(a, b, static_cast<float>(k) / static_cast<float>(looks), &h1, &t1);
                const float s0 = Dot(Cross(Unit(t0 - h0), q - h0), n), s1 = Dot(Cross(Unit(t1 - h1), q - h1), n);
                if ((s0 <= 0.0f) != (s1 <= 0.0f)) {
                    const float u = s0 / (s0 - s1);
                    const Vec3 h = h0 + (h1 - h0) * u, t = t0 + (t1 - t0) * u;
                    const float on = Dot(q - h, Unit(t - h));
                    if (on >= -0.01f && on <= Length(t - h) + grace) any = !any;  // back again: not through
                }
                h0 = h1;
                t0 = t1;
            }
        }
        return any;
    }

    Blade blade_[kBlades];
};

// --- Several of them -----------------------------------------------------------------------------------------

struct BodyView {
    bool used = false;
    int pieces = 0, awakeRigids = 0;
    double sinceCut = 0.0;  // s of the world's clock since its last cut
    double since = 0.0;     // s since his death
    float distance = 0.0f;  // m from the player
};
inline BodyView ViewOf(const Sliced& b, double sinceDeath, float distance) {
    BodyView v;
    v.used = b.begun();
    v.pieces = b.Pieces();
    v.awakeRigids = b.stats().awakeRigids;
    v.since = sinceDeath;
    v.sinceCut = b.Records() ? b.Time() - b.record(b.Records() - 1).at : 1e9;
    v.distance = distance;
    return v;
}
// The body to let go whole (ragdoll, pieces and mesh together) before body `cutting` may be cut again, or
// -1. The oldest first, never the one being cut, one still moving, or one cut in the last 3 s. `refuse`:
// there is no room and nothing to let go: the cut does not happen, the frame does.
inline int LetGo(const BodyView* v, int n, int cutting, int mostAll, bool* refuse) {
    int all = 0, best = -1;
    for (int i = 0; i < n; ++i) all += v[i].used ? v[i].pieces : 0;
    *refuse = false;
    if (all + 2 <= mostAll) return -1;
    for (int i = 0; i < n; ++i) {
        if (!v[i].used || i == cutting || v[i].awakeRigids || v[i].sinceCut < 3.0 || v[i].pieces < 2) continue;
        if (best < 0 || v[i].since > v[best].since) best = i;
    }
    *refuse = best < 0;
    return best;
}
// Sliced::Step's `share` for `awake` moving solids in all bodies: many get fewer substeps each.
inline float RateFor(int awake) { return awake <= 48 ? 1.0f : awake <= 96 ? 0.67f : 0.5f; }

}  // namespace tsv::pieces

#pragma pop_macro("far")
#pragma pop_macro("near")
