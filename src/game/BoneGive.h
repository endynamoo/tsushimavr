#pragma once

// The enemy's body gives where he is hit (hit_react.txt, docs/HIT-REACTIONS.md "The give"). Pure: no
// game memory, no Windows; HitReactBodyGame.cpp does the reading and writing (bone_give_selftest).
//
// The owner, 2026-12-17 (headset, bout 370): "The same hand displacement we apply to our hands needs
// to be their hit reaction as well to the appropiate bone."
//
// It replaces stage 2's chain (HitReactBody.h, 2026-12-11), which never moved anybody: it asked for the
// last joint of Jin's chest by name, and no enemy's rig has it ("his rig lacks a spine or shoulder
// joint by name", every hit of bout 370, not only the brutes'). The ragdoll found the same people's
// bones all along: the 17 ROLES below by their joints' names (RagdollDrive.h), on all seven rigs seen
// (637 to 656 joints).
//
// The technique is stage 1's: a push added to his freshly animated model pose at the pose hook
// (+0xB2E6AC), fresh each job from its age on the world clock. Nothing accumulates, the game's own
// animation plays on under it, and it ends exactly at 0.
//
// How it moves him: each role gets one rigid move (a turn about its own joint, then its parent's
// move), and each joint goes with the role that owns it. So bones keep their length, and one pass over
// his joints is all it costs. The struck point is pushed `cm` along the blow:
//   head        the skull and the neck turn (the head snaps), the chest a little
//   chest       the chest and the abdomen turn away (a hit off his middle twists him), the head lags
//   belly       the belly goes with the blow and the chest folds over it
//   shoulder    the chest twists, the arm after it
//   upper arm   the shoulder turns, the arm with it
//   arm, hand   the hand is pushed along the blow, as the player's own is at a stop: the elbow and the
//               shoulder bend to it (two bones between the shoulder and the hand)
//   leg         his hips drop and both knees bend, the struck one aside with the blow, never backward; the
//               feet stay where the game has them, to the bit (two bones between the hip and the ankle)
//   a guard     the hand that holds the struck shield or weapon, wherever on it the blow fell
// What he holds hangs on a joint near his hand, so that joint goes with the hand (OwnSockets).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/HeadFollow.h"
#include "game/HitReact.h"     // Settings, Strength, SpringAt
#include "game/RagdollDrive.h"  // Role, RigMap, Owners, TreeFromBlocks, Vec3

