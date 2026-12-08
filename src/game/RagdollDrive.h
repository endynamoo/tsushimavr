#pragma once

// The ragdoll's game side, its pure part (docs/RAGDOLL.md phase B3, 2026-12-08). RagdollGame.cpp
// reads and writes the game; everything it decides is here, so ragdoll_drive_selftest can test it:
//
// - ragdoll.txt's words (off without the file; `probe` simulates and logs, writes nothing; `on`
//   writes the ragdoll's pose into the corpse's model pose at the pose hook).
// - Whether a death gets a ragdoll (the gates: the switch, the distance, the live cap, a finisher's
//   pair move, the rig).
// - The rig's tree: the job's parent table checked, each joint's owner (the nearest role at or
//   above it), and the role map checked against the tree (each body's joint under its parent's).
// - The write: for each role, the move from the clip's pose to the ragdoll's, in model space
//   (W x Old^-1 x New x W^-1, row vectors), applied to every joint the role owns. A joint above
//   the pelvis (the root) keeps the clip.
// - The clock: the world's dt (the game's time scale, Mushin's x0.10 included), none across a
//   stall (a pause, a cutscene, no focus), never a catch-up.
// - The ground: a 3x3 grid of rays as a Ground::Field, holes filled.
// - The write check: the palette's pelvis after the hook against what was written; a write that
//   does not stick gives the body back to the game.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/DeathProbe.h"  // NextWord, NumberWord
#include "game/Ragdoll.h"
#include "game/RagdollRig.h"

namespace tsv::ragdoll {

inline constexpr char kSwitchName[] = "ragdoll";
inline constexpr uint32_t kMostRigJoints = 2048;
inline constexpr int kMostLive = 6;

// --- ragdoll.txt ---------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Probe, On };
inline const char* ModeName(Mode m) {
    return m == Mode::On ? "ON (writes the corpse's pose)"
           : m == Mode::Probe ? "PROBE (simulates and logs, writes nothing)"
                              : "off";
}

// ragdoll.txt: "probe" (the default with the file), "on", "off"; "max 4" (live ragdolls, 1-6),
// "range 30" (m), "blend 150" (ms from the clip to the ragdoll), "gravity 9.81" (m/s2),
// "substeps 8", "stall 250" (ms without a job that counts as a stall: no step across it),
// "hit 1" (the killing blow's impulse, x), "quiet" (no per-ragdoll 1 s lines), "live" (a hard
// head punch ragdolls a living enemy for a moment, LiveRagdoll.h), "live_hold 0.45" (s).
struct Switch {
    Mode mode = Mode::Off;
    int most = 4;
    float range = 3000.0f;  // cm
    float blendMs = 150.0f;
    float gravity = 9.81f;
    int substeps = 8;
    float stall = 0.25f;  // s
    float hit = 1.0f;
    bool quiet = false;
    // `live`: a hard head punch (HeadKnock.h Knock) ragdolls a LIVING enemy for a moment over the
    // game's own Stun reaction, then gives him back to it (LiveRagdoll.h, docs/LIVE-RAGDOLL.md).
    bool live = false;
    float liveHold = 0.45f;  // s at full weight (`live_hold`)
    bool operator==(const Switch&) const = default;
};

inline Switch ParseSwitch(bool exists, const std::string& text) {
    Switch s;
    if (!exists) return s;
    s.mode = Mode::Probe;
    size_t at = 0;
    std::string word, value;
    while (deathprobe::NextWord(text, &at, &word)) {
        float v = 0.0f;
        const auto number = [&](float lo, float hi) {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, lo, hi, &v)) return true;
            at = back;
            return false;
        };
        if (word == "off") s.mode = Mode::Off;
        else if (word == "on") s.mode = Mode::On;
        else if (word == "probe") s.mode = Mode::Probe;
        else if (word == "quiet") s.quiet = true;
        else if (word == "max" && number(1.0f, static_cast<float>(kMostLive))) s.most = static_cast<int>(v);
        else if (word == "range" && number(1.0f, 100.0f)) s.range = v * 100.0f;
        else if (word == "blend" && number(0.0f, 2000.0f)) s.blendMs = v;
        else if (word == "gravity" && number(1.0f, 30.0f)) s.gravity = v;
        else if (word == "substeps" && number(1.0f, 16.0f)) s.substeps = static_cast<int>(v);
        else if (word == "stall" && number(50.0f, 2000.0f)) s.stall = v / 1000.0f;
        else if (word == "hit" && number(0.0f, 4.0f)) s.hit = v;
        else if (word == "live") s.live = true;
        else if (word == "live_hold" && number(0.0f, 3.0f)) s.liveHold = v;
    }
    return s;
}

