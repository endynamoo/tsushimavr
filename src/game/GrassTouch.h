#pragma once

// Grass touch (grass_touch.txt, docs/GRASS-TOUCH.md): the player's body, arms and blades push the
// grass, the flowers and the bushes aside, through the game's own displacement map. No game,
// Windows or D3D code here, so the rules can be tested on their own (grass_touch_selftest).
//
// What the game does [static, build v1053.9.1110.1020]: one 256x256 map of two floats
// (R16G16_FLOAT) lies over 100 m of ground, its centre 40 m ahead of the camera and moved in
// whole cells of 39.0625 cm. Each render clears it to 0 (the pass begun at +0x60EF20), draws the
// `Displacement` particles into it, and then every grass blade reads it at its root: x and y are a
// push in the world's own x and y, and a longer push leans the blade further (the lean's tangent
// grows by its length times the blade's height in 1.7 m). Of the game's 44 grass kinds 23 read it
// in full, 6 stiff ones by 0.3 or less, 15 not at all [data].
//
// So the mod writes its own pushes into that map right after the game clears it. Here: which
// cells, and how far. A cell is fixed in the world, so a push does not shimmer as the player
// moves, and both eyes are given the same cells.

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

// The body's height (cm): to the chest (the proxy body's rest chest is at 131 cm).
inline constexpr float kBodyTop = 130.0f;

inline constexpr float kDefaultBody = 30.0f;  // cm
inline constexpr float kDefaultHands = 6.0f;  // cm
inline constexpr float kDefaultBlade = 3.0f;  // cm
inline constexpr float kLeastBody = 5.0f, kMostBody = 60.0f;
inline constexpr float kLeastHands = 2.0f, kMostHands = 20.0f;
inline constexpr float kLeastBlade = 1.0f, kMostBlade = 20.0f;
inline constexpr float kLeastStrength = 0.25f, kMostStrength = 4.0f;
inline constexpr int kMostEffects = 4;

// Names once looked for as displacement particle systems. No loaded one has any of them as its own
// name: `grass_displacement` is a part inside four others, `PsysGrassDisplacement` an entry of a
// code list (docs/GRASS-TOUCH.md). Only Ibuki's ring still tries them (IbukiGame.cpp).
inline constexpr const char* kDefaultNames[] = {"grass_displacement", "PsysGrassDisplacement",
                                                "fx_grass_displacement", "grassdisplacement"};
inline constexpr int kDefaultNameCount =
    static_cast<int>(sizeof(kDefaultNames) / sizeof(kDefaultNames[0]));

// Plausible bone lengths (cm); outside them the palette is not Jin's posed arm (a load, a
// cutscene's stand-in): that arm does not push.
inline constexpr float kLeastForearm = 12.0f, kMostForearm = 45.0f;
inline constexpr float kLeastHand = 8.0f, kMostHand = 30.0f;

// The arms and the blades push only while low (owner 2026-12-16: "the VR hands/arms ... when
// low"): the map has no height, so a raised hand would still part the grass under it. In full
// up to `low` - kLowFade above the ground under the player, nothing from `low` + kLowFade.
inline constexpr float kDefaultLow = 110.0f;  // cm above the ground: tall grass's height
inline constexpr float kLeastLow = 30.0f, kMostLow = 200.0f;
inline constexpr float kLowFade = 15.0f;

// --- grass_touch.txt ---------------------------------------------------------------------------

