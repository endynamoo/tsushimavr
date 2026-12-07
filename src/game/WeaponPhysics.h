#pragma once

// A weapon let go of as a real rigid body (weapon_physics.txt, 2026-12-06): the katana, the
// tanto and the scabbard. The owner: "Can we replace the weapon physics system so they have
// better gravity simulation?" The research (captures/PHYSICS-RAGDOLL-RESEARCH-2026-12-06.md,
// part A) found the old drop right in its gravity but with no spin, no drag, no bounce and no
// walls: it fell until its hilt reached the floor, then swung flat in 0.25 s. This is its
// path 1, our own rigid body. No game or Windows code here, so it can be tested on its own.
//
// - Its state: the centre of mass, an orientation (quaternion), the velocity and the angular
//   momentum. Its mass and centre of mass come from the Body (NativeDrop.h): the katana is
//   1.2 kg, 12 cm past the guard; its inertia is a handle and a blade, each a rod.
// - It leaves the hand with the hand's velocity and the hand's spin (HandSpin, below), and
//   the centre of mass gets the spin's share (v + w x r): a thrown katana tumbles.
// - Gravity 981 cm/s^2, light air drag, light spin drag, in fixed 1/240 s steps whatever the
//   frame rate.
// - It touches the world at a few spheres along it (pommel, guard, pairs at the edge and the
//   back, tip), against planes that the game's rays found: down rays under it, and rays along
//   the spheres' paths to where they will be a few images later (never through walls). An
//   impact is found at its time (no tunnelling at 30 m/s), and answered by an impulse at the
//   point that touched, with bounce and friction by surface type (stone clatters, dirt thuds,
//   water takes it).
// - On the ground it rolls onto the flat of its blade, and sleeps when still.
// - Point first, fast enough and straight enough, it sticks in what can take it: ground that
//   is not stone or water, and wooden walls and trees.
//
// Everything is in the game's world: cm, kg, seconds, z up. A place is a 4x4 whose rows are
// its X, Y and Z axes and its origin (the hilt's middle for blades), as in NativeDraw.h.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::weaponphysics {

inline constexpr float kGravity = 981.0f;       // cm/s^2
inline constexpr float kStep = 1.0f / 240.0f;   // s, every step whatever the frame rate
inline constexpr float kMostFrame = 0.25f;      // s of one image at most, as the old drop
inline constexpr float kMostSpeed = 3000.0f;    // cm/s from the hand (30 m/s)
inline constexpr float kMostSpin = 40.0f;       // rad/s from the hand
inline constexpr float kAirDrag = 1.0e-4f;      // per cm: 0.2 g at 14 m/s, falls at 31 m/s
inline constexpr float kSpinDrag = 0.2f;        // per s in the air
inline constexpr float kRollDrag = 1.5f;        // per s on the ground: it stops rolling
// A blade is flat, not round: on the ground it rolls onto the flat of its blade (its X out of
// the ground) at up to this rate (rad/s), and its roll about itself is let go of at this rate
// (per s). Without it the curve rocks it from edge to edge for seconds.
inline constexpr float kFlatRate = 6.0f;
inline constexpr float kFlatGrip = 10.0f;
inline constexpr float kFlatSpeed = 100.0f;     // cm/s: faster than this it is not lying
inline constexpr float kSlop = 0.3f;            // cm into a surface that is let be
inline constexpr float kBounceLeast = 35.0f;    // cm/s into it: slower never bounces
inline constexpr float kBounceCounted = 60.0f;  // cm/s back out of it: a bounce for the log
inline constexpr float kSleepSpeed = 6.0f;      // cm/s, and
inline constexpr float kSleepSpin = 0.35f;      // rad/s, for
inline constexpr float kSleepTime = 0.3f;       // s, touching something: asleep
inline constexpr float kSettleTime = 0.15f;     // s to roll onto the flat of its blade
inline constexpr float kMostAwake = 12.0f;      // s: then it sleeps where it is
inline constexpr float kAnswerWait = 0.15f;     // s with no ground found: his feet's height
inline constexpr float kDownReach = 45.0f;      // cm round a down ray's hit that it holds
inline constexpr float kSweepReach = 30.0f;     // and round a hit along the path,
inline constexpr float kWallReach = 150.0f;     // or along a wall: walls are big, and a blade
                                                // turns or slides along one far from its hit
inline constexpr float kSweepLife = 1.5f;       // s a hit along the path is kept untouched
inline constexpr float kDeepLeast = 6.0f;       // cm behind a plane that is still in it,
inline constexpr float kDeepLate = 0.035f;      // and s of its speed (an answer is late)
inline constexpr float kLookLeast = 0.035f;     // s ahead a ray along the path looks
inline constexpr float kLookMost = 0.1f;
inline constexpr float kLookTurn = 0.6f;        // rad it turns in that time at most

// Sticking in, as the old drop (NativeDrop.h uses these): at least this fast into it, within
// 45 degrees of straight in, 6 to 12 cm deep by speed.
inline constexpr float kStickCos = 0.7071f;
inline constexpr float kStickSpeed = 150.0f;
inline constexpr float kStickFast = 900.0f;
inline constexpr float kStickLeast = 6.0f;
inline constexpr float kStickMost = 12.0f;
// And the point moves along itself, not across: a tumbling slap does not stick.
inline constexpr float kStickAlong = 0.7f;

// The game's surface types, in the order of its table of names (+0x17B6AC0).
inline constexpr const char* kSurfaces[] = {
    "Unspecified", "Leaves", "Stone",   "SolidMetal", "Ice",   "Bamboo", "Water",
    "Wood",        "Body",   "Dirt",    "Grass",      "Gravel", "Tile",   "Fabric",
    "Sand",        "Snow",   "Leather", "Ash",        "Mud",   "PackedDirt", "Straw",
    "Puddle",      "Moss",   "RiverRock", "RedGoo",   "Ink"};
inline constexpr int kSurfaceCount = static_cast<int>(sizeof(kSurfaces) / sizeof(kSurfaces[0]));
inline constexpr int kNoSurface = -1;  // not looked up

inline const char* SurfaceName(int surface) {
    return surface >= 0 && surface < kSurfaceCount ? kSurfaces[surface] : "not known";
}

// A blade lies down on water and hard things. On a body it would be left in the air when
// that moves. It can stick in everything else, and in what is not known (headset,
// 2026-11-30: "Keep all of these").
inline bool CanStickIn(int surface) {
    switch (surface) {
        case 2:   // Stone
        case 3:   // SolidMetal
        case 4:   // Ice
        case 6:   // Water
        case 8:   // Body
        case 12:  // Tile
        case 21:  // Puddle
        case 23:  // RiverRock
            return false;
        default:
            return true;
    }
}

// A wall (a normal with Z of 0.5 or less) only takes it when it is known to be wood: a house
// wall that is not known may be plaster or stone.
inline bool CanStickInWall(int surface) {
    return surface == 5 || surface == 7 || surface == 20;  // Bamboo, Wood, Straw
}