inline int DescribeSwitch(const Switch& s, char* out, size_t size) {
    if (s.mode == Mode::Off) return std::snprintf(out, size, "off");
    return std::snprintf(out, size,
                         "%s: deaths within %.0f m, at most %d at once, blend %.0f ms, gravity %.2f "
                         "m/s2, %d substeps, a stall after %.0f ms, the blow x%.2f%s%s",
                         ModeName(s.mode), s.range / 100.0f, s.most, s.blendMs, s.gravity, s.substeps,
                         s.stall * 1000.0f, s.hit, s.quiet ? ", quiet" : "",
                         s.live ? "; LIVE: a hard head punch ragdolls a living enemy for a moment" : "");
}

// The solver's tuning from the switch.
inline Config ConfigOf(const Switch& s) {
    Config c;
    c.substeps = s.substeps;
    c.gravity = V3(0.0f, 0.0f, -s.gravity);
    return c;
}

// --- Whether a death gets a ragdoll ------------------------------------------------------------------

enum class Skip : uint8_t { None, Off, NotDead, Far, Full, Finisher, Ally, NoRig, NoJin };
inline const char* SkipName(Skip s) {
    switch (s) {
        case Skip::None: return "taken";
        case Skip::Off: return "ragdoll.txt is off";
        case Skip::NotDead: return "downed, not dead (no killing hit of the mod's)";
        case Skip::Far: return "too far";
        case Skip::Full: return "the live ragdolls are at the cap";
        case Skip::Finisher: return "a finisher's pair move has him";
        case Skip::Ally: return "an ally or an animal";
        case Skip::NoRig: return "his rig is not mapped";
        case Skip::NoJin: return "Jin's rig is not known (the role hashes)";
    }
    return "?";
}

struct Death {
    int from = -1, to = -1;   // life states (0 alive, 2 downed or dying, 3 dead)
    bool modKill = false;     // a killing hit of the mod's on him in the last 300 ms
    float distance = 0.0f;    // cm from Jin (NAN: not known)
    int live = 0;             // ragdolls running now
    bool finisher = false;    // a finisher or a pair move has him
    bool allyOrAnimal = false;
};
inline Skip Judge(const Switch& s, const Death& d) {
    if (s.mode == Mode::Off) return Skip::Off;
    if (d.allyOrAnimal) return Skip::Ally;
    if (!(d.to == 3 || (d.to == 2 && d.modKill)) || d.from < 0 || d.from >= 2) return Skip::NotDead;
    if (std::isfinite(d.distance) && d.distance > s.range) return Skip::Far;
    if (d.finisher) return Skip::Finisher;
    if (d.live >= s.most) return Skip::Full;
    return Skip::None;
}

// --- The rig's tree -----------------------------------------------------------------------------------

// The job's parent table: entry 0 a root (-1 or 0), every other entry -1 (a root, at most 8) or a
// joint before it. Strict order lets one pass find each joint's owner.
inline bool ParentsValid(const int32_t* parents, uint32_t count) {
    if (!parents || count < 2 || count > kMostRigJoints) return false;
    if (parents[0] != -1 && parents[0] != 0) return false;
    int roots = 1;
    for (uint32_t j = 1; j < count; ++j) {
        const int32_t p = parents[j];
        if (p == -1) {
            if (++roots > 8) return false;
            continue;
        }
        if (p < 0 || static_cast<uint32_t>(p) >= j) return false;
    }
    return true;
}

// A parent table read from the game as raw bytes: int32 entries when they make a tree in order,
// else int16 ones (`bytes` may hold only count * 2). The width (32 or 16), or 0 when neither is a
// tree. The probe of 2026-12-08: the job's [job+0xB0] table had 4 entries on every 653-joint
// enemy (it is a rope's), so RagdollGame.cpp also looks in the rig's header (RIG_PARENTS).
inline int ParentsFrom(const void* raw, size_t bytes, uint32_t count, int32_t* out) {
    if (!raw || !out || count < 2 || count > kMostRigJoints) return 0;
    if (bytes >= static_cast<size_t>(count) * 4) {
        std::memcpy(out, raw, static_cast<size_t>(count) * 4);
        if (ParentsValid(out, count)) return 32;
    }
    if (bytes >= static_cast<size_t>(count) * 2) {
        const auto* narrow = static_cast<const int16_t*>(raw);
        for (uint32_t j = 0; j < count; ++j) {
            int16_t v;
            std::memcpy(&v, narrow + j, sizeof(v));
            out[j] = v;
        }
        if (ParentsValid(out, count)) return 16;
    }
    return 0;
}

