#pragma once

// The nock at the string (bow_nock.txt). The owner, 2026-12-05: "I want the bow to be easier to
// nock", then after bout 193: "I want it to start hooking when I'm within a decent radius of
// the bowstring." No game or OpenXR code here, so it is tested on its own
// (tests/bow_nock_selftest.cpp).
//
// Until bout 103 an arrow nocked when the right hand came within 20 cm of the left one
// (vr_bow.txt's nockRadius). PR #44 made that a 32 cm sphere round the arrow rest; in bout 193
// it nocked an arrow 31 cm from the rest, beside the bow, 20 cm from the string. Now the arrow
// nocks where the string is:
//
//   the string  in the bow hand's grip (OpenXR's grip pose): the stave runs along -Z, through
//               the fist from the little finger to the thumb, and the string is `brace` (20 cm)
//               behind the arrow rest along +Y. Bouts 103 to 193 (every logged draw, 30
//               samples): the drawing hand is on the grip's +Y side, 14 to 47 degrees off it,
//               and in bout 193 it was on the -Y side only after the arrow had gone. The bow's
//               own skeleton puts its string's middle 22.7 cm behind its grip and its tips
//               73 cm up and down (bout 193); the hand that holds the string is a few cm
//               nearer the bow than that, so 20
//   the zone    a capsule round the string: within `string` cm (25) of the string's line, no
//               further than `span` cm (35) up or down it from the nocking point (the string
//               level with the rest). The hand must be behind the bow: a hand in front of it
//               never nocks, whatever the numbers. 14 and 20 until bout 197 (the owner: "the
//               bow needs a bigger radius from the bowstring", then "a little easier to
//               attach an arrow")
//   angle       the arrow's line (the right hand to the rest) may be up to `angle` degrees
//               (65) off square to the stave; only a hand far up or down the string is refused
//   snap        1 (the default): in the zone the arrow snaps onto the string at once, the
//               lock-in swing (ArrowNock.h) carries it there, with a clear tick in both hands.
//               0: the old nock, the hands within vr_bow.txt's 20 cm, no angle
//
// The draw (DrawLength) is the arrow's: from the rest back to the drawing hand, and only
// behind the bow. It is the distance while the hand is within 60 degrees of square behind the
// bow, and never more than twice how far behind the bow's plane the hand is, so it falls to 0
// as the hand comes round beside the bow and is 0 in front of it (bout 193: a hand 25 cm in
// front of the bow counted as drawn 52 cm, a full draw). RT past `start` (20 cm), full at
// `full` (36); an arrow nocked further out than that does not draw at once: the draw starts
// `margin` (4 cm) past the nearest after the nock (DrawStart). Until bout 197 those were 28,
// 52 and 6: the owner wanted "30% less range to be fully drawn", so all three are 0.7 of that.
//
// The game's animation (BowAnim.h): `anim` (0.5) is the game's share of Jin's arms while an
// arrow is nocked or drawn; 0 is the arms all the player's, as until bout 197. 0.75 in bout
// 197; the owner after bout 198: "increase our control during the draw to 50%".
//
// bow_nock.txt: "string <cm>" (5 to 35), "brace <cm>" (10 to 35), "span <cm>" (0 to 70),
// "angle <deg>" (0 to 90), "snap 0|1", "start <cm>" (5 to 60), "full <cm>" (10 to 90, at
// least 4 past the start), "margin <cm>" (0 to 20), "anim <0 to 1>", in any order, #
// comments; no file is the defaults. Out-of-range numbers keep the default. "zone" (PR #44's
// sphere round the rest) is no longer read: it is noted and skipped. Read live (ten times a
// second), so it can be tuned while playing.
//
// Space: the XR stage, metres; the bow hand's turn a unit quaternion x, y, z, w.

#include <cmath>
#include <sstream>
#include <string>

