#pragma once

// Hit reactions, stage 1: a punched enemy's head kicks back with the blow (docs/HIT-REACTIONS.md,
// 2026-12-11). Pure: no game memory, no Windows; HitReactGame.cpp does the reading and writing.
//
// The owner: "If I punch a enemy in the face, their head should kick back from the force ...
// This is meant to be subtle and help connect the player and the enemy more intimately."
//
// The technique (HIT-REACTIONS.md 1a): an additive spring-damper turn of the struck chain, added
// to the enemy's freshly animated model pose at the pose hook (+0xB2E6AC, OnModelPoseDone), before
// skinning. The pose there is absolute model space, so each pivot's turn moves its joint and every
// joint below it (headfollow::TurnJoints). The game rewrites the buffer every job, so the turn is
// added fresh each job from the reaction's age on the world clock: nothing accumulates, two jobs
// at the same age (both eyes) give the same pose, slow motion stretches it and a pause holds it.
//
// Stage 1's chain is the head block only, on Jin's joint names: the skull (Jin's 17, turning
// 17..493) and the neck's base (Jin's 12, turning 12..493). The chest (10, whose block takes the
// arms) waits for stage 2 and its own block check.
//
// hit_react.txt (no file: probe):
//   off | probe | on      probe computes and logs everything and writes nothing; on writes
//   head <deg>            the skull's turn at strength 1 (12)
//   max <deg>             the most a single reaction turns the skull (18)
//   knee <cm/s>           the fist speed where strength reaches 1 (500)
//   hz <f>                the spring's frequency (3.0)
// The give (BoneGive.h, 2026-12-17: the struck bone is pushed along the blow, on every rig; a head
// it takes is not stage 1's):
//   push <cm>             how far the struck point goes at strength 1 and power x1 (10; 0: no give)
//   push_max <cm>         the most one blow pushes it (16)
//   back <s>              how long it takes to come back (0.35)
//   brute <x>             how many times a normal enemy's weight a brute has (1.7: he gives less)
//   guard <share>         of the push for a blow his guard stopped, in the arm that holds it (0.9)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/DeathProbe.h"   // NextWord, NumberWord
#include "game/HeadFollow.h"   // TurnJoints, FromAxisAngle, Cross, Dot, Normalize

namespace tsv::hitreact {

inline constexpr const char* kSwitchName = "hit react";
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDegree = kPi / 180.0f;

// --- Jin's head block (docs/BONE-MAP.md, CameraProbe.cpp kSkullJoint / kLastHeadJoint) ---------
inline constexpr int kJinNeck = 12;      // the neck's base: the block's first joint
inline constexpr int kJinSkull = 17;     // the skull: the head's pivot
inline constexpr int kJinLastHead = 493;  // the head block's last joint (face, hair, mask, helmet)
inline constexpr int kJinBlock = kJinLastHead - kJinNeck + 1;  // 482
inline constexpr int kJinJoints = 655;
inline constexpr int kMostBlock = 640;   // a block bigger than this is refused (buffer size)

inline constexpr int kJinBody = kJinJoints - kJinBlock;  // 173: Jin's joints outside his head block
// The block's size: at least 90% of Jin's 482, at most 125% (an enemy's own helmet, mask, hair and
// beard joints sit in his head block: the 656-joint rig's is 523, 41 more than Jin's).
inline constexpr float kSizeTolerance = 0.10f;
inline constexpr float kSizeMore = 0.25f;
// At least 85% of Jin's head joints by name in his block (the 656-joint rig holds 455 of 482, 94%).
// The share of HIS block's names that are Jin's is NOT a check: his own head joints lower it (87% on
// the 656-joint rig, which the old 90% rule refused, 2026-12-11).
inline constexpr float kNamesCovered = 0.85f;
inline constexpr float kNearSkullCm = 40.0f;    // every block joint this close to his skull
inline constexpr float kMostMoveCm = 40.0f;     // a written joint at most this far from the game's
inline constexpr int kMostImpulses = 3;         // stacked reactions on one head
inline constexpr float kStackCap = 1.3f;        // their sum at most 1.3 x max
inline constexpr int kLinks = 2;                // skull, neck

// --- The switch -----------------------------------------------------------------------------------

enum class Mode : uint8_t { Off, Probe, On };

inline const char* ModeName(Mode m) {
    return m == Mode::On ? "on" : m == Mode::Probe ? "probe" : "off";
}

struct Settings {
    Mode mode = Mode::Probe;  // no file: probe (logs only) until verified in the headset
    float floor = 150.0f;     // cm/s: slower does nothing (a tap)
    float knee = 500.0f;      // cm/s: strength 1
    float head = 12.0f;       // deg at the skull at strength 1
    float most = 18.0f;       // deg: one reaction's cap at the skull
    float hz = 3.0f;
    float zeta = 0.55f;
    float falloff = 0.35f;    // each link up the chain gets this share of the one below
    // The give (BoneGive.h). The push is the player's own hand's at a stop (Recoil.h: 10.8 cm in bout 370).
    float push = 10.0f;      // cm at the struck point at strength 1, power x1
    float pushMost = 16.0f;  // cm: one blow's cap
    float back = 0.35f;      // s until it is back
    float brute = 1.7f;      // a brute's weight, of a normal enemy's
    float guard = 0.9f;      // of the push, for a blow his guard stopped
    bool operator==(const Settings&) const = default;
};

inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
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
        else if (word == "probe") s.mode = Mode::Probe;
        else if (word == "on") s.mode = Mode::On;
        else if (word == "head" && number(0.0f, 30.0f)) s.head = v;
        else if (word == "max" && number(0.0f, 30.0f)) s.most = v;
        else if (word == "knee" && number(200.0f, 3000.0f)) s.knee = v;
        else if (word == "hz" && number(1.0f, 8.0f)) s.hz = v;
        else if (word == "push" && number(0.0f, 60.0f)) s.push = v;
        else if (word == "push_max" && number(0.0f, 60.0f)) s.pushMost = v;
        else if (word == "back" && number(0.15f, 1.5f)) s.back = v;
        else if (word == "brute" && number(0.5f, 5.0f)) s.brute = v;
        else if (word == "guard" && number(0.0f, 2.0f)) s.guard = v;
    }
    return s;
}

