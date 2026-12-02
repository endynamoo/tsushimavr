#pragma once

// Arrows in flight at Jin, and whether the real blade is set to deflect one
// (arrow_deflect.txt). Only the arithmetic is here: ArrowDeflect.cpp reads the game's
// arrows (RE-NOTES.md "Arrows in flight"), and tests/arrow_selftest.cpp checks this.
//
// The blade must be swung at the arrow, like swatting a ball with a racket: it is in the
// arrow's path now, will be within 0.2 s, or was within 0.3 s (or is up across the line in
// front of him), and its tip moved at kSwat or more there. A blade only held in the way
// does nothing (bout 20: arrows were deflected by a blade moving 270 to 316 cm/s, "too
// easy"). A fast swat, kSwing or more, deflects with the tighter, perfect timing.

#include <cmath>

namespace tsv::arrows {

inline constexpr float kChestHeight = 130.0f;  // cm above his feet, where an arrow at him lands
inline constexpr float kRadius = 30.0f;        // cm from the blade to the arrow's path
inline constexpr float kGuardRadius = 45.0f;   // cm, for a blade held across, with kRadius
inline constexpr float kInFront = 15.0f;       // cm before his chest, toward the arrow
inline constexpr float kAcross = 0.866f;       // cos 30 deg: a held blade is not along the path
inline constexpr float kSwat = 900.0f;         // cm/s of the tip: slower deflects nothing
inline constexpr float kSwing = 1500.0f;       // cm/s of the tip: a hard swat, so perfect
inline constexpr float kLookAhead = 0.2f;      // s that a swing is followed ahead
inline constexpr double kRemember = 0.3;       // s that a blade which crossed the path counts
inline constexpr float kMinSpeed = 1500.0f;    // cm/s: slower is not an arrow
inline constexpr float kMiss = 120.0f;         // cm from his chest: further, it is not at him
inline constexpr float kHorizon = 4.0f;        // s: further ahead is not watched
inline constexpr float kLate = 0.03f;          // s: a press later than this is no use
inline constexpr float kDeflectLead = 0.20f;   // s before it lands that LB goes down
inline constexpr float kPerfectLead = 0.10f;

// arrow_deflect.txt: "<radius cm> <lead s> <perfect lead s> <swat cm/s> <perfect cm/s>",
// each optional.
struct Config {
    bool on = false;
    float radius = kRadius;
    float lead = kDeflectLead;
    float perfectLead = kPerfectLead;
    float swat = kSwat;
    float perfect = kSwing;
};

inline Config Parse(bool exists, const float* numbers, int count) {
    Config config;
    config.on = exists;
    auto take = [&](int i, float low, float high, float fallback) {
        if (i >= count || !std::isfinite(numbers[i])) {
            return fallback;
        }
        return std::fmin(std::fmax(numbers[i], low), high);
    };
    config.radius = take(0, 10.0f, 80.0f, kRadius);
    config.lead = take(1, 0.0f, 1.0f, kDeflectLead);
    config.perfectLead = take(2, 0.0f, config.lead, std::fmin(kPerfectLead, config.lead));
    config.swat = take(3, 0.0f, 4000.0f, kSwat);
    config.perfect = take(4, config.swat, 6000.0f, std::fmax(kSwing, config.swat));
    return config;
}

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float Length(const float a[3]) { return std::sqrt(Dot(a, a)); }

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Length(d);
}