// How a surface answers an impact: its bounce (restitution), its grip (Coulomb friction) and
// how much it soaks up (per s, water).
struct Material {
    float bounce;
    float grip;
    float soak;
};
inline Material MaterialOf(int surface) {
    switch (surface) {
        case 2: case 3: case 12: case 23:  // Stone, SolidMetal, Tile, RiverRock: a clatter
            return {0.30f, 0.40f, 0.0f};
        case 4:  // Ice
            return {0.25f, 0.08f, 0.0f};
        case 5: case 7:  // Bamboo, Wood
            return {0.20f, 0.45f, 0.0f};
        case 11:  // Gravel
            return {0.12f, 0.60f, 0.0f};
        case 9: case 19:  // Dirt, PackedDirt: a thud
            return {0.08f, 0.60f, 0.0f};
        case 1: case 10: case 14: case 15: case 17: case 20: case 22: case 13: case 16:
            // Leaves, Grass, Sand, Snow, Ash, Straw, Moss, Fabric, Leather
            return {0.05f, 0.70f, 0.0f};
        case 18: case 24: case 25:  // Mud, RedGoo, Ink
            return {0.02f, 0.80f, 2.0f};
        case 6: case 21:  // Water, Puddle: it lies on it, as the old drop
            return {0.0f, 0.90f, 6.0f};
        case 8:  // Body
            return {0.10f, 0.60f, 0.0f};
        default:  // Unspecified, or not known
            return {0.12f, 0.55f, 0.0f};
    }
}

// weapon_physics.txt: no file is all on. Words: `off` (the old drop), `on`, `bounce <0..3>`,
// `friction <0..3>`, `drag <0..5>` (shares of the defaults), `spin 0|1` (the hand's spin),
// `walls 0|1` (rays along its path), `stick_walls 0|1` (into wooden walls and trees). `#`
// starts a comment.
struct Config {
    bool on = true;
    float bounce = 1.0f;
    float friction = 1.0f;
    float drag = 1.0f;
    bool spin = true;
    bool walls = true;
    bool stickWalls = true;

    bool operator==(const Config& o) const {
        return on == o.on && bounce == o.bounce && friction == o.friction && drag == o.drag &&
               spin == o.spin && walls == o.walls && stickWalls == o.stickWalls;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline Config Parse(const std::string& text) {
    Config c;
    std::string clean;
    bool comment = false;
    for (char ch : text) {
        comment = ch == '#' ? true : ch == '\n' ? false : comment;
        clean += comment ? ' ' : ch;
    }
    std::istringstream in(clean);
    std::string word;
    while (in >> word) {
        for (char& ch : word) {
            ch = static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        }
        if (word == "off") {
            c.on = false;
            continue;
        }
        if (word == "on") {
            c.on = true;
            continue;
        }
        float* share = word == "bounce"     ? &c.bounce
                       : word == "friction" ? &c.friction
                       : word == "drag"     ? &c.drag
                                            : nullptr;
        bool* flag = word == "spin"          ? &c.spin
                     : word == "walls"       ? &c.walls
                     : word == "stick_walls" ? &c.stickWalls
                                             : nullptr;
        if (!share && !flag) {
            continue;
        }
        const std::streampos at = in.tellg();
        float number = 0.0f;
        if (!(in >> number)) {
            in.clear();
            in.seekg(at);
            continue;
        }
        if (share) {
            const float most = share == &c.drag ? 5.0f : 3.0f;
            if (std::isfinite(number) && number >= 0.0f && number <= most) {
                *share = number;
            }
        } else if (number == 0.0f || number == 1.0f) {
            *flag = number == 1.0f;
        }
    }
    return c;
}

// --- Small vector and quaternion maths (quaternions are x, y, z, w) ---------------------

namespace math {

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                        a[0] * b[1] - a[1] * b[0]};
    out[0] = c[0];
    out[1] = c[1];
    out[2] = c[2];
}
inline float Length(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline bool Finite(const float* a, int n) {
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(a[i])) {
            return false;
        }
    }
    return true;
}

inline void Rotate(const float q[4], const float v[3], float out[3]) {
    // v + 2w (u x v) + 2 u x (u x v), u the vector part
    const float u[3] = {q[0], q[1], q[2]};
    float t[3];
    Cross(u, v, t);
    for (float& x : t) {
        x *= 2.0f;
    }
    float ut[3];
    Cross(u, t, ut);
    for (int i = 0; i < 3; ++i) {
        out[i] = v[i] + q[3] * t[i] + ut[i];
    }
}

inline void Multiply(const float a[4], const float b[4], float out[4]) {  // a, then b's turn after
    const float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                        a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                        a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                        a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    std::memcpy(out, r, sizeof(r));
}

inline void Normalize(float q[4]) {
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(l > 1.0e-12f)) {
        q[0] = q[1] = q[2] = 0.0f;
        q[3] = 1.0f;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        q[i] /= l;
    }
}

// The turn whose rows are a place's X, Y and Z (NativeDraw.h ToQuaternion, the same).
inline void FromRows(const float m[16], float q[4]) {
    nativedraw::ToQuaternion(m, q);
    Normalize(q);
}

inline void ToRows(const float q[4], float m[16]) {
    const float axes[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int r = 0; r < 3; ++r) {
        Rotate(q, axes[r], m + 4 * r);
        m[4 * r + 3] = 0.0f;
    }
    m[15] = 1.0f;
}

// q turned by w (rad/s, the world's) for t seconds, exactly.
inline void Turn(float q[4], const float w[3], float t) {
    const float angle = Length(w) * t;
    if (!(angle > 1.0e-9f)) {
        return;
    }
    const float s = std::sin(0.5f * angle) / Length(w);
    const float d[4] = {w[0] * s, w[1] * s, w[2] * s, std::cos(0.5f * angle)};
    Multiply(d, q, q);
    Normalize(q);
}

// The turn (rad, the world's) that takes a to b, the short way.
inline void Between(const float a[4], const float b[4], float out[3]) {
    const float inverse[4] = {-a[0], -a[1], -a[2], a[3]};
    float d[4];
    Multiply(b, inverse, d);
    if (d[3] < 0.0f) {
        for (float& x : d) {
            x = -x;
        }
    }
    const float s = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float angle = 2.0f * std::atan2(s, d[3]);
    for (int i = 0; i < 3; ++i) {
        out[i] = s > 1.0e-9f ? d[i] / s * angle : 0.0f;
    }
}

inline void Slerp(const float a[4], const float b[4], float t, float out[4]) {
    float w[3];
    Between(a, b, w);
    float q[4] = {a[0], a[1], a[2], a[3]};
    Turn(q, w, t);
    std::memcpy(out, q, sizeof(q));
}

}  // namespace math

