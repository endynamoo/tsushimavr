#pragma once

// Grass touch (grass_touch.txt, docs/GRASS-TOUCH.md): Jin's body, forearms and hands push the
// grass, the flowers and the bushes aside, through the game's own grass displacement. No game or
// Windows code here, so the rules can be tested on their own (grass_touch_selftest).
//
// What the game does [static, build v1053.9.1110.1020; GRASS-DISPLACEMENT-2026-12-08.md]: there is
// no list of colliders. Particles whose draw kind is `Displacement` (technique
// FX_PARTICLE_DISPLACEMENT) are drawn into a displacement map; each grass kind reads it with its
// DISPLACEMENT_BEND_SCALE and DISPLACEMENT_TWIST_SCALE, and meshes whose material has
// `InteractiveDeformation` (the bushes, the tall flowers) with the environment's
// DISPLACEMENT_SCALE_FOR_GEOM. Trees, rocks and buildings do not read it. So a collider is fed
// by starting the game's displacement particle system (a psys resource, kind 0x3C8, found by its
// name hash among every loaded psys, PsysKindList.h, or in a prefab table) once per point, as Jin's child,
// with its local place and parent joint set on the instance (docs/GRASS-TOUCH.md): the game
// moves it with the joint every frame, and both eyes see the same map.
//
// The shapes the owner asked for (2026-12-08): one big cylinder for the body and legs, and a
// few capsules for the forearms and hands (elbow -> wrist -> fingertip). Each is fed as points
// along its axis (and, for the body, a ring round it), as close as its radius over `strength`.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/EffectCatalogue.h"