namespace tsv::bownock {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kString = 0.25f;      // m round the string's line that nocks
inline constexpr float kBrace = 0.20f;       // m from the arrow rest back to the string
inline constexpr float kSpan = 0.35f;        // m up and down the string from the nocking point
inline constexpr float kAngle = 65.0f;       // degrees, the default
inline constexpr float kRestUp = 0.04f;      // m up the bow hand's grip to the arrow rest
inline constexpr float kDrawMargin = 0.04f;  // m past the nearest after the nock to draw
inline constexpr float kDrawStart = 0.20f;   // m of draw where RT (the game's draw) starts
inline constexpr float kFullDraw = 0.36f;    // m of draw for the full draw
inline constexpr float kAnim = 0.5f;         // the game's share of the arms (BowAnim.h)
inline constexpr float kStringMin = 0.05f, kStringMax = 0.35f;
inline constexpr float kStartMin = 0.05f, kStartMax = 0.60f;
inline constexpr float kFullMin = 0.10f, kFullMax = 0.90f;
inline constexpr float kFullPastStart = 0.04f;  // m: full is at least this past the start
inline constexpr float kMarginMax = 0.20f;
inline constexpr float kBraceMin = 0.10f, kBraceMax = 0.35f;
inline constexpr float kSpanMax = 0.70f;

struct Config {
    float string = kString;
    float brace = kBrace;
    float span = kSpan;
    float angle = kAngle;
    bool snap = true;
    float start = kDrawStart;   // m: RT past this much draw
    float full = kFullDraw;     // m: the full draw
    float margin = kDrawMargin; // m past the nearest after the nock
    float anim = kAnim;         // 0 to 1: the game's share of the arms while nocked or drawn
    bool read = false;      // bow_nock.txt was there and had a word
    bool oldZone = false;   // it had "zone", which is no longer read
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
        if (word != "string" && word != "brace" && word != "span" && word != "angle" &&
            word != "snap" && word != "zone" && word != "start" && word != "full" &&
            word != "margin" && word != "anim") {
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
        if (word == "string" && number >= kStringMin * 100.0f && number <= kStringMax * 100.0f) {
            c.string = number / 100.0f;
        } else if (word == "brace" && number >= kBraceMin * 100.0f &&
                   number <= kBraceMax * 100.0f) {
            c.brace = number / 100.0f;
        } else if (word == "span" && number >= 0.0f && number <= kSpanMax * 100.0f) {
            c.span = number / 100.0f;
        } else if (word == "angle" && number >= 0.0f && number <= 90.0f) {
            c.angle = number;
        } else if (word == "snap") {
            c.snap = number != 0.0f;
        } else if (word == "zone") {
            c.oldZone = true;
        } else if (word == "start" && number >= kStartMin * 100.0f &&
                   number <= kStartMax * 100.0f) {
            c.start = number / 100.0f;
        } else if (word == "full" && number >= kFullMin * 100.0f && number <= kFullMax * 100.0f) {
            c.full = number / 100.0f;
        } else if (word == "margin" && number >= 0.0f && number <= kMarginMax * 100.0f) {
            c.margin = number / 100.0f;
        } else if (word == "anim" && number >= 0.0f && number <= 1.0f) {
            c.anim = number;
        }
    }
    // A full draw that is not past the start keeps both defaults, scaled together.
    if (!(c.full >= c.start + kFullPastStart)) {
        c.start = kDrawStart;
        c.full = kFullDraw;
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

inline bool UnitTurn(const float q[4]) {
    const float size = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    return std::isfinite(size) && std::fabs(size - 1.0f) <= 0.1f;
}

// The bow's stave: the bow hand's grip axis (OpenXR grip -Z, through the closed fist from the
// little finger to the thumb). False for a turn that is not a unit quaternion.
inline bool Stave(const float q[4], float out[3]) {
    if (!UnitTurn(q)) {
        return false;
    }
    const float down[3] = {0.0f, 0.0f, -1.0f};
    Rotate(q, down, out);
    return true;
}

// Which way is behind the bow, from it toward the string and the archer: the grip's +Y,
// square to the stave (bouts 103 to 193: every draw is on that side). False as Stave.
inline bool Back(const float q[4], float out[3]) {
    if (!UnitTurn(q)) {
        return false;
    }
    const float y[3] = {0.0f, 1.0f, 0.0f};
    Rotate(q, y, out);
    return true;
}

// The arrow rest: `kRestUp` along the stave from the bow hand, or the hand without a stave.
inline void Rest(const float bowHand[3], const float* stave, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = bowHand[k] + (stave ? stave[k] * kRestUp : 0.0f);
    }
}

// The nocking point: the string's point level with the rest, `brace` behind it.
inline void NockPoint(const float rest[3], const float back[3], float brace, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = rest[k] + back[k] * brace;
    }
}

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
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
    const float a = std::sqrt(Dot(line, line));
    const float b = std::sqrt(Dot(stave, stave));
    if (!(a > 1e-4f) || !(b > 1e-4f)) {
        return 0.0f;
    }
    float cos = Dot(line, stave) / (a * b);
    cos = std::fabs(cos > 1.0f ? 1.0f : (cos < -1.0f ? -1.0f : cos));
    return std::asin(cos) / kDegree;
}

