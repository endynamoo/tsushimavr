#pragma once

// Deaths, before a ragdoll (docs/RAGDOLL.md; research PHYSICS-RAGDOLL-RESEARCH-2026-12-06.md
// part B). The game has no ragdoll: a death is a canned animation whose last pose is bent onto
// the ground. Two switches, the pure part here (DeathProbeGame.cpp is the game's side):
//
// death_probe.txt (off without it; read only unless `write`): for each enemy within `range` who
//   dies, his life state over time, the killing hit (the mod's, or the game's), his pose job
//   (found as [person+0x278]+0x40 at the pose hook +0xB2E6AC, else by its place), its joint
//   count, key joints at `hz` for `seconds`, the death's action ids (leads), when the pose
//   stopped moving (the animation's end) and whether and how long pose jobs go on after it,
//   whether the world palette is the hook's model pose times the job's world matrix (nothing
//   bends it after the hook), and his drawn weapon's physics fields as it falls. With `write
//   20` the corpse's model pose is raised 20 cm at the hook for 1 s once it is still: on screen
//   and in the palette that shows whether writes there stick.
// death_anims.txt (on without it): the mod's killing hit carries the blade's real speed (up to
//   `cap`, not 1287 cm/s), `out` against the swing as the game's own hits do, and Jin's heavy
//   attack's reaction tag, so that the game may pick stronger, directional deaths.

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/Dismember.h"  // Matches, PatternSize, kJinJoints