// `a` is `b` or above it.
inline bool Above(const int32_t* parents, uint32_t count, int a, int b) {
    for (int j = b, guard = 0; j >= 0 && static_cast<uint32_t>(j) < count && guard < 4096; ++guard) {
        if (j == a) return true;
        const int p = parents[j];
        if (p == j) return false;
        j = p;
    }
    return false;
}

// Each joint's owner: the role whose joint is the nearest at or above it, or -1 (the root and what
// is above the pelvis). False when the tree does not fit the roles: each body's joint must be under
// its parent body's, and each carried role (the skull, the hands, the feet) under its body's joint.
inline bool Owners(const int32_t* parents, uint32_t count, const RigMap& rig, int8_t* owner) {
    if (!owner || !ParentsValid(parents, count) || rig.joints != count || !Complete(rig)) return false;
    int8_t roleAt[kMostRigJoints];
    for (uint32_t j = 0; j < count; ++j) roleAt[j] = -1;
    for (int r = 0; r < kRoles; ++r) {
        const int j = rig.role[r];
        if (j < 0) continue;
        if (roleAt[j] >= 0) return false;  // two roles on one joint
        roleAt[j] = static_cast<int8_t>(r);
    }
    for (int i = 1; i < kBodies; ++i) {
        const int parentJoint = rig.role[kBodyDefs[kBodyDefs[i].parent].joint];
        const int joint = rig.role[kBodyDefs[i].joint];
        if (!Above(parents, count, parentJoint, joint) || parentJoint == joint) return false;
    }
    for (int c = 0; c < kCarriedCount; ++c) {
        const int bodyJoint = rig.role[kBodyDefs[kCarried[c].body].joint];
        const int carried = rig.role[kCarried[c].role];
        if (!Above(parents, count, bodyJoint, carried) || bodyJoint == carried) return false;
    }
    for (uint32_t j = 0; j < count; ++j) {
        if (roleAt[j] >= 0) owner[j] = roleAt[j];
        else owner[j] = parents[j] >= 0 ? owner[parents[j]] : static_cast<int8_t>(-1);
    }
    return true;
}

// --- Matrices (row-major 4x4, row vectors: rows X, Y, Z, place) ----------------------------------------

inline void BoneToRows(const Bone& b, float toUnits, float m[16]) {
    const Vec3 X = Rotate(b.q, V3(1, 0, 0)), Y = Rotate(b.q, V3(0, 1, 0)), Z = Rotate(b.q, V3(0, 0, 1));
    const float r[16] = {X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0,
                         b.p.x * toUnits, b.p.y * toUnits, b.p.z * toUnits, 1};
    for (int i = 0; i < 16; ++i) m[i] = r[i];
}

// The inverse of an affine row-major 4x4 (any 3x3 part with a determinant). False when flat.
inline bool InverseAffine(const float m[16], float out[16]) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const float det = a * A + b * B + c * C;
    if (!(std::fabs(det) > 1e-12f) || !std::isfinite(det)) return false;
    const float k = 1.0f / det;
    float r[16] = {A * k, -(b * i - c * h) * k, (b * f - c * e) * k, 0,
                   B * k, (a * i - c * g) * k, -(a * f - c * d) * k, 0,
                   C * k, -(a * h - b * g) * k, (a * e - b * d) * k, 0,
                   0, 0, 0, 1};
    const float tx = m[12], ty = m[13], tz = m[14];
    r[12] = -(tx * r[0] + ty * r[4] + tz * r[8]);
    r[13] = -(tx * r[1] + ty * r[5] + tz * r[9]);
    r[14] = -(tx * r[2] + ty * r[6] + tz * r[10]);
    for (int n = 0; n < 16; ++n) {
        if (!std::isfinite(r[n])) return false;
        out[n] = r[n];
    }
    return true;
}