// The draw: from the rest back to the drawing hand, only behind the bow. `back` unit (Back),
// or null when the bow's turn is not known: then the plain distance, as before. The distance
// while the hand is within 60 degrees of square behind the bow, at most twice how far behind
// the bow's plane it is (falling to 0 as it comes round beside the bow), and 0 in front.
inline float DrawLength(const float rest[3], const float* back, const float drawHand[3]) {
    const float d = Distance(rest, drawHand);
    if (!back || !std::isfinite(d)) {
        return std::isfinite(d) ? d : 0.0f;
    }
    const float rel[3] = {drawHand[0] - rest[0], drawHand[1] - rest[1], drawHand[2] - rest[2]};
    const float behind = Dot(rel, back);
    return std::fmax(0.0f, std::fmin(d, 2.0f * behind));
}

struct Check {
    float distance = 0.0f;  // m: the draw hand to the string's zone line (snap 1), or between
                            // the hands (snap 0, or no turn)
    float toNock = 0.0f;    // m: the draw hand to the nocking point (snap 1)
    float behind = 0.0f;    // m: how far behind the bow's plane (through the rest) it is
    float along = 0.0f;     // m: up (+) or down the string from the nocking point
    float angle = 0.0f;     // degrees off square to the stave
    float draw = 0.0f;      // m: DrawLength
    bool string = false;    // measured to the string (snap 1 with the bow's turn known)
    bool inZone = false;
    bool angleOk = true;
    bool front = false;     // the hand is in front of the bow (or level with it)
    bool nock = false;
};

// Whether the arrow in `drawHand` nocks now, and the draw. `turnKnown`: `bowTurn` is the bow
// hand's. `oldRadius`: vr_bow.txt's nockRadius, for snap 0 and a bow whose turn is not known.
inline Check Measure(const Config& config, float oldRadius, const float bowHand[3],
                     const float bowTurn[4], bool turnKnown, const float drawHand[3]) {
    Check c;
    float stave[3], back[3];
    const bool hasTurn = turnKnown && Stave(bowTurn, stave) && Back(bowTurn, back);
    float rest[3];
    Rest(bowHand, hasTurn ? stave : nullptr, rest);
    c.draw = DrawLength(rest, hasTurn ? back : nullptr, drawHand);
    if (hasTurn) {
        const float rel[3] = {drawHand[0] - rest[0], drawHand[1] - rest[1],
                              drawHand[2] - rest[2]};
        c.behind = Dot(rel, back);
        c.front = !(c.behind > 0.0f);
    }
    if (!config.snap || !hasTurn) {
        c.distance = Distance(bowHand, drawHand);
        c.angle = OffSquare(bowHand, drawHand, hasTurn ? stave : nullptr);
        c.inZone = c.distance <= oldRadius;
        c.nock = c.inZone;
        return c;
    }
    c.string = true;
    float nockAt[3];
    NockPoint(rest, back, config.brace, nockAt);
    c.toNock = Distance(nockAt, drawHand);
    const float fromNock[3] = {drawHand[0] - nockAt[0], drawHand[1] - nockAt[1],
                               drawHand[2] - nockAt[2]};
    c.along = Dot(fromNock, stave);
    // The nearest point of the zone's line: the string, `span` up and down from the nock.
    const float t = std::fmax(-config.span, std::fmin(config.span, c.along));
    const float nearest[3] = {nockAt[0] + stave[0] * t, nockAt[1] + stave[1] * t,
                              nockAt[2] + stave[2] * t};
    c.distance = Distance(nearest, drawHand);
    c.angle = OffSquare(rest, drawHand, stave);
    c.inZone = c.distance <= config.string && !c.front;
    c.angleOk = c.angle <= config.angle;
    c.nock = c.inZone && c.angleOk && std::isfinite(c.distance);
    return c;
}

// Where the draw (RT) starts after a nock: `start` (bow_nock.txt's), or `margin` past the
// nearest the draw came since the nock, whichever is further.
inline float DrawStart(float drawStart, float nearest, float margin = kDrawMargin) {
    return std::fmax(drawStart, nearest + margin);
}

}  // namespace tsv::bownock