namespace tsv::deathprobe {

inline constexpr char kName[] = "death";
inline constexpr char kAnimsName[] = "death anims";

// --- Fields (Nov build v1053.9.1110.1020) --------------------------------------------------------
// A person (RE-NOTES.md, GameMove.h, Dismember.h, RealHit.cpp).
inline constexpr uintptr_t kLifeState = 0x3DFC;  // int: 0 alive, 2 downed or dying, 3 dead
inline constexpr uintptr_t kHealth = 0x1974;
inline constexpr uintptr_t kPlace = 0x180;       // his feet, the world (cm)
inline constexpr uintptr_t kVelocity = 0x1E0;    // cm/s
inline constexpr uintptr_t kPalette = 0x278;     // world joints: joint i is entry i + 1 (0x40)
inline constexpr uintptr_t kDef = 0x28;
inline constexpr uintptr_t kSkeleton = 0x190;    // [def+0x190] -> [+0x18]: count +0x18
inline constexpr uintptr_t kCorpseKind = 0x3EB8; // CORPSE_KIND (research B.1; a lead)
inline constexpr uintptr_t kAction = 0x16D0;     // u32: goes up as he starts something (Jin's)
inline constexpr uintptr_t kAnimator = 0x2F8;    // +0x9EBC40 reads it
inline constexpr uintptr_t kAnimatorAction = 0x660;  // an action of his (a lead): +0xEA busy
inline constexpr uintptr_t kActionOwner = 0x38;  // in an action: the person (+0x9EF590)
inline constexpr uintptr_t kActionResource = 0x28;
inline constexpr uintptr_t kResourceId = 0x18;   // u64 (EnemyReaction.h)
inline constexpr uintptr_t kHolder = 0x9C8;      // his things: owner +0x28, list +0x40/+0x48
inline constexpr uintptr_t kHolderOwner = 0x28;
inline constexpr uintptr_t kItems = 0x40;
inline constexpr uintptr_t kItemCount = 0x48;
inline constexpr uintptr_t kDrawn = 0x2B8;
inline constexpr uintptr_t kMoveState = 0x500;   // in the holder: -1 with no move
// A loose thing (research A.2, disassembly of +0x9E4770 and +0x93F840).
inline constexpr uintptr_t kParent = 0x38;
inline constexpr uintptr_t kMatrix = 0x150;      // rows X, Y, Z, then its place
inline constexpr uintptr_t kLinear = 0x1E0;      // cm/s
inline constexpr uintptr_t kAngular = 0x1F0;     // rad/s
inline constexpr uintptr_t kGravity = 0x370;     // the ammo's (0, 0, -980); a weapon's: a lead
inline constexpr uintptr_t kMotionKind = 0x33C;  // +0x300 + 0x3C: 0 Fixed, 1 Keyframed, 2 Dynamic
inline constexpr uintptr_t kRestBits = 0x14C;    // bit 0: at rest
// The skeleton job at the pose hook +0xB2E6AC (rbx; rsi the model-space matrices).
inline constexpr uintptr_t kJobOutput = 0x98;    // == [person+0x278] + 0x40
inline constexpr uintptr_t kJobCount = 0xF8;
inline constexpr uintptr_t kPaletteFirst = 0x40;
inline constexpr uint32_t kMostJoints = 2048;

// The game's drop of a carried thing with its swing's momentum, DROP_GADGET(kind) -> (holder,
// kind): a log-only hook at its start says whether a death drops his weapon through it.
struct Piece {
    const char* name;
    uint32_t rva;
    const char* pattern;
};
inline constexpr Piece kDropGadget = {
    "DROP_GADGET", 0xB0C490,
    "40 56 57 48 81 EC D8 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00 48 8B "
    "41 40 8B FA 48 63 51 48 48 8B F1"};

struct Found {
    uint32_t dropGadget = 0;
};

// At its place, or by its pattern (`find` gives the only match's rva, or 0).
template <typename Fetch, typename Find>
Found Locate(Fetch&& fetch, Find&& find) {
    Found f;
    const size_t n = dismember::PatternSize(kDropGadget.pattern);
    if (n && dismember::Matches(fetch(kDropGadget.rva, n), kDropGadget.pattern)) {
        f.dropGadget = kDropGadget.rva;
    } else {
        f.dropGadget = find(kDropGadget.pattern);
    }
    return f;
}

// --- Key joints ------------------------------------------------------------------------------------
// On Jin's 655-joint rig (BONE-MAP.md): pelvis, abdomen, chest, skull, hands, ankles.
struct KeyJoint {
    int joint;
    const char* name;
};
inline constexpr KeyJoint kKeyJoints[] = {
    {3, "pelvis"},      {5, "abdomen"},      {10, "chest"},     {17, "head"},
    {513, "left hand"}, {561, "right hand"}, {597, "left foot"}, {618, "right foot"},
};
inline constexpr int kKeys = static_cast<int>(sizeof(kKeyJoints) / sizeof(kKeyJoints[0]));

// Key `k` on a rig of `count` joints: Jin's joints on his rig, else spread over it (the
// root first), or -1.
inline int KeyIndex(uint32_t count, int k) {
    if (k < 0 || k >= kKeys || count == 0 || count > kMostJoints) return -1;
    if (count == static_cast<uint32_t>(dismember::kJinJoints)) return kKeyJoints[k].joint;
    return static_cast<int>(static_cast<uint64_t>(k) * (count - 1) / (kKeys - 1));
}

// A model-space point through the job's world matrix (rows X, Y, Z, place).
inline void ModelToWorld(const float world[16], const float p[3], float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = p[0] * world[i] + p[1] * world[4 + i] + p[2] * world[8 + i] + world[12 + i];
    }
}

inline float Apart(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

// --- The words -----------------------------------------------------------------------------------

// The next word of `text` from `*at`, lower case, or false at the end. '#' starts a comment.
inline bool NextWord(const std::string& text, size_t* at, std::string* word) {
    size_t i = *at;
    for (;;) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        if (i < text.size() && text[i] == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
            continue;
        }
        break;
    }
    if (i >= text.size()) {
        *at = i;
        return false;
    }
    word->clear();
    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) {
        word->push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(text[i]))));
        ++i;
    }
    *at = i;
    return true;
}

inline bool NumberWord(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !std::isfinite(v) || v < lo || v > hi) {
        return false;
    }
    *out = v;
    return true;
}