inline bool IdentityRows(const float m[16], float tolerance) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (std::fabs(m[r * 4 + c] - (r == c ? 1.0f : 0.0f)) > tolerance) return false;
        }
    }
    return true;
}

// Each role's move in model space (the game's units), from `before` to `after` (world poses in
// metres; `toMetres` 0.01): delta = W x Old^-1 x New x W^-1. `have` gets a bit per role moved.
inline bool RoleDeltas(const Pose& before, const Pose& after, const float world[16], float toMetres,
                       float out[kRoles][16], uint32_t* have) {
    *have = 0;
    float worldInv[16];
    if (!(toMetres > 0.0f) || !InverseAffine(world, worldInv)) return false;
    const float units = 1.0f / toMetres;
    for (int r = 0; r < kRoles; ++r) {
        if (!((before.valid >> r) & 1u) || !((after.valid >> r) & 1u)) continue;
        float o[16], oInv[16], n[16], t1[16], t2[16], t3[16];
        BoneToRows(before.bone[r], units, o);
        BoneToRows(after.bone[r], units, n);
        if (!InverseAffine(o, oInv)) return false;
        MulRows(world, oInv, t1);
        MulRows(t1, n, t2);
        MulRows(t2, worldInv, t3);
        for (int i = 0; i < 16; ++i) {
            if (!std::isfinite(t3[i])) return false;
            out[r][i] = t3[i];
        }
        *have |= 1u << r;
    }
    return true;
}

// joints[j] = joints[j] x delta[owner[j]] for every owned joint whose owner moved. Returns how many.
inline int ApplyDeltas(float* joints, uint32_t count, const int8_t* owner, const float deltas[kRoles][16],
                       uint32_t have) {
    int n = 0;
    for (uint32_t j = 0; j < count; ++j) {
        const int r = owner[j];
        if (r < 0 || r >= kRoles || !((have >> r) & 1u)) continue;
        float* m = joints + static_cast<size_t>(j) * 16;
        float out[16];
        MulRows(m, deltas[r], out);
        for (int i = 0; i < 16; ++i) m[i] = out[i];
        ++n;
    }
    return n;
}

// Every joint finite and within `most` of `centre` (model space, the game's units).
inline bool SaneJoints(const float* joints, uint32_t count, const float centre[3], float most) {
    for (uint32_t j = 0; j < count; ++j) {
        const float* m = joints + static_cast<size_t>(j) * 16;
        for (int i = 0; i < 16; ++i) {
            if (!std::isfinite(m[i])) return false;
        }
        const float dx = m[12] - centre[0], dy = m[13] - centre[1], dz = m[14] - centre[2];
        if (dx * dx + dy * dy + dz * dz > most * most) return false;
    }
    return true;
}

// --- The world's clock ------------------------------------------------------------------------------

// From one pose job of the corpse to the next: the world's dt. Nothing across a stall (no job for
// `stall` s of wall time: a pause, a cutscene, the headset without focus) and nothing while the
// game's time scale is 0 (a menu) or unknown.
class Clock {
public:
    float Next(double wallNow, float timeScale, float stall) {
        const double last = last_;
        last_ = wallNow;
        if (last < 0.0) return 0.0f;
        const double gap = wallNow - last;
        if (!(gap > 0.0) || gap > stall) {
            ++stalls_;
            return 0.0f;
        }
        if (!std::isfinite(timeScale) || timeScale <= 0.0f) return 0.0f;
        const float scale = timeScale > 2.0f ? 2.0f : timeScale;
        return static_cast<float>(gap) * scale;
    }
    int stalls() const { return stalls_; }

private:
    double last_ = -1.0;
    int stalls_ = 0;
};

// --- The ground ---------------------------------------------------------------------------------------

