#pragma once

// What the player threw or shot that sticks in a body follows the bone it went into (the owner,
// 2026-12-16 ~11:55, headset: "Kunai need to follow ragdoll bodies after death."). No game or
// Windows code here: tested on its own (tests/stuck_follow_selftest.cpp). The game side is
// CameraProbe.cpp: KunaiTick fastens a kunai at its hit, MeasureGadgets follows it each image.
//
// Why they hung in the air. A kunai that hits an enemy leaves the game's world at the hit: the
// game's ammo hit (+0xBAD500) ends in +0x848240 (its dead bit and its removal from the world) and
// +0x70F380 (a list that deletes it a little later), so KunaiTick sees it leave the update list
// ("it left the game's update list (it hit something)"). The kunai the player sees in the body is
// the mod's own model (KunaiArc.h Field::AddOnBody). It was drawn at his root place
// ([person+0x180], his feet) plus 100 cm, upright, and only that place was followed. His root does
// not move with his bones: the mod's ragdoll writes his joints (and the game's own death clip
// moves them too), so once he fell the kunai stayed a metre above the spot where he died. The log
// of 2026-12-16 11:43 has eight kunai "in the enemy's body" of four Mongols, all drawn so.
//
// Now each one is fastened to the bone it went into, at its hit (Fasten):
//   1. Where it went in: the game's impact point (the ammo's +0x5F0, which its hit copies from the
//      hit record's +0xA0 [static]) when that lies near his bones; else the point of its last
//      flight line nearest his bones, kAxisBackCm short of the bone's line; else his chest.
//   2. Which bone: the nearest of his ragdoll roles' bones (Ragdoll.h Role; each a segment from
//      its role's joint to the next role's, owned by the first, as a skeleton's bone is), his rig
//      mapped by Jin's joint hashes as the ragdoll maps a corpse (RagdollGame.h RoleJoints);
//      without that map, his nearest joint.
//   3. The kunai's matrix in that joint's frame: its +Z along its flight, its tip (kTipCm along +Z
//      from its handle, GadgetMeshData.h kKunai) kBuryCm past where it went in.
// Each image (Follow) it is drawn at that joint's world matrix in his palette ([person+0x278],
// joint j at entry j + 1), which carries the ragdoll's writes (RagdollGame.cpp's stick check reads
// the same rows), times the fastened matrix: through his death, the ragdoll's fall, its sleep,
// its release (the game's pose again) and the game's own death clip alike.
// A cut-off part carries what is stuck in it: a head flying from its own palette (DecapGame.h
// fragment::HeadNowOf, FollowHead) a kunai in his head; a part the game's DISMEMBER made (an arm,
// the game's own head piece) a kunai on a bone it took (PieceTakes), through the piece's own
// world matrix, fastened to it once (FollowPiece).
//
// Matrices are the game's: 16 floats by rows, the X, Y and Z axes and then the place (cm); a point
// p goes to p.x row0 + p.y row1 + p.z row2 + row3, so "A, then B" is Mul(A, B).

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/Ragdoll.h"  // Role, kRoles, kRoleNames

namespace tsv::stuck {

using ragdoll::kRoles;

inline constexpr float kTipCm = 16.5f;          // the kunai's tip from its origin (its handle)
inline constexpr float kBuryCm = 5.0f;          // its tip this far past where it went in
inline constexpr float kAxisBackCm = 7.0f;      // from the flight's line: the tip this far short of the bone
inline constexpr float kImpactReachCm = 35.0f;  // the game's impact point this near a bone is taken
inline constexpr float kLineReachCm = 60.0f;    // the flight's line this near a bone is taken
inline constexpr float kPieceReachCm = 120.0f;  // a piece's place this near the kunai when fastened to it
inline constexpr float kJumpMostCm = 400.0f;    // an image's place this far from the last: a bad read

// --- Small vectors and matrices --------------------------------------------------------------

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}
inline float Length(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Length(d);
}
// `a` made 1 long; false (unchanged) when it has no length or is not finite.
inline bool Normalize(float a[3]) {
    const float n = Length(a);
    if (!(n > 1.0e-6f) || !std::isfinite(n)) return false;
    for (int i = 0; i < 3; ++i) a[i] /= n;
    return true;
}