inline int Describe(const Settings& s, char* out, size_t size) {
    if (s.mode == Mode::Off) return std::snprintf(out, size, "off");
    return std::snprintf(out, size,
                         "%s: a punched head turns %.0f deg at strength 1 (at most %.0f), nothing under %.0f "
                         "cm/s, strength 1 at %.0f cm/s, %.1f Hz; the struck bone is pushed %.0f cm at strength 1 "
                         "(at most %.0f), back in %.2f s, a brute x%.1f as heavy, through a guard x%.2f%s",
                         ModeName(s.mode), s.head, s.most, s.floor, s.knee, s.hz, s.push, s.pushMost, s.back,
                         s.brute, s.guard,
                         s.mode == Mode::Probe ? "; nothing written (logs only)" : "; WRITES the pose");
}

// --- Strength -------------------------------------------------------------------------------------

// The fist's (or blade's) speed as a strength, with a soft knee: 0 under `floor`, rising to 1 at
// `knee`, then easing toward 1.5 and never past it.
inline float Strength(float speed, float floor, float knee) {
    if (!std::isfinite(speed) || speed < floor || !(knee > floor)) return 0.0f;
    if (speed <= knee) return (speed - floor) / (knee - floor);
    return 1.0f + 0.5f * (1.0f - std::exp(-(speed - knee) / 600.0f));
}

// How stiff a kind of enemy is (HIT-REACTIONS.md 2): higher turns less. `rank` 0 normal,
// 1 elite, 2 boss (EliteBoss.h Rank). `brute`: a brute's, the heavy shield bearer's too.
inline float SizeFor(const char* archetype, int rank, float brute = 2.2f) {
    if (rank >= 2) return 2.5f;
    if (rank == 1) return 1.5f;
    const std::string name = archetype ? archetype : "";
    if (name.find("Brute") != std::string::npos || name.find("HeavyShield") != std::string::npos) return brute;
    if (name.find("Shieldman") != std::string::npos || name.find("Samurai") != std::string::npos ||
        name.find("DualSword") != std::string::npos) {
        return 1.2f;
    }
    return 1.0f;
}

// Each link's peak angle (radians): link 0 the skull, link 1 the neck's base.
inline float PeakAt(const Settings& s, float strength, float size, int link) {
    if (!(strength > 0.0f) || !(size > 0.0f)) return 0.0f;
    const float deg = strength * s.head * std::pow(s.falloff, static_cast<float>(link)) / size;
    return std::clamp(deg, 0.0f, s.most) * kDegree;
}