namespace tsv::grasstouch {

inline constexpr const char* kName = "grass touch";

// Jin's joints (docs/BONE-MAP.md, FingerPose.h): world palette at [Jin+0x278], joint i at
// palette + (i + 1) * 0x40, a row-major 4x4 whose translation is m[12..14] (cm).
inline constexpr int32_t kRootJoint = -1;  // the entity itself: on the ground, Z up, his heading
inline constexpr int32_t kForearm[2] = {505, 553};  // left, right: the elbow end
inline constexpr int32_t kWrist[2] = {513, 561};
inline constexpr int32_t kMiddleTip[2] = {513 + 11, 561 + 11};  // the middle finger's last joint
inline constexpr float kTipBeyond = 2.0f;   // cm past the last joint (FingerPose.h kTip)
inline constexpr int kMostJoint = 654;

// The body's cylinder in the entity's own frame (cm): from just above the ground to the chest
// (the proxy body's rest chest is at 131 cm).
inline constexpr float kBodyBottom = 10.0f;
inline constexpr float kBodyTop = 130.0f;

inline constexpr float kDefaultBody = 30.0f;  // cm
inline constexpr float kDefaultHands = 6.0f;  // cm
inline constexpr float kLeastBody = 5.0f, kMostBody = 60.0f;
inline constexpr float kLeastHands = 2.0f, kMostHands = 20.0f;
inline constexpr float kLeastStrength = 0.25f, kMostStrength = 4.0f;
inline constexpr int kMostEffects = 4;
inline constexpr int kMostEmitters = 64;
inline constexpr int kMostPerCapsule = 12;

// The displacement psys tried when grass_touch.txt names none, in order. `grass_displacement`:
// its hash (0x7A8D3E8B2642E9B8) is in core_common.sprig (always loaded) four times, in records
// of one kind [data]; `PsysGrassDisplacement` is entry 3 of the exe's code-prefab enum (names at
// +0x17BC610), held by index, not by name, so its hash is unlikely to match [static]; the others
// are guesses. Each is looked for among every loaded psys (PsysKindList.h), then in the tables
// near Jin; when none is found, the census logs the psys running under Jin (docs/GRASS-TOUCH.md).
inline constexpr const char* kDefaultNames[] = {"grass_displacement", "PsysGrassDisplacement",
                                                "fx_grass_displacement", "grassdisplacement"};
inline constexpr int kDefaultNameCount =
    static_cast<int>(sizeof(kDefaultNames) / sizeof(kDefaultNames[0]));

// Plausible bone lengths (cm); outside them the palette is not Jin's posed arm (a load, a
// cutscene's stand-in): no arm emitters are placed.
inline constexpr float kLeastForearm = 12.0f, kMostForearm = 45.0f;
inline constexpr float kLeastHand = 8.0f, kMostHand = 30.0f;

// The arms push only while low (owner 2026-12-16: "the VR hands/arms ... when low"): the map the
// grass reads is drawn from above, so a raised hand would still part the grass under it. A
// forearm or hand whose lowest end is more than `low` cm above the ground under Jin has its
// points held inside the body's cylinder (where the body pushes anyway) until it comes back
// below; kLowBand keeps it from flickering at the line.
inline constexpr float kDefaultLow = 110.0f;  // cm above the ground: tall grass's height
inline constexpr float kLeastLow = 30.0f, kMostLow = 200.0f;
inline constexpr float kLowBand = 15.0f;
// Where a held arm point waits: on the body's axis, at the knees (the entity's frame).
inline constexpr float kHeldPlace[4] = {0.0f, 0.0f, 40.0f, 1.0f};

// --- grass_touch.txt ---------------------------------------------------------------------------

struct Settings {
    bool file = false;
    bool on = true;      // on by default; "off" turns it off
    bool probe = false;  // "probe": the shapes worked out and logged, nothing spawned
    bool body = true;    // "body off": no body cylinder
    bool hands = true;   // "hands off": no forearms and hands
    float bodyRadius = kDefaultBody;
    float handRadius = kDefaultHands;
    float strength = 1.0f;  // more emitters closer together: the game's map adds them up
    // "low <cm>": the arms push only below this height above the ground; "low off": always.
    float low = kDefaultLow;  // 0: always
    // The displacement psys by name hash (`effect <hex|name>`); none: kDefaultNames.
    uint64_t effect[kMostEffects] = {};
    int effects = 0;
};

// `effect <word>`: a psys name hash in hex, or a name (hashed as the game does, lower case).
// A name is 6 to 64 letters, digits and `_`, with at least one letter that is not a hex digit
// or an `_` (so a short hex-looking word is read as hex, and junk is refused).
inline bool ReadEffect(const std::string& word, uint64_t* out);

inline bool ReadHex(const std::string& word, uint64_t* out) {
    if (word.empty() || word.size() > 18) return false;
    const char* begin = word.c_str();
    char* end = nullptr;
    const unsigned long long v = std::strtoull(begin, &end, 16);
    if (!end || *end != 0 || v == 0 || v == ~0ull) return false;
    *out = static_cast<uint64_t>(v);
    return true;
}

inline bool ReadFloat(const std::string& word, float* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

inline bool ReadEffect(const std::string& word, uint64_t* out) {
    if (ReadHex(word, out)) return true;
    if (word.size() < 6 || word.size() > 64) return false;
    bool named = false;
    for (const char c : word) {
        const bool letter = c >= 'a' && c <= 'z';
        const bool digit = c >= '0' && c <= '9';
        if (!letter && !digit && c != '_') return false;
        if (c == '_' || (letter && c > 'f')) named = true;
    }
    if (!named) return false;
    *out = fxcat::NameHash(word);
    return *out != 0;
}

// Words, any order, `#` starts a comment; unknown words are ignored, numbers out of range too.
//   off | probe | body <cm> | body off | hands <cm> | hands off | strength <x> |
//   low <cm> | low off | effect <hex|name>
inline Settings Parse(const std::string& text, bool file = true) {
    Settings s;
    s.file = file;
    std::string words[256];
    int count = 0;
    {
        std::string word;
        bool comment = false;
        auto flush = [&]() {
            if (!word.empty() && count < 256) words[count++] = word;
            word.clear();
        };
        for (const char c : text) {
            if (c == '\n' || c == '\r') {
                comment = false;
                flush();
            } else if (comment) {
            } else if (c == '#') {
                comment = true;
                flush();
            } else if (std::isspace(static_cast<unsigned char>(c))) {
                flush();
            } else {
                word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
        flush();
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const std::string next = i + 1 < count ? words[i + 1] : std::string();
        float v = NAN;
        uint64_t id = 0;
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "probe") {
            s.probe = true;
        } else if (w == "body" || w == "hands") {
            bool& use = w == "body" ? s.body : s.hands;
            float& radius = w == "body" ? s.bodyRadius : s.handRadius;
            const float least = w == "body" ? kLeastBody : kLeastHands;
            const float most = w == "body" ? kMostBody : kMostHands;
            if (next == "off") {
                use = false;
                ++i;
            } else if (next == "on") {
                use = true;
                ++i;
            } else if (ReadFloat(next, &v)) {
                if (v >= least && v <= most) radius = v;
                ++i;
            }
        } else if (w == "strength" && ReadFloat(next, &v)) {
            if (v >= kLeastStrength && v <= kMostStrength) s.strength = v;
            ++i;
        } else if (w == "low" && next == "off") {
            s.low = 0.0f;
            ++i;
        } else if (w == "low" && ReadFloat(next, &v)) {
            if (v >= kLeastLow && v <= kMostLow) s.low = v;
            ++i;
        } else if (w == "effect" && ReadEffect(next, &id)) {
            bool seen = false;
            for (int k = 0; k < s.effects; ++k) seen = seen || s.effect[k] == id;
            if (!seen && s.effects < kMostEffects) s.effect[s.effects++] = id;
            ++i;
        }
    }
    return s;
}

inline bool SameShapes(const Settings& a, const Settings& b) {
    if (a.on != b.on || a.probe != b.probe || a.body != b.body || a.hands != b.hands ||
        a.bodyRadius != b.bodyRadius || a.handRadius != b.handRadius ||
        a.strength != b.strength || a.effects != b.effects) {
        return false;
    }
    for (int i = 0; i < a.effects; ++i) {
        if (a.effect[i] != b.effect[i]) return false;
    }
    return true;
}

// --- The shapes ---------------------------------------------------------------------------------

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 Add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 Mul(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(V3 a) { return std::sqrt(Dot(a, a)); }
inline bool Finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

enum Part : int { kBody = 0, kLeftForearm, kRightForearm, kLeftHand, kRightHand, kPartCount };

inline const char* PartName(int part) {
    switch (part) {
        case kBody: return "body";
        case kLeftForearm: return "left forearm";
        case kRightForearm: return "right forearm";
        case kLeftHand: return "left hand";
        case kRightHand: return "right hand";
        default: return "?";
    }
}

// A capsule (the body's is a cylinder with its ring): from `a` to `b`, `radius` cm. The body's
// is in the entity's frame; the arms' in the world, and attached to `joint`.
struct Capsule {
    int part = kBody;
    int32_t joint = kRootJoint;
    V3 a, b;
    float radius = 0.0f;
    bool ring = false;  // the body: a ring of four round each point as well
};

// The closest distance from `p` to the segment a-b, less the radius: below 0 inside.
inline float Distance(const Capsule& c, V3 p) {
    const V3 ab = Sub(c.b, c.a);
    const float len2 = Dot(ab, ab);
    float t = len2 > 1e-6f ? Dot(Sub(p, c.a), ab) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return Length(Sub(p, Add(c.a, Mul(ab, t)))) - c.radius;
}

// How many points along a capsule: no further apart than radius / strength, ends included.
inline int PointsAlong(float length, float radius, float strength) {
    if (!(length >= 0.0f) || !(radius > 0.0f) || !(strength > 0.0f)) return 1;
    const float spacing = radius / strength;
    const int n = static_cast<int>(std::ceil(length / spacing - 1e-4f)) + 1;
    return n < 1 ? 1 : (n > kMostPerCapsule ? kMostPerCapsule : n);
}

// The body's cylinder, in the entity's own frame (on the ground, Z up).
inline Capsule BodyCapsule(float radius) {
    Capsule c;
    c.part = kBody;
    c.joint = kRootJoint;
    c.a = {0.0f, 0.0f, kBodyBottom};
    c.b = {0.0f, 0.0f, kBodyTop};
    c.radius = radius;
    c.ring = true;
    return c;
}

// The arms' joints in the world (cm), read from the palette by the game's side.
struct ArmJoints {
    bool known[2] = {};
    V3 elbow[2], wrist[2], tip[2];
};

// A forearm (elbow -> wrist) and a hand (wrist -> fingertip) for each side whose lengths are
// plausible. Returns how many were written to `out`.
inline int ArmCapsules(const ArmJoints& j, float radius, Capsule* out, int room) {
    int n = 0;
    for (int side = 0; side < 2; ++side) {
        if (!j.known[side] || !Finite(j.elbow[side]) || !Finite(j.wrist[side]) ||
            !Finite(j.tip[side])) {
            continue;
        }
        const float fore = Length(Sub(j.wrist[side], j.elbow[side]));
        const float hand = Length(Sub(j.tip[side], j.wrist[side]));
        if (!(fore >= kLeastForearm && fore <= kMostForearm) ||
            !(hand >= kLeastHand && hand <= kMostHand) || n + 2 > room) {
            continue;
        }
        Capsule f;
        f.part = side == 0 ? kLeftForearm : kRightForearm;
        f.joint = kForearm[side];
        f.a = j.elbow[side];
        f.b = j.wrist[side];
        f.radius = radius;
        out[n++] = f;
        Capsule h;
        h.part = side == 0 ? kLeftHand : kRightHand;
        h.joint = kWrist[side];
        h.a = j.wrist[side];
        h.b = j.tip[side];
        h.radius = radius;
        out[n++] = h;
    }
    return n;
}

// --- The emitters and their packing --------------------------------------------------------------

// One psys instance: attached to `joint` (kRootJoint: the entity's own matrix, palette entry 0)
// at `local` in its frame. The instance's local place is a float4 at +0x120 (x, y, z; w unread).
struct Emitter {
    int part = kBody;
    int32_t joint = kRootJoint;
    V3 at;     // where it is now: the entity's frame for the body, the world for the arms
    V3 local;  // in the joint's own frame (the body's: the same as `at`)
};

inline void Pack(const Emitter& e, float out[4]) {
    out[0] = e.local.x;
    out[1] = e.local.y;
    out[2] = e.local.z;
    out[3] = 1.0f;
}

// A point in the world into a joint's own frame. Row-vector matrices: world = local * R + T,
// rows R0 = m[0..2], R1 = m[4..6], R2 = m[8..10], T = m[12..14]; rows may carry a scale, so each
// is divided by its own length squared. False when the matrix is not usable.
inline bool WorldToLocal(const float m[16], V3 world, V3* local) {
    const V3 r0{m[0], m[1], m[2]}, r1{m[4], m[5], m[6]}, r2{m[8], m[9], m[10]};
    const V3 t{m[12], m[13], m[14]};
    const float l0 = Dot(r0, r0), l1 = Dot(r1, r1), l2 = Dot(r2, r2);
    if (!Finite(r0) || !Finite(r1) || !Finite(r2) || !Finite(t) || !Finite(world) ||
        !(l0 > 1e-6f) || !(l1 > 1e-6f) || !(l2 > 1e-6f)) {
        return false;
    }
    // Close to orthogonal, or the inverse by rows is wrong.
    const float tol = 0.05f;
    if (std::fabs(Dot(r0, r1)) > tol * std::sqrt(l0 * l1) ||
        std::fabs(Dot(r0, r2)) > tol * std::sqrt(l0 * l2) ||
        std::fabs(Dot(r1, r2)) > tol * std::sqrt(l1 * l2)) {
        return false;
    }
    const V3 d = Sub(world, t);
    *local = {Dot(d, r0) / l0, Dot(d, r1) / l1, Dot(d, r2) / l2};
    return true;
}

inline V3 LocalToWorld(const float m[16], V3 local) {
    return {local.x * m[0] + local.y * m[4] + local.z * m[8] + m[12],
            local.x * m[1] + local.y * m[5] + local.z * m[9] + m[13],
            local.x * m[2] + local.y * m[6] + local.z * m[10] + m[14]};
}

// The points of one capsule, written to `out` from `n` up to `room`. For the body (`ring`), each
// point along the axis also gets four round it at 0.7 of the radius (so the cylinder's edge, not
// only its axis, pushes). The `local` of the arms' points is filled by the caller (it needs the
// joint's matrix); the body's is its own place.
inline int PlaceCapsule(const Capsule& c, float strength, Emitter* out, int n, int room) {
    const V3 ab = Sub(c.b, c.a);
    const int points = PointsAlong(Length(ab), c.radius, strength);
    for (int i = 0; i < points && n < room; ++i) {
        const float t = points == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(points - 1);
        const V3 p = Add(c.a, Mul(ab, t));
        Emitter e;
        e.part = c.part;
        e.joint = c.joint;
        e.at = p;
        e.local = p;
        out[n++] = e;
        if (!c.ring) continue;
        const float r = c.radius * 0.7f;
        const V3 round[4] = {{r, 0.0f, 0.0f}, {-r, 0.0f, 0.0f}, {0.0f, r, 0.0f}, {0.0f, -r, 0.0f}};
        for (const V3& o : round) {
            if (n >= room) break;
            Emitter q = e;
            q.at = Add(p, o);
            q.local = q.at;
            out[n++] = q;
        }
    }
    return n;
}

// How many points of each part, for the log.
struct Counts {
    int part[kPartCount] = {};
    int total = 0;
    int capsules = 0;
};

inline Counts Count(const Emitter* e, int n, int capsules) {
    Counts c;
    for (int i = 0; i < n; ++i) {
        if (e[i].part >= 0 && e[i].part < kPartCount) ++c.part[e[i].part];
    }
    c.total = n;
    c.capsules = capsules;
    return c;
}

// --- The arms only when low ---------------------------------------------------------------------

// The lowest end of a world capsule above the ground at `groundZ` (cm).
inline float LowestAbove(const Capsule& c, float groundZ) {
    return (c.a.z < c.b.z ? c.a.z : c.b.z) - groundZ;
}

// Whether an arm part pushes now: below `low` to start, back above `low` + kLowBand to stop.
// `low` 0 ("low off"): always. A height not known keeps what it was.
inline bool StaysLow(float lowest, bool wasLow, float low) {
    if (!(low > 0.0f)) return true;
    if (!std::isfinite(lowest)) return wasLow;
    return wasLow ? lowest <= low + kLowBand : lowest <= low;
}

// Settings that change only the gate, not the shapes: no new spawn needed.
inline bool SameGate(const Settings& a, const Settings& b) { return a.low == b.low; }

// --- What was fed, for the 10 s line ------------------------------------------------------------

inline constexpr uint64_t kFedLogMs = 10000;

// One tick: the points on their joints and running, by part; the arm points held at the body
// (raised arms); the points whose instance keeps no count (the game's: assumed to run).
struct FedTick {
    int fed[kPartCount] = {};
    int held = 0;
    int unknown = 0;
};

inline int Total(const FedTick& t) {
    int n = t.unknown;
    for (int p = 0; p < kPartCount; ++p) n += t.fed[p];
    return n;
}

// The ticks of one window, summed.
struct FedWindow {
    uint64_t start = 0;  // 0: not begun
    int ticks = 0;
    int64_t fed[kPartCount] = {};
    int64_t held = 0;
    int64_t unknown = 0;
    int peak = 0;      // the most points fed at one tick
    int restarts = 0;  // ended instances started again
};

inline void Add(FedWindow& w, const FedTick& t, uint64_t now) {
    if (!w.start) w.start = now ? now : 1;
    ++w.ticks;
    for (int p = 0; p < kPartCount; ++p) w.fed[p] += t.fed[p];
    w.held += t.held;
    w.unknown += t.unknown;
    const int total = Total(t);
    if (total > w.peak) w.peak = total;
}

inline bool Due(const FedWindow& w, uint64_t now) {
    return w.start != 0 && now >= w.start && now - w.start >= kFedLogMs;
}

// A sum over the window as the average per tick.
inline float PerTick(const FedWindow& w, int64_t sum) {
    return w.ticks > 0 ? static_cast<float>(sum) / static_cast<float>(w.ticks) : 0.0f;
}

inline float FedPerTick(const FedWindow& w) {
    int64_t sum = w.unknown;
    for (int p = 0; p < kPartCount; ++p) sum += w.fed[p];
    return PerTick(w, sum);
}

}  // namespace tsv::grasstouch