// How fast a held thing turns, from its place in each image (rad/s, the world's): the
// hand's spin as it lets go, smoothed over 40 ms as HandSpeed (NativeDrop.h) smooths its
// speed. A gap or a jump of more than 70 degrees in one image (a snap turn) forgets it.
class HandSpin {
public:
    void Add(const float place[16], float dt) {
        if (!place || !(dt > 0.0f && dt <= 0.1f) || !nativesword::Rigid(place)) {
            *this = HandSpin();
            return;
        }
        float q[4];
        math::FromRows(place, q);
        if (!known_) {
            std::memcpy(q_, q, sizeof(q_));
            known_ = true;
            return;
        }
        float turn[3];
        math::Between(q_, q, turn);
        std::memcpy(q_, q, sizeof(q_));
        if (!(math::Length(turn) <= 1.2f)) {
            spin_[0] = spin_[1] = spin_[2] = 0.0f;
            return;
        }
        const float share = 1.0f - std::exp(-dt / 0.04f);
        for (int i = 0; i < 3; ++i) {
            spin_[i] += (turn[i] / dt - spin_[i]) * share;
        }
    }
    const float* spin() const { return spin_; }

private:
    bool known_ = false;
    float q_[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float spin_[3] = {};
};

// --- Its shape --------------------------------------------------------------------------

inline constexpr int kMostPoints = 8;

struct Point {
    float at[3];  // along it, in its own frame
    float radius;
    const char* name;
};

struct Shape {
    float mass = 1.2f;              // kg
    float com[3] = {0, 0, 12.0f};   // its centre of mass, in its own frame
    float across = 1233.0f;         // kg cm^2 about the centre, across it
    float along = 37.0f;            // and about its own Z
    int count = 0;
    Point point[kMostPoints] = {};
    int tip = -1;                   // its far end (the point of a blade)
    float into[3] = {0, 0, 1};      // the way that point goes in, in its own frame
    int down[3] = {0, 0, 0};        // the points under which rays look straight down
    // The points whose paths are looked along, and how far: 0 all the way, 1 half way. The ends,
    // which turn the most, get both (a spinning blade's path is an arc, and one straight ray
    // cuts its corner). Every ray starts back where the point came from, which is known to be open.
    static constexpr int kSweeps = 7;
    int sweep[kSweeps] = {};
    int part[kSweeps] = {};
};

// From its length along its own Z (`from` the pommel or end, `to` the tip or the other end),
// where it balances, whether it is curved (NativeDraw.h's curve, toward its +Y), its mass
// (kg; 0: 1.1 kg a metre) and its guard's radius (cm; 0: none, a scabbard). Nonsense gives
// the katana.
inline Shape MakeShape(float from, float to, float balance, bool curved, float mass,
                       float guard) {
    constexpr int kSweepsOf = Shape::kSweeps;
    if (!(std::isfinite(from) && std::isfinite(to) && to > from + 5.0f && to - from < 400.0f)) {
        from = -23.7f;
        to = 85.6f;
        balance = 12.0f;
        guard = 3.8f;
    }
    const float length = to - from;
    if (!(std::isfinite(balance) && balance > from && balance < to)) {
        balance = from + 0.5f * length;
    }
    Shape s;
    s.mass = std::isfinite(mass) && mass > 0.02f && mass < 10.0f ? mass : 0.011f * length;
    const bool blade = std::isfinite(guard) && guard > 0.0f && from < 0.0f && to > 0.0f;
    const auto curve = [curved](float z) {
        return curved ? nativedraw::CurveY(z, nativedraw::kCurve) : 0.0f;
    };
    const auto add = [&s, &curve](float z, float y, float radius, const char* name) {
        Point& p = s.point[s.count++];
        p.at[0] = 0.0f;
        p.at[1] = curve(z) + y;
        p.at[2] = z;
        p.radius = radius;
        p.name = name;
    };
    // Along the blade, a pair: its edge and its back. It is flat, not round: on its edge it
    // stands on one of them and falls onto its flat; on its flat it lies on both.
    if (blade) {
        const bool katana = to > 50.0f;
        const float half = katana ? 1.0f : 0.6f;     // half its width, edge to back
        const float thin = katana ? 0.5f : 0.4f;     // half its thickness
        const float point = 0.4f;
        const float nearTip = to - (katana ? 8.0f : 4.0f);  // the flat near the tip
        add(from + 1.6f, 0.0f, 1.6f, "pommel");
        add(0.0f, 0.0f, std::fmin(guard, 6.0f), "guard");
        add(0.45f * to, half, thin, "edge");
        add(0.45f * to, -half, thin, "back");
        add(nearTip, half, thin, "edge");
        add(nearTip, -half, thin, "back");
        add(to - point, 0.0f, point, "tip");
        const int down[3] = {0, 2, 4};
        const int sweep[kSweepsOf] = {0, 0, 1, 2, 4, 6, 6};
        const int part[kSweepsOf] = {1, 0, 0, 0, 0, 1, 0};
        std::memcpy(s.down, down, sizeof(down));
        std::memcpy(s.sweep, sweep, sizeof(sweep));
        std::memcpy(s.part, part, sizeof(part));
    } else {
        add(from + 2.0f, 0.0f, 2.0f, "end");
        add(from + length / 3.0f, 0.8f, 1.2f, "body");
        add(from + length / 3.0f, -0.8f, 1.2f, "body");
        add(from + 2.0f * length / 3.0f, 0.8f, 1.2f, "body");
        add(from + 2.0f * length / 3.0f, -0.8f, 1.2f, "body");
        add(to - 2.0f, 0.0f, 2.0f, "end");
        const int down[3] = {0, 1, 3};
        const int sweep[kSweepsOf] = {0, 0, 1, 3, 4, 5, 5};
        const int part[kSweepsOf] = {1, 0, 0, 0, 0, 1, 0};
        std::memcpy(s.down, down, sizeof(down));
        std::memcpy(s.sweep, sweep, sizeof(sweep));
        std::memcpy(s.part, part, sizeof(part));
    }
    s.tip = s.count - 1;
    s.com[0] = 0.0f;
    s.com[1] = curve(balance);
    s.com[2] = balance;
    // Inertia across: a handle (from to 0) and a blade (0 to the tip), each a rod, their
    // shares set by where it balances. A scabbard, or a share that makes no sense: one rod.
    const auto rod = [](float m, float a, float b, float about) {
        const float l = b - a, c = 0.5f * (a + b);
        return m * (l * l / 12.0f + (c - about) * (c - about));
    };
    float across = rod(s.mass, from, to, balance);
    if (blade) {
        const float ch = 0.5f * from, cb = 0.5f * to;
        const float share = (balance - ch) / (cb - ch);  // the blade's share of the mass
        if (share > 0.1f && share < 0.95f) {
            across = rod(s.mass * (1.0f - share), from, 0.0f, balance) +
                     rod(s.mass * share, 0.0f, to, balance);
        }
    }
    s.across = std::fmax(across, 1.0f);
    // About its own Z it is thin: a few kg cm^2. Kept at 3% of across, or a touch at its
    // curved side would spin it about itself like a drill.
    s.along = 0.03f * s.across;
    // Its point goes in along the curve's tangent there (NativeDrop.h Tip).
    s.into[0] = 0.0f;
    s.into[1] = 0.0f;
    s.into[2] = 1.0f;
    if (curved) {
        const float past = to - nativedraw::kLevel;
        const float r = nativedraw::kCurve;
        if (std::fabs(past) < 0.9f * r) {
            const float lean = past / std::sqrt(r * r - past * past);
            const float size = std::hypot(1.0f, lean);
            s.into[1] = lean / size;
            s.into[2] = 1.0f / size;
        }
    }
    return s;
}

// --- The body ---------------------------------------------------------------------------

// What it met, for the log (and later sparks and sounds).
struct Bounce {
    float speed = 0.0f;  // cm/s into it
    int surface = kNoSurface;
    int point = 0;       // Shape::point
    bool wall = false;
    float time = 0.0f;   // s after it left the hand
};

struct Stats {
    float speed = 0.0f;      // cm/s, its centre's, as it left the hand
    float spin = 0.0f;       // rad/s
    float tumble = 0.0f;     // rad/s of that end over end (across it)
    int bounces = 0;
    float hardest = 0.0f;    // cm/s, the hardest bounce
    int hardestSurface = kNoSurface;
    float firstTouch = -1.0f;  // s
    float slid = 0.0f;       // cm its centre moved while it touched something
    float time = 0.0f;       // s from the hand to rest, or to sticking in
    bool stuck = false;
    bool wall = false;       // stuck in a wall
    float angle = 0.0f;      // degrees from the surface (90 straight in) when it stuck
    float stuckSpeed = 0.0f; // cm/s into it
    float depth = 0.0f;      // cm in
    int surface = kNoSurface;  // what it rests or sticks in
    bool forced = false;     // still moving after kMostAwake: put to sleep
    bool floor = false;      // rested on his feet's height (no ground found)
};

// A plane that a ray found: where, which way out, and what.
struct Plane {
    bool used = false;
    float at[3] = {};
    float n[3] = {0, 0, 1};
    int surface = kNoSurface;
    float reach = 0.0f;   // cm round `at`; 0 is everywhere (his feet's height)
    float born = 0.0f;    // s, or when it was last touched
    bool wall = false;    // reach is along it, and it goes all the way down
    // The points found in it (a bit each), pushed out however deep they are: one found late
    // stays found while it slows down. Others that deep are on its far side.
    uint32_t inside = 0;
};

class Rigid {
public:
    static constexpr int kDownPlanes = 4;   // one for each down ray (NativeDrop.h's 0 to 3)
    static constexpr int kSweepPlanes = 12;
    static constexpr int kPlanes = kDownPlanes + kSweepPlanes + 1;  // and his feet's height
    static constexpr int kFloor = kPlanes - 1;