namespace tsv::bonegive {

using ragdoll::Clamp;
using ragdoll::Cross;
using ragdoll::Dot;
using ragdoll::Finite;
using ragdoll::Flatten;
using ragdoll::kAbdomen;
using ragdoll::kChest;
using ragdoll::kFootL;
using ragdoll::kFootR;
using ragdoll::kForearmL;
using ragdoll::kForearmR;
using ragdoll::kHandL;
using ragdoll::kHandR;
using ragdoll::kHead;
using ragdoll::kNeck;
using ragdoll::kPelvis;
using ragdoll::kRoles;
using ragdoll::kShinL;
using ragdoll::kShinR;
using ragdoll::kThighL;
using ragdoll::kThighR;
using ragdoll::kUpperArmL;
using ragdoll::kUpperArmR;
using ragdoll::Length;
using ragdoll::RigMap;
using ragdoll::Unit;
using ragdoll::V3;
using ragdoll::Vec3;

inline constexpr int kMostImpulses = 3;       // stacked on one body
inline constexpr float kStackCap = 1.3f;      // their sum at most this of a joint's most
inline constexpr float kLeastLever = 12.0f;   // cm: a blow nearer its joint turns it no more than one here
inline constexpr float kMostMoveCm = 60.0f;   // a joint moved farther than this: nothing is written
inline constexpr float kMostDropCm = 6.0f;    // his hips, when a leg gives
inline constexpr float kMostShiftCm = 5.0f;   // his belly, against his hips
inline constexpr float kZeta = 0.55f;         // the spring: one small overshoot back

// --- The blow ------------------------------------------------------------------------------------

enum class Kind : uint8_t { Slice, Thrust, Punch, Guard };
inline const char* KindName(Kind k) {
    return k == Kind::Slice ? "slice" : k == Kind::Thrust ? "thrust" : k == Kind::Punch ? "punch" : "blow on his guard";
}

// The way he is pushed (unit, `move`'s frame): along the blow; a slice along the edge's drag (its
// motion with the part along the steel taken out), 30% of the push mixed in. False: no motion.
inline bool WayOf(Kind kind, const float move[3], const float blade[3], float out[3]) {
    float d[3] = {move[0], move[1], move[2]};
    if (!headfollow::Normalize(d)) return false;
    std::memcpy(out, d, sizeof(d));
    float b[3] = {blade[0], blade[1], blade[2]};
    if (kind != Kind::Slice || !headfollow::Normalize(b)) return true;
    const float along = headfollow::Dot(d, b);
    float t[3] = {d[0] - along * b[0], d[1] - along * b[1], d[2] - along * b[2]};
    if (!(headfollow::Dot(t, t) > 0.0025f) || !headfollow::Normalize(t)) return true;
    float mix[3];
    for (int k = 0; k < 3; ++k) mix[k] = 0.7f * t[k] + 0.3f * d[k];
    if (headfollow::Normalize(mix)) std::memcpy(out, mix, sizeof(mix));
    return true;
}

// How far the struck point is pushed (cm): the speed's strength (the soft knee) times the power
// (0.5 to 1.5; unknown 1) over his weight, of `push`, at most `pushMost`. 0: a tap.
inline float PushOf(const hitreact::Settings& s, float speed, float power, float weight, bool guard) {
    const float strength = hitreact::Strength(speed, s.floor, s.knee);
    if (!(strength > 0.0f) || !(weight > 0.0f)) return 0.0f;
    const float p = std::isfinite(power) && power > 0.0f ? Clamp(power, 0.5f, 1.5f) : 1.0f;
    return Clamp(s.push * strength * p * (guard ? s.guard : 1.0f) / weight, 0.0f, s.pushMost);
}

// --- Whose joint is it ------------------------------------------------------------------------------

inline Vec3 PlaceOf(const float* joints, int j) {
    const float* m = joints + static_cast<size_t>(j) * 16 + 12;
    return V3(m[0], m[1], m[2]);
}

// Each bone's line: from its role's joint to this role's (or on, for the ends), and how thick it is.
struct Bone {
    int role, to;
    float on;      // cm past its joint, along its parent's line, when `to` is -1
    int from;      // ... the parent
    float thick;   // cm
};
inline constexpr Bone kBones[] = {
    {kPelvis, kAbdomen, 0, -1, 14},     {kAbdomen, kChest, 0, -1, 13},     {kChest, kNeck, 0, -1, 15},
    {kNeck, kHead, 0, -1, 6},           {kHead, -1, 14, kNeck, 9},         {kUpperArmL, kForearmL, 0, -1, 5},
    {kForearmL, kHandL, 0, -1, 4},      {kHandL, -1, 14, kForearmL, 4},    {kUpperArmR, kForearmR, 0, -1, 5},
    {kForearmR, kHandR, 0, -1, 4},      {kHandR, -1, 14, kForearmR, 4},    {kThighL, kShinL, 0, -1, 8},
    {kShinL, kFootL, 0, -1, 5},         {kFootL, -1, 0, -1, 6},            {kThighR, kShinR, 0, -1, 8},
    {kShinR, kFootR, 0, -1, 5},         {kFootR, -1, 0, -1, 6},
};

// How far `p` is from a bone's skin (cm; below 0 in it), and how far along it (0 to 1).
inline float ToBone(const Vec3 at[kRoles], const Bone& b, Vec3 p, float* along = nullptr) {
    const Vec3 a = at[b.role];
    Vec3 c = a;
    if (b.to >= 0) c = at[b.to];
    else if (b.from >= 0) c = a + Unit(a - at[b.from]) * b.on;
    const Vec3 ac = c - a;
    const float l2 = Dot(ac, ac);
    const float t = l2 > 1e-4f ? Clamp(Dot(p - a, ac) / l2, 0.0f, 1.0f) : 0.0f;
    if (along) *along = t;
    return Length(p - (a + ac * t)) - b.thick;
}

// The nearest bone to `p` of the roles in `mask`, or -1.
inline int NearestBone(const Vec3 at[kRoles], Vec3 p, uint32_t mask, float* cm, float* along = nullptr) {
    int best = -1;
    float least = INFINITY;
    for (const Bone& b : kBones) {
        float t = 0.0f;
        const float d = (mask >> b.role) & 1u ? ToBone(at, b, p, &t) : INFINITY;
        if (d < least) {
            least = d;
            best = b.role;
            if (along) *along = t;
        }
    }
    *cm = least;
    return best;
}

inline constexpr uint32_t Bit(int r) { return 1u << r; }
inline constexpr uint32_t kTrunk = Bit(kPelvis) | Bit(kAbdomen) | Bit(kChest);
inline constexpr uint32_t kArmL = Bit(kUpperArmL) | Bit(kForearmL) | Bit(kHandL);
inline constexpr uint32_t kArmR = Bit(kUpperArmR) | Bit(kForearmR) | Bit(kHandR);
inline constexpr uint32_t kLegL = Bit(kThighL) | Bit(kShinL) | Bit(kFootL);
inline constexpr uint32_t kLegR = Bit(kThighR) | Bit(kShinR) | Bit(kFootR);
inline constexpr uint32_t kEvery = (1u << kRoles) - 1u;

// The owners without the names of his blocks (the 637-joint bandits: one of their joints lies where
// Jin's does not, and the whole map by blocks is refused). A rig is in depth-first order, so his role
// joints cut it into stretches: after the head's joint his head's, after an arm's that arm's, and so
// on; inside a stretch the nearest bone owns the joint. Between an arm and the next limb the trunk's
// own last joints lie too.
inline void OwnersByPlace(const float* joints, uint32_t count, const RigMap& rig, int8_t* owner) {
    Vec3 at[kRoles];
    for (int r = 0; r < kRoles; ++r) at[r] = PlaceOf(joints, rig.role[r]);
    for (uint32_t j = 0; j < count; ++j) {
        const int i = static_cast<int>(j);
        uint32_t may = 0;
        if (i >= rig.role[kThighR]) may = kLegR | Bit(kPelvis);
        else if (i >= rig.role[kThighL]) may = kLegL | Bit(kPelvis);
        else if (i >= rig.role[kUpperArmR]) may = kArmR | kTrunk;
        else if (i >= rig.role[kUpperArmL]) may = kArmL | kTrunk;
        else if (i >= rig.role[kHead]) may = Bit(kHead) | (i + 1 == rig.role[kUpperArmL] ? Bit(kChest) : 0u);
        else if (i >= rig.role[kNeck]) may = Bit(kNeck);
        else if (i >= rig.role[kPelvis]) may = kTrunk;
        float cm = 0.0f;
        owner[j] = static_cast<int8_t>(may ? NearestBone(at, PlaceOf(joints, i), may, &cm) : -1);
        if (cm > 60.0f) owner[j] = -1;
    }
    for (int r = 0; r < kRoles; ++r) owner[rig.role[r]] = static_cast<int8_t>(r);
}

// The sockets: what he holds hangs on one of these, and the names say nothing of them (they come after
// his last leg, so the blocks give them to it). `stray[j]`: a joint of no name of Jin's, or one on the
// root. One that the blocks gave to a leg, the trunk or nobody goes with the nearest bone within 30 cm,
// else it stays with the game. `carried`: the joints his things hang on now (a sword, a shield): always
// the nearest hand's or forearm's within 45 cm. Returns how many changed hands.
inline constexpr float kSocketCm = 30.0f;
inline constexpr float kCarriedCm = 45.0f;
inline int OwnSockets(const float* joints, uint32_t count, const RigMap& rig, const uint8_t* stray,
                      const int* carried, int carriedCount, int8_t* owner) {
    Vec3 at[kRoles];
    bool role[ragdoll::kMostRigJoints] = {};
    for (int r = 0; r < kRoles; ++r) {
        at[r] = PlaceOf(joints, rig.role[r]);
        role[rig.role[r]] = true;
    }
    int changed = 0;
    const auto give = [&](int j, int to) {
        changed += owner[j] != to ? 1 : 0;
        owner[j] = static_cast<int8_t>(to);
    };
    for (uint32_t j = 1; j < count; ++j) {
        if (role[j] || !stray || !stray[j]) continue;
        if (owner[j] >= 0 && !((kLegL | kLegR | kTrunk) >> owner[j] & 1u)) continue;
        float cm = 0.0f;
        const int to = NearestBone(at, PlaceOf(joints, static_cast<int>(j)), kEvery, &cm);
        give(static_cast<int>(j), cm <= kSocketCm ? to : -1);
    }
    constexpr uint32_t kHolds = Bit(kForearmL) | Bit(kHandL) | Bit(kForearmR) | Bit(kHandR);
    for (int i = 0; i < carriedCount; ++i) {
        const int j = carried[i];
        if (j <= 0 || static_cast<uint32_t>(j) >= count || role[j]) continue;
        float cm = 0.0f;
        const int to = NearestBone(at, PlaceOf(joints, j), kHolds, &cm);
        if (cm <= kCarriedCm) give(j, to);
    }
    return changed;
}

// The roles are where a body's are (model cm): false with `bad` the bone that is not.
inline bool CheckPose(const Vec3 at[kRoles], int* bad, float* cm) {
    static constexpr float kLongest[kRoles] = {40, 45, 45, 35, 0, 50, 45, 0, 50, 45, 0, 75, 75, 0, 75, 75, 0};
    for (const Bone& b : kBones) {
        if (!Finite(at[b.role])) {
            *bad = b.role;
            *cm = NAN;
            return false;
        }
        if (b.to < 0) continue;
        const float l = Length(at[b.to] - at[b.role]);
        if (!(l <= kLongest[b.role])) {
            *bad = b.role;
            *cm = l;
            return false;
        }
    }
    const float tall = Length(at[kHead] - at[kPelvis]);
    *bad = kHead;
    *cm = tall;
    return tall >= 30.0f && tall <= 120.0f;
}

// --- The impulse -----------------------------------------------------------------------------------

enum class Zone : uint8_t { Head, Chest, Belly, Shoulder, Arm, Leg };
inline const char* ZoneName(Zone z) {
    switch (z) {
        case Zone::Head: return "head";
        case Zone::Chest: return "chest";
        case Zone::Belly: return "belly";
        case Zone::Shoulder: return "shoulder";
        case Zone::Arm: return "arm";
        case Zone::Leg: return "leg";
    }
    return "?";
}

// The most one blow turns each role's joint (degrees).
inline constexpr float kMostDeg[kRoles] = {0, 10, 13, 16, 26, 26, 38, 15, 26, 38, 15, 0, 0, 0, 0, 0, 0};

struct Impulse {
    bool used = false;
    bool aimed = false;
    Kind kind = Kind::Slice;
    float cm = 0.0f;         // PushOf
    float atWorld[3] = {};   // where it met him, world cm
    float wayWorld[3] = {};  // WayOf, world, unit
    float age = 0.0f;        // world seconds
    float held = -1.0f;      // a blade that rests on him (BladeBody.h): this share of the push now, no spring
    // Aim's, in his model space:
    Zone zone = Zone::Chest;
    int struck = -1;             // the role struck
    Vec3 turn[kRoles] = {};      // its peak turn, axis times angle
    Vec3 shift;                  // his belly's peak move
    float drop = 0.0f;           // his hips' peak drop, cm
    Vec3 knee[2] = {};           // each knee's peak push, cm
    Vec3 reach[2] = {};          // each hand's
};

// Which bone, and each joint's share of the push. `at`, `way` (unit) and `up` (unit): model space.
inline void Aim(Impulse* m, const Vec3 pose[kRoles], Vec3 at, Vec3 way, Vec3 up) {
    float cm = 0.0f, along = 0.0f;
    const bool guard = m->kind == Kind::Guard;
    m->struck = NearestBone(pose, at, guard ? kArmL | kArmR : kEvery, &cm, &along);
    const auto is = [&](uint32_t mask) { return m->struck >= 0 && ((mask >> m->struck) & 1u) != 0; };
    const bool right = is(kArmR | kLegR);
    const int upper = right ? kUpperArmR : kUpperArmL;
    if (is(Bit(kHead) | Bit(kNeck))) m->zone = Zone::Head;
    else if (guard || is(Bit(kForearmL) | Bit(kForearmR) | Bit(kHandL) | Bit(kHandR))) m->zone = Zone::Arm;
    else if (is(Bit(kUpperArmL) | Bit(kUpperArmR))) m->zone = along < 0.35f ? Zone::Shoulder : Zone::Arm;
    else if (is(kLegL | kLegR)) m->zone = Zone::Leg;
    else if (is(Bit(kChest))) m->zone = Zone::Chest;
    else m->zone = Zone::Belly;
    for (Vec3& t : m->turn) t = Vec3{};
    m->shift = Vec3{};
    m->drop = 0.0f;
    m->knee[0] = m->knee[1] = m->reach[0] = m->reach[1] = Vec3{};
    // The joint turns so that the struck point goes `c` cm, as much along the blow as it can.
    const auto turn = [&](int role, float c) {
        const Vec3 arm = at - pose[role];
        const Vec3 axis = Cross(arm, way);
        const float lever = Length(axis);  // the arm's part across the blow
        if (!(lever > 1.0f)) return;       // straight through the joint: it turns nothing
        const float angle = Clamp(c / std::fmax(Length(arm), kLeastLever), 0.0f, kMostDeg[role] * hitreact::kDegree);
        m->turn[role] += axis * (angle / lever);
    };
    const float c = m->cm;
    switch (m->zone) {
        case Zone::Head:
            turn(kHead, 0.55f * c);
            turn(kNeck, 0.45f * c);
            turn(kChest, 0.15f * c);
            break;
        case Zone::Chest:
            turn(kChest, 0.45f * c);
            turn(kAbdomen, 0.65f * c);
            m->turn[kNeck] = (m->turn[kChest] + m->turn[kAbdomen]) * -0.4f;  // the head stays behind
            break;
        case Zone::Belly: {
            const Vec3 flat = Flatten(way, up);
            const float l = Length(flat);
            if (l > 0.2f) {
                m->shift = flat * (Clamp(0.45f * c, 0.0f, kMostShiftCm) / l);
                // Over the blow: his chest's top comes toward where it came from.
                const float fold = Clamp(0.8f * c / 30.0f, 0.0f, kMostDeg[kChest] * hitreact::kDegree);
                m->turn[kChest] = Cross(up, flat * (1.0f / l)) * -fold;
            }
            turn(kAbdomen, 0.25f * c);  // off his middle: a twist
            break;
        }
        case Zone::Shoulder:
            turn(kChest, 0.55f * c);
            turn(kAbdomen, 0.25f * c);
            turn(upper, 0.5f * c);
            m->turn[kNeck] = m->turn[kChest] * -0.4f;
            break;
        case Zone::Arm:
            if (m->struck == upper) {
                turn(upper, 0.75f * c);
                turn(kChest, 0.3f * c);
            } else {
                m->reach[right ? 1 : 0] = way * (0.9f * c);
                turn(kChest, 0.15f * c);
            }
            break;
        case Zone::Leg: {
            m->drop = Clamp(0.5f * c, 0.0f, kMostDropCm);
            m->knee[right ? 1 : 0] = Flatten(way, up) * (0.75f * c);
            const Vec3 flat = Flatten(way, up);
            if (Length(flat) > 0.2f) m->turn[kAbdomen] = Cross(up, Unit(flat)) * (-0.3f * c / 40.0f);
            break;
        }
    }
    m->aimed = true;
}

// --- In time -----------------------------------------------------------------------------------------

// How long each part takes to come back, of `back` (s): the arms first, the legs last.
inline float BackOf(const hitreact::Settings& s, int role) {
    const uint32_t b = Bit(role);
    const float share = b & (kArmL | kArmR) ? 0.85f : b & (Bit(kHead) | Bit(kNeck)) ? 0.95f
                        : b & (kLegL | kLegR | Bit(kPelvis)) ? 1.15f : 1.1f;
    return s.back * share;
}
inline constexpr float kLongestBack = 1.15f;
// 0 at the start, 1 a seventh of the way, a small overshoot back, exactly 0 at BackOf.
inline float SpringOf(const hitreact::Settings& s, int role, float age) {
    return hitreact::SpringAt(age, 1.35f / std::fmax(0.05f, BackOf(s, role)), kZeta);
}
inline bool Over(const Impulse& m, const hitreact::Settings& s) {
    return !m.used || (m.held < 0.0f && m.age >= s.back * kLongestBack);
}
// How much of its push a role has now: a blow's spring, or what the blade holds.
inline float ShareOf(const Impulse& m, const hitreact::Settings& s, int role) {
    return m.held >= 0.0f ? std::fmin(1.0f, m.held) : SpringOf(s, role, m.age);
}
// A held push, one step (`dt` world s): up in about 0.1 s while the blade presses, back in about 0.3.
inline float HeldStep(float held, bool presses, float dt) {
    const float to = presses ? 1.0f : 0.0f;
    const float now = to + (std::fmax(0.0f, held) - to) * std::exp(-std::fmax(0.0f, dt) / (presses ? 0.04f : 0.1f));
    return !presses && now < 0.02f ? 0.0f : now;
}

// --- The pose ----------------------------------------------------------------------------------------

// A rigid move: p -> p * R + t (row vectors).
struct Move {
    float r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    Vec3 t;
    bool still = true;
};
inline Vec3 Turned(Vec3 v, const float r[9]) {
    return V3(v.x * r[0] + v.y * r[3] + v.z * r[6], v.x * r[1] + v.y * r[4] + v.z * r[7],
              v.x * r[2] + v.y * r[5] + v.z * r[8]);
}
inline Move TurnAbout(Vec3 pivot, Vec3 turn) {
    Move m;
    const float angle = Length(turn);
    if (!(angle > 1e-6f)) return m;
    const Vec3 u = turn * (1.0f / angle);
    const float axis[3] = {u.x, u.y, u.z};
    headfollow::FromAxisAngle(axis, angle, m.r);
    m.t = pivot - Turned(pivot, m.r);
    m.still = false;
    return m;
}
inline Move Shifted(Vec3 by) {
    Move m;
    m.t = by;
    m.still = !(Length(by) > 1e-6f);
    return m;
}
// `first`, then `then`.
inline Move Then(const Move& first, const Move& then) {
    if (first.still) return then;
    if (then.still) return first;
    Move m;
    headfollow::Multiply(first.r, then.r, m.r);
    m.t = Turned(first.t, then.r) + then.t;
    m.still = false;
    return m;
}
// The bone from `a` to `b` taken to the one from `c` toward `d`, the shortest way.
inline Move BoneTo(Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const Vec3 u = Unit(b - a), v = Unit(d - c);
    const Vec3 axis = Cross(u, v);
    const float s = Length(axis);
    const float angle = std::atan2(s, Dot(u, v));
    return Then(s > 1e-6f ? TurnAbout(a, axis * (angle / s)) : Move{}, Shifted(c - a));
}

// Two bones from `a` through `b` to `c`, whose ends go to `a2` and `c2`: where the middle joint goes, its
// bend as it was, pushed by `push`, or along `spare` from a straight limb. Both keep their length; `c2`
// comes as near as they reach. False: no limb.
inline bool Bend(Vec3 a, Vec3 b, Vec3 c, Vec3 a2, Vec3* c2, Vec3 push, Vec3 spare, Vec3* b2) {
    const float l1 = Length(b - a), l2 = Length(c - b);
    float span = Length(*c2 - a2);
    if (!(l1 > 8.0f) || !(l2 > 8.0f) || !(span > 4.0f)) return false;
    const Vec3 line = (*c2 - a2) * (1.0f / span);
    // As far as they reach; a limb the game itself has stretched keeps its own span.
    const float most = std::fmax(Length(c - a), 0.995f * (l1 + l2)), least = std::fabs(l1 - l2) + 2.0f;
    if (span > most || span < least) {
        span = Clamp(span, least, most);
        *c2 = a2 + line * span;
    }
    const float along = Clamp((l1 * l1 - l2 * l2 + span * span) / (2.0f * span), -l1, l1);
    const Vec3 mid = a2 + line * along;
    Vec3 bend = Flatten(b + (a2 - a) - mid, line);
    if (!(Length(bend) > 0.5f)) bend = Unit(Flatten(spare, line));
    const Vec3 way = Unit(bend), aside = Flatten(push, line);
    const float back = std::fmin(0.0f, Dot(aside, way));  // never the wrong way round
    bend = bend + aside - way * back;
    *b2 = mid + Unit(bend, way) * std::sqrt(std::fmax(0.0f, l1 * l1 - along * along));
    return true;
}

// The most each role turned, the drop and the hands' push, for the log.
struct Said {
    float deg[kRoles] = {};
    float drop = 0.0f;
    float reach = 0.0f;
};

// Every role's move now. False when nothing moves.
inline bool MovesOf(const Impulse* imps, int n, const hitreact::Settings& s, const Vec3 pose[kRoles], Vec3 up,
                    Move out[kRoles], Said* said) {
    Vec3 turn[kRoles] = {}, shift, knee[2] = {}, reach[2] = {};
    float drop = 0.0f;
    for (int i = 0; i < n; ++i) {
        const Impulse& m = imps[i];
        if (!m.used || !m.aimed) continue;
        for (int r = 0; r < kRoles; ++r) {
            if (Length(m.turn[r]) > 0.0f) turn[r] += m.turn[r] * ShareOf(m, s, r);
        }
        shift += m.shift * ShareOf(m, s, kAbdomen);
        const float leg = ShareOf(m, s, kThighL);
        drop += m.drop * std::fmax(0.0f, leg);  // never up: a straight leg cannot get longer
        knee[0] += m.knee[0] * leg;
        knee[1] += m.knee[1] * leg;
        const float arm = ShareOf(m, s, kHandL);
        reach[0] += m.reach[0] * arm;
        reach[1] += m.reach[1] * arm;
    }
    drop = Clamp(drop, 0.0f, kStackCap * kMostDropCm);
    const float went = Length(shift);
    if (went > kStackCap * kMostShiftCm) shift = shift * (kStackCap * kMostShiftCm / went);
    for (int r = 0; r < kRoles; ++r) {
        const float most = kStackCap * kMostDeg[r] * hitreact::kDegree, a = Length(turn[r]);
        if (!std::isfinite(a)) return false;
        if (a > most) turn[r] = a > 1e-9f ? turn[r] * (most / a) : Vec3{};
        if (said) said->deg[r] = std::fmax(said->deg[r], std::fmin(a, most) / hitreact::kDegree);
    }
    if (said) said->drop = std::fmax(said->drop, drop);
    for (int r = 0; r < kRoles; ++r) out[r] = Move{};
    out[kPelvis] = Shifted(up * -drop);
    const auto hang = [&](int role, int parent) { out[role] = Then(TurnAbout(pose[role], turn[role]), out[parent]); };
    out[kAbdomen] = Then(Then(TurnAbout(pose[kAbdomen], turn[kAbdomen]), Shifted(shift)), out[kPelvis]);
    hang(kChest, kAbdomen);
    hang(kNeck, kChest);
    hang(kHead, kNeck);
    // The arms: the hand pushed, the elbow between it and the shoulder; then the shoulder's own turn.
    for (int arm = 0; arm < 2; ++arm) {
        const int upper = arm ? kUpperArmR : kUpperArmL, fore = upper + 1, hand = upper + 2;
        hang(upper, kChest);
        out[fore] = out[hand] = out[upper];
        const float went = Length(reach[arm]);
        if (!(went > 1e-3f)) continue;
        const float most = kStackCap * s.pushMost;
        if (went > most) reach[arm] = reach[arm] * (most / went);
        if (said) said->reach = std::fmax(said->reach, std::fmin(went, most));
        Vec3 to = pose[hand] + reach[arm], elbow;
        if (!Bend(pose[upper], pose[fore], pose[hand], pose[upper], &to, Vec3{}, up * -1.0f, &elbow)) continue;
        const Move shoulder = out[upper];
        out[upper] = Then(BoneTo(pose[upper], pose[fore], pose[upper], elbow), shoulder);
        out[fore] = Then(BoneTo(pose[fore], pose[hand], elbow, to), shoulder);
        out[hand] = Then(Shifted(to - pose[hand]), shoulder);
    }
    // The legs: the hip goes down, the ankle stays, the knee bends between them.
    for (int leg = 0; leg < 2; ++leg) {
        const int thigh = leg ? kThighR : kThighL, shin = thigh + 1, foot = thigh + 2;
        if (!(drop > 1e-3f) && !(Length(knee[leg]) > 1e-3f)) continue;
        out[thigh] = out[kPelvis];
        const Vec3 hip = pose[thigh] - up * drop, ahead = Cross(up, pose[kThighR] - pose[kThighL]);
        Vec3 ankle = pose[foot], bent;
        if (!Bend(pose[thigh], pose[shin], pose[foot], hip, &ankle, knee[leg], ahead, &bent)) continue;
        out[thigh] = BoneTo(pose[thigh], pose[shin], hip, bent);
        out[shin] = BoneTo(pose[shin], pose[foot], bent, ankle);
    }
    bool any = false;
    for (int r = 0; r < kRoles; ++r) any = any || !out[r].still;
    return any;
}

// Moves a copy of his pose: each joint with its owner's role. The feet and what nobody owns are not
// touched. `most` gets the farthest move and `which` its joint. False (a value not finite, or a joint
// moved over kMostMoveCm): the copy must not be written.
inline bool Apply(float* joints, uint32_t count, const int8_t* owner, const Move moves[kRoles], float* most,
                  int* which) {
    *most = 0.0f;
    *which = -1;
    for (uint32_t j = 0; j < count; ++j) {
        const int r = owner[j];
        if (r < 0 || r >= kRoles || moves[r].still) continue;
        const Move& m = moves[r];
        float* q = joints + static_cast<size_t>(j) * 16;
        for (int row = 0; row < 3; ++row) {
            const Vec3 v = Turned(V3(q[row * 4], q[row * 4 + 1], q[row * 4 + 2]), m.r);
            if (!Finite(v)) return false;
            q[row * 4] = v.x;
            q[row * 4 + 1] = v.y;
            q[row * 4 + 2] = v.z;
        }
        const Vec3 p = V3(q[12], q[13], q[14]), to = Turned(p, m.r) + m.t;
        const float d = Length(to - p);
        if (!(d <= kMostMoveCm)) return false;
        q[12] = to.x;
        q[13] = to.y;
        q[14] = to.z;
        if (d > *most) {
            *most = d;
            *which = static_cast<int>(j);
        }
    }
    return true;
}

}  // namespace tsv::bonegive