struct Settings {
    bool file = false;
    bool on = true;      // on by default; "off" turns it off
    bool probe = false;  // "probe": also the shapes every 5 s, the map read back every 10 s
    bool test = false;   // "test": all the grass within 3 m laid one way, to see the path work
    bool body = true;    // "body off": no body cylinder
    bool hands = true;   // "hands off": no forearms and hands
    bool blade = true;   // "blade off": no blades
    float bodyRadius = kDefaultBody;
    float handRadius = kDefaultHands;
    float bladeRadius = kDefaultBlade;
    float strength = 1.0f;  // the push's length
    // "low <cm>": the arms and blades push only below this height above the ground; "low off": always.
    float low = kDefaultLow;  // 0: always
    // `effect <hex|name>`: read, no longer used (the particle systems of before 2026-12-17).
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
//   off | probe | test | body <cm> | body off | hands <cm> | hands off | blade <cm> |
//   blade off | strength <x> |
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
        } else if (w == "test") {
            s.test = true;
        } else if (w == "body" || w == "hands" || w == "blade") {
            const bool body = w == "body", hands = w == "hands";
            bool& use = body ? s.body : hands ? s.hands : s.blade;
            float& radius = body ? s.bodyRadius : hands ? s.handRadius : s.bladeRadius;
            const float least = body ? kLeastBody : hands ? kLeastHands : kLeastBlade;
            const float most = body ? kMostBody : hands ? kMostHands : kMostBlade;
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

inline bool Same(const Settings& a, const Settings& b) {
    return a.file == b.file && a.on == b.on && a.probe == b.probe && a.test == b.test &&
           a.body == b.body && a.hands == b.hands && a.blade == b.blade &&
           a.bodyRadius == b.bodyRadius && a.handRadius == b.handRadius &&
           a.bladeRadius == b.bladeRadius && a.strength == b.strength && a.low == b.low &&
           a.effects == b.effects;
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

enum Part : int {
    kBody = 0, kLeftForearm, kRightForearm, kLeftHand, kRightHand, kBlade, kSecondBlade, kPartCount
};

inline const char* PartName(int part) {
    switch (part) {
        case kBody: return "body";
        case kLeftForearm: return "left forearm";
        case kRightForearm: return "right forearm";
        case kLeftHand: return "left hand";
        case kRightHand: return "right hand";
        case kBlade: return "blade";
        case kSecondBlade: return "second blade";
        default: return "?";
    }
}

// A capsule in the world (cm), from `a` to `b`. `out` is the way its push goes right on its axis,
// where "away from the axis" has none (level, a length of 1).
struct Capsule {
    int part = kBody;
    V3 a, b;
    float radius = 0.0f;
    V3 out{1.0f, 0.0f, 0.0f};
    bool gated = false;  // pushes only while low (Weight)
};

// The level way from `from` to `to`, or `otherwise` when they are too close to have one.
inline V3 LevelWay(V3 from, V3 to, V3 otherwise) {
    const float x = to.x - from.x, y = to.y - from.y;
    const float len = std::sqrt(x * x + y * y);
    return len > 1.0f ? V3{x / len, y / len, 0.0f} : otherwise;
}

// The body: upright from the ground `root` (the player's own place), `ahead` the way it faces.
inline Capsule BodyCapsule(V3 root, V3 ahead, float radius) {
    Capsule c;
    c.part = kBody;
    c.a = c.b = root;
    c.b.z += kBodyTop;
    c.radius = radius;
    c.out = LevelWay({0.0f, 0.0f, 0.0f}, Mul(ahead, 100.0f), {1.0f, 0.0f, 0.0f});
    return c;
}

// The arms' joints in the world (cm), read from the palette by the game's side.
struct ArmJoints {
    bool known[2] = {};
    V3 elbow[2], wrist[2], tip[2];
};

// A forearm (elbow -> wrist) and a hand (wrist -> fingertip) for each side whose lengths are
// plausible, pushing away from the body at `root`. Returns how many were written to `out`.
inline int ArmCapsules(const ArmJoints& j, V3 root, float radius, Capsule* out, int room) {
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
        f.a = j.elbow[side];
        f.b = j.wrist[side];
        f.radius = radius;
        f.out = LevelWay(root, j.wrist[side], {1.0f, 0.0f, 0.0f});
        f.gated = true;
        out[n++] = f;
        Capsule h = f;
        h.part = side == 0 ? kLeftHand : kRightHand;
        h.a = j.wrist[side];
        h.b = j.tip[side];
        out[n++] = h;
    }
    return n;
}

// A blade from its hilt to its tip. False when its length is no blade's.
inline constexpr float kLeastBladeLength = 10.0f, kMostBladeLength = 260.0f;
inline bool BladeCapsule(int part, V3 hilt, V3 tip, V3 root, float radius, Capsule* out) {
    if (!Finite(hilt) || !Finite(tip)) return false;
    const float length = Length(Sub(tip, hilt));
    if (!(length >= kLeastBladeLength && length <= kMostBladeLength)) return false;
    Capsule c;
    c.part = part;
    c.a = hilt;
    c.b = tip;
    c.radius = radius;
    c.out = LevelWay(root, tip, {1.0f, 0.0f, 0.0f});
    c.gated = true;
    *out = c;
    return true;
}

// --- The map's cells ----------------------------------------------------------------------------

inline constexpr int kMapCells = 256;
inline constexpr float kCell = 39.0625f;  // cm: 100 m / 256
// The cells kept round the player: 24 x 24, 4.7 m each way.
inline constexpr int kWindow = 24;
inline constexpr int kWindowCells = kWindow * kWindow;

inline int CellOf(float at) { return static_cast<int>(std::floor(at / kCell)); }
inline float CellMiddle(int cell) { return (static_cast<float>(cell) + 0.5f) * kCell; }

// Where world cell (x, y) is in the map whose centre is at (cx, cy) cm: its column and row (the
// rows go down as y grows, as the shader reads it). False outside the map.
inline bool Texel(int x, int y, float cx, float cy, int* column, int* row) {
    const int nx = static_cast<int>(std::lround(cx / kCell));
    const int ny = static_cast<int>(std::lround(cy / kCell));
    const int c = x - nx + kMapCells / 2;
    const int r = ny - y + kMapCells / 2 - 1;
    if (c < 0 || c >= kMapCells || r < 0 || r >= kMapCells) return false;
    *column = c;
    *row = r;
    return true;
}

// Whether a map's centre is where the game puts it: on a corner of its cells.
inline bool OnCellCorner(float cx, float cy) {
    if (!std::isfinite(cx) || !std::isfinite(cy)) return false;
    const float x = cx / kCell, y = cy / kCell;
    return std::fabs(x - std::round(x)) < 0.02f && std::fabs(y - std::round(y)) < 0.02f;
}

// --- The pushes ---------------------------------------------------------------------------------

struct Push {
    float x = 0.0f, y = 0.0f;
};
inline float Size(Push p) { return std::sqrt(p.x * p.x + p.y * p.y); }

// How far past its radius a shape still pushes: a bit over a cell, so that whatever its place
// in the cells, some cell's middle is always inside (a hand is far smaller than a cell).
inline constexpr float kReachPast = 50.0f;
// The push at strength 1, before the shader's smoothing over 4 x 4 cells: about half of the
// body's is left and a third of a hand's, so grass beside them reads 1.5 to 2.5: a lean of some
// 60 degrees in 1.7 m grass and 30 in knee-high grass (worked out, to be tuned in the headset).
inline constexpr float kBodyPush = 4.0f;
inline constexpr float kArmPush = 5.0f;
inline constexpr float kMostPush = 20.0f;
inline constexpr float kSampleStep = 12.0f;  // cm between the points taken along a shape
inline constexpr int kMostSamples = 24;

inline float Smooth(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// How much a shape pushes `away` cm from its axis: in full to its radius + 10, then down to
// nothing at radius + kReachPast.
inline float Falloff(float away, float radius) {
    return 1.0f - Smooth((away - radius - 10.0f) / (kReachPast - 10.0f));
}

// How much an arm or blade pushes at `above` cm over the ground; `low` 0: always in full.
inline float Weight(float above, float low) {
    if (!(low > 0.0f)) return 1.0f;
    if (!std::isfinite(above)) return 0.0f;
    return 1.0f - Smooth((above - (low - kLowFade)) / (2.0f * kLowFade));
}

// The cells round the player, by place in the window. (x, y): the world cell of entry 0.
struct Grid {
    int x = 0, y = 0;
    bool set = false;
    Push cell[kWindowCells];
};

// One shape's push added to `want`. Returns its strongest push before the sum (0: too high, or
// outside the window).
inline float AddShape(const Capsule& c, float groundZ, float low, float strength, Grid& want) {
    if (!Finite(c.a) || !Finite(c.b) || !(c.radius > 0.0f)) return 0.0f;
    const V3 ab = Sub(c.b, c.a);
    const float level = std::sqrt(ab.x * ab.x + ab.y * ab.y);
    // Points by its whole length for a gated shape (its height matters), else by its level one.
    const float length = c.gated ? Length(ab) : level;
    int points = static_cast<int>(std::ceil(length / kSampleStep)) + 1;
    points = points > kMostSamples ? kMostSamples : points;
    const float reach = c.radius + kReachPast;
    Push sum[kWindowCells];
    float most[kWindowCells] = {};
    float strongest = 0.0f;
    for (int i = 0; i < points; ++i) {
        const float t = points == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(points - 1);
        const V3 p = Add(c.a, Mul(ab, t));
        const float w = c.gated ? Weight(p.z - groundZ, low) : 1.0f;
        if (!(w > 0.0f)) continue;
        const int x0 = CellOf(p.x - reach), x1 = CellOf(p.x + reach);
        const int y0 = CellOf(p.y - reach), y1 = CellOf(p.y + reach);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const int cx = x - want.x, cy = y - want.y;
                if (cx < 0 || cx >= kWindow || cy < 0 || cy >= kWindow) continue;
                const float dx = CellMiddle(x) - p.x, dy = CellMiddle(y) - p.y;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float m = w * Falloff(d, c.radius);
                if (!(m > 0.0f)) continue;
                // Away from the axis; near the axis itself, the shape's own way out. Over a cell at
                // least, or the cells on either side of a hand would cancel out where it is.
                const float own = 1.0f - Smooth(d / std::fmax(c.radius + 10.0f, kCell));
                const float ax = d > 1e-3f ? dx / d : 0.0f, ay = d > 1e-3f ? dy / d : 0.0f;
                const int k = cy * kWindow + cx;
                sum[k].x += m * (ax * (1.0f - own) + c.out.x * own);
                sum[k].y += m * (ay * (1.0f - own) + c.out.y * own);
                if (m > most[k]) most[k] = m;
            }
        }
    }
    const float full = (c.part == kBody ? kBodyPush : kArmPush) * strength;
    for (int k = 0; k < kWindowCells; ++k) {
        const float size = Size(sum[k]);
        if (!(most[k] > 0.0f) || !(size > 1e-4f)) continue;
        const float m = most[k] * full;
        want.cell[k].x += sum[k].x / size * m;
        want.cell[k].y += sum[k].y / size * m;
        if (m > strongest) strongest = m;
    }
    return strongest;
}