// The shortest distance between the segments a0-a1 and b0-b1 (Ericson, "Real-Time
// Collision Detection" 5.1.9). Either may be a point.
inline float SegmentDistance(const float a0[3], const float a1[3], const float b0[3],
                             const float b1[3]) {
    const float d1[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]};
    const float d2[3] = {b1[0] - b0[0], b1[1] - b0[1], b1[2] - b0[2]};
    const float r[3] = {a0[0] - b0[0], a0[1] - b0[1], a0[2] - b0[2]};
    const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    constexpr float kTiny = 1.0e-6f;
    float s = 0.0f, t = 0.0f;
    if (a <= kTiny && e <= kTiny) {
        return Length(r);
    }
    if (a <= kTiny) {
        t = std::fmin(std::fmax(f / e, 0.0f), 1.0f);
    } else {
        const float c = Dot(d1, r);
        if (e <= kTiny) {
            s = std::fmin(std::fmax(-c / a, 0.0f), 1.0f);
        } else {
            const float b = Dot(d1, d2);
            const float denom = a * e - b * b;
            s = denom > kTiny ? std::fmin(std::fmax((b * f - c * e) / denom, 0.0f), 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::fmin(std::fmax(-c / a, 0.0f), 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::fmin(std::fmax((b - c) / a, 0.0f), 1.0f);
            }
        }
    }
    const float p[3] = {a0[0] + d1[0] * s, a0[1] + d1[1] * s, a0[2] + d1[2] * s};
    const float q[3] = {b0[0] + d2[0] * t, b0[1] + d2[1] * t, b0[2] + d2[2] * t};
    const float out = Distance(p, q);
    return std::isfinite(out) ? out : 1.0e9f;
}

// An arrow at Jin: when it lands (s from now) and where its path ends.
struct Incoming {
    bool at = false;
    float eta = 0.0f;   // s, real time
    float miss = 0.0f;  // cm from his chest where it passes nearest
    float impact[3] = {};
};

// `pos` and `move` (cm, cm/s) are the arrow's; `chest` is where it would land on him. An
// arrow aimed at him lands at his chest after `homingEta` s if `homing`, wherever it
// flies now (the game steers it to him). Otherwise it is at him if it flies at least
// kMinSpeed and passes within kMiss of his chest within kHorizon s.
inline Incoming Toward(const float pos[3], const float move[3], const float chest[3],
                       bool homing, float homingEta) {
    Incoming in;
    if (homing && std::isfinite(homingEta) && homingEta > -kLate && homingEta <= kHorizon) {
        in.at = true;
        in.eta = homingEta;
        for (int k = 0; k < 3; ++k) {
            in.impact[k] = chest[k];
        }
        return in;
    }
    const float speed = Length(move);
    if (!(speed >= kMinSpeed) || !std::isfinite(speed)) {
        return in;
    }
    const float to[3] = {chest[0] - pos[0], chest[1] - pos[1], chest[2] - pos[2]};
    const float t = Dot(to, move) / (speed * speed);
    if (!(t > 0.0f && t <= kHorizon)) {
        return in;
    }
    float nearest[3];
    for (int k = 0; k < 3; ++k) {
        nearest[k] = pos[k] + move[k] * t;
    }
    in.miss = Distance(nearest, chest);
    if (!(in.miss <= kMiss)) {
        return in;
    }
    in.at = true;
    in.eta = t;
    for (int k = 0; k < 3; ++k) {
        in.impact[k] = nearest[k];
    }
    return in;
}

// Why the blade deflects an arrow.
enum class Why {
    None,
    Across,   // the blade is in its path now
    Swing,    // the swing reaches its path within kLookAhead s
    Guard,    // held up across the line, in front of him
    Crossed,  // it was in its path within kRemember s
};

inline const char* Name(Why why) {
    switch (why) {
        case Why::Across:
            return "the blade is in its path";
        case Why::Swing:
            return "the swing reaches its path";
        case Why::Guard:
            return "the blade is held across it";
        case Why::Crossed:
            return "the blade crossed its path just now";
        default:
            return "no blade in its path";
    }
}

struct Judgement {
    Why why = Why::None;
    float distance = 1.0e9f;  // cm from the blade to the path now
};

