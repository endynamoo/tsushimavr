#pragma once

// Which way a VR swing goes, seen from Jin, and how hard: to pick the game attack whose
// enemy reaction (a block on the right side, a parry, a guard stagger) matches it. The owner
// (2026-12-02): "track the angle of the swing to pick the right direct block or stagger".
// The world is z up; `forward` is Jin's facing on the ground.

#include <cmath>

namespace tsv::swingaim {

// The way the blade travels, as Jin sees it.
enum class Way {
    ToRight,    // a cut from his left to his right
    UpRight,
    Up,         // a rising cut
    UpLeft,
    ToLeft,     // a cut from his right to his left
    DownLeft,
    Down,       // an overhead cut
    DownRight,
    Thrust,     // straight at the foe
    None,       // too short to tell
};

inline const char* Name(Way way) {
    switch (way) {
        case Way::ToRight: return "to the right";
        case Way::UpRight: return "up and right";
        case Way::Up: return "rising";
        case Way::UpLeft: return "up and left";
        case Way::ToLeft: return "to the left";
        case Way::DownLeft: return "down and left";
        case Way::Down: return "overhead";
        case Way::DownRight: return "down and right";
        case Way::Thrust: return "thrust";
        default: return "unknown";
    }
}

inline constexpr float kShortest = 15.0f;       // cm of tip travel to tell a way
inline constexpr float kThrustShare = 0.75f;    // forward share of the travel for a thrust
inline constexpr float kHeavySpeed = 2500.0f;   // cm/s, both hands (as RealHit's stagger)

struct Aim {
    Way way = Way::None;
    bool heavy = false;
    float degrees = 0.0f;  // of the travel across Jin's view: 0 to the right, 90 up
};

// `from`/`to`: the blade tip at the start and now; `forward`: Jin's facing (x, y).
inline Aim Classify(const float from[3], const float to[3], const float forward[2], bool twoHands,
                    float speed, bool thrust) {
    Aim aim;
    aim.heavy = twoHands && speed >= kHeavySpeed;
    float fx = forward[0], fy = forward[1];
    const float flat = std::sqrt(fx * fx + fy * fy);
    if (!(flat > 1e-4f)) {
        return aim;
    }
    fx /= flat;
    fy /= flat;
    const float rx = fy, ry = -fx;  // Jin's right
    const float m[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float ahead = m[0] * fx + m[1] * fy;
    const float side = m[0] * rx + m[1] * ry;
    const float up = m[2];
    const float across = std::sqrt(side * side + up * up);
    const float length = std::sqrt(across * across + ahead * ahead);
    if (!(length >= kShortest)) {
        return aim;
    }
    if (thrust || (ahead > 0.0f && ahead >= kThrustShare * length)) {
        aim.way = Way::Thrust;
        return aim;
    }
    float degrees = std::atan2(up, side) * 57.2957795f;
    if (degrees < 0.0f) {
        degrees += 360.0f;
    }
    aim.degrees = degrees;
    const int sector = static_cast<int>(std::floor((degrees + 22.5f) / 45.0f)) % 8;
    aim.way = static_cast<Way>(sector);
    return aim;
}

}  // namespace tsv::swingaim