// death_probe.txt: "off", "range 15" (m), "seconds 4" (the close trace), "hz 30", "watch 30"
// (s of pose-job counting after it), "max 6" (corpses traced at once), "write 20" (cm; 0 none),
// "no_csv" (no death_trace.csv).
struct Config {
    bool on = false;
    float range = 1500.0f;  // cm
    float seconds = 4.0f;
    float hz = 30.0f;
    float watch = 30.0f;
    int most = 6;
    float writeCm = 0.0f;
    bool csv = true;
    bool operator==(const Config&) const = default;
};
inline constexpr int kMostTraces = 8;

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    std::string word, value;
    while (NextWord(text, &at, &word)) {
        float v = 0.0f;
        const auto number = [&](float lo, float hi) {
            size_t back = at;
            if (NextWord(text, &at, &value) && NumberWord(value, lo, hi, &v)) return true;
            at = back;
            return false;
        };
        if (word == "off") c.on = false;
        else if (word == "on") c.on = true;
        else if (word == "no_csv") c.csv = false;
        else if (word == "range" && number(1.0f, 100.0f)) c.range = v * 100.0f;
        else if (word == "seconds" && number(0.5f, 20.0f)) c.seconds = v;
        else if (word == "hz" && number(1.0f, 120.0f)) c.hz = v;
        else if (word == "watch" && number(0.0f, 300.0f)) c.watch = v;
        else if (word == "max" && number(1.0f, static_cast<float>(kMostTraces))) c.most = static_cast<int>(v);
        else if (word == "write" && number(0.0f, 100.0f)) c.writeCm = v;
    }
    return c;
}

inline int Describe(const Config& c, char* out, size_t size) {
    if (!c.on) return std::snprintf(out, size, "the probe off");
    return std::snprintf(out, size,
                         "the probe ON: deaths within %.0f m, key joints at %.0f Hz for %.1f s, "
                         "pose jobs counted for %.0f s more, at most %d at once%s; %s",
                         c.range / 100.0f, c.hz, c.seconds, c.watch, c.most,
                         c.csv ? ", samples to death_trace.csv" : "",
                         c.writeCm > 0.0f ? "the write test ON (a still corpse raised at the hook)"
                                          : "read only");
}

// death_anims.txt: "off", "cap 3000" (cm/s; 1287 is the old cap), "out swing|normal", "tag
// heavy|light|none|<16 hex digits>".
enum class Tag : uint8_t { None, Heavy, Light, Hash };
struct Anims {
    bool on = true;
    float cap = 3000.0f;
    bool outSwing = true;
    Tag tag = Tag::Heavy;
    uint64_t hash = 0;
    bool operator==(const Anims&) const = default;
};
inline constexpr float kOldCap = 1287.0f;  // RealHit.cpp kFastest

inline bool HashWord(const std::string& word, uint64_t* out) {
    std::string w = word;
    if (w.size() > 2 && w[0] == '0' && w[1] == 'x') w = w.substr(2);
    if (w.empty() || w.size() > 16) return false;
    for (char ch : w) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
    }
    *out = std::strtoull(w.c_str(), nullptr, 16);
    return *out != 0;
}

inline Anims ParseAnims(bool exists, const std::string& text) {
    Anims a;
    if (!exists) return a;
    size_t at = 0;
    std::string word, value;
    while (NextWord(text, &at, &word)) {
        float v = 0.0f;
        if (word == "off") a.on = false;
        else if (word == "on") a.on = true;
        else if (word == "cap" || word == "out" || word == "tag") {
            const size_t back = at;
            if (!NextWord(text, &at, &value)) break;
            uint64_t h = 0;
            if (word == "cap" && NumberWord(value, 500.0f, 10000.0f, &v)) a.cap = v;
            else if (word == "out" && value == "swing") a.outSwing = true;
            else if (word == "out" && value == "normal") a.outSwing = false;
            else if (word == "tag" && value == "heavy") a.tag = Tag::Heavy;
            else if (word == "tag" && value == "light") a.tag = Tag::Light;
            else if (word == "tag" && value == "none") a.tag = Tag::None;
            else if (word == "tag" && HashWord(value, &h)) {
                a.tag = Tag::Hash;
                a.hash = h;
            } else at = back;
        }
    }
    return a;
}

inline const char* TagName(Tag t) {
    return t == Tag::Heavy ? "Jin's heavy attack's" : t == Tag::Light ? "Jin's light attack's"
         : t == Tag::Hash  ? "the given"
                           : "no";
}