// --- The spring -----------------------------------------------------------------------------------

// The shape of an impulse on an underdamped spring, peak 1: 0 at the start (no pop), the peak a
// little before a quarter period, one small overshoot back. A fade over the last part (from 0.9
// to 1.35 periods) brings it to exactly 0, so a reaction ends at 1.35 / hz world seconds (0.45 s
// at 3 Hz) whatever its size.
inline float SpringAt(float t, float hz, float zeta) {
    if (!(t > 0.0f) || !(hz > 0.0f) || !(zeta > 0.0f) || !(zeta < 1.0f)) return 0.0f;
    const float wn = 2.0f * kPi * hz;
    const float wd = wn * std::sqrt(1.0f - zeta * zeta);
    const float tPeak = std::atan(std::sqrt(1.0f - zeta * zeta) / zeta) / wd;
    const float gMax = std::exp(-zeta * wn * tPeak) * std::sin(wd * tPeak);
    const float end = 1.35f / hz, fadeFrom = 0.9f / hz;
    if (t >= end) return 0.0f;
    float g = std::exp(-zeta * wn * t) * std::sin(wd * t) / gMax;
    if (t > fadeFrom) {
        const float u = (t - fadeFrom) / (end - fadeFrom);
        g *= 0.5f * (1.0f + std::cos(u * kPi));
    }
    return g;
}
inline float SpringEnd(float hz) { return hz > 0.0f ? 1.35f / hz : 0.0f; }

// --- Frames ---------------------------------------------------------------------------------------