inline bool Finite16(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    return true;
}

inline float Det3(const float m[16]) {
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
           m[2] * (m[4] * m[9] - m[5] * m[8]);
}

// A matrix as read from the game, its last column made (0, 0, 0, 1) (as RagdollRig.h ReadPose
// does: the game's rows are not trusted there).
inline void Affine(float m[16]) {
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

// A joint's (or a piece's) world matrix as read (Affine first): finite, each axis between 0.2 and
// 5 long, not flat. A torn or freed read mostly fails here.
inline bool Sane(const float m[16]) {
    if (!Finite16(m)) return false;
    for (int r = 0; r < 3; ++r) {
        const float n = Length(m + r * 4);
        if (!(n > 0.2f && n < 5.0f)) return false;
    }
    return std::fabs(Det3(m)) > 1.0e-2f;
}

inline void Identity(float m[16]) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// `a`, then `b` (both affine): out = a b.
inline void Mul(const float a[16], const float b[16], float out[16]) {
    float o[16];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
        }
    }
    std::memcpy(out, o, sizeof(o));
}

// The affine inverse; false when the axes are flat or a value is not finite.
inline bool Invert(const float m[16], float out[16]) {
    if (!Finite16(m)) return false;
    const float det = Det3(m);
    if (!(std::fabs(det) > 1.0e-6f)) return false;
    const float k = 1.0f / det;
    float o[16] = {};
    o[0] = (m[5] * m[10] - m[6] * m[9]) * k;
    o[1] = (m[2] * m[9] - m[1] * m[10]) * k;
    o[2] = (m[1] * m[6] - m[2] * m[5]) * k;
    o[4] = (m[6] * m[8] - m[4] * m[10]) * k;
    o[5] = (m[0] * m[10] - m[2] * m[8]) * k;
    o[6] = (m[2] * m[4] - m[0] * m[6]) * k;
    o[8] = (m[4] * m[9] - m[5] * m[8]) * k;
    o[9] = (m[1] * m[8] - m[0] * m[9]) * k;
    o[10] = (m[0] * m[5] - m[1] * m[4]) * k;
    for (int c = 0; c < 3; ++c) {
        o[12 + c] = -(m[12] * o[c] + m[13] * o[4 + c] + m[14] * o[8 + c]);
    }
    o[15] = 1.0f;
    if (!Finite16(o)) return false;
    std::memcpy(out, o, sizeof(o));
    return true;
}

inline void Point(const float m[16], const float p[3], float out[3]) {
    float o[3];
    for (int c = 0; c < 3; ++c) o[c] = p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + m[12 + c];
    std::memcpy(out, o, sizeof(o));
}

// The drawn kunai's axes made 1 long and square (a joint's scale is not the kunai's): +Z kept, X
// made square to it, Y = Z x X. False when they collapse.
inline bool Square(float m[16]) {
    float* x = m;
    float* y = m + 4;
    float* z = m + 8;
    if (!Normalize(z)) return false;
    const float d = Dot(x, z);
    for (int i = 0; i < 3; ++i) x[i] -= d * z[i];
    if (!Normalize(x)) {
        // X along Z: any square one.
        const float up[3] = {0.0f, 0.0f, 1.0f}, side[3] = {1.0f, 0.0f, 0.0f};
        Cross(std::fabs(z[2]) < 0.9f ? up : side, z, x);
        if (!Normalize(x)) return false;
    }
    Cross(z, x, y);
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
    return Finite16(m);
}

// --- The kunai at its hit --------------------------------------------------------------------

// The kunai's world matrix stuck at `tip` along the unit-ish `dir` (its flight): +Z along it, its
// handle (the origin) kTipCm back, X across turned by `turn` (radians) round +Z so two kunai side
// by side are not alike. False when `dir` has no length.
inline bool StickMatrix(const float tip[3], const float dirIn[3], float turn, float out[16]) {
    float z[3] = {dirIn[0], dirIn[1], dirIn[2]};
    if (!Normalize(z)) return false;
    const float up[3] = {0.0f, 0.0f, 1.0f}, side[3] = {1.0f, 0.0f, 0.0f};
    float x[3];
    Cross(std::fabs(z[2]) < 0.9f ? up : side, z, x);
    if (!Normalize(x)) return false;
    float zx[3];
    Cross(z, x, zx);
    const float c = std::cos(turn), s = std::sin(turn);
    float m[16];
    for (int i = 0; i < 3; ++i) {
        m[i] = x[i] * c + zx[i] * s;
        m[8 + i] = z[i];
        m[12 + i] = tip[i] - z[i] * kTipCm;
    }
    Cross(m + 8, m, m + 4);
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
    if (!Finite16(m)) return false;
    std::memcpy(out, m, sizeof(m));
    return true;
}

