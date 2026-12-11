#pragma once

// Hit reactions, stage 2: a struck enemy's body yields with the blow, and a slice pulls the
// shoulder nearest the cut along with the blade (docs/HIT-REACTIONS.md stage 2, 2026-12-11).
// Pure: no game memory, no Windows; HitReactBodyGame.cpp does the reading and writing.
//
// The owner: "if I slice an enemy, the mesh should pull with the blade in accordance to the
// physic. This is meant to be subtle."
//
// The same technique as stage 1 (HitReact.h): an additive spring-damper turn added to his freshly
// animated model pose at the pose hook (+0xB2E6AC), fresh each job from the reaction's age on the
// world clock. The pose there is absolute model space, so each pivot's turn moves its joint and
// every joint below it (headfollow::TurnJoints).
//
// The chain, on Jin's joint names (RE-NOTES "Spine joints", BONE-MAP.md):
//   link 0  the chest       Jin's 10, turning 10..590 (neck, head and both arms ride on it)
//   link 1  the mid spine   Jin's 7,  turning 7..590
//   link 2  the low spine   Jin's 5,  turning 5..594
//   link 3  left clavicle   Jin's 498, turning 498..537 (the left arm)
//   link 4  right clavicle  Jin's 545, turning 545..585 (the right arm)
// The spine joint nearest the contact is struck at full strength, the ones below it at half per
// link (the ones above ride along). A slice or a punch within 30 cm of an upper arm (Jin's 499 /
// 546), and nearer it than the chest, also pulls that clavicle along the blade's way, and the
// spine then takes half. A thrust pushes the spine only. A hit far from the spine (a thigh) gives
// the low spine 30%.
//
// The way: a punch or a thrust pushes along its motion d. A slice drags along the blade's motion
// with its part along the steel removed, t = move - (move . b) b, mixed 70/30 with d (the edge
// pulls the body, the steel does not).
//
// hit_react.txt words (HitReact.h Parse): body <deg> (4), shoulder <deg> (6), body_hz <f> (2.0);
// `off | probe | on` is shared with stage 1.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/HeadFollow.h"  // TurnJoints, FromAxisAngle, Cross, Dot, Normalize
#include "game/HitReact.h"    // Settings, Strength, SpringAt, SpringEnd, kDegree

