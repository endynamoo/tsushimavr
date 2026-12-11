#pragma once

// Punch assist (hand_to_hand.txt `assist`, `assist_reach`, `assist_speed`, `open_hand`). The owner,
// 2026-12-11: "increase the hit registration and make it so the punches are more magnetic. It
// needs to feel like we're controlling Jin, the expert samurai. So we can assist a bit to make it
// feel more smooth." And: "if you're not holding the grip and the trigger when you're punching
// ... it reduces the damage by 1/3. So if you're not holding anything, you do 1/3 the damage. If
// you're holding one button, you do 2/3 the damage ... You need to press both buttons to get a
// critical hit."
//
// The live test of 11:22:59 to 11:23:30 that day: about 40 punch lunges, 2 hits, both at the slow
// end of the motion (58 and 134 cm/s): the knuckles' rays touched him only as the fist stopped.
// So:
//   - The magnet: a punch whose peak reached `assist_speed`, with its fist within a forgiving
//     volume round an enemy's body (the line from his hips to his neck: torso or head), heading
//     toward it, lands on the nearest point of that line. The volume grows with the punch's speed
//     (Radius). Each punch lands once (on one person).
//   - Damage, stagger and knock-down read the punch's PEAK speed, not its speed at contact.
//   - The closure: an empty hand always punches; neither grip nor trigger does `open_hand`'s
//     first share (1/3), one of the two its second (2/3), both the whole punch, and only that is
//     the CRITICAL: the stagger, the head knock-down and launch, the charged punch.
//   - An open or half-closed hand punches only with an enemy within `assist_reach` in front, so a
//     running arm swing is no punch; and no fist punches or lunges while the arm sprint drives his
//     steps.
//
// No game or Windows code here, so it can be tested on its own (punch_assist_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::punchassist {

inline constexpr float kHipsUp = 95.0f;      // cm over his feet: the bottom of the line
inline constexpr float kHeadUp = 165.0f;     // cm: its top when his neck is not known
inline constexpr float kBaseRadius = 22.0f;  // cm round the line at assist 1, a slow punch
inline constexpr float kSpeedRadius = 20.0f; // cm more at kFullSpeed
inline constexpr float kFullSpeed = 1100.0f; // cm/s: Unarmed.h's hard
inline constexpr float kHeadingCos = 0.17f;  // the fist heads toward him: within 80 degrees
inline constexpr float kOnHim = 6.0f;        // cm: this near, any heading
inline constexpr float kFrontCos = 0.5f;     // "in front": within 60 degrees of his forward
// The magnet's strength: up to 4 times its first volume; 3 by default since the punch dash
// (PunchDash.h, the owner 2026-12-11: "That magnetic effect, we need to strengthen it by like
// 300%").
inline constexpr float kMostAssist = 4.0f;
inline constexpr float kAssistDefault = 3.0f;

struct Settings {
    float assist = kAssistDefault;  // 0 (none: the knuckles' rays alone) to kMostAssist
    float reach = 130.0f;    // cm, flat from Jin to him: a fist's reach and the lunge
    float speed = 300.0f;    // cm/s: the slowest punch peak the magnet takes
    float none = 1.0f / 3.0f;  // share of a punch by a hand with neither grip nor trigger
    float one = 2.0f / 3.0f;   // by a hand with one of them
};

// --- The closure -----------------------------------------------------------------------------------
inline int Tier(bool grip, bool trigger) { return (grip ? 1 : 0) + (trigger ? 1 : 0); }
inline bool Critical(int tier) { return tier >= 2; }
inline float Share(const Settings& s, int tier) {
    return tier >= 2 ? 1.0f : tier == 1 ? s.one : s.none;
}
inline const char* TierName(int tier) {
    return tier >= 2 ? "a full fist (critical)" : tier == 1 ? "a half fist (one button)"
                                                            : "an open hand (no button)";
}

// --- The magnet ------------------------------------------------------------------------------------
inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// How far round his line a punch at `peak` cm/s lands (cm); 0 with the assist off.
inline float Radius(const Settings& s, float peak) {
    if (!(s.assist > 0.0f) || !std::isfinite(peak)) return 0.0f;
    const float strength = s.assist > kMostAssist ? kMostAssist : s.assist;
    return strength * (kBaseRadius + kSpeedRadius * Clamp01(peak / kFullSpeed));
}

// The nearest point to `p` on the line from `a` to `b`.
inline void Nearest(const float a[3], const float b[3], const float p[3], float out[3]) {
    float ab[3], ap[3], len = 0.0f, along = 0.0f;
    for (int k = 0; k < 3; ++k) {
        ab[k] = b[k] - a[k];
        ap[k] = p[k] - a[k];
        len += ab[k] * ab[k];
        along += ab[k] * ap[k];
    }
    const float t = len > 1e-6f ? Clamp01(along / len) : 0.0f;
    for (int k = 0; k < 3; ++k) out[k] = a[k] + ab[k] * t;
}