// `test`: everything within kTestReach of the player laid the same way (the world's +x).
inline constexpr float kTestReach = 300.0f;
inline constexpr float kTestPush = 8.0f;
inline void TestDisc(V3 root, Grid& want) {
    for (int k = 0; k < kWindowCells; ++k) {
        const float dx = CellMiddle(want.x + k % kWindow) - root.x;
        const float dy = CellMiddle(want.y + k / kWindow) - root.y;
        want.cell[k] = dx * dx + dy * dy <= kTestReach * kTestReach ? Push{kTestPush, 0.0f} : Push{};
    }
}

// An empty window with the player in its middle.
inline Grid WindowAt(V3 root) {
    Grid g;
    g.x = CellOf(root.x) - kWindow / 2;
    g.y = CellOf(root.y) - kWindow / 2;
    g.set = true;
    return g;
}

inline void Limit(Grid& g) {
    for (Push& p : g.cell) {
        const float size = Size(p);
        if (!std::isfinite(size)) {
            p = Push{};
        } else if (size > kMostPush) {
            p.x *= kMostPush / size;
            p.y *= kMostPush / size;
        }
    }
}

// --- The grass's own time -----------------------------------------------------------------------

// Pushed down fast, back up slower, so a quick swing leaves a short wake and nothing snaps.
inline constexpr float kDownTime = 0.04f;  // s
inline constexpr float kUpTime = 0.30f;
inline constexpr float kStale = 1.0f;  // a gap this long starts over