namespace tsv::hitreact::body {

// --- Jin's joints by name ----------------------------------------------------------------------

// The names the body needs, in this order (indices into Jin's 655-joint rig).
enum Name : int {
    kLow, kMid, kChest,                  // spine 5, 7, 10
    kClavL, kUpperL, kClavLLast,         // 498, 499, 537
    kClavR, kUpperR, kClavRLast,         // 545, 546, 585
    kChestLast, kLowLast,                // 590, 594
    kNames
};
inline constexpr int kJinIndex[kNames] = {5, 7, 10, 498, 499, 537, 545, 546, 585, 590, 594};
inline constexpr int kJinRegionFirst = 5;
inline constexpr int kJinRegionLast = 594;
inline constexpr int kJinRegion = kJinRegionLast - kJinRegionFirst + 1;  // 590
inline constexpr int kJinArmBlock[2] = {537 - 498 + 1, 585 - 545 + 1};    // 40, 41
inline constexpr int kMostRegion = 640;  // a region bigger than this is refused (buffer size)

inline constexpr int kLinks = 5;
enum Link : int { kLinkChest, kLinkMid, kLinkLow, kLinkLeft, kLinkRight };
inline constexpr int kSpineLinks = 3;

inline constexpr float kSizeTolerance = 0.10f;   // the region's and arms' sizes within +-10% of Jin's
inline constexpr float kNamesShared = 0.90f;     // at least 90% of the region's names in Jin's
inline constexpr float kNearChestCm = 150.0f;    // every region joint this close to his chest
inline constexpr float kSpineStepCm = 30.0f;     // low-mid, mid-chest, chest-clavicle at most this apart
inline constexpr float kClavStepCm = 25.0f;      // clavicle to upper arm at most this apart
inline constexpr float kMostMoveCm = 40.0f;      // a written joint at most this far from the game's
inline constexpr float kShoulderReachCm = 30.0f; // a contact this close to an upper arm pulls it
inline constexpr float kFarFromSpineCm = 25.0f;  // the nearest spine joint farther: a limb hit
inline constexpr float kLimbShare = 0.3f;        // ... and the low spine takes this much
inline constexpr float kSpineFalloff = 0.5f;     // each spine link below the struck one
inline constexpr float kShoulderSpineShare = 0.5f;  // the spine's share when a shoulder is pulled
inline constexpr float kSliceEdge = 0.7f;        // a slice's way: 70% the edge's drag, 30% the push
inline constexpr int kMostImpulses = 3;
inline constexpr float kStackCap = 1.3f;

// --- His rig by name --------------------------------------------------------------------------

enum class RigWhy : uint8_t { Ok, Missing, Order, Size, Names };

inline const char* RigWhyName(RigWhy w) {
    switch (w) {
        case RigWhy::Ok: return "the body passes";
        case RigWhy::Missing: return "his rig lacks a spine or shoulder joint by name";
        case RigWhy::Order: return "his spine and shoulder joints are out of Jin's order";
        case RigWhy::Size: return "his body's blocks are not Jin's size";
        case RigWhy::Names: return "his body's names are not Jin's";
    }
    return "?";
}

// His joints named as Jin's kJinIndex, the written region (his low spine to its last joint) and
// whether it passed.
struct Rig {
    RigWhy why = RigWhy::Missing;
    int at[kNames] = {};
    float shared = 0.0f;
    int first() const { return at[kLow]; }
    int last() const { return at[kLowLast]; }
    int size() const { return at[kLowLast] - at[kLow] + 1; }
    bool ok() const { return why == RigWhy::Ok; }
    // Link `l`'s pivot and the block it turns (his rig's indices).
    int Pivot(int l) const {
        static constexpr int kPivot[kLinks] = {kChest, kMid, kLow, kClavL, kClavR};
        return at[kPivot[l]];
    }
    int BlockLast(int l) const {
        static constexpr int kEnd[kLinks] = {kChestLast, kChestLast, kLowLast, kClavLLast, kClavRLast};
        return at[kEnd[l]];
    }
};

// The by-name map (the same rule as stage 1's head block): every joint found by Jin's name, in
// Jin's order, the region and both arm blocks within +-10% of Jin's size, and at least 90% of the
// region's names in Jin's region. `jinNames`: Jin's hashes at kJinIndex; `jinRegion`: Jin's
// hashes 5..594, sorted. The pose check (CheckPose) follows at the first job.
inline Rig MapRig(const uint64_t* hashes, int count, const uint64_t jinNames[kNames], const uint64_t* jinRegion,
                  int jinRegionSize) {
    Rig r;
    for (int k = 0; k < kNames; ++k) {
        r.at[k] = IndexOf(hashes, count, jinNames[k]);
        if (r.at[k] < 0) {
            r.why = RigWhy::Missing;
            return r;
        }
    }
    // Jin's order: 5 < 7 < 10 < 498 < 499 < 537 < 545 < 546 < 585 <= 590 <= 594.
    for (int k = 0; k + 1 < kNames; ++k) {
        const bool strict = k + 1 < kChestLast;
        if (strict ? !(r.at[k] < r.at[k + 1]) : !(r.at[k] <= r.at[k + 1])) {
            r.why = RigWhy::Order;
            return r;
        }
    }
    const auto within = [](int size, int jin) {
        return size >= jin * (1.0f - kSizeTolerance) && size <= jin * (1.0f + kSizeTolerance);
    };
    const int arms[2] = {r.at[kClavLLast] - r.at[kClavL] + 1, r.at[kClavRLast] - r.at[kClavR] + 1};
    if (!within(r.size(), kJinRegion) || r.size() > kMostRegion || !within(arms[0], kJinArmBlock[0]) ||
        !within(arms[1], kJinArmBlock[1])) {
        r.why = RigWhy::Size;
        return r;
    }
    int shared = 0;
    for (int i = r.first(); i <= r.last(); ++i) {
        if (std::binary_search(jinRegion, jinRegion + jinRegionSize, hashes[i])) ++shared;
    }
    r.shared = static_cast<float>(shared) / static_cast<float>(r.size());
    if (r.shared < kNamesShared) {
        r.why = RigWhy::Names;
        return r;
    }
    r.why = RigWhy::Ok;
    return r;
}

inline const float* PlaceIn(const float* region, int index) { return region + static_cast<size_t>(index) * 16 + 12; }

inline float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// The pose check at the first job (`region`: his joints first()..last(), the game's pose): the
// spine and shoulders are where a body's are (each step under kSpineStepCm / kClavStepCm) and
// every joint of the region is within kNearChestCm of his chest. `tip` gets the arm blocks'
// joint farthest from his low spine (region index: it moves the most, the write check's).
// False with `bad` the joint (his index) and `cm` how far.
inline bool CheckPose(const Rig& r, const float* region, int* tip, int* bad, float* cm) {
    const int n = r.size();
    const auto at = [&](int name) { return PlaceIn(region, r.at[name] - r.first()); };
    const int steps[][2] = {{kLow, kMid}, {kMid, kChest}, {kChest, kClavL}, {kChest, kClavR}};
    for (const auto& s : steps) {
        const float d = Apart(at(s[0]), at(s[1]));
        if (!(d <= kSpineStepCm)) {
            *bad = r.at[s[1]];
            *cm = d;
            return false;
        }
    }
    const int arms[][2] = {{kClavL, kUpperL}, {kClavR, kUpperR}};
    for (const auto& s : arms) {
        const float d = Apart(at(s[0]), at(s[1]));
        if (!(d <= kClavStepCm)) {
            *bad = r.at[s[1]];
            *cm = d;
            return false;
        }
    }
    const float* chest = at(kChest);
    for (int i = 0; i < n; ++i) {
        const float d = Apart(PlaceIn(region, i), chest);
        if (!(d <= kNearChestCm)) {
            *bad = r.first() + i;
            *cm = d;
            return false;
        }
    }
    const float* low = at(kLow);
    float most = -1.0f;
    *tip = -1;
    for (int side = 0; side < 2; ++side) {
        const int from = r.at[side ? kClavR : kClavL] - r.first(), to = r.at[side ? kClavRLast : kClavLLast] - r.first();
        for (int i = from; i <= to; ++i) {
            const float d = Apart(PlaceIn(region, i), low);
            if (d > most) {
                most = d;
                *tip = i;
            }
        }
    }
    *bad = -1;
    *cm = 0.0f;
    return *tip >= 0;
}

// --- The blow ----------------------------------------------------------------------------------

enum class Kind : uint8_t { Slice, Thrust, Punch };

inline const char* KindName(Kind k) { return k == Kind::Slice ? "slice" : k == Kind::Thrust ? "thrust" : "punch"; }

// The way the body is pushed (unit, the same frame as `move`): a punch or a thrust along its
// motion; a slice along the edge's drag (the motion with its part along the blade removed), 30%
// of the push mixed in. A slice with no blade known, or one drawn straight along the steel,
// pushes along its motion. False when there is no motion.
inline bool WayOf(Kind kind, const float move[3], const float blade[3], float out[3]) {
    float d[3] = {move[0], move[1], move[2]};
    if (!headfollow::Normalize(d)) return false;
    std::memcpy(out, d, sizeof(d));
    if (kind != Kind::Slice) return true;
    float b[3] = {blade[0], blade[1], blade[2]};
    if (!headfollow::Normalize(b)) return true;
    const float along = headfollow::Dot(move, b);
    float t[3] = {move[0] - along * b[0], move[1] - along * b[1], move[2] - along * b[2]};
    const float speed = std::sqrt(headfollow::Dot(move, move));
    if (!(std::sqrt(headfollow::Dot(t, t)) > 0.05f * speed) || !headfollow::Normalize(t)) return true;
    float mix[3];
    for (int k = 0; k < 3; ++k) mix[k] = kSliceEdge * t[k] + (1.0f - kSliceEdge) * d[k];
    if (headfollow::Normalize(mix)) std::memcpy(out, mix, sizeof(mix));
    return true;
}

// The blow's size before the bone: the speed's strength (HitReact.h Strength, the soft knee)
// times its power (DamagePower.h; 0.5..1.5, unknown 1) over his stiffness (HitReact.h SizeFor).
inline float AmountOf(const Settings& s, float speed, float power, float size) {
    const float strength = Strength(speed, s.floor, s.knee);
    if (!(strength > 0.0f) || !(size > 0.0f)) return 0.0f;
    const float p = std::isfinite(power) && power > 0.0f ? std::clamp(power, 0.5f, 1.5f) : 1.0f;
    return strength * p / size;
}

inline bool Enabled(const Settings& s) { return s.torso > 0.0f || s.shoulder > 0.0f; }

// --- One reaction ------------------------------------------------------------------------------

struct Impulse {
    bool used = false;
    bool aimed = false;
    Kind kind = Kind::Slice;
    float amount = 0.0f;     // AmountOf
    float atWorld[3] = {};   // where it met him, world cm
    float wayWorld[3] = {};  // WayOf, world, unit
    int struck = -1;         // the spine link struck (kLinkChest..kLinkLow), from his pose
    int side = -1;           // the shoulder pulled: 0 left, 1 right, -1 none
    bool limb = false;       // far from the spine: the low spine at kLimbShare
    float axis[kLinks][3] = {};
    bool hasAxis[kLinks] = {};
    float peak[kLinks] = {};  // radians
    float age = 0.0f;         // world seconds
};

// The bone and the axes, at the first job (model space): `at` and `way` the blow's; `pivots`
// each link's pivot; `uppers` the upper arms (left, right).
inline void Aim(Impulse* m, const Settings& s, const float at[3], const float way[3], const float pivots[kLinks][3],
                const float uppers[2][3]) {
    float nearest = INFINITY;
    m->struck = kLinkLow;
    for (int l = 0; l < kSpineLinks; ++l) {
        const float d = Apart(at, pivots[l]);
        if (d < nearest) {
            nearest = d;
            m->struck = l;
        }
    }
    m->limb = !(nearest <= kFarFromSpineCm);
    m->side = -1;
    if (m->kind != Kind::Thrust && s.shoulder > 0.0f) {
        const float dl = Apart(at, uppers[0]), dr = Apart(at, uppers[1]);
        const float d = std::fmin(dl, dr);
        // Nearer the upper arm than the chest: a shoulder, not the sternum.
        if (d <= kShoulderReachCm && d < Apart(at, pivots[kLinkChest])) m->side = dl <= dr ? 0 : 1;
    }
    float spine = s.torso * m->amount;
    if (m->side >= 0) spine *= kShoulderSpineShare;
    if (m->limb && m->side < 0) {
        m->struck = kLinkLow;  // a thigh or a far limb: only the low spine gives, a little
        spine *= kLimbShare;
    }
    for (int l = 0; l < kLinks; ++l) m->peak[l] = 0.0f;
    for (int l = m->struck; l < kSpineLinks; ++l) {
        const float deg = spine * std::pow(kSpineFalloff, static_cast<float>(l - m->struck));
        m->peak[l] = std::clamp(deg, 0.0f, s.torsoMost) * kDegree;
    }
    if (m->side >= 0) m->peak[kLinkLeft + m->side] = std::clamp(s.shoulder * m->amount, 0.0f, s.shoulderMost) * kDegree;
    for (int l = 0; l < kLinks; ++l) {
        m->hasAxis[l] = false;
        for (int k = 0; k < 3; ++k) m->axis[l][k] = 0.0f;
        if (!(m->peak[l] > 0.0f)) continue;
        const float arm[3] = {at[0] - pivots[l][0], at[1] - pivots[l][1], at[2] - pivots[l][2]};
        float axis[3];
        headfollow::Cross(arm, way, axis);
        if (headfollow::Dot(axis, axis) > 1.0e-4f && headfollow::Normalize(axis)) {
            std::memcpy(m->axis[l], axis, sizeof(axis));
            m->hasAxis[l] = true;
        }
    }
    m->aimed = true;
}

inline bool IsShoulder(int link) { return link >= kLinkLeft; }

inline float LinkSpring(const Settings& s, int link, float age) {
    return IsShoulder(link) ? SpringAt(age, s.shoulderHz, s.shoulderZeta) : SpringAt(age, s.bodyHz, s.bodyZeta);
}

// The impulse is back at exactly 0 on every link.
inline bool Over(const Impulse& m, const Settings& s) {
    return !m.used || m.age >= std::fmax(SpringEnd(s.bodyHz), SpringEnd(s.shoulderHz));
}

// The turns at this moment of every impulse on one body, summed as rotation vectors and capped at
// kStackCap x the link's max. False when nothing turns.
inline bool Turns(const Impulse* imps, int n, const Settings& s, float delta[kLinks][9], float angle[kLinks]) {
    bool any = false;
    for (int l = 0; l < kLinks; ++l) {
        const float cap = kStackCap * (IsShoulder(l) ? s.shoulderMost : s.torsoMost) * kDegree;
        float v[3] = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < n; ++i) {
            const Impulse& m = imps[i];
            if (!m.used || !m.aimed || !m.hasAxis[l]) continue;
            const float a = m.peak[l] * LinkSpring(s, l, m.age);
            for (int k = 0; k < 3; ++k) v[k] += m.axis[l][k] * a;
        }
        float len = std::sqrt(headfollow::Dot(v, v));
        if (!std::isfinite(len)) len = 0.0f;
        angle[l] = std::fmin(len, cap);
        const float identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        if (len < 1.0e-6f) {
            std::memcpy(delta[l], identity, sizeof(identity));
            continue;
        }
        const float axis[3] = {v[0] / len, v[1] / len, v[2] / len};
        headfollow::FromAxisAngle(axis, angle[l], delta[l]);
        any = true;
    }
    return any;
}

