#pragma once

// Where a piece dropped from the VR menu goes, and its fall (the Inventory and Equipment pages'
// Drop, inventory.txt and gear.txt). Pure: tested in tests/gear_selftest.cpp; GearGame.cpp
// drives it, with the game's ground rays (GroundRay.h) asked through the gear's own slot.
//
// The owner, 2026-12-16 (headset): "The Inventory page works but doesn't actually drop items in
// front of you." The log of that drop (#23, a kept tall shield, 11:46): the ask was queued while
// the menu paused the game (its time 0, the game's thread quiet), ran on the first image after
// Resume, and laid the piece ON THE GROUND 80 cm along Jin's ROOT's forward (GearGame InFront).
// In VR the root is not where the player looks: that image's "turn: ... view-root=70" put it 70
// deg to the side, a 40 cm marker in the grass by the feet.
//
// Now it appears kAhead cm in front of the player's EYE along the view's level heading, at chest
// to waist height (kBelowEye under the eye, kLowest..kHighest over the feet), and falls with
// gravity to the ground under it: a ray straight down there, else the feet's height. As the
// drop runs on the first image after the menu closes, the player sees it fall. A wall between
// the eye and that place (a ray along the way) brings it to kNear cm in front instead. Several in
// one image stand kSpread cm apart, side by side.
//
// Spaces: Jin's model space (forward x, left y, up z; his feet at z = 0) for the start; the
// world's (cm, z up) for the fall and the rays.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tsv::geardrop {

inline constexpr float kAhead = 70.0f;       // cm in front of the eye, level
inline constexpr float kNear = 25.0f;        // cm: a wall within kAhead
inline constexpr float kBelowEye = 55.0f;    // cm under the eye: chest to waist
inline constexpr float kLowest = 60.0f;      // cm over the feet, at least (a crouch: still in sight)
inline constexpr float kHighest = 130.0f;    // and at most
inline constexpr float kBodyEye = 160.0f;    // the eye when the view is not known (over the root)
inline constexpr float kMostEyeOff = 150.0f;  // cm: an eye further from his root is not his
inline constexpr float kLevelMin = 0.25f;    // the view's forward this level at least gives the heading
inline constexpr float kSpread = 25.0f;      // cm between pieces dropped in one image
inline constexpr float kMostSide = 75.0f;
inline constexpr float kGravity = 981.0f;    // cm/s^2
inline constexpr float kMostStep = 0.05f;    // s: one image's step at most (a hitch never skips it)
inline constexpr float kRayUp = 20.0f;       // a down ray starts this far over the place
inline constexpr float kRayDown = 2000.0f;   // and looks this far down (GroundRay.cpp Cast)
inline constexpr float kMostBelowFeet = 300.0f;  // a ground further under the feet is not used
inline constexpr uint64_t kRayWaitMs = 1500;     // the rays' answer waited for this long

enum class Heading : uint8_t { View, ViewUp, Body };
inline const char* HeadingName(Heading h) {
    switch (h) {
        case Heading::View: return "the view's heading";
        case Heading::ViewUp: return "the view's heading (looking straight down or up: by its up)";
        case Heading::Body: return "Jin's forward (the view not known)";
    }
    return "?";
}