// `from` is the arrow, `impact` where it lands; the blade is hilt-tip, which move at
// `hiltMove` and `tipMove` (cm/s, or 0). `eta` is when it lands (s).
inline Judgement Judge(const float from[3], const float impact[3], const float hilt[3],
                       const float tip[3], const float hiltMove[3], const float tipMove[3],
                       float eta, float radius) {
    Judgement out;
    out.distance = SegmentDistance(from, impact, hilt, tip);
    if (out.distance <= radius) {
        out.why = Why::Across;
        return out;
    }
    // A swing, followed ahead while the arrow flies on.
    const float ahead = std::fmin(kLookAhead, std::fmax(eta, 0.0f));
    for (int step = 1; step <= 4 && ahead > 0.0f; ++step) {
        const float t = ahead * static_cast<float>(step) / 4.0f;
        const float gone = eta > 0.0f ? std::fmin(t / eta, 1.0f) : 1.0f;
        float h[3], p[3], a[3];
        for (int k = 0; k < 3; ++k) {
            h[k] = hilt[k] + hiltMove[k] * t;
            p[k] = tip[k] + tipMove[k] * t;
            a[k] = from[k] + (impact[k] - from[k]) * gone;
        }
        if (SegmentDistance(a, impact, h, p) <= radius) {
            out.why = Why::Swing;
            return out;
        }
    }
    // Held up across the line, between the arrow and his chest.
    const float path[3] = {from[0] - impact[0], from[1] - impact[1], from[2] - impact[2]};
    const float blade[3] = {tip[0] - hilt[0], tip[1] - hilt[1], tip[2] - hilt[2]};
    const float pathLength = Length(path), bladeLength = Length(blade);
    if (out.distance <= kGuardRadius * radius / kRadius && pathLength > 1.0f &&
        bladeLength > 1.0f) {
        const float middle[3] = {0.5f * (hilt[0] + tip[0]) - impact[0],
                                 0.5f * (hilt[1] + tip[1]) - impact[1],
                                 0.5f * (hilt[2] + tip[2]) - impact[2]};
        const float front = Dot(middle, path) / pathLength;
        const float along = std::fabs(Dot(blade, path)) / (pathLength * bladeLength);
        if (front >= kInFront && along <= kAcross) {
            out.why = Why::Guard;
        }
    }
    return out;
}

enum class Grade { None, Deflect, Perfect };

inline const char* Name(Grade grade) {
    switch (grade) {
        case Grade::Deflect:
            return "deflect";
        case Grade::Perfect:
            return "perfect deflect";
        default:
            return "nothing";
    }
}

// A blade that swats at it (the tip at `swat` or more, Jin's own run left out) deflects
// it; a hard swat (`perfect` or more) deflects it perfectly. Slower does nothing.
inline Grade GradeOf(Why why, float swing, float swat = kSwat, float perfect = kSwing) {
    if (why == Why::None || !std::isfinite(swing) || swing < swat) {
        return Grade::None;
    }
    return swing >= perfect ? Grade::Perfect : Grade::Deflect;
}

inline float LeadOf(Grade grade, const Config& config) {
    return grade == Grade::Perfect ? config.perfectLead : config.lead;
}

// LB goes down `lead` s before it lands, or at once if that is past but it has not landed.
inline bool PressNow(float eta, float lead) {
    return std::isfinite(eta) && eta <= lead && eta > kLate;
}

// How long LB is held: through the landing, and a little after.
inline unsigned HoldMs(Grade grade, float eta) {
    const float after = grade == Grade::Perfect ? 0.15f : 0.35f;
    const float seconds = std::fmin(std::fmax(std::fmax(eta, 0.0f) + after, 0.12f), 1.2f);
    return static_cast<unsigned>(seconds * 1000.0f + 0.5f);
}

// The game's clock: ticks of 1/1440 s (RE-NOTES.md). When an arrow aimed at him lands,
// in real seconds: its arrival less now, slowed by the game's time scale.
inline float SecondsUntil(int arrival, int now, float timeScale) {
    const float scale = std::isfinite(timeScale) && timeScale >= 0.02f && timeScale <= 2.0f
                            ? timeScale
                            : 1.0f;
    return static_cast<float>(static_cast<double>(arrival - now) / 1440.0) / scale;
}

}  // namespace tsv::arrows