// `now` (what the grass holds) taken `dt` seconds toward `want`, moved to `want`'s window first.
inline void Settle(Grid& now, const Grid& want, float dt) {
    Grid moved;
    moved.x = want.x;
    moved.y = want.y;
    moved.set = true;
    if (now.set && dt >= 0.0f && dt < kStale) {
        for (int k = 0; k < kWindowCells; ++k) {
            const int ox = want.x + k % kWindow - now.x, oy = want.y + k / kWindow - now.y;
            if (ox >= 0 && ox < kWindow && oy >= 0 && oy < kWindow) {
                moved.cell[k] = now.cell[oy * kWindow + ox];
            }
        }
    }
    const float step = dt > 0.0f ? (dt < kStale ? dt : kStale) : 0.0f;
    const float down = 1.0f - std::exp(-step / kDownTime), up = 1.0f - std::exp(-step / kUpTime);
    for (int k = 0; k < kWindowCells; ++k) {
        Push& p = moved.cell[k];
        const Push& w = want.cell[k];
        const float a = Size(w) >= Size(p) ? down : up;
        p.x += (w.x - p.x) * a;
        p.y += (w.y - p.y) * a;
    }
    now = moved;
}

// --- What the render writes ---------------------------------------------------------------------

inline constexpr float kLeastPush = 0.02f;  // below this a cell is left at the game's 0

