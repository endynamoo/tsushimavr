#pragma once

// The horse's detector for the auto interactions (AutoInteract.h, Kind::Horse): where Jin's feet
// are from his horse's saddle, how fast they go at it, and whether he faces it. The owner,
// 2026-12-08: "Once you're in range, you just automatically mount. That way, if you jump, you can
// still mount the horse, and you don't have to do any gripping." No game or XR code here
// (tests/auto_mount_selftest.cpp); CameraProbe.cpp's MeasureAutoMount measures (Seen), and
// HeadTracking.cpp hands it to the auto interactions, which press the game's own mount (RT).
//
//   his horse   the one he rode last this session (CameraProbe's g_lastHorse), or else Jin's own
//               horse in the game's world (IS_HERO_HORSE, DebugTools HeroHorseInWorld): a horse
//               called or met again after it was out of the world is found before his first ride.
//   the zone    around the saddle's front (the middle of the rein ends, ReinAnchor.h), in the
//               horse's own frame: `range` cm to either side, kBehind times it behind (over the
//               hindquarters, a jump from behind) and kAhead times it ahead; his feet from
//               kBelow cm under that point (standing) to kAbove over it (falling onto the horse).
//               Reach() is 1 at its edge; AutoInteract.h's gate shrinks it after a dismount.

#include <cmath>
#include <cstdint>

namespace tsv::automount {

inline constexpr float kAhead = 0.7f;          // the zone ahead of the saddle, times the range
inline constexpr float kBehind = 1.2f;         // and behind it (was 1.5 of a 90 cm range)
inline constexpr float kAbove = 150.0f;        // cm his feet may be over the saddle's front
inline constexpr float kBelow = 260.0f;        // and under it (standing: 186 to 203, 2026-12-08)
inline constexpr float kHorseFast = 250.0f;    // cm/s: the horse moves too fast to get on
inline constexpr float kReinsApart = 25.1f;    // cm between the rein ends (ReinMount.h)

// --- Where he is from the saddle --------------------------------------------------------

// Jin's feet (his root) from the saddle's front, in the horse's frame: forward, left, up (cm).
struct Place {
    bool known = false;
    float forward = 0.0f;
    float left = 0.0f;
    float up = 0.0f;
};

// From the rein ends of his horse `ends` (the world: [0] the left's, [1] the right's) and his
// root `root` (row-vector, rows forward, left, up, then its place). Not known when the ends
// are not a pair of reins or anything is not finite. The horse's forward is its left turned
// a quarter clockwise about up (x = y cross z).
inline Place Locate(const float ends[2][3], const float root[16]) {
    Place p;
    float model[2][3];
    for (int side = 0; side < 2; ++side) {
        const float d[3] = {ends[side][0] - root[12], ends[side][1] - root[13],
                            ends[side][2] - root[14]};
        for (int r = 0; r < 3; ++r) {
            model[side][r] = d[0] * root[r * 4] + d[1] * root[r * 4 + 1] + d[2] * root[r * 4 + 2];
        }
    }
    const float bar[3] = {model[0][0] - model[1][0], model[0][1] - model[1][1],
                          model[0][2] - model[1][2]};
    const float apart = std::sqrt(bar[0] * bar[0] + bar[1] * bar[1] + bar[2] * bar[2]);
    const float flat = std::sqrt(bar[0] * bar[0] + bar[1] * bar[1]);
    if (!std::isfinite(apart) || !(std::fabs(apart - kReinsApart) < 3.0f) || !(flat > 5.0f)) {
        return p;
    }
    const float left[2] = {bar[0] / flat, bar[1] / flat};
    const float forward[2] = {left[1], -left[0]};
    // Jin (the model's origin) from the middle of the ends.
    const float rel[3] = {-(model[0][0] + model[1][0]) * 0.5f, -(model[0][1] + model[1][1]) * 0.5f,
                          -(model[0][2] + model[1][2]) * 0.5f};
    p.forward = rel[0] * forward[0] + rel[1] * forward[1];
    p.left = rel[0] * left[0] + rel[1] * left[1];
    p.up = rel[2];
    p.known = std::isfinite(p.forward) && std::isfinite(p.left) && std::isfinite(p.up);
    return p;
}

// How far into the zone of `range` cm he is: 1 at its edge, below 1 inside. Infinity when
// his feet are too high over the saddle or too far under it, or nothing is known.
inline float Reach(const Place& p, float range) {
    if (!p.known || !(range > 0.0f) || p.up > kAbove || p.up < -kBelow) {
        return INFINITY;
    }
    const float along = p.forward / (range * (p.forward >= 0.0f ? kAhead : kBehind));
    const float across = p.left / range;
    return std::sqrt(along * along + across * across);
}

// cm/s of Jin's feet toward the saddle, from his velocity `v` (his model space: forward, left,
// up) and the saddle's place in it `saddle` (his root to the saddle's front). Only across the
// ground; 0 when he is over it.
inline float Approach(const float v[3], const float saddle[3]) {
    const float flat = std::sqrt(saddle[0] * saddle[0] + saddle[1] * saddle[1]);
    if (!(flat > 1.0f) || !std::isfinite(v[0]) || !std::isfinite(v[1])) {
        return 0.0f;
    }
    return (v[0] * saddle[0] + v[1] * saddle[1]) / flat;
}

// The velocity of a point over time (cm/s), smoothed; samples closer than kMin s apart are
// skipped, and a gap over kGap s starts again.
class Velocity {
public:
    static constexpr double kMin = 0.03;
    static constexpr double kGap = 0.5;
    static constexpr float kTau = 0.1f;  // s