    bool active() const { return active_; }
    bool asleep() const { return active_ && asleep_; }
    bool stuck() const { return stuck_; }
    bool turning() const { return turning_; }
    float depth() const { return stats_.depth; }
    const Stats& stats() const { return stats_; }
    const Shape& shape() const { return shape_; }
    const Config& config() const { return config_; }
    float time() const { return time_; }
    bool groundKnown() const { return groundKnown_; }
    float speed() const { return math::Length(v_); }
    const Plane& plane(int i) const { return planes_[i]; }  // for the tests

    // `place` the origin's (the hilt for blades), `velocity` the hand's (at the origin),
    // `spin` the hand's (rad/s, the world's; null: none), `floor` his feet's height. False,
    // and nothing changes, unless all can be read.
    bool Start(const float place[16], const float velocity[3], const float spin[3],
               const Shape& shape, float floor, const Config& config) {
        if (!nativesword::Rigid(place) || !math::Finite(velocity, 3) || !std::isfinite(floor) ||
            shape.count < 2 || !(shape.mass > 0.0f) || !(shape.across > 0.0f) ||
            !(shape.along > 0.0f)) {
            return false;
        }
        *this = Rigid();
        shape_ = shape;
        config_ = config;
        floor_ = floor;
        math::FromRows(place, q_);
        float com[3];
        math::Rotate(q_, shape_.com, com);
        for (int i = 0; i < 3; ++i) {
            x_[i] = place[12 + i] + com[i];
        }
        float w[3] = {0.0f, 0.0f, 0.0f};
        if (config.spin && spin && math::Finite(spin, 3)) {
            const float size = math::Length(spin);
            const float keep = size > kMostSpin ? kMostSpin / size : 1.0f;
            for (int i = 0; i < 3; ++i) {
                w[i] = spin[i] * keep;
            }
        }
        float around[3];
        math::Cross(w, com, around);  // the centre's share of the spin
        for (int i = 0; i < 3; ++i) {
            v_[i] = velocity[i] + around[i];
        }
        const float speed = math::Length(v_);
        if (speed > kMostSpeed) {
            for (float& c : v_) {
                c *= kMostSpeed / speed;
            }
        }
        Momentum(w, l_);
        stats_.speed = math::Length(v_);
        stats_.spin = math::Length(w);
        float axis[3];
        Axis(axis);
        const float spinAlong = math::Dot(w, axis);
        stats_.tumble = std::sqrt(std::fmax(0.0f, stats_.spin * stats_.spin - spinAlong * spinAlong));
        std::memcpy(xWas_, x_, sizeof(xWas_));
        active_ = true;
        return true;
    }

    void Clear() { *this = Rigid(); }

    // Where its origin is, as a place.
    void Place(float out[16]) const {
        math::ToRows(q_, out);
        float com[3];
        math::Rotate(q_, shape_.com, com);
        for (int i = 0; i < 3; ++i) {
            out[12 + i] = x_[i] - com[i];
        }
    }

    // A point of its shape in the world, and how fast it moves.
    void PointAt(int i, float out[3]) const { At(shape_.point[i].at, out); }
    void PointVelocity(int i, float out[3]) const {
        float p[3], r[3], w[3];
        PointAt(i, p);
        for (int k = 0; k < 3; ++k) {
            r[k] = p[k] - x_[k];
        }
        Omega(w);
        math::Cross(w, r, out);
        for (int k = 0; k < 3; ++k) {
            out[k] += v_[k];
        }
    }

    // The path of a point for a ray: from where it is to where it will be a little later
    // (two and a half images at least: the answer comes an image late, and covers the next).
    // False when it hardly moves.
    // `part` 1 is half way (Shape::part).
    bool Path(int i, int part, float from[3], float to[3]) const {
        float w[3];
        Omega(w);
        const float turn = math::Length(w);
        float look = std::fmin(kLookMost, turn > 1.0e-3f ? kLookTurn / turn : kLookMost);
        look = std::fmin(kMostFrame, std::fmax(look, std::fmax(kLookLeast, 2.5f * lastDt_)));
        PointAt(i, from);
        Predict(i, part == 1 ? 0.5f * look : look, w, to);
        float way[3];
        for (int k = 0; k < 3; ++k) {
            way[k] = to[k] - from[k];
        }
        const float length = math::Length(way);
        if (!(length > 0.5f)) {
            return false;
        }
        // Past it by its radius and 3 cm, and from back where it came from by its radius and
        // 4 cm: a point that slid a little into a wall before the wall was known still meets
        // its face (a ray that starts inside meets nothing). Not more: from further back, a
        // ray could start behind a thin wall that the point is leaving, and meet its far side.
        const float past = shape_.point[i].radius + 3.0f;
        const float back = shape_.point[i].radius + 4.0f;
        for (int k = 0; k < 3; ++k) {
            to[k] += way[k] / length * past;
            from[k] -= way[k] / length * back;
        }
        return true;
    }

    // Where a point will be in t seconds, falling and turning as it does now.
    void Predict(int i, float t, const float w[3], float out[3]) const {
        float q[4] = {q_[0], q_[1], q_[2], q_[3]};
        math::Turn(q, w, t);
        float local[3], r[3];
        for (int k = 0; k < 3; ++k) {
            local[k] = shape_.point[i].at[k] - shape_.com[k];
        }
        math::Rotate(q, local, r);
        for (int k = 0; k < 3; ++k) {
            out[k] = x_[k] + v_[k] * t + r[k];
        }
        out[2] -= 0.5f * kGravity * t * t;
    }

    // A down ray's answer (`ray` 0 to 3): the ground under a point, or nothing (null).
    void SetGround(int ray, const float at[3], const float n[3], int surface) {
        if (ray < 0 || ray >= kDownPlanes) {
            return;
        }
        Plane& p = planes_[ray];
        p.used = false;
        if (!at || !n || !math::Finite(at, 3) || !math::Finite(n, 3)) {
            return;
        }
        if (!Set(&p, at, n, surface, kDownReach)) {
            return;
        }
        groundKnown_ = true;
    }