// The kunai's world matrix `kunai` in the frame of `joint` (its world matrix): what Follow takes.
inline bool Fasten(const float kunai[16], const float joint[16], float local[16]) {
    float inverse[16];
    if (!Sane(joint) || !Invert(joint, inverse)) return false;
    float o[16];
    Mul(kunai, inverse, o);
    if (!Finite16(o)) return false;
    std::memcpy(local, o, sizeof(o));
    return true;
}

// Its world matrix now: the fastened `local` on `joint` as the joint is now. False when the joint's
// matrix is not sane (keep the last place).
inline bool Follow(const float local[16], const float joint[16], float out[16]) {
    if (!Sane(joint)) return false;
    float o[16];
    Mul(local, joint, o);
    if (!Square(o)) return false;
    std::memcpy(out, o, sizeof(o));
    return true;
}

// --- Which bone ------------------------------------------------------------------------------

// His roles' joints in the world (cm), as read from his palette.
struct Bones {
    float at[kRoles][3] = {};
    uint32_t valid = 0;  // bit r: at[r] read
    bool Has(int r) const { return r >= 0 && r < kRoles && ((valid >> r) & 1u) != 0; }
    void Set(int r, const float p[3]) {
        if (r < 0 || r >= kRoles || !std::isfinite(p[0] + p[1] + p[2])) return;
        std::memcpy(at[r], p, sizeof(at[r]));
        valid |= 1u << r;
    }
};

// A bone: from its owner's joint to `to`'s, or (to < 0) on from the owner's joint `extend` cm
// along the line from `from`'s joint (the head past the neck, a hand past the wrist; 0: a point).
struct Segment {
    int8_t owner;
    int8_t to;
    int8_t from;
    float extend;
};
inline constexpr Segment kSegments[] = {
    {ragdoll::kPelvis, ragdoll::kAbdomen, -1, 0.0f},
    {ragdoll::kAbdomen, ragdoll::kChest, -1, 0.0f},
    {ragdoll::kChest, ragdoll::kNeck, -1, 0.0f},
    {ragdoll::kNeck, ragdoll::kHead, -1, 0.0f},
    {ragdoll::kHead, -1, ragdoll::kNeck, 20.0f},
    {ragdoll::kChest, ragdoll::kUpperArmL, -1, 0.0f},
    {ragdoll::kUpperArmL, ragdoll::kForearmL, -1, 0.0f},
    {ragdoll::kForearmL, ragdoll::kHandL, -1, 0.0f},
    {ragdoll::kHandL, -1, ragdoll::kForearmL, 9.0f},
    {ragdoll::kChest, ragdoll::kUpperArmR, -1, 0.0f},
    {ragdoll::kUpperArmR, ragdoll::kForearmR, -1, 0.0f},
    {ragdoll::kForearmR, ragdoll::kHandR, -1, 0.0f},
    {ragdoll::kHandR, -1, ragdoll::kForearmR, 9.0f},
    {ragdoll::kPelvis, ragdoll::kThighL, -1, 0.0f},
    {ragdoll::kThighL, ragdoll::kShinL, -1, 0.0f},
    {ragdoll::kShinL, ragdoll::kFootL, -1, 0.0f},
    {ragdoll::kFootL, -1, ragdoll::kShinL, 0.0f},
    {ragdoll::kPelvis, ragdoll::kThighR, -1, 0.0f},
    {ragdoll::kThighR, ragdoll::kShinR, -1, 0.0f},
    {ragdoll::kShinR, ragdoll::kFootR, -1, 0.0f},
    {ragdoll::kFootR, -1, ragdoll::kShinR, 0.0f},
};