inline bool Finite3(const float v[3]) {
    return v && std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

// The side offset of the `index`-th piece of one image: 0, +1, -1, +2, -2 ... spreads (left +).
inline float SideOf(int index) {
    if (index <= 0) return 0.0f;
    const int step = (index + 1) / 2;
    const float side = std::min(kMostSide, kSpread * static_cast<float>(step));
    return index % 2 ? side : -side;
}

struct Start {
    float at[3] = {kAhead, 0.0f, kBodyEye - kBelowEye};  // where it appears
    float nearAt[3] = {kNear, 0.0f, kBodyEye - kBelowEye};  // where it appears behind a wall
    float eye[3] = {0.0f, 0.0f, kBodyEye};               // the eye it is dropped from (the wall ray)
    float way[2] = {1.0f, 0.0f};                          // the level heading (unit)
    Heading from = Heading::Body;
    float offDeg = 0.0f;  // the heading from Jin's forward (deg, left +): the old drop's error
};

// The start of the `index`-th piece dropped this image. `eye`, `look` (the view's forward) and
// `up` (the view's up): model space; `viewKnown` false (or any of them not finite, or the eye
// too far from his root): Jin's forward from an eye over his root.
inline Start StartAt(const float eye[3], const float look[3], const float up[3], bool viewKnown, int index) {
    Start s;
    float wx = 1.0f, wy = 0.0f;
    if (viewKnown && Finite3(eye) && Finite3(look) && std::hypot(eye[0], eye[1]) <= kMostEyeOff) {
        float lx = look[0], ly = look[1];
        float len = std::hypot(lx, ly);
        Heading from = Heading::View;
        if (!(len >= kLevelMin) && Finite3(up)) {
            // Looking straight down, the view's up lies along the heading (straight up: against).
            const float sign = look[2] < 0.0f ? 1.0f : -1.0f;
            lx = up[0] * sign;
            ly = up[1] * sign;
            len = std::hypot(lx, ly);
            from = Heading::ViewUp;
        }
        if (len >= kLevelMin) {
            wx = lx / len;
            wy = ly / len;
            s.from = from;
            for (int k = 0; k < 3; ++k) s.eye[k] = eye[k];
        }
    }
    s.way[0] = wx;
    s.way[1] = wy;
    s.offDeg = std::atan2(wy, wx) * 57.29578f;
    const float side = SideOf(index);
    const float left[2] = {-wy, wx};
    const float z = std::clamp(s.eye[2] - kBelowEye, kLowest, kHighest);
    s.at[0] = s.eye[0] + wx * kAhead + left[0] * side;
    s.at[1] = s.eye[1] + wy * kAhead + left[1] * side;
    s.at[2] = z;
    s.nearAt[0] = s.eye[0] + wx * kNear + left[0] * side;
    s.nearAt[1] = s.eye[1] + wy * kNear + left[1] * side;
    s.nearAt[2] = z;
    return s;
}

// --- The rays (world) ---------------------------------------------------------------------
// 0 along the way from the eye to the start (a wall: GroundRay.h CastSolid, what Jin can stand
// on), 1 straight down at the start, 2 straight down at the near place (the game's own ground
// filter, GroundRay.cpp Cast: kRayDown from where it starts).
inline constexpr int kWallRay = 0;
inline constexpr int kStartRay = 1;
inline constexpr int kNearRay = 2;
inline constexpr int kDropRays = 3;

struct Rays {
    float from[kDropRays][3] = {};
    float to[kDropRays][3] = {};
    bool sweep[kDropRays] = {true, false, false};
};

inline Rays RaysFor(const float eye[3], const float start[3], const float nearAt[3]) {
    Rays r;
    for (int k = 0; k < 3; ++k) {
        r.from[kWallRay][k] = eye[k];
        r.to[kWallRay][k] = start[k];
        r.from[kStartRay][k] = r.to[kStartRay][k] = start[k];
        r.from[kNearRay][k] = r.to[kNearRay][k] = nearAt[k];
    }
    r.from[kStartRay][2] += kRayUp;
    r.to[kStartRay][2] = r.from[kStartRay][2] - kRayDown;
    r.from[kNearRay][2] += kRayUp;
    r.to[kNearRay][2] = r.from[kNearRay][2] - kRayDown;
    return r;
}

// What the rays say: a wall on the way (it falls at the near place), and the ground under where
// it falls (`known` false: the feet's height stays). `startZ`: the start's height; `feetZ`: the
// feet's (a ground further than kMostBelowFeet under them is not used: a hole in the world).
struct Landing {
    bool wall = false;
    bool known = false;
    float ground = 0.0f;
};
inline Landing Resolve(bool wallHit, bool startHit, float startGround, bool nearHit, float nearGround, float startZ,
                       float feetZ) {
    Landing l;
    l.wall = wallHit;
    const bool hit = wallHit ? nearHit : startHit;
    const float h = wallHit ? nearGround : startGround;
    l.known = hit && std::isfinite(h) && h <= startZ + kRayUp + 1.0f &&
              (!std::isfinite(feetZ) || h >= feetZ - kMostBelowFeet);
    if (l.known) l.ground = h;
    return l;
}

// --- The fall (world heights) ---------------------------------------------------------------
enum class Floor : uint8_t { Feet, Ray };
inline const char* FloorName(Floor f) { return f == Floor::Ray ? "the ground there (a ray)" : "your feet's height"; }

struct Fall {
    float z = 0.0f;       // its height now
    float vz = 0.0f;      // cm/s (down: negative)
    float floor = 0.0f;   // where it comes to rest
    float time = 0.0f;    // s fallen
    bool landed = false;
    Floor by = Floor::Feet;
};

// A fall from `z` onto the feet's height until a ray says better (one under them already: lands).
inline Fall Begin(float z, float feetZ) {
    Fall f;
    f.z = z;
    f.floor = std::isfinite(feetZ) ? feetZ : z;
    if (!(f.z > f.floor)) {
        f.z = f.floor;
        f.landed = true;
    }
    return f;
}

// The ray's ground: it falls on to it (lower than where it lies: falls again), or comes up on to
// it (higher: it was under the ground). False: not used.
inline bool SetGround(Fall* f, const Landing& l) {
    if (!l.known) return false;
    f->floor = l.ground;
    f->by = Floor::Ray;
    if (f->z < f->floor) {
        f->z = f->floor;
        f->vz = 0.0f;
        f->landed = true;
    } else if (f->z > f->floor + 0.5f) {
        f->landed = false;
    }
    return true;
}

// One image's step of `dt` s (at most kMostStep). True the step it lands.
inline bool Step(Fall* f, float dt) {
    if (f->landed) return false;
    if (!(dt > 0.0f)) return false;
    dt = std::min(dt, kMostStep);
    f->vz -= kGravity * dt;
    f->z += f->vz * dt;
    f->time += dt;
    if (f->z <= f->floor) {
        f->z = f->floor;
        f->vz = 0.0f;
        f->landed = true;
        return true;
    }
    return false;
}

}  // namespace tsv::geardrop