    // `seconds` any steady clock. True once a velocity is known.
    bool Update(double seconds, const float p[3]) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
            return known_;
        }
        if (!have_ || seconds - at_ > kGap || seconds < at_) {
            have_ = true;
            known_ = false;
            at_ = seconds;
            for (int i = 0; i < 3; ++i) {
                last_[i] = p[i];
                v_[i] = 0.0f;
            }
            return false;
        }
        const double dt = seconds - at_;
        if (dt < kMin) {
            return known_;
        }
        const float k = known_ ? static_cast<float>(1.0 - std::exp(-dt / kTau)) : 1.0f;
        for (int i = 0; i < 3; ++i) {
            const float now = static_cast<float>((p[i] - last_[i]) / dt);
            v_[i] += (now - v_[i]) * k;
            last_[i] = p[i];
        }
        at_ = seconds;
        known_ = true;
        return true;
    }
    bool known() const { return known_; }
    const float* value() const { return v_; }
    float speed() const { return std::sqrt(v_[0] * v_[0] + v_[1] * v_[1] + v_[2] * v_[2]); }

private:
    bool have_ = false;
    bool known_ = false;
    double at_ = 0.0;
    float last_[3] = {};
    float v_[3] = {};
};

// --- What CameraProbe measured (MeasureAutoMount), for HeadTracking ------------------------------

struct Seen {
    int riding = -1;          // 1 in the saddle, 0 on foot, -1 not known
    bool horse = false;       // his horse was found, on foot
    bool fromWorld = false;   // found as his own horse in the game's world, not as the last ridden
    Place place;              // his feet from its saddle's front
    float horseSpeed = -1.0f; // cm/s, -1 not known
    float approach = 0.0f;    // cm/s of his feet toward the saddle
    float rise = 0.0f;        // cm/s of his feet up (negative: falling)
    bool moved = false;       // his velocity is known
    float facingCos = NAN;    // cos of the angle from his facing to the saddle (level), NAN unknown
};

// His facing's cosine to the saddle: `saddle` is his root to the saddle's front in his model space
// (forward, left, up). NAN when it is over him.
inline float FacingCos(const float saddle[3]) {
    const float flat = std::sqrt(saddle[0] * saddle[0] + saddle[1] * saddle[1]);
    if (!(flat > 1.0f) || !std::isfinite(flat)) return NAN;
    return saddle[0] / flat;
}

}  // namespace tsv::automount