struct Body {
    uint64_t who = 0;
    float feet[3] = {};
    float top[3] = {};  // his neck, or kHeadUp over his feet
};
// The line of a body whose neck is not known.
inline Body BodyAt(uint64_t who, const float feet[3], const float* neck) {
    Body b;
    b.who = who;
    for (int k = 0; k < 3; ++k) {
        b.feet[k] = feet[k];
        b.top[k] = neck ? neck[k] : feet[k];
    }
    if (!neck) b.top[2] = feet[2] + kHeadUp;
    return b;
}

inline float FlatGap(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}

// An enemy within reach in front of Jin (`forward` his torso's, any length; flat).
inline bool InReachInFront(const Settings& s, const float jin[3], const float forward[3],
                           const Body* bodies, int n) {
    const float f = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1]);
    for (int i = 0; i < n && bodies; ++i) {
        const float gap = FlatGap(jin, bodies[i].feet);
        if (!std::isfinite(gap) || gap > s.reach) continue;
        if (gap < 1.0f || !(f > 1e-4f)) return true;
        const float cosv = ((bodies[i].feet[0] - jin[0]) * forward[0] +
                            (bodies[i].feet[1] - jin[1]) * forward[1]) / (gap * f);
        if (cosv >= kFrontCos) return true;
    }
    return false;
}

struct Pick {
    int index = -1;
    float point[3] = {};  // where on his line the punch lands
    float gap = 0.0f;     // cm from the fist to it
    float radius = 0.0f;  // the volume it was within
};

// `fist` the knuckles now, `way` the punch's motion (any length), `jin` his feet, `peak` the
// punch's fastest (cm/s). The nearest body whose line the fist is within Radius of, heading
// toward it, and within `reach` of Jin.
inline Pick Choose(const Settings& s, const float fist[3], const float way[3], const float jin[3],
                   float peak, const Body* bodies, int n) {
    Pick pick;
    if (!(peak >= s.speed) || !bodies) return pick;
    const float radius = Radius(s, peak);
    if (!(radius > 0.0f)) return pick;
    const float wl = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    for (int i = 0; i < n; ++i) {
        const Body& b = bodies[i];
        if (!b.who || !(FlatGap(jin, b.feet) <= s.reach)) continue;
        float bottom[3] = {b.feet[0], b.feet[1], b.feet[2] + kHipsUp};
        float at[3];
        Nearest(bottom, b.top, fist, at);
        float d[3];
        for (int k = 0; k < 3; ++k) d[k] = at[k] - fist[k];
        const float gap = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!std::isfinite(gap) || gap > radius) continue;
        if (gap > kOnHim) {
            if (!(wl > 1e-4f)) continue;
            const float heading = (d[0] * way[0] + d[1] * way[1] + d[2] * way[2]) / (gap * wl);
            if (heading < kHeadingCos) continue;
        }
        if (pick.index >= 0 && gap >= pick.gap) continue;
        pick.index = i;
        pick.gap = gap;
        pick.radius = radius;
        for (int k = 0; k < 3; ++k) pick.point[k] = at[k];
    }
    return pick;
}

// A ray for the game's hit: from a little behind the fist through `point`, `past` cm beyond it,
// so that it meets his body's collider. The fist on his line: along the punch's `way` instead.
// False when neither gives a direction.
inline bool RayThrough(const float fist[3], const float point[3], const float way[3], float past,
                       float from[3], float to[3]) {
    float d[3], len = 0.0f;
    for (int k = 0; k < 3; ++k) {
        d[k] = point[k] - fist[k];
        len += d[k] * d[k];
    }
    len = std::sqrt(len);
    if (!(len > 1.0f)) {
        len = 0.0f;
        for (int k = 0; k < 3; ++k) {
            d[k] = way[k];
            len += d[k] * d[k];
        }
        len = std::sqrt(len);
        if (!(len > 1e-4f) || !std::isfinite(len)) return false;
    }
    for (int k = 0; k < 3; ++k) {
        const float unit = d[k] / len;
        from[k] = fist[k] - unit * 10.0f;
        to[k] = point[k] + unit * past;
    }
    return true;
}

// The punch's velocity for the hit: its way, as fast as its peak (never slower than it was).
inline void PeakVelocity(const float v[3], float peak, float out[3]) {
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float scale = len > 1e-3f && std::isfinite(peak) && peak > len ? peak / len : 1.0f;
    for (int k = 0; k < 3; ++k) out[k] = v[k] * scale;
}

}  // namespace tsv::punchassist