    // A hit along a point's path: kept for a while, or the same one met again refreshed.
    void AddSweep(const float at[3], const float n[3], int surface) {
        if (!math::Finite(at, 3) || !math::Finite(n, 3)) {
            return;
        }
        const float size = math::Length(n);
        if (!(size > 0.5f && size < 1.5f)) {
            return;
        }
        Plane* same = nullptr;
        Plane* empty = nullptr;
        Plane* oldest = nullptr;
        for (int i = kDownPlanes; i < kDownPlanes + kSweepPlanes; ++i) {
            Plane& p = planes_[i];
            if (!p.used || time_ - p.born > kSweepLife) {
                empty = empty ? empty : &p;
                continue;
            }
            // The same surface met again: near the last hit, or (a wall) in the same plane
            // within its reach.
            const float d[3] = {at[0] - p.at[0], at[1] - p.at[1], at[2] - p.at[2]};
            const float facing = math::Dot(n, p.n) / size;
            const bool close = math::Length(d) < 10.0f && facing > 0.97f;
            const bool along = p.wall && facing > 0.99f && std::fabs(math::Dot(d, p.n)) < 1.5f &&
                               math::Length(d) < 0.5f * p.reach;
            if (!same && (close || along)) {
                same = &p;
            }
            if (!oldest || p.born < oldest->born) {
                oldest = &p;
            }
        }
        Plane* slot = same ? same : empty ? empty : oldest;
        const bool wall = n[2] / size <= 0.5f;
        if (slot && Set(slot, at, n, surface, wall ? kWallReach : kSweepReach) && !wall) {
            groundKnown_ = true;
        }
    }

    // Freezes it where it is (planted by hand, NativeDrop.h Plant).
    void Freeze(const float place[16], float depth) {
        if (!active_ || !nativesword::Rigid(place)) {
            return;
        }
        math::FromRows(place, q_);
        float com[3];
        math::Rotate(q_, shape_.com, com);
        for (int i = 0; i < 3; ++i) {
            x_[i] = place[12 + i] + com[i];
            v_[i] = l_[i] = 0.0f;
        }
        stuck_ = asleep_ = true;
        stats_.stuck = true;
        stats_.depth = depth;
        stats_.time = time_;
    }

    // Turns it to `place`'s angle over `seconds` as it falls, not spinning (a death's drop
    // point-down, NativeDrop.h PointDown). Touching anything ends the turn at once.
    void TurnTo(const float place[16], float seconds) {
        if (!active_ || asleep_ || stuck_ || !nativesword::Rigid(place)) {
            return;
        }
        std::memcpy(turnFrom_, q_, sizeof(turnFrom_));
        math::FromRows(place, turnTo_);
        turn_ = 0.0f;
        turnTime_ = std::fmax(0.05f, seconds);
        turning_ = true;
        l_[0] = l_[1] = l_[2] = 0.0f;
    }

    // The bounces not yet told, oldest first.
    bool TakeBounce(Bounce* out) {
        if (bounceRead_ == bounceWrite_) {
            return false;
        }
        *out = bounces_[bounceRead_ % kBounceKept];
        ++bounceRead_;
        return true;
    }

    void Update(float dt) {
        if (!active_ || asleep_ || !(dt > 0.0f) || !std::isfinite(dt)) {
            return;
        }
        dt = std::fmin(dt, kMostFrame);
        lastDt_ = dt;
        acc_ += dt;
        while (acc_ >= kStep * 0.999f && !asleep_) {  // a float's rounding is not a step lost
            acc_ -= kStep;
            Step(kStep);
        }
    }

    // All its energy (kinetic and height): it never gains any, but by pushing out of a
    // surface it was found in late.
    float Energy() const {
        float w[3];
        Omega(w);
        return 0.5f * shape_.mass * math::Dot(v_, v_) + 0.5f * math::Dot(l_, w) +
               shape_.mass * kGravity * x_[2];
    }
    const float* momentum() const { return l_; }
    const float* velocity() const { return v_; }
    const float* centre() const { return x_; }
    void Spin(float out[3]) const { Omega(out); }

private:
    static constexpr int kBounceKept = 8;
    static constexpr int kMostPairs = 128;  // every point against every plane

    struct Pair {
        int point;
        int plane;
        float gap;
        float r[3];     // from the centre to where it touches
        float n[3];
        float target;   // cm/s out along n wanted
        float kn;       // its effective mass along n
        float jn;       // impulse so far
        float jt[3];
        Material m;
    };

    void Axis(float out[3]) const {
        const float z[3] = {0.0f, 0.0f, 1.0f};
        math::Rotate(q_, z, out);
    }

    // The inverse inertia in the world, applied: about its own Z it is `along`, across it
    // `across`.
    void InverseInertia(const float u[3], float out[3]) const {
        float a[3];
        Axis(a);
        const float ua = math::Dot(u, a);
        const float k = 1.0f / shape_.along - 1.0f / shape_.across;
        for (int i = 0; i < 3; ++i) {
            out[i] = u[i] / shape_.across + k * ua * a[i];
        }
    }
    void Momentum(const float w[3], float out[3]) const {
        float a[3];
        Axis(a);
        const float wa = math::Dot(w, a);
        for (int i = 0; i < 3; ++i) {
            out[i] = shape_.across * w[i] + (shape_.along - shape_.across) * wa * a[i];
        }
    }
    void Omega(float out[3]) const { InverseInertia(l_, out); }

    void At(const float local[3], float out[3]) const {
        float d[3];
        for (int k = 0; k < 3; ++k) {
            d[k] = local[k] - shape_.com[k];
        }
        math::Rotate(q_, d, out);
        for (int k = 0; k < 3; ++k) {
            out[k] += x_[k];
        }
    }

    bool Set(Plane* p, const float at[3], const float n[3], int surface, float reach) {
        const float size = math::Length(n);
        if (!(size > 0.5f && size < 1.5f)) {
            return false;
        }
        const float unit[3] = {n[0] / size, n[1] / size, n[2] / size};
        const float moved[3] = {at[0] - p->at[0], at[1] - p->at[1], at[2] - p->at[2]};
        const bool same = p->used && math::Dot(unit, p->n) > 0.99f &&
                          std::fabs(math::Dot(moved, unit)) < 1.5f;
        p->inside = same ? p->inside : 0u;
        p->used = true;
        for (int k = 0; k < 3; ++k) {
            p->at[k] = at[k];
            p->n[k] = unit[k];
        }
        p->surface = surface;
        p->reach = reach;
        p->born = time_;
        p->wall = p->n[2] <= 0.5f;
        return true;
    }

    bool FloorUsed() const { return !groundKnown_ && time_ >= kAnswerWait; }