// Turns a copy of the region (his joints first()..last()): each shoulder about its clavicle
// first, then the chest, the mid and the low spine, each about its own pivot (a child's turn
// before its parent's, as stage 1's skull before the neck). `pivots` are the game's places
// before any turn. Then the guard: every value finite and every joint within kMostMoveCm of where
// the game put it (`game`, the region untouched). False: the copy must not be written.
inline bool ApplyTurns(float* region, const float* game, const Rig& r, const float delta[kLinks][9],
                       const float pivots[kLinks][3]) {
    const int n = r.size();
    if (!r.ok() || n <= 0 || n > kMostRegion) return false;
    static constexpr int kOrder[kLinks] = {kLinkLeft, kLinkRight, kLinkChest, kLinkMid, kLinkLow};
    for (const int l : kOrder) {
        const int first = r.Pivot(l) - r.first(), last = r.BlockLast(l) - r.first();
        if (first < 0 || last >= n || first > last) return false;
        headfollow::TurnJoints(region, static_cast<uint32_t>(n), static_cast<uint32_t>(first),
                               static_cast<uint32_t>(last), pivots[l], delta[l]);
    }
    for (int i = 0; i < n; ++i) {
        const float* m = region + static_cast<size_t>(i) * 16;
        for (int k = 0; k < 16; ++k) {
            if (!std::isfinite(m[k])) return false;
        }
        if (Apart(m + 12, PlaceIn(game, i)) > kMostMoveCm) return false;
    }
    return true;
}

}  // namespace tsv::hitreact::body