struct Cell {
    int x = 0, y = 0;  // the world cell
    Push push;
};
struct Cells {
    int count = 0;
    Cell cell[kWindowCells];
};

inline Cells Written(const Grid& g) {
    Cells out;
    if (!g.set) return out;
    for (int k = 0; k < kWindowCells; ++k) {
        if (Size(g.cell[k]) < kLeastPush) continue;
        Cell& c = out.cell[out.count++];
        c.x = g.x + k % kWindow;
        c.y = g.y + k / kWindow;
        c.push = g.cell[k];
    }
    return out;
}

// What a blade of grass rooted at (x, y) cm reads of the cells: the shader's own smoothing, a
// cubic B-spline over the 4 x 4 cells round it.
inline Push ReadAt(const Cells& cells, float x, float y) {
    const float u = x / kCell - 0.5f, v = y / kCell - 0.5f;
    const int x0 = static_cast<int>(std::floor(u)), y0 = static_cast<int>(std::floor(v));
    const auto weight = [](float t, int i) {
        const float s = 1.0f - t;
        switch (i) {
            case -1: return s * s * s / 6.0f;
            case 0: return (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
            case 1: return (3.0f * s * s * s - 6.0f * s * s + 4.0f) / 6.0f;
            case 2: return t * t * t / 6.0f;
            default: return 0.0f;
        }
    };
    const float fx = u - static_cast<float>(x0), fy = v - static_cast<float>(y0);
    Push out;
    for (int i = 0; i < cells.count; ++i) {
        const Cell& c = cells.cell[i];
        const float w = weight(fx, c.x - x0) * weight(fy, c.y - y0);
        out.x += c.push.x * w;
        out.y += c.push.y * w;
    }
    return out;
}

// A 16-bit float, as the map holds (to check what was read back).
inline float FromHalf(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const float size = e == 31  ? (m ? NAN : INFINITY)
                       : e == 0 ? std::ldexp(static_cast<float>(m), -24)
                                : std::ldexp(static_cast<float>(m + 1024), e - 25);
    return (h & 0x8000) ? -size : size;
}

// How the cells written compare with the map read back (Compare; `map`: kMapCells rows of
// kMapCells pairs of halves, x then y).
struct Proof {
    int written = 0;    // the mod's cells inside the map
    int held = 0;       // of those, the map's value within 2 % (or 0.01)
    int strangers = 0;  // other cells of the map that are not 0
    float worst = 0.0f;  // the largest difference in one of the mod's cells
    float strongest = 0.0f;
};

inline Proof Compare(const Cells& cells, float cx, float cy, const uint16_t* map) {
    Proof p;
    int set = 0;
    for (int k = 0; k < kMapCells * kMapCells; ++k) {
        if ((map[k * 2] & 0x7FFF) || (map[k * 2 + 1] & 0x7FFF)) ++set;
    }
    int ours = 0;
    for (int i = 0; i < cells.count; ++i) {
        const Cell& c = cells.cell[i];
        int column = 0, row = 0;
        if (!Texel(c.x, c.y, cx, cy, &column, &row)) continue;
        ++p.written;
        const uint16_t* at = map + (row * kMapCells + column) * 2;
        if ((at[0] & 0x7FFF) || (at[1] & 0x7FFF)) ++ours;
        const float off = Size({FromHalf(at[0]) - c.push.x, FromHalf(at[1]) - c.push.y});
        const float size = Size(c.push);
        if (off <= 0.01f || off <= 0.02f * size) ++p.held;
        if (!(off <= p.worst)) p.worst = off;
        if (size > p.strongest) p.strongest = size;
    }
    p.strangers = set - ours;
    return p;
}

}  // namespace tsv::grasstouch