    // Every point near enough to a plane to matter this step.
    int Gather(Pair* pairs) {
        if (FloorUsed()) {
            Plane& f = planes_[kFloor];
            f.used = true;
            f.at[0] = x_[0];
            f.at[1] = x_[1];
            f.at[2] = floor_;
            f.n[0] = f.n[1] = 0.0f;
            f.n[2] = 1.0f;
            f.surface = kNoSurface;
            f.reach = 0.0f;
        } else {
            planes_[kFloor].used = false;
        }
        int count = 0;
        for (int i = 0; i < shape_.count; ++i) {
            float p[3], pv[3];
            PointAt(i, p);
            PointVelocity(i, pv);
            const float deep = kDeepLeast + math::Length(pv) * kDeepLate;
            for (int j = 0; j < kPlanes && count < kMostPairs; ++j) {
                const Plane& plane = planes_[j];
                if (!plane.used ||
                    (j >= kDownPlanes && j < kFloor && time_ - plane.born > kSweepLife)) {
                    continue;
                }
                const float off[3] = {p[0] - plane.at[0], p[1] - plane.at[1], p[2] - plane.at[2]};
                const float dist = math::Dot(off, plane.n);
                if (plane.reach > 0.0f && plane.wall) {
                    // A wall goes down to the ground: a blade that slides down it is still
                    // held out of it, far below where it was met.
                    const float flat = std::hypot(plane.n[0], plane.n[1]);
                    const float along = flat > 1.0e-3f
                                            ? std::fabs(off[0] * -plane.n[1] + off[1] * plane.n[0]) / flat
                                            : 0.0f;
                    if (along > plane.reach || off[2] > plane.reach) {
                        continue;
                    }
                } else if (plane.reach > 0.0f) {
                    const float side = math::Dot(off, off) - dist * dist;
                    if (side > plane.reach * plane.reach) {
                        continue;
                    }
                }
                const float gap = dist - shape_.point[i].radius;
                const uint32_t bit = 1u << i;
                if (gap >= 0.0f) {
                    planes_[j].inside &= ~bit;
                }
                if (gap > 60.0f || (j != kFloor && gap < -deep && !(plane.inside & bit))) {
                    continue;
                }
                if (gap < -kSlop) {
                    planes_[j].inside |= bit;
                }
                if (gap < 5.0f && j >= kDownPlanes && j < kFloor) {
                    planes_[j].born = time_;  // what it is near is kept,
                    if (plane.wall && gap < 1.0f) {  // and a wall follows what slides along it
                        for (int k = 0; k < 3; ++k) {
                            planes_[j].at[k] = p[k] - plane.n[k] * dist;
                        }
                    }
                }
                Pair& pair = pairs[count++];
                pair.point = i;
                pair.plane = j;
                pair.gap = gap;
                for (int k = 0; k < 3; ++k) {
                    pair.n[k] = plane.n[k];
                    pair.r[k] = p[k] - plane.n[k] * shape_.point[i].radius - x_[k];
                }
                pair.jn = 0.0f;
                pair.jt[0] = pair.jt[1] = pair.jt[2] = 0.0f;
                pair.m = MaterialOf(plane.surface);
            }
        }
        return count;
    }

    float Closing(const Pair& p) const {  // cm/s along n at the point (below 0: into it)
        float w[3], c[3];
        Omega(w);
        math::Cross(w, p.r, c);
        return (v_[0] + c[0]) * p.n[0] + (v_[1] + c[1]) * p.n[1] + (v_[2] + c[2]) * p.n[2];
    }

    float EffectiveMass(const float r[3], const float d[3]) const {
        float rd[3], i[3], c[3];
        math::Cross(r, d, rd);
        InverseInertia(rd, i);
        math::Cross(i, r, c);
        const float k = 1.0f / shape_.mass + math::Dot(d, c);
        return k > 0.0f ? 1.0f / k : 0.0f;
    }

    void Push(const float r[3], const float j[3]) {
        float t[3];
        math::Cross(r, j, t);
        for (int k = 0; k < 3; ++k) {
            v_[k] += j[k] / shape_.mass;
            l_[k] += t[k];
        }
    }

    // Moved and turned for t seconds. The turn is the exact one of a body that is round
    // about its own Z, with no torque: a spin about itself, and that axis carried round its
    // angular momentum. (Turning by w = I^-1 L at once lets the axis creep toward L and the
    // energy grow without end.)
    void Move(float t) {
        if (!(t > 0.0f)) {
            return;
        }
        for (int k = 0; k < 3; ++k) {
            x_[k] += v_[k] * t;
        }
        float a[3];
        Axis(a);
        const float about = math::Dot(l_, a) * (1.0f / shape_.along - 1.0f / shape_.across);
        const float spin[3] = {a[0] * about, a[1] * about, a[2] * about};
        const float carry[3] = {l_[0] / shape_.across, l_[1] / shape_.across, l_[2] / shape_.across};
        math::Turn(q_, spin, t);
        math::Turn(q_, carry, t);
    }

    // Point first, fast enough, straight enough, along itself, into what takes it.
    bool TryStick(const Pair& p) {
        if (p.point != shape_.tip || !point_ || turning_) {
            return false;
        }
        const Plane& plane = planes_[p.plane];
        const bool wall = plane.n[2] <= 0.5f;
        if (wall ? !(config_.stickWalls && CanStickInWall(plane.surface))
                 : !CanStickIn(plane.surface)) {
            return false;
        }
        float into[3], pv[3];
        math::Rotate(q_, shape_.into, into);
        PointVelocity(p.point, pv);
        const float speed = math::Length(pv);
        const float closing = -math::Dot(pv, p.n);
        const float straight = -math::Dot(into, p.n);
        if (closing < kStickSpeed || straight < kStickCos ||
            math::Dot(pv, into) < kStickAlong * speed) {
            return false;
        }
        const float share = std::fmin(1.0f, (closing - kStickSpeed) / (kStickFast - kStickSpeed));
        stats_.depth = kStickLeast + (kStickMost - kStickLeast) * share;
        std::memcpy(slideFrom_, x_, sizeof(slideFrom_));
        std::memcpy(slideWay_, into, sizeof(slideWay_));
        slideTime_ = std::fmax(0.03f, 2.0f * stats_.depth / closing);  // slows down evenly
        slide_ = 0.0f;
        stuck_ = true;
        v_[0] = v_[1] = v_[2] = 0.0f;
        l_[0] = l_[1] = l_[2] = 0.0f;
        stats_.stuck = true;
        stats_.wall = wall;
        stats_.angle = std::asin(std::fmin(1.0f, straight)) * 57.29578f;
        stats_.stuckSpeed = closing;
        stats_.surface = plane.surface;
        stats_.time = time_;
        return true;
    }