inline int DescribeAnims(const Anims& a, char* out, size_t size) {
    if (!a.on) {
        return std::snprintf(out, size, "off: killing hits as before (%.0f cm/s at most, the "
                                        "ray's normal, the swing's own tag)", kOldCap);
    }
    return std::snprintf(out, size,
                         "ON: the mod's killing hits carry the blade's speed up to %.0f cm/s, "
                         "out %s, %s reaction tag%s",
                         a.cap, a.outSwing ? "against the swing" : "along the ray's normal",
                         TagName(a.tag), a.tag == Tag::Hash ? " (hit_tag-style hash)" : "");
}

// A killing hit's speed and out, from the blade's uncapped motion `raw` (cm/s). `speed` and
// `out` are the hit's (x y z w; w kept). Out must stay 1 long or the game drops the place
// (+0x859BA0). Returns the speeds before and after; `outChanged` when the out was replaced.
struct Shaped {
    float was = 0.0f;  // the speed the hit had (cm/s)
    float now = 0.0f;  // the speed it carries
    bool outChanged = false;
};
inline Shaped ShapeKillingHit(const Anims& a, const float raw[3], float speed[4], float out[4]) {
    Shaped s;
    s.was = std::sqrt(speed[0] * speed[0] + speed[1] * speed[1] + speed[2] * speed[2]);
    s.now = s.was;
    if (!a.on || !std::isfinite(raw[0] + raw[1] + raw[2])) return s;
    const float length = std::sqrt(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]);
    if (!(length > 1.0f)) return s;
    const float keep = length > a.cap ? a.cap / length : 1.0f;
    for (int k = 0; k < 3; ++k) speed[k] = raw[k] * keep;
    s.now = length * keep;
    if (a.outSwing) {
        for (int k = 0; k < 3; ++k) out[k] = -raw[k] / length;
        s.outChanged = true;
    }
    return s;
}

// --- The pose's motion -------------------------------------------------------------------------
// The key joints in the world, sample by sample: when they last moved (more than kStillCm
// between samples at any joint), and how far at most. The animation's end is the last move.
inline constexpr float kStillCm = 0.5f;
struct Motion {
    float lastMove = -1.0f;  // s since the trace's start, -1 never
    float most = 0.0f;       // the most any joint moved between two samples, cm
    int samples = 0;
    bool havePrev = false;
    float prev[kKeys][3] = {};
    // `t` in seconds since the start, `p` the joints (non-finite ones are skipped).
    void Add(float t, const float p[kKeys][3]) {
        float step = 0.0f;
        for (int k = 0; k < kKeys; ++k) {
            if (!std::isfinite(p[k][0] + p[k][1] + p[k][2])) continue;
            if (havePrev && std::isfinite(prev[k][0] + prev[k][1] + prev[k][2])) {
                const float d = Apart(p[k], prev[k]);
                if (d > step) step = d;
            }
        }
        if (havePrev && step > kStillCm) lastMove = t;
        if (step > most) most = step;
        std::memcpy(prev, p, sizeof(prev));
        havePrev = true;
        ++samples;
    }
    bool StillSince(float t, float seconds) const {
        return havePrev && samples > 2 && t - (lastMove < 0.0f ? 0.0f : lastMove) >= seconds;
    }
};

// --- The weapon's fall ----------------------------------------------------------------------------
struct WeaponSample {
    float t = 0.0f;  // s
    bool attached = true;
    int kind = -1;  // motion kind, -1 not read
    float z = NAN;  // its place's height, cm
    float v[3] = {NAN, NAN, NAN};
    float w[3] = {NAN, NAN, NAN};
};
struct Fall {
    float detached = -1.0f;  // s: its parent went to none
    float dynamic = -1.0f;   // s: its motion kind became 2
    float rest = -1.0f;      // s: still (below kRestSpeed) for kRestFor after it moved
    float gravity = NAN;     // cm/s², the slope of its vertical speed while it fell
    int bounces = 0;         // its vertical speed turned from down to up
    float fastest = 0.0f;    // cm/s
    float spin = 0.0f;       // rad/s, the most
    float drop = 0.0f;       // cm from its height when let go to its lowest
    int fitted = 0;          // samples in the gravity fit
};
inline constexpr float kRestSpeed = 3.0f;    // cm/s (research A.3's sleep)
inline constexpr float kRestFor = 0.3f;      // s
inline constexpr float kFallingAt = -10.0f;  // cm/s: falling
inline constexpr float kBounceDown = -30.0f, kBounceUp = 10.0f;

