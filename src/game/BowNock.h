#pragma once

// The easy nock (bow_nock.txt). The owner, 2026-12-05: "I want the bow to be easier to nock."
// No game or OpenXR code here, so it is tested on its own (tests/bow_nock_selftest.cpp).
//
// Until now an arrow nocked when the right wrist came within 20 cm of the left one
// (vr_bow.txt's nockRadius). Bouts 103 to 191 showed every nock at 19 or 20 cm, the edge,
// the hands held 22 to 29 cm apart for a second or more without a nock, and up to 3.4 s from
// the arrow in hand to the nock. Now:
//
//   zone   a sphere of `zone` cm (32) around the arrow rest: the top of the left fist, 4 cm
//          up the bow hand's grip from the controller's middle (where the arrow lies)
//   angle  the arrow's line (the right hand to the rest) may be up to `angle` degrees (65)
//          off square to the bow's stave (the grip's axis, OpenXR's -Z through the fist);
//          only a hand straight above or below the fist, along the stave, is refused
//   snap   1 (the default): inside the zone the arrow snaps onto the string at once, the
//          lock-in swing (ArrowNock.h) carries it there, with a clear tick in both hands.
//          0: the old nock, the wrists within vr_bow.txt's 20 cm, no angle
//
// The draw is as it was: RT past 28 cm between the wrists, full at 52. An arrow nocked
// further out than that does not draw at once: the draw starts 6 cm past the nearest the
// hands came after the nock (DrawStart), so a nock at 32 cm pulled straight back draws at 38,
// and one brought in to 20 first draws at 28 as before.
//
// bow_nock.txt: "zone <cm>", "angle <deg>", "snap 0|1", in any order, # comments; no file is
// the defaults. Out-of-range numbers keep the default.
//
// Space: the XR stage, metres; the bow hand's turn a unit quaternion x, y, z, w.

#include <cmath>
#include <sstream>
#include <string>

namespace tsv::bownock {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kZone = 0.32f;        // m, the default
inline constexpr float kAngle = 65.0f;       // degrees, the default
inline constexpr float kRestUp = 0.04f;      // m up the bow hand's grip to the arrow rest
inline constexpr float kDrawMargin = 0.06f;  // m past the nearest after the nock to draw
inline constexpr float kZoneMin = 0.10f, kZoneMax = 0.40f;

struct Config {
    float zone = kZone;
    float angle = kAngle;
    bool snap = true;
    bool read = false;  // bow_nock.txt was there and had a word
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
        for (char& ch : word) ch = static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        if (word != "zone" && word != "angle" && word != "snap") {
            continue;
        }
        const std::streampos at = in.tellg();
        float number = 0.0f;
        if (!(in >> number)) {
            in.clear();
            in.seekg(at);
            continue;
        }
        c.read = true;
        if (word == "zone" && number >= kZoneMin * 100.0f && number <= kZoneMax * 100.0f) {
            c.zone = number / 100.0f;
        } else if (word == "angle" && number >= 0.0f && number <= 90.0f) {
            c.angle = number;
        } else if (word == "snap") {
            c.snap = number != 0.0f;
        }
    }
    return c;
}

// `v` turned by the unit quaternion `q` (x, y, z, w).
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // t = 2 * cross(q.xyz, v); out = v + w * t + cross(q.xyz, t)
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]),
                        2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

// The bow's stave: the bow hand's grip axis (OpenXR grip -Z, through the closed fist from the
// little finger to the thumb). False for a turn that is not a unit quaternion.
inline bool Stave(const float q[4], float out[3]) {
    const float size = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!std::isfinite(size) || std::fabs(size - 1.0f) > 0.1f) {
        return false;
    }
    const float down[3] = {0.0f, 0.0f, -1.0f};
    Rotate(q, down, out);
    return true;
}

// The arrow rest: `kRestUp` along the stave from the bow hand, or the hand without a stave.
inline void Rest(const float bowHand[3], const float* stave, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = bowHand[k] + (stave ? stave[k] * kRestUp : 0.0f);
    }
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// Degrees the arrow's line (from `drawHand` to `rest`) is off square to the stave: 0 across
// the bow, 90 along it. 0 when either means nothing (the hand at the rest, no stave).
inline float OffSquare(const float rest[3], const float drawHand[3], const float* stave) {
    if (!stave) {
        return 0.0f;
    }
    const float line[3] = {rest[0] - drawHand[0], rest[1] - drawHand[1], rest[2] - drawHand[2]};
    const float a = std::sqrt(line[0] * line[0] + line[1] * line[1] + line[2] * line[2]);
    const float b = std::sqrt(stave[0] * stave[0] + stave[1] * stave[1] + stave[2] * stave[2]);
    if (!(a > 1e-4f) || !(b > 1e-4f)) {
        return 0.0f;
    }
    float cos = (line[0] * stave[0] + line[1] * stave[1] + line[2] * stave[2]) / (a * b);
    cos = std::fabs(cos > 1.0f ? 1.0f : (cos < -1.0f ? -1.0f : cos));
    return std::asin(cos) / kDegree;
}

struct Check {
    float distance = 0.0f;  // m: the draw hand to the rest (snap 1) or the wrists (snap 0)
    float angle = 0.0f;     // degrees off square to the stave
    bool inZone = false;
    bool angleOk = true;
    bool nock = false;
};

// Whether the arrow in `drawHand` nocks now. `turnKnown`: `bowTurn` is the bow hand's.
// `oldRadius`: vr_bow.txt's nockRadius, for snap 0.
inline Check Measure(const Config& config, float oldRadius, const float bowHand[3],
                     const float bowTurn[4], bool turnKnown, const float drawHand[3]) {
    Check c;
    float stave[3];
    const bool hasStave = turnKnown && Stave(bowTurn, stave);
    if (!config.snap) {
        c.distance = Distance(bowHand, drawHand);
        c.angle = OffSquare(bowHand, drawHand, hasStave ? stave : nullptr);
        c.inZone = c.distance <= oldRadius;
        c.nock = c.inZone;
        return c;
    }
    float rest[3];
    Rest(bowHand, hasStave ? stave : nullptr, rest);
    c.distance = Distance(rest, drawHand);
    c.angle = OffSquare(rest, drawHand, hasStave ? stave : nullptr);
    c.inZone = c.distance <= config.zone;
    c.angleOk = c.angle <= config.angle;
    c.nock = c.inZone && c.angleOk;
    return c;
}

// Where the draw (RT) starts after a nock: vr_bow.txt's drawStart, or `kDrawMargin` past the
// nearest the wrists came since the nock, whichever is further.
inline float DrawStart(float drawStart, float nearest) {
    return std::fmax(drawStart, nearest + kDrawMargin);
}

}  // namespace tsv::bownock