    void Resolve(Pair* pairs, int count, float h) {
        // Touching ones only.
        Pair* touch[kMostPairs];
        int n = 0;
        for (int i = 0; i < count; ++i) {
            if (pairs[i].gap <= kSlop) {
                touch[n++] = &pairs[i];
            }
        }
        if (n == 0) {
            return;
        }
        if (turning_) {  // a death's turn ends at the first touch
            std::memcpy(q_, turnTo_, sizeof(q_));
            turning_ = false;
            return;  // the next step finds what it touches, turned
        }
        float hardest = 0.0f;
        Pair* first = nullptr;
        for (int i = 0; i < n; ++i) {
            Pair& p = *touch[i];
            const float vn = Closing(p);
            if (vn < 0.0f && TryStick(p)) {
                return;
            }
            p.kn = EffectiveMass(p.r, p.n);
            const float bounce = std::fmin(1.0f, p.m.bounce * config_.bounce);
            p.target = vn < -kBounceLeast ? -bounce * vn : 0.0f;
            if (p.target > 0.0f && -vn > hardest) {
                hardest = -vn;
                first = &p;
            }
        }
        if (first && first->target >= kBounceCounted && time_ - lastBounce_ > 0.06f) {
            lastBounce_ = time_;
            const Plane& plane = planes_[first->plane];
            Bounce b;
            b.speed = hardest;
            b.surface = plane.surface;
            b.point = first->point;
            b.wall = plane.n[2] <= 0.5f;
            b.time = time_;
            bounces_[bounceWrite_ % kBounceKept] = b;
            ++bounceWrite_;
            if (bounceWrite_ - bounceRead_ > kBounceKept) {
                bounceRead_ = bounceWrite_ - kBounceKept;
            }
            ++stats_.bounces;
            if (hardest > stats_.hardest) {
                stats_.hardest = hardest;
                stats_.hardestSurface = plane.surface;
            }
        }
        for (int pass = 0; pass < 8; ++pass) {
            for (int i = 0; i < n; ++i) {
                Pair& p = *touch[i];
                const float vn = Closing(p);
                const float total = std::fmax(0.0f, p.jn + p.kn * (p.target - vn));
                const float dj = total - p.jn;
                p.jn = total;
                const float j[3] = {p.n[0] * dj, p.n[1] * dj, p.n[2] * dj};
                Push(p.r, j);
                // Friction: the sliding stopped, as far as the grip allows.
                float w[3], c[3];
                Omega(w);
                math::Cross(w, p.r, c);
                float vt[3];
                const float along = Closing(p);
                for (int k = 0; k < 3; ++k) {
                    vt[k] = v_[k] + c[k] - p.n[k] * along;
                }
                const float slide = math::Length(vt);
                if (slide < 1.0e-4f) {
                    continue;
                }
                const float t[3] = {vt[0] / slide, vt[1] / slide, vt[2] / slide};
                const float kt = EffectiveMass(p.r, t);
                float next[3];
                for (int k = 0; k < 3; ++k) {
                    next[k] = p.jt[k] - t[k] * kt * slide;
                }
                const float most = std::fmin(3.0f, p.m.grip * config_.friction) * p.jn;
                const float size = math::Length(next);
                if (size > most) {
                    for (float& x : next) {
                        x *= size > 0.0f ? most / size : 0.0f;
                    }
                }
                const float dt[3] = {next[0] - p.jt[0], next[1] - p.jt[1], next[2] - p.jt[2]};
                std::memcpy(p.jt, next, sizeof(next));
                Push(p.r, dt);
            }
        }
        // Touching: it stops rolling, and water and mud soak it up.
        float soak = 0.0f;
        float up[3] = {0.0f, 0.0f, 0.0f};
        int surface = kNoSurface;
        float most = -1.0f;
        for (int i = 0; i < n; ++i) {
            const Pair& p = *touch[i];
            soak = std::fmax(soak, p.m.soak);
            for (int k = 0; k < 3; ++k) {
                up[k] += p.n[k] * (p.jn + 1.0e-3f);
            }
            if (p.jn > most) {
                most = p.jn;
                surface = planes_[p.plane].surface;
            }
            if (p.plane >= kDownPlanes && p.plane < kFloor) {
                planes_[p.plane].born = time_;  // what it leans on is kept
            }
        }
        const float keep = std::exp(-(kRollDrag + soak) * h);
        for (int k = 0; k < 3; ++k) {
            l_[k] *= keep;
        }
        const float size0 = math::Length(up);
        if (size0 > 0.0f && math::Length(v_) < kFlatSpeed) {
            // Onto the flat of its blade: its turn about itself goes to where X is along the
            // ground's normal, whichever way is nearer.
            float a[3], x[3], y[3], w[3];
            Axis(a);
            const float e[3] = {1.0f, 0.0f, 0.0f}, f[3] = {0.0f, 1.0f, 0.0f};
            math::Rotate(q_, e, x);
            math::Rotate(q_, f, y);
            const float c = math::Dot(x, up) / size0;
            const float want = kFlatRate * (c < 0.0f ? -1.0f : 1.0f) * math::Dot(y, up) / size0;
            Omega(w);
            const float now = math::Dot(w, a);
            const float change = (want - now) * (1.0f - std::exp(-kFlatGrip * h));
            for (int k = 0; k < 3; ++k) {
                l_[k] += shape_.along * change * a[k];
            }
        }
        if (soak > 0.0f) {
            const float k2 = std::exp(-soak * h);
            for (float& c : v_) {
                c *= k2;
            }
        }
        touched_ = true;
        const float size = math::Length(up);
        if (size > 0.0f) {
            for (int k = 0; k < 3; ++k) {
                up_[k] = up[k] / size;
            }
        }
        stats_.surface = surface;
        stats_.floor = planes_[touch[0]->plane].reach == 0.0f;
        if (stats_.firstTouch < 0.0f) {
            stats_.firstTouch = time_;
        }
    }

