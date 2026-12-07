#pragma once

// The ragdoll's rigs and its reader (docs/RAGDOLL.md, phases B2 and B3, 2026-12-07). Pure: it
// reads buffers it is handed and touches no game memory itself.
//
// A rig map names, for one skeleton, the joint index of each Role (Ragdoll.h). Jin's 655-joint
// rig is known (docs/BONE-MAP.md, Dismember.h kBones). The enemies' rigs seen by the death probe
// (DEATH-TRACES-2026-12-07: 653 joints for the intro Mongols, the Halberdman and the
// FlashGrenadier; 637 for bandits; 641 for one bandit skirmisher) are NOT known yet: their rows
// are -1 until B3 fills them, best by joint hash (MapByHash; the dismember probe prints hashes,
// for example "nearest joint 79 (4F550ADCC5A20689)").
//
// The pose hook's buffers (+0xB2E6AC, OnModelPoseDone): the job's model-space joints are 4x4
// row-major float matrices, 0x40 bytes apart (rows X, Y, Z, then the place, game cm); the job's
// world matrix [rbx]..[rbx+0x30] has the same layout; a joint's world matrix is model x world
// (row vectors, as DeathProbe.h ModelToWorld).

#include <cmath>
#include <cstdint>

#include "game/Ragdoll.h"

namespace tsv::ragdoll {

struct RigMap {
    uint32_t joints;          // the rig's joint count ([job+0xF8])
    const char* name;
    int16_t role[kRoles];     // the joint of each role, -1 not known
};

// Roles in Ragdoll.h's order: pelvis, abdomen, chest, neck, head, L upper arm, L forearm, L hand,
// R upper arm, R forearm, R hand, L thigh, L shin, L foot, R thigh, R shin, R foot.
inline constexpr RigMap kJinRig = {
    655, "Jin (hero, 655)", {3, 5, 10, 12, 17, 499, 505, 513, 546, 553, 561, 595, 596, 597, 616, 617, 618}};
// B3 fills these (docs/RAGDOLL.md "Rig maps to fill").
inline constexpr RigMap kRig653 = {
    653, "Mongol / Halberdman / FlashGrenadier (653, unmapped)",
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
inline constexpr RigMap kRig637 = {
    637, "bandit (637, unmapped)", {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
inline constexpr RigMap kRig641 = {
    641, "bandit skirmisher (641, unmapped)",
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
inline constexpr const RigMap* kRigs[] = {&kJinRig, &kRig653, &kRig637, &kRig641};

// Each role's joint hash on Jin's rig, to find the same joints on another rig. 0 = not known yet
// (B3: log [def] hashes at kJinRig's joints once, as the dismember probe does at kRigCheck).
inline constexpr uint64_t kRoleHash[kRoles] = {};

// Every role the solver needs has a joint inside the rig.
inline bool Complete(const RigMap& rig) {
    for (int r = 0; r < kRoles; ++r) {
        if (!((NeededRoles() >> r) & 1u)) continue;
        if (rig.role[r] < 0 || static_cast<uint32_t>(rig.role[r]) >= rig.joints) return false;
    }
    return true;
}

// The map for a rig of `joints` joints, or null when there is none (or it is not filled in).
inline const RigMap* FindRig(uint32_t joints) {
    for (const RigMap* r : kRigs) {
        if (r->joints == joints) return Complete(*r) ? r : nullptr;
    }
    return nullptr;
}

// A rig's map from its joints' hashes (`hashes[count]`) and each role's hash: true when every
// needed role's hash was found exactly once.
inline bool MapByHash(const uint64_t* hashes, uint32_t count, const uint64_t roleHash[kRoles],
                      const char* name, RigMap* out) {
    if (!hashes || !out || count == 0 || count > 0x7FFF) return false;
    RigMap m{count, name, {}};
    for (int r = 0; r < kRoles; ++r) {
        m.role[r] = -1;
        if (roleHash[r] == 0) continue;
        int found = -1, times = 0;
        for (uint32_t j = 0; j < count; ++j) {
            if (hashes[j] == roleHash[r]) {
                found = static_cast<int>(j);
                ++times;
            }
        }
        if (times == 1) m.role[r] = static_cast<int16_t>(found);
    }
    *out = m;
    return Complete(m);
}

// A row-major 4x4 (rows X, Y, Z, place) as a Bone, the place times `toMetres`. The axes are made
// 1 long (a scaled world matrix is fine); false for a mirror, a flat matrix or a NaN.
inline bool BoneFromRows(const float m[16], float toMetres, Bone* out) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    Vec3 X = V3(m[0], m[1], m[2]), Y = V3(m[4], m[5], m[6]);
    const Vec3 Zin = V3(m[8], m[9], m[10]);
    if (Length(X) < 1e-6f || Length(Y) < 1e-6f || Length(Zin) < 1e-6f) return false;
    X = Unit(X);
    Y = Unit(Flatten(Y, X));
    if (Length(Y) < 0.5f) return false;
    const Vec3 Z = Cross(X, Y);
    if (Dot(Z, Zin) <= 0.0f) return false;
    out->q = FromBasis(X, Y, Z);
    out->p = V3(m[12], m[13], m[14]) * toMetres;
    return true;
}

// a x b for row-major 4x4 affine matrices (row vectors: a then b).
inline void MulRows(const float a[16], const float b[16], float out[16]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[r * 4 + c] = a[r * 4 + 0] * b[0 * 4 + c] + a[r * 4 + 1] * b[1 * 4 + c] +
                             a[r * 4 + 2] * b[2 * 4 + c] + a[r * 4 + 3] * b[3 * 4 + c];
        }
    }
}

// The B3 reader's pure part: the pose hook's model-space joints (`joints`, `count` of them, 16
// floats each) and the job's world matrix to a world Pose in metres (`toMetres` 0.01 for the
// game's cm), for the roles `rig` names. False when the count is not the rig's, a needed role is
// missing or a matrix is bad. Writing the pose back waits for the `write 20` test.
inline bool ReadPose(const float* joints, uint32_t count, const float world[16], const RigMap& rig,
                     float toMetres, Pose* out) {
    if (!joints || !world || !out || count != rig.joints || !(toMetres > 0.0f)) return false;
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        const int j = rig.role[r];
        if (j < 0 || static_cast<uint32_t>(j) >= count) continue;
        float m[16];
        MulRows(joints + static_cast<size_t>(j) * 16, world, m);
        m[3] = m[7] = m[11] = 0.0f;
        m[15] = 1.0f;
        Bone b;
        if (!BoneFromRows(m, toMetres, &b)) return false;
        p.bone[r] = b;
        p.valid |= 1u << r;
    }
    if ((p.valid & NeededRoles()) != NeededRoles()) return false;
    *out = p;
    return true;
}

}  // namespace tsv::ragdoll