// A 3x3 grid of ray hits around (cx, cy), `spacing` apart (cm; NAN where a ray met nothing), as a
// Field in metres. Holes take the middle of the hits; false when fewer than 3 hit.
inline bool FieldFromRays(const float heights[9], float cx, float cy, float spacing, float toMetres,
                          Ground* out) {
    float sorted[9];
    int n = 0;
    for (int i = 0; i < 9; ++i) {
        if (std::isfinite(heights[i])) sorted[n++] = heights[i];
    }
    if (n < 3 || !(spacing > 0.0f) || !(toMetres > 0.0f)) return false;
    for (int i = 1; i < n; ++i) {
        for (int j = i; j > 0 && sorted[j] < sorted[j - 1]; --j) {
            const float t = sorted[j];
            sorted[j] = sorted[j - 1];
            sorted[j - 1] = t;
        }
    }
    const float middle = sorted[n / 2];
    Ground g;
    g.kind = Ground::Kind::Field;
    g.nx = g.ny = 3;
    g.cell = spacing * toMetres;
    g.originX = (cx - spacing) * toMetres;
    g.originY = (cy - spacing) * toMetres;
    for (int i = 0; i < 9; ++i) g.height[i] = (std::isfinite(heights[i]) ? heights[i] : middle) * toMetres;
    *out = g;
    return true;
}

// --- Does the write stick? ----------------------------------------------------------------------------

// The camera update compares the palette's pelvis with the pelvis written at the hook (cm apart).
// After `kStickChecks` checks: stuck when most of them matched; otherwise the write is undone
// somewhere after the hook, and the body goes back to the game.
class StickCheck {
public:
    static constexpr int kStickChecks = 10;
    static constexpr float kStickCm = 3.0f;
    // A check; returns false once the write is known NOT to stick.
    bool Add(float apartCm) {
        if (!std::isfinite(apartCm)) return Ok();
        ++checks_;
        if (apartCm <= kStickCm) ++matched_;
        if (apartCm > most_) most_ = apartCm;
        return Ok();
    }
    bool Ok() const { return checks_ < kStickChecks || matched_ * 2 > checks_; }
    bool Known() const { return checks_ >= kStickChecks; }
    int checks() const { return checks_; }
    int matched() const { return matched_; }
    float most() const { return most_; }

private:
    int checks_ = 0, matched_ = 0;
    float most_ = 0.0f;
};

// --- The killing blow -----------------------------------------------------------------------------------

// The mod's killing hit (dismember::Blow's units: cm and cm/s) as the solver's: m and m/s.
struct Blow {
    bool known = false;
    Vec3 at, velocity;  // m, m/s
    float power = 1.0f;
};
inline Blow BlowFrom(const float atCm[3], const float moveCmS[3], float power, float scale) {
    Blow b;
    const Vec3 at = V3(atCm[0], atCm[1], atCm[2]) * 0.01f;
    const Vec3 v = V3(moveCmS[0], moveCmS[1], moveCmS[2]) * 0.01f;
    if (!Finite(at) || !Finite(v) || !std::isfinite(power) || !std::isfinite(scale)) return b;
    b.known = true;
    b.at = at;
    b.velocity = v;
    b.power = (power > 0.0f ? power : 1.0f) * scale;
    return b;
}

// --- The local frame ----------------------------------------------------------------------------------

// The probe of 2026-12-08 (four corpses, 817 lines): no simulated body ever slept, each wandered
// 80 to 270 m in 4 minutes and one rose 7 m. The solver works in float metres, and the bodies were
// near (-586, -5971, 28) m: a float's step there is 0.49 mm, while gravity moves a body 0.02 mm in
// one substep (8 substeps at 80 Hz). The velocities, (x - xPrev) / h, came out in steps of
// 0.35 m/s: noise that never settles. So the ragdoll is simulated around an anchor (the clip's
// pelvis at the start, in whole metres), and only its input and output are moved.
inline Vec3 AnchorOf(const Pose& p) {
    const Vec3 c = p.bone[kPelvis].p;
    if (!Finite(c)) return Vec3{};
    return V3(std::round(c.x), std::round(c.y), std::round(c.z));
}
inline void ShiftPose(Pose* p, Vec3 by) {
    for (int r = 0; r < kRoles; ++r) {
        if ((p->valid >> r) & 1u) p->bone[r].p = p->bone[r].p + by;
    }
}
// False for a callback ground (it cannot be moved): the caller keeps it world-placed.
inline bool ShiftGround(Ground* g, Vec3 by) {
    switch (g->kind) {
        case Ground::Kind::Plane: g->point = g->point + by; return true;
        case Ground::Kind::Field:
            g->originX += by.x;
            g->originY += by.y;
            for (int i = 0; i < g->nx * g->ny && i < Ground::kMost * Ground::kMost; ++i) g->height[i] += by.z;
            return true;
        case Ground::Kind::None: return true;
        default: return false;
    }
}

}  // namespace tsv::ragdoll