    // Out of what it is in: the point moved out along n, by turning and moving it as an
    // impulse would.
    void PushOut(Pair* pairs, int count) {
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < count; ++i) {
                Pair& p = pairs[i];
                float at[3];
                PointAt(p.point, at);
                const Plane& plane = planes_[p.plane];
                const float off[3] = {at[0] - plane.at[0], at[1] - plane.at[1], at[2] - plane.at[2]};
                const float gap = math::Dot(off, plane.n) - shape_.point[p.point].radius;
                if (gap >= -kSlop) {
                    continue;
                }
                for (int k = 0; k < 3; ++k) {
                    p.r[k] = at[k] - plane.n[k] * shape_.point[p.point].radius - x_[k];
                }
                const float move = -(gap + kSlop) * 0.8f;
                const float kn = EffectiveMass(p.r, p.n);
                const float j[3] = {p.n[0] * move * kn, p.n[1] * move * kn, p.n[2] * move * kn};
                float t[3], turn[3];
                math::Cross(p.r, j, t);
                InverseInertia(t, turn);
                for (int k = 0; k < 3; ++k) {
                    x_[k] += j[k] / shape_.mass;
                }
                math::Turn(q_, turn, 1.0f);
            }
        }
    }

    void Step(float h) {
        time_ += h;
        if (stuck_) {  // sliding in along its point, as the old drop
            slide_ = std::fmin(1.0f, slide_ + h / slideTime_);
            const float in = stats_.depth * (1.0f - (1.0f - slide_) * (1.0f - slide_));
            for (int k = 0; k < 3; ++k) {
                x_[k] = slideFrom_[k] + slideWay_[k] * in;
            }
            asleep_ = slide_ >= 1.0f;
            return;
        }
        if (settling_) {
            settle_ = std::fmin(1.0f, settle_ + h / kSettleTime);
            math::Slerp(settleFrom_, settleTo_, nativedraw::SmoothStep(0.0f, 1.0f, settle_), q_);
            // Its lowest point kept on what it lies on: moved, not turned.
            Pair pairs[kMostPairs];
            const int count = Gather(pairs);
            float lowest = 1.0e30f;
            const float* n = up_;
            for (int i = 0; i < count; ++i) {
                if (pairs[i].gap < lowest && math::Dot(pairs[i].n, up_) > 0.7f) {
                    lowest = pairs[i].gap;
                    n = planes_[pairs[i].plane].n;
                }
            }
            if (lowest < 5.0f) {
                for (int k = 0; k < 3; ++k) {
                    x_[k] -= n[k] * lowest;
                }
            }
            // And out of a wall it leans on.
            for (int i = 0; i < count; ++i) {
                const Plane& plane = planes_[pairs[i].plane];
                if (math::Dot(plane.n, up_) > 0.7f) {
                    continue;
                }
                float p[3];
                PointAt(pairs[i].point, p);
                const float off[3] = {p[0] - plane.at[0], p[1] - plane.at[1], p[2] - plane.at[2]};
                const float gap = math::Dot(off, plane.n) - shape_.point[pairs[i].point].radius;
                if (gap < 0.0f) {
                    for (int k = 0; k < 3; ++k) {
                        x_[k] -= plane.n[k] * gap;
                    }
                }
            }
            asleep_ = settle_ >= 1.0f;
            return;
        }
        if (turning_) {
            turn_ = std::fmin(1.0f, turn_ + h / turnTime_);
            math::Slerp(turnFrom_, turnTo_, 1.0f - (1.0f - turn_) * (1.0f - turn_), q_);
            l_[0] = l_[1] = l_[2] = 0.0f;
            turning_ = turn_ < 1.0f;
        }
        // Gravity, and the air.
        v_[2] -= kGravity * h;
        const float drag = kAirDrag * config_.drag * math::Length(v_) * h;
        for (float& c : v_) {
            c /= 1.0f + drag;
        }
        const float spinKeep = std::exp(-kSpinDrag * config_.drag * h);
        for (float& c : l_) {
            c *= spinKeep;
        }
        // To each impact in turn, at its time, within the step.
        touched_ = false;
        Pair pairs[kMostPairs];
        float left = h;
        int count = 0;
        for (int pass = 0; pass < 4 && left > 1.0e-7f; ++pass) {
            count = Gather(pairs);
            Resolve(pairs, count, h);
            if (stuck_) {
                return;
            }
            float next = left;
            for (int i = 0; i < count; ++i) {
                if (pairs[i].gap <= kSlop) {
                    continue;
                }
                const float vn = Closing(pairs[i]);
                if (vn < 0.0f) {
                    next = std::fmin(next, (pairs[i].gap - 0.5f * kSlop) / -vn);
                }
            }
            next = std::fmax(0.0f, next);
            Move(next);
            left -= next;
        }
        Move(left);
        count = Gather(pairs);
        PushOut(pairs, count);
        // How far it slid, and asleep when still.
        if (touched_) {
            const float d[3] = {x_[0] - xWas_[0], x_[1] - xWas_[1], x_[2] - xWas_[2]};
            stats_.slid += math::Length(d);
        }
        std::memcpy(xWas_, x_, sizeof(xWas_));
        float w[3];
        Omega(w);
        const bool still = touched_ && math::Length(v_) < kSleepSpeed && math::Length(w) < kSleepSpin;
        quiet_ = still ? quiet_ + h : 0.0f;
        if (quiet_ >= kSleepTime || time_ >= kMostAwake) {
            stats_.forced = quiet_ < kSleepTime;
            Settle();
        }
    }

    // Still: it rolls onto the flat of its blade (its X out of the ground, or into it,
    // whichever is nearer), as the old drop lay down.
    void Settle() {
        v_[0] = v_[1] = v_[2] = 0.0f;
        l_[0] = l_[1] = l_[2] = 0.0f;
        stats_.time = time_;
        std::memcpy(settleFrom_, q_, sizeof(settleFrom_));
        std::memcpy(settleTo_, q_, sizeof(settleTo_));
        float a[3];
        Axis(a);
        const float along = math::Dot(up_, a);
        float x[3] = {up_[0] - along * a[0], up_[1] - along * a[1], up_[2] - along * a[2]};
        const float size = math::Length(x);
        if (touched_ && size > 0.2f) {
            const float e[3] = {1.0f, 0.0f, 0.0f};
            float now[3];
            math::Rotate(q_, e, now);
            const float side = math::Dot(now, x) < 0.0f ? -1.0f : 1.0f;
            for (float& c : x) {
                c *= side / size;
            }
            float y[3];
            math::Cross(a, x, y);
            float rows[16] = {x[0], x[1], x[2], 0, y[0], y[1], y[2], 0, a[0], a[1], a[2], 0, 0, 0, 0, 1};
            math::FromRows(rows, settleTo_);
        }
        settle_ = 0.0f;
        settling_ = true;
    }

    bool active_ = false;
    bool asleep_ = false;
    bool stuck_ = false;
    bool point_ = true;  // it can stick in (NativeDrop.h Body::point)
    Shape shape_;
    Config config_;
    float x_[3] = {};
    float q_[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float v_[3] = {};
    float l_[3] = {};
    float floor_ = 0.0f;
    float time_ = 0.0f;
    float acc_ = 0.0f;
    float lastDt_ = 1.0f / 30.0f;  // until the first image: the longest look ahead
    float quiet_ = 0.0f;
    bool touched_ = false;
    bool groundKnown_ = false;
    float up_[3] = {0.0f, 0.0f, 1.0f};
    float xWas_[3] = {};
    Plane planes_[kPlanes];
    Stats stats_;
    Bounce bounces_[kBounceKept];
    unsigned bounceRead_ = 0;
    unsigned bounceWrite_ = 0;
    float lastBounce_ = -1.0f;
    bool settling_ = false;
    float settle_ = 0.0f;
    float settleFrom_[4] = {0, 0, 0, 1};
    float settleTo_[4] = {0, 0, 0, 1};
    bool turning_ = false;
    float turn_ = 1.0f;
    float turnTime_ = 0.25f;
    float turnFrom_[4] = {0, 0, 0, 1};
    float turnTo_[4] = {0, 0, 0, 1};
    float slide_ = 0.0f;
    float slideTime_ = 0.03f;
    float slideFrom_[3] = {};
    float slideWay_[3] = {};

public:
    // Whether its far end may stick in (no_blade_stick.txt, and never a scabbard's).
    void SetPoint(bool point) { point_ = point; }
};

// --- Log lines --------------------------------------------------------------------------

// "the katana thrown 14.2 m/s, spin 9.1 rad/s (8.7 end over end)".
inline void DescribeStart(char* out, size_t size, const char* name, const Stats& s) {
    std::snprintf(out, size, "the %s %s %.1f m/s, spin %.1f rad/s (%.1f end over end)", name,
                  s.speed >= 250.0f ? "thrown" : "dropped", s.speed / 100.0f, s.spin, s.tumble);
}

// "the katana BOUNCED off Stone at 340 cm/s (its tip, a wall), 0.42 s after the hand".
inline void DescribeBounce(char* out, size_t size, const char* name, const Shape& shape,
                           const Bounce& b) {
    const char* point = b.point >= 0 && b.point < shape.count && shape.point[b.point].name
                            ? shape.point[b.point].name
                            : "?";
    std::snprintf(out, size, "the %s BOUNCED off %s at %.0f cm/s (its %s%s), %.2f s after the hand",
                  name, SurfaceName(b.surface), b.speed, point, b.wall ? ", a wall" : "", b.time);
}

// "the katana bounced 2x (hardest 340 cm/s on Stone), slid 34 cm, came to rest 1.8 s after
// the hand, on Dirt", or "the katana STUCK in Grass at 63 deg, 7.9 cm in at 520 cm/s, 0.4 s
// after the hand, bounced 0x".
inline void DescribeEnd(char* out, size_t size, const char* name, const Stats& s) {
    if (s.stuck) {
        std::snprintf(out, size,
                      "the %s STUCK in %s%s at %.0f deg, %.1f cm in at %.0f cm/s, %.2f s after "
                      "the hand, bounced %dx",
                      name, SurfaceName(s.surface), s.wall ? " (a wall)" : "", s.angle, s.depth,
                      s.stuckSpeed, s.time, s.bounces);
        return;
    }
    std::snprintf(out, size,
                  "the %s bounced %dx (hardest %.0f cm/s on %s), slid %.0f cm, came to rest %.2f s "
                  "after the hand, on %s%s",
                  name, s.bounces, s.hardest, SurfaceName(s.hardestSurface), s.slid, s.time,
                  s.floor ? "his feet's height (no ground found)" : SurfaceName(s.surface),
                  s.forced ? " (still moving after 12 s: put to rest)" : "");
}

inline void DescribeConfig(char* out, size_t size, const Config& c) {
    if (!c.on) {
        std::snprintf(out, size, "OFF (the old drop: no spin, bounce or walls)");
        return;
    }
    std::snprintf(out, size,
                  "ON: bounce %.2f, friction %.2f, drag %.2f, the hand's spin %s, walls %s, sticks "
                  "in wooden walls %s",
                  c.bounce, c.friction, c.drag, c.spin ? "on" : "off", c.walls ? "on" : "off",
                  c.stickWalls ? "on" : "off");
}

}  // namespace tsv::weaponphysics