// A segment's two ends; false when a joint it needs was not read.
inline bool Ends(const Bones& b, const Segment& s, float a[3], float c[3]) {
    if (!b.Has(s.owner)) return false;
    std::memcpy(a, b.at[s.owner], 3 * sizeof(float));
    if (s.to >= 0) {
        if (!b.Has(s.to)) return false;
        std::memcpy(c, b.at[s.to], 3 * sizeof(float));
        return true;
    }
    float along[3] = {0.0f, 0.0f, 0.0f};
    if (s.extend > 0.0f && b.Has(s.from)) {
        for (int i = 0; i < 3; ++i) along[i] = b.at[s.owner][i] - b.at[s.from][i];
        if (!Normalize(along)) along[0] = along[1] = along[2] = 0.0f;
    }
    for (int i = 0; i < 3; ++i) c[i] = a[i] + along[i] * s.extend;
    return true;
}

// The point of segment a-b nearest `p`.
inline void OnSegment(const float a[3], const float b[3], const float p[3], float out[3]) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float len2 = Dot(ab, ab);
    float t = len2 > 1.0e-6f ? Dot(ap, ab) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    for (int i = 0; i < 3; ++i) out[i] = a[i] + ab[i] * t;
}

// The nearest points of segments p0-p1 and q0-q1 (Ericson, Real-Time Collision Detection 5.1.9).
inline void Nearest(const float p0[3], const float p1[3], const float q0[3], const float q1[3], float onP[3],
                    float onQ[3]) {
    const float d1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    const float d2[3] = {q1[0] - q0[0], q1[1] - q0[1], q1[2] - q0[2]};
    const float r[3] = {p0[0] - q0[0], p0[1] - q0[1], p0[2] - q0[2]};
    const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    const auto clamp = [](float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; };
    float s = 0.0f, t = 0.0f;
    if (a <= 1.0e-6f && e <= 1.0e-6f) {
        s = t = 0.0f;
    } else if (a <= 1.0e-6f) {
        t = clamp(f / e);
    } else {
        const float c = Dot(d1, r);
        if (e <= 1.0e-6f) {
            s = clamp(-c / a);
        } else {
            const float b = Dot(d1, d2), denom = a * e - b * b;
            s = denom > 1.0e-6f ? clamp((b * f - c * e) / denom) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = clamp(-c / a);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = clamp((b - c) / a);
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        onP[i] = p0[i] + d1[i] * s;
        onQ[i] = q0[i] + d2[i] * t;
    }
}

struct Pick {
    int role = -1;             // the owner of the nearest bone, -1 none
    float distance = 1.0e9f;   // cm
    float onBone[3] = {};      // its nearest point on the bone
    float onLine[3] = {};      // and on the line (NearestBoneToLine), else the point itself
};

// The bone nearest the point `p`.
inline Pick NearestBone(const Bones& b, const float p[3]) {
    Pick best;
    for (const Segment& s : kSegments) {
        float a[3], c[3], on[3];
        if (!Ends(b, s, a, c)) continue;
        OnSegment(a, c, p, on);
        const float d = Apart(on, p);
        if (d < best.distance) {
            best.role = s.owner;
            best.distance = d;
            std::memcpy(best.onBone, on, sizeof(on));
            std::memcpy(best.onLine, p, sizeof(best.onLine));
        }
    }
    return best;
}

// The bone nearest the line from `from` to `to` (the flight's last stretch).
inline Pick NearestBoneToLine(const Bones& b, const float from[3], const float to[3]) {
    Pick best;
    for (const Segment& s : kSegments) {
        float a[3], c[3], onLine[3], onBone[3];
        if (!Ends(b, s, a, c)) continue;
        Nearest(from, to, a, c, onLine, onBone);
        const float d = Apart(onLine, onBone);
        if (d < best.distance) {
            best.role = s.owner;
            best.distance = d;
            std::memcpy(best.onBone, onBone, sizeof(onBone));
            std::memcpy(best.onLine, onLine, sizeof(onLine));
        }
    }
    return best;
}

// Where the kunai's tip goes for a hit, and from what. `impact` the game's impact point (null
// when not read), `from` / `dir` its last place and its flight's way, `chest` his chest's joint
// (null when not read). False when nothing near his bones is found and his chest is not known.
enum class TipFrom : uint8_t { Impact, Line, Chest };
inline const char* TipFromName(TipFrom t) {
    return t == TipFrom::Impact ? "the game's impact point" : t == TipFrom::Line ? "its flight's line" : "his chest";
}
inline bool TipFor(const Bones& b, const float* impact, const float from[3], const float dirIn[3],
                   const float* chest, float tip[3], Pick* pick, TipFrom* how) {
    float dir[3] = {dirIn[0], dirIn[1], dirIn[2]};
    if (!Normalize(dir)) return false;
    if (impact && std::isfinite(impact[0] + impact[1] + impact[2])) {
        const Pick p = NearestBone(b, impact);
        if (p.role >= 0 && p.distance <= kImpactReachCm) {
            for (int i = 0; i < 3; ++i) tip[i] = impact[i] + dir[i] * kBuryCm;
            *pick = p;
            *how = TipFrom::Impact;
            return true;
        }
    }
    // The line through its last place, 3 m back and 2.5 m on (it may have passed through him).
    const float a[3] = {from[0] - dir[0] * 300.0f, from[1] - dir[1] * 300.0f, from[2] - dir[2] * 300.0f};
    const float c[3] = {from[0] + dir[0] * 250.0f, from[1] + dir[1] * 250.0f, from[2] + dir[2] * 250.0f};
    const Pick line = NearestBoneToLine(b, a, c);
    if (line.role >= 0 && line.distance <= kLineReachCm) {
        for (int i = 0; i < 3; ++i) tip[i] = line.onLine[i] - dir[i] * kAxisBackCm;
        *pick = line;
        *how = TipFrom::Line;
        return true;
    }
    if (chest && std::isfinite(chest[0] + chest[1] + chest[2])) {
        // On his chest's joint (a stab in the chest), whatever bone lies nearest it.
        Pick p;
        p.role = ragdoll::kChest;
        p.distance = b.Has(ragdoll::kChest) ? Apart(b.at[ragdoll::kChest], chest) : 0.0f;
        std::memcpy(p.onBone, chest, sizeof(p.onBone));
        std::memcpy(p.onLine, chest, sizeof(p.onLine));
        for (int i = 0; i < 3; ++i) tip[i] = chest[i] - dir[i] * kAxisBackCm;
        *pick = p;
        *how = TipFrom::Chest;
        return true;
    }
    return false;
}

// --- Cut-off parts ---------------------------------------------------------------------------

// Each role's parent role (the trunk up from the pelvis, the limbs out from the chest and pelvis).
inline constexpr int8_t kParentRole[kRoles] = {
    -1,                   // pelvis
    ragdoll::kPelvis,     // abdomen
    ragdoll::kAbdomen,    // chest
    ragdoll::kChest,      // neck
    ragdoll::kNeck,       // head
    ragdoll::kChest,      // left upper arm
    ragdoll::kUpperArmL,  // left forearm
    ragdoll::kForearmL,   // left hand
    ragdoll::kChest,      // right upper arm
    ragdoll::kUpperArmR,  // right forearm
    ragdoll::kForearmR,   // right hand
    ragdoll::kPelvis,     // left thigh
    ragdoll::kThighL,     // left shin
    ragdoll::kShinL,      // left foot
    ragdoll::kPelvis,     // right thigh
    ragdoll::kThighR,     // right shin
    ragdoll::kShinR,      // right foot
};

// Whether a part cut off at role `cut` (its bone and every bone past it) took role `role`'s bone.
// The pelvis is never a cut (it would take the whole man).
inline bool PieceTakes(int cut, int role) {
    if (cut <= ragdoll::kPelvis || cut >= kRoles || role < 0 || role >= kRoles) return false;
    for (int r = role, n = 0; r >= 0 && n < kRoles; r = kParentRole[r], ++n) {
        if (r == cut) return true;
    }
    return false;
}

// The role whose joint is `joint` in his map, else -1.
inline int RoleOfJoint(const int16_t roles[kRoles], int joint) {
    if (joint < 0) return -1;
    for (int r = 0; r < kRoles; ++r) {
        if (roles[r] == joint) return r;
    }
    return -1;
}

// A flying head's move (Decap.h Move: x -> R x + t, R by rows) as a matrix of ours.
inline void MoveMatrix(const float R[9], const float t[3], float out[16]) {
    for (int m = 0; m < 3; ++m) {
        for (int c = 0; c < 3; ++c) out[m * 4 + c] = R[c * 3 + m];
        out[m * 4 + 3] = 0.0f;
    }
    for (int c = 0; c < 3; ++c) out[12 + c] = t[c];
    out[15] = 1.0f;
}

// A kunai fastened to his joint `jointNow` (`local`), in a head that flies from its own palette:
// the head as it was at the cut (its skull `skullKept`), moved by the flight (`move`). The joint
// keeps its place against his skull as his body has them now (`skullNow`): his head block is
// one rigid piece. The skull itself: jointNow == skullNow.
inline bool FollowHead(const float local[16], const float jointNow[16], const float skullNow[16],
                       const float skullKept[16], const float move[16], float out[16]) {
    if (!Sane(jointNow) || !Sane(skullNow) || !Sane(skullKept)) return false;
    float inverse[16], toSkull[16], kept[16], o[16];
    if (!Invert(skullNow, inverse)) return false;
    Mul(jointNow, inverse, toSkull);  // the joint in his skull's frame
    Mul(toSkull, skullKept, kept);    // the joint at the cut
    Mul(local, kept, o);              // the kunai at the cut
    Mul(o, move, o);                  // and moved by the flight
    if (!Square(o)) return false;
    std::memcpy(out, o, sizeof(o));
    return true;
}

// A kunai fastened to a cut-off part: `kunai` its world matrix now, `piece` the part's world
// matrix now. Then FollowPiece(inPiece, the part's matrix each image).
inline bool FastenToPiece(const float kunai[16], const float piece[16], float inPiece[16]) {
    if (!Sane(piece) || Apart(kunai + 12, piece + 12) > kPieceReachCm) return false;
    return Fasten(kunai, piece, inPiece);
}
inline bool FollowPiece(const float inPiece[16], const float piece[16], float out[16]) {
    return Follow(inPiece, piece, out);
}

// An image's place against the last drawn one: a jump of over kJumpMostCm is a bad read (a part
// freed and its memory taken), kept at the last.
inline bool Believable(const float now[16], const float* last) {
    return !last || Apart(now + 12, last + 12) <= kJumpMostCm;
}

// --- What a stuck kunai holds on to ----------------------------------------------------------

enum class On : uint8_t { Bone, Head, Piece, Last, Feet };
inline const char* OnName(On o) {
    switch (o) {
        case On::Bone: return "his bone";
        case On::Head: return "his flying head";
        case On::Piece: return "a cut-off part";
        case On::Last: return "its last place";
        default: return "his feet";
    }
}

struct Hold {
    bool ok = false;        // fastened (else drawn the old way, upright at his feet + 100 cm)
    int32_t joint = -1;     // his joint (palette entry joint + 1)
    int8_t role = -1;       // the ragdoll role whose bone it is on; -1 his nearest joint
    float local[16] = {};   // the kunai's matrix in that joint's frame
    uint64_t tick = 0;      // when it was fastened (ms): a part cut off before is not its part
    uint8_t head = 0;       // in his head: the mod's cut of it (0 none, 1 it flies, 2 hidden on his body)
    // A cut-off part that carries it, fastened once (FastenToPiece).
    uintptr_t piece = 0;
    uintptr_t pieceVtable = 0;
    float inPiece[16] = {};
    bool pieceTried = false;
    // The last place it was drawn (the world): kept for an image whose joint reads wrong, and where
    // it lies when its part goes.
    float last[16] = {};
    bool lastOk = false;
};

// The 10 s line's count: what each drawn kunai held on to, image by image.
struct Tally {
    uint32_t bone = 0, head = 0, piece = 0, last = 0, feet = 0;
    void Add(On o) {
        switch (o) {
            case On::Bone: ++bone; break;
            case On::Head: ++head; break;
            case On::Piece: ++piece; break;
            case On::Last: ++last; break;
            default: ++feet; break;
        }
    }
    uint32_t Images() const { return bone + head + piece + last + feet; }
};

}  // namespace tsv::stuck