inline float Length3(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

inline Fall AnalyseFall(const WeaponSample* s, int n) {
    Fall f;
    float startZ = NAN, lowZ = NAN;
    bool down = false, moved = false;
    float stillFrom = -1.0f;
    // A least-squares line through (t, vz) of the falling samples of the first free fall.
    double st = 0, sv = 0, stt = 0, stv = 0;
    bool fitting = true;
    for (int i = 0; i < n; ++i) {
        const WeaponSample& x = s[i];
        if (x.attached && x.kind != 2 && std::isfinite(x.z)) startZ = x.z;  // its height held
        if (!x.attached && f.detached < 0.0f) {
            f.detached = x.t;
            if (!std::isfinite(startZ)) startZ = x.z;
        }
        if (x.kind == 2 && f.dynamic < 0.0f) f.dynamic = x.t;
        const bool loose = !x.attached || x.kind == 2;
        if (!loose) continue;
        if (!std::isfinite(startZ)) startZ = x.z;
        if (std::isfinite(x.z) && (!std::isfinite(lowZ) || x.z < lowZ)) lowZ = x.z;
        const bool vKnown = std::isfinite(x.v[0] + x.v[1] + x.v[2]);
        const float speed = vKnown ? Length3(x.v) : NAN;
        if (vKnown && speed > f.fastest) f.fastest = speed;
        if (std::isfinite(x.w[0] + x.w[1] + x.w[2]) && Length3(x.w) > f.spin) f.spin = Length3(x.w);
        if (!vKnown) continue;
        const float vz = x.v[2];
        if (vz < kBounceDown) down = true;
        if (down && vz > kBounceUp) {
            ++f.bounces;
            down = false;
            fitting = false;  // the first fall ends at the first bounce
        }
        if (fitting && vz < kFallingAt) {
            st += x.t;
            sv += vz;
            stt += static_cast<double>(x.t) * x.t;
            stv += static_cast<double>(x.t) * vz;
            ++f.fitted;
        } else if (f.fitted > 0 && vz >= kFallingAt) {
            fitting = false;  // landed
        }
        if (speed > kRestSpeed) {
            moved = true;
            stillFrom = -1.0f;
        } else if (moved) {
            if (stillFrom < 0.0f) stillFrom = x.t;
            if (f.rest < 0.0f && x.t - stillFrom >= kRestFor) f.rest = stillFrom;
        }
    }
    if (f.fitted >= 3) {
        const double d = f.fitted * stt - st * st;
        if (d > 1e-9) f.gravity = static_cast<float>(-(f.fitted * stv - st * sv) / d);
    }
    if (std::isfinite(startZ) && std::isfinite(lowZ)) f.drop = startZ - lowZ;
    return f;
}

inline int DescribeFall(const Fall& f, char* out, size_t size) {
    if (f.detached < 0.0f && f.dynamic < 0.0f) {
        return std::snprintf(out, size, "stayed attached (never let go, never Dynamic)");
    }
    char g[48], r[48];
    if (std::isfinite(f.gravity)) std::snprintf(g, sizeof(g), "%.0f cm/s2 over %d samples", f.gravity, f.fitted);
    else std::snprintf(g, sizeof(g), "not measured (%d falling samples)", f.fitted);
    if (f.rest >= 0.0f) std::snprintf(r, sizeof(r), "at rest at %.2f s", f.rest);
    else std::snprintf(r, sizeof(r), "never at rest");
    return std::snprintf(out, size,
                         "let go at %.2f s, Dynamic at %.2f s; gravity %s; %d bounce(s); fastest "
                         "%.0f cm/s, spin up to %.1f rad/s; fell %.0f cm; %s",
                         f.detached, f.dynamic, g, f.bounces, f.fastest, f.spin, f.drop, r);
}

// --- Pose jobs per second ----------------------------------------------------------------------
inline float PerSecond(uint32_t jobs, float seconds) {
    return seconds > 0.0f ? static_cast<float>(jobs) / seconds : 0.0f;
}

}  // namespace tsv::deathprobe
