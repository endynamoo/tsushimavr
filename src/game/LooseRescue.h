#pragma once

// A loose weapon or scabbard that came to rest under the ground is lifted out (bout 239,
// 2026-12-08). The owner: "Weapons can end up beneath the ground, and it's blocking me from
// picking up the katana I dropped." Without the world's rays a dropped thing falls to the height
// of Jin's feet when it was let go (NativeDrop.h); on a slope, or where rays were missed, that
// can be inside the hill, where the player can neither see it nor point a pull at it.
//
// This does not need the rays, but uses them when they answer:
// - a ray down at its place (cast from above it and above Jin's feet) that finds the ground
//   more than kSunk above it: it is lifted onto that ground, where it lies;
// - no answer for kNoAnswer s (no rays): if Jin stands within kNear of it (flat) and it lies
//   more than kBelowFeet below his feet, it is put at his feet, where he stands on the ground.
// Either way it stays loose, so the force pull takes it as before (ForcePull.h never looks at
// heights). Nothing happens while it moves, while he rides or is in the air, or when it is
// where it should be.
//
// No game or Windows code here (loose_rescue_selftest); CameraProbe.cpp asks the rays and
// moves the things (nativedrop::Fallen::MoveTo).

#include <cmath>

namespace tsv::looserescue {

inline constexpr float kSunk = 25.0f;       // cm under the ground found below it: lifted
inline constexpr float kBelowFeet = 45.0f;  // cm under his feet with no ground known
inline constexpr float kNear = 400.0f;      // cm (flat) from his feet for that
inline constexpr float kNoAnswer = 1.0f;    // s without a ray's answer: no rays
inline constexpr float kAskEvery = 0.5f;    // s between two rays for one resting thing
inline constexpr float kRayAbove = 200.0f;  // cm above it or his feet, whichever is higher
inline constexpr float kRayDown = 2000.0f;  // cm down from there (NativeDrop.h kRayDown)
inline constexpr float kThickness = 3.0f;   // cm above the ground (NativeDrop.h kThickness)
inline constexpr float kSameSpot = 5.0f;    // cm: a ray's answer is for where it is now

struct Seen {
    bool resting = false;   // it has come to rest (in flight: never moved)
    float at[3] = {};       // its origin (the hilt or the scabbard's mouth), world cm
    bool feetKnown = false;
    float feet[3] = {};     // Jin's root, world cm
    bool standing = false;  // on foot and on the ground: not riding, not in the air
    bool groundKnown = false;  // a ray down at `groundAt` found the ground
    float groundAt[2] = {};
    float ground = 0.0f;
    float waited = 0.0f;  // s since the first ray asked for it went unanswered (0: answered)
};

enum class Act { Keep, ToGround, ToFeet };

struct Plan {
    Act act = Act::Keep;
    float to[3] = {};
    const char* why = "";
};

inline bool Finite3(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

inline float Flat(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

// Where a ray for it starts: above it and above his feet, so that it starts out of the ground.
inline void RayFrom(const Seen& s, float from[3]) {
    from[0] = s.at[0];
    from[1] = s.at[1];
    const float top = s.feetKnown && std::isfinite(s.feet[2]) ? std::fmax(s.at[2], s.feet[2])
                                                              : s.at[2];
    from[2] = top + kRayAbove;
}

inline Plan Judge(const Seen& s) {
    Plan p;
    if (!s.resting) {
        return p;
    }
    const bool feet = s.feetKnown && s.standing && Finite3(s.feet);
    if (!Finite3(s.at)) {
        if (feet) {
            p.act = Act::ToFeet;
            p.why = "its place is not a number";
            p.to[0] = s.feet[0];
            p.to[1] = s.feet[1];
            p.to[2] = s.feet[2] + kThickness;
        }
        return p;
    }
    const bool here = s.groundKnown && std::isfinite(s.ground) &&
                      std::hypot(s.at[0] - s.groundAt[0], s.at[1] - s.groundAt[1]) <= kSameSpot;
    if (here) {
        if (s.at[2] < s.ground - kSunk) {
            p.act = Act::ToGround;
            p.why = "under the ground the ray found";
            p.to[0] = s.at[0];
            p.to[1] = s.at[1];
            p.to[2] = s.ground + kThickness;
        }
        return p;  // the ground is known: it lies where it should
    }
    if (feet && s.waited >= kNoAnswer && Flat(s.at, s.feet) <= kNear &&
        s.at[2] < s.feet[2] - kBelowFeet) {
        p.act = Act::ToFeet;
        p.why = "below his feet, and no ray answers";
        p.to[0] = s.feet[0];
        p.to[1] = s.feet[1];
        p.to[2] = s.feet[2] + kThickness;
    }
    return p;
}

}  // namespace tsv::looserescue