// A world point into the job's model space (the inverse of DeathProbe.h ModelToWorld: rows X, Y,
// Z, place; the rows orthogonal, any scale). False when the matrix is degenerate.
inline bool WorldToModel(const float world[16], const float p[3], float out[3], bool point = true) {
    const float d[3] = {p[0] - (point ? world[12] : 0.0f), p[1] - (point ? world[13] : 0.0f),
                        p[2] - (point ? world[14] : 0.0f)};
    for (int i = 0; i < 3; ++i) {
        const float* r = world + i * 4;
        const float len2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
        if (!(len2 > 1.0e-8f) || !std::isfinite(len2)) return false;
        out[i] = (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / len2;
    }
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// --- One reaction ---------------------------------------------------------------------------------

// One punch on the head: its turn axis and peak per link (model space), and its age on the world
// clock. The axis is (at - pivot) x way: the skull turns back and away from the fist.
struct Impulse {
    bool used = false;
    bool aimed = false;      // the axes are known (the first job after it, in his model space)
    float atWorld[3] = {};   // where the fist met him, world cm
    float wayWorld[3] = {};  // the fist's way, world, unit
    float axis[kLinks][3] = {};
    bool hasAxis[kLinks] = {};
    float peak[kLinks] = {};  // radians
    float age = 0.0f;         // world seconds
};

// The axes of an impulse at `at` (model cm) along `way` (model, unit) about each pivot (model cm).
inline void Aim(Impulse* imp, const float at[3], const float way[3], const float pivots[kLinks][3]) {
    for (int l = 0; l < kLinks; ++l) {
        const float arm[3] = {at[0] - pivots[l][0], at[1] - pivots[l][1], at[2] - pivots[l][2]};
        float axis[3];
        headfollow::Cross(arm, way, axis);
        // A push straight through the pivot turns nothing about it.
        imp->hasAxis[l] = headfollow::Dot(axis, axis) > 1.0e-4f && headfollow::Normalize(axis);
        for (int k = 0; k < 3; ++k) imp->axis[l][k] = imp->hasAxis[l] ? axis[k] : 0.0f;
    }
    imp->aimed = true;
}

// The turns at this moment of every impulse on one head, summed as rotation vectors (they are a
// few degrees: the sum is the composed turn to well under a tenth of a degree) and capped at
// kStackCap x max. `angle` gets each link's angle (radians); false when nothing turns.
inline bool Turns(const Impulse* imps, int n, const Settings& s, float delta[kLinks][9], float angle[kLinks]) {
    bool any = false;
    const float cap = kStackCap * s.most * kDegree;
    for (int l = 0; l < kLinks; ++l) {
        float v[3] = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < n; ++i) {
            const Impulse& m = imps[i];
            if (!m.used || !m.aimed || !m.hasAxis[l]) continue;
            const float a = m.peak[l] * SpringAt(m.age, s.hz, s.zeta);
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

// The impulse's time is over (it is back at exactly 0).
inline bool Over(const Impulse& m, const Settings& s) { return !m.used || m.age >= SpringEnd(s.hz); }

// --- The head block -------------------------------------------------------------------------------

enum class BlockWhy : uint8_t { Ok, NoNeck, NoSkull, NoLast, Order, Size, Names, Body };

struct Block {
    BlockWhy why = BlockWhy::NoNeck;
    int first = -1, skull = -1, last = -1;  // his joints named as Jin's 12, 17 and 493
    int size = 0;
    float shared = 0.0f;   // of his block's names, the share in Jin's block (logged, not checked)
    float covered = 0.0f;  // of Jin's block's names, the share in his block
    int own = 0;           // his block's names that are none of Jin's (his own head joints)
    int body = 0;          // his block's names that are Jin's body joints (outside Jin's head block)
    bool ok() const { return why == BlockWhy::Ok; }
};

inline const char* BlockWhyName(BlockWhy w) {
    switch (w) {
        case BlockWhy::Ok: return "the head block passes";
        case BlockWhy::NoNeck: return "his rig has no neck by name";
        case BlockWhy::NoSkull: return "his rig has no skull by name";
        case BlockWhy::NoLast: return "his rig has no last head joint by name";
        case BlockWhy::Order: return "the neck, skull and last head joint are out of order";
        case BlockWhy::Size: return "the head block's size is not a head's";
        case BlockWhy::Names: return "the head block holds too few of Jin's head joints";
        case BlockWhy::Body: return "the head block holds a body joint of Jin's (not a head's)";
    }
    return "?";
}

inline int IndexOf(const uint64_t* hashes, int count, uint64_t h) {
    if (!h) return -1;
    for (int i = 0; i < count; ++i) {
        if (hashes[i] == h) return i;
    }
    return -1;
}

// The by-name block check (HIT-REACTIONS.md 4, stage 1): his joints named as Jin's 12, 17 and 493
// bound a block (in that order) of 90% to 125% of Jin's 482 joints that holds at least 85% of Jin's
// head joints by name and NONE of Jin's body joints (`jinBody`: Jin's hashes outside 12..493, sorted):
// a wrong or shifted range takes in a body joint or misses the head's. His own joints (names Jin has
// nowhere: a helmet, a beard) are allowed: enemy rigs are not Jin's. They are guarded by the distance
// check (every joint near his skull, NearSkull at the first job) and by ApplyTurns. `jinBlock`: Jin's
// hashes 12..493, sorted.
inline Block CheckBlock(const uint64_t* hashes, int count, const uint64_t* jinBlock, int jinBlockSize,
                        const uint64_t* jinBody, int jinBodySize, uint64_t neck, uint64_t skull, uint64_t last) {
    Block b;
    b.first = IndexOf(hashes, count, neck);
    b.skull = IndexOf(hashes, count, skull);
    b.last = IndexOf(hashes, count, last);
    if (b.first < 0) { b.why = BlockWhy::NoNeck; return b; }
    if (b.skull < 0) { b.why = BlockWhy::NoSkull; return b; }
    if (b.last < 0) { b.why = BlockWhy::NoLast; return b; }
    if (!(b.first < b.skull && b.skull < b.last)) { b.why = BlockWhy::Order; return b; }
    b.size = b.last - b.first + 1;
    int shared = 0;
    for (int i = b.first; i <= b.last; ++i) {
        if (std::binary_search(jinBlock, jinBlock + jinBlockSize, hashes[i])) {
            ++shared;
        } else if (jinBody && std::binary_search(jinBody, jinBody + jinBodySize, hashes[i])) {
            ++b.body;
        } else {
            ++b.own;
        }
    }
    b.shared = static_cast<float>(shared) / static_cast<float>(b.size);
    b.covered = jinBlockSize > 0 ? static_cast<float>(shared) / static_cast<float>(jinBlockSize) : 0.0f;
    const float lo = kJinBlock * (1.0f - kSizeTolerance), hi = kJinBlock * (1.0f + kSizeMore);
    if (b.size < lo || b.size > hi || b.size > kMostBlock) { b.why = BlockWhy::Size; return b; }
    if (b.body > 0) { b.why = BlockWhy::Body; return b; }
    if (b.covered < kNamesCovered) { b.why = BlockWhy::Names; return b; }
    b.why = BlockWhy::Ok;
    return b;
}

// The farthest joint of a block (`n` matrices, 16 floats each) from its skull (`skull`, an index
// into the block), cm; and which. NaN when a place is not finite.
inline float FarthestFromSkull(const float* block, int n, int skull, int* which) {
    const float* s = block + static_cast<size_t>(skull) * 16 + 12;
    float most = 0.0f;
    *which = -1;
    for (int i = 0; i < n; ++i) {
        const float* p = block + static_cast<size_t>(i) * 16 + 12;
        const float d[3] = {p[0] - s[0], p[1] - s[1], p[2] - s[2]};
        const float cm = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!std::isfinite(cm)) {
            *which = i;
            return NAN;
        }
        if (cm > most) {
            most = cm;
            *which = i;
        }
    }
    return most;
}

// --- The write ------------------------------------------------------------------------------------

// Turns a copy of the head block (`n` matrices from his joint `first`; the skull `skull - first`
// in it): the skull's turn first about the skull (its subtree), then the neck's about the neck's
// base (the whole block), so the skull's turn rides on the neck's as a child's on its parent's.
// `pivots` must be the block's own places before the turn (model cm). Then the guard: every
// value finite and every joint within kMostMoveCm of where the game put it (`game`, the same
// block untouched). False: the copy must not be written.
inline bool ApplyTurns(float* block, const float* game, int n, int skull, const float delta[kLinks][9],
                       const float pivots[kLinks][3]) {
    if (n <= 0 || skull <= 0 || skull >= n) return false;
    headfollow::TurnJoints(block, static_cast<uint32_t>(n), static_cast<uint32_t>(skull),
                           static_cast<uint32_t>(n - 1), pivots[0], delta[0]);
    headfollow::TurnJoints(block, static_cast<uint32_t>(n), 0, static_cast<uint32_t>(n - 1), pivots[1], delta[1]);
    for (int i = 0; i < n; ++i) {
        const float* m = block + static_cast<size_t>(i) * 16;
        for (int k = 0; k < 16; ++k) {
            if (!std::isfinite(m[k])) return false;
        }
        const float* g = game + static_cast<size_t>(i) * 16 + 12;
        const float d[3] = {m[12] - g[0], m[13] - g[1], m[14] - g[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > kMostMoveCm * kMostMoveCm) return false;
    }
    return true;
}

// --- Does the write stick? ------------------------------------------------------------------------

// As RagdollDrive.h StickCheck, but relative: the head moves only a few cm, under StickCheck's
// fixed 3 cm, so a write that does NOT stick would pass it. A check counts only while the written
// skull is at least kMinOffCm from the game's; it matches when the palette's skull is nearer the
// written one than half that offset. Known after kChecks counted checks.
class WriteCheck {
public:
    static constexpr int kChecks = 10;
    static constexpr float kMinOffCm = 1.0f;
    // The palette's skull (what is drawn) from the written one and from the game's own, and the
    // written one from the game's own (cm).
    void Add(float paletteToWritten, float paletteToGame, float writtenToGame) {
        if (!std::isfinite(paletteToWritten) || !std::isfinite(paletteToGame) || !std::isfinite(writtenToGame) ||
            writtenToGame < kMinOffCm || Known()) {
            return;
        }
        ++checks_;
        if (paletteToWritten < 0.5f * writtenToGame) ++matched_;
        written_ += writtenToGame;
        drawn_ += paletteToGame;
    }
    bool Known() const { return checks_ >= kChecks; }
    bool Sticks() const { return matched_ * 2 > checks_; }
    int checks() const { return checks_; }
    int matched() const { return matched_; }
    float written() const { return checks_ ? written_ / checks_ : 0.0f; }  // average cm written off the game's
    float drawn() const { return checks_ ? drawn_ / checks_ : 0.0f; }      // average cm drawn off the game's

private:
    int checks_ = 0, matched_ = 0;
    float written_ = 0.0f, drawn_ = 0.0f;
};

}  // namespace tsv::hitreact
