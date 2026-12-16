#pragma once

// Arrows aimed in flight, the kunai's way (the owner, 2026-12-16 ~13:55 in the headset: "Arrows
// should get the same kunai treatment so it has that same auto aim magic"). No game or Windows
// code here, so it is tested on its own (tests/arrow_aim_selftest.cpp). The game side is
// CameraProbe.cpp: OnArrowLaunch and MakeMultiNock queue each arrow Jin looses (QueueArrowFlight),
// ArrowAimTick picks its target and steers it each camera update.
//
//   1. The target, at the loose: the enemy the arrow is aimed at. Of the living hostiles within
//      `rangeCm` whose aim point lies within `coneDeg` of the arrow's line (each arrow of a
//      multi-nock fan: `fanConeDeg` of its own line), the one the player looks at (within
//      kLookDeg of the view's middle), else the nearest (PickTarget). The arrows of one multi-nock
//      each take their own where there are enough, as the kunai of a volley (MultiHold.h
//      PickUntaken); when all in an arrow's cone are taken, it shares the nearest.
//   2. The arc: the kunai's own (KunaiArc.h MakeArc and Steer, not a copy): from where the arrow
//      is, leaving along its line, ending at his head or chest (`arrow_aim_target`), followed each
//      update as he moves, its point only turning forward and down and never back.
//   3. The draw's strength is kept: the arc's speed and gravity are the arrow's own as the game
//      launched it (the draw sets its speed). Its arc bows over the straight line by the drop that
//      speed and gravity give, as the arrow's own flight would (a weaker draw is slower and so lobs
//      higher); the steer only turns the arrow, never driving it faster than kMostSpeed times its
//      own speed; and an enemy beyond the reach of its speed (Reachable) is not taken, so that
//      arrow keeps its natural flight and drop.
//   4. Given up (the arrow flies on by itself) when its target is down or gone from the game, has
//      moved more than kLeaveDeg out of the cone (seen from where the arc began, off its first
//      line), or the arrow passed him (GiveUp).
//   5. The launch nudge (ArrowAssist.h, no_arrow_assist.txt) is not used while this is on: the
//      arrow leaves along the bow and bends in flight instead.
//
// vr_bow.txt's words (after its numbers): "arrow_aim on|off", "arrow_aim_cone <deg>",
// "arrow_aim_fan_cone <deg>", "arrow_aim_target head|chest", "arrow_aim_range <m>".

#include <cctype>
#include <cmath>
#include <cstddef>

#include "game/KunaiArc.h"

namespace tsv::arrowaim {

inline constexpr float kDegree = kunai::kDegree;
inline constexpr float kLookDeg = 10.0f;     // the enemy within this of the view's middle is preferred
inline constexpr float kLeaveDeg = 12.0f;    // out of the cone by more than this: given up
inline constexpr float kMostSpeed = 1.25f;   // the steer drives an arrow at most this times its speed
inline constexpr float kNearestCm = 150.0f;  // nearer than this to the arrow: point blank, not taken
inline constexpr float kHeadCm = 160.0f;     // his head over his feet, when his bones are not read
inline constexpr float kChestCm = kunai::kChestCm;
inline constexpr float kHitCm = 60.0f;       // with no hit place read: its sweep came this near
inline constexpr float kBodyCm = 60.0f;      // the game's hit place this near his upright line is on him
inline constexpr float kTallCm = 220.0f;     // ... from 30 cm below his feet to this over them
inline constexpr float kBoneFarCm = 250.0f;  // a bone farther than this from his feet is not believed

enum class Target { Head, Chest };
inline const char* TargetName(Target t) { return t == Target::Head ? "head" : "chest"; }

struct Config {
    bool on = true;
    float coneDeg = 8.0f;       // arrow_aim_cone 1..30: around a single arrow's line
    float fanConeDeg = 12.0f;   // arrow_aim_fan_cone 1..30: around each line of a multi-nock fan
    Target target = Target::Head;
    float rangeCm = 4000.0f;    // arrow_aim_range 5..80 m
};

inline bool operator==(const Config& a, const Config& b) {
    return a.on == b.on && a.coneDeg == b.coneDeg && a.fanConeDeg == b.fanConeDeg && a.target == b.target &&
           a.rangeCm == b.rangeCm;
}
inline bool operator!=(const Config& a, const Config& b) { return !(a == b); }

// The letters of the value of "<word> <value>" in `text` (KunaiArc.h WordAt), lower case, at most
// `size` - 1: false when the word is not there or has no letters after it.
inline bool WordText(const char* text, const char* word, char* out, size_t size) {
    const char* q = kunai::WordAt(text, word);
    if (!q || !out || size < 2) return false;
    size_t n = 0;
    while (q[n] && std::isalpha(static_cast<unsigned char>(q[n])) && n + 1 < size) {
        out[n] = static_cast<char>(std::tolower(static_cast<unsigned char>(q[n])));
        ++n;
    }
    out[n] = '\0';
    return n > 0;
}

// vr_bow.txt's words, each kept at its default when missing or out of range.
inline Config Parse(const char* text) {
    Config c;
    char word[16];
    if (WordText(text, "arrow_aim", word, sizeof(word))) {
        if (word[0] == 'o' && word[1] == 'f' && word[2] == 'f' && !word[3]) c.on = false;
    }
    float v = 0.0f;
    if (kunai::WordValue(text, "arrow_aim_cone", &v) && v >= 1.0f && v <= 30.0f) c.coneDeg = v;
    if (kunai::WordValue(text, "arrow_aim_fan_cone", &v) && v >= 1.0f && v <= 30.0f) c.fanConeDeg = v;
    if (WordText(text, "arrow_aim_target", word, sizeof(word))) {
        if (word[0] == 'c' && word[1] == 'h' && word[2] == 'e' && word[3] == 's' && word[4] == 't' && !word[5]) {
            c.target = Target::Chest;
        }
    }
    if (kunai::WordValue(text, "arrow_aim_range", &v) && v >= 5.0f && v <= 80.0f) c.rangeCm = v * 100.0f;
    return c;
}

// The cone of an arrow: a single shot's, or one of a multi-nock fan's (`count` arrows loosed).
inline float ConeFor(const Config& c, int count) { return count > 1 ? c.fanConeDeg : c.coneDeg; }

// Whether a thing leaving `from` at `speed` (cm/s) under `gravity` (cm/s^2 down) can reach `to`
// at all, whatever its angle: v^4 >= g (g x^2 + 2 y v^2), x the flat distance and y the rise.
inline bool Reachable(float speed, float gravity, const float from[3], const float to[3]) {
    if (!(speed > 1.0f) || !std::isfinite(speed)) return false;
    if (!(gravity > 0.0f) || !std::isfinite(gravity)) return true;
    const float x2 = (to[0] - from[0]) * (to[0] - from[0]) + (to[1] - from[1]) * (to[1] - from[1]);
    const float y = to[2] - from[2];
    const double v2 = static_cast<double>(speed) * speed;
    return v2 * v2 - static_cast<double>(gravity) * (gravity * static_cast<double>(x2) + 2.0 * y * v2) >= 0.0;
}

// The player's gaze, for the preference: the eye and the view's middle (any length).
struct Look {
    float eye[3] = {};
    float dir[3] = {1.0f, 0.0f, 0.0f};
    float deg = kLookDeg;
};

struct Choice {
    kunai::Pick pick;      // index -1 none; cm, offDeg (off the arrow's line), inRange, inCone
    bool looked = false;   // the one the player looks at (else the nearest)
    bool shared = false;   // every one in its cone was taken by an earlier arrow of its volley
    float lookDeg = -1.0f; // with `looked`: how far off the gaze he was
    int tooNear = 0;       // in the cone, but point blank
    int beyondReach = 0;   // in the cone, but past the reach of the arrow's speed
};

// `from` the arrow and `dir` its line (any length); `points` the living hostiles' aim points (cm,
// the game's space). `look` the gaze (null: none), `taken` those an earlier arrow of its volley
// took (by index, null: none). `speed` and `gravity` the arrow's own (Reachable).
inline Choice PickTarget(const float from[3], const float dir[3], const float (*points)[3], int count,
                         float rangeCm, float coneDeg, const Look* look, const bool* taken, float speed,
                         float gravity) {
    Choice best;
    float line[3], gaze[3];
    if (!kunai::Unit(dir, line) || !points || count <= 0) return best;
    const bool gazeKnown = look && kunai::Unit(look->dir, gaze);
    const float cosCone = std::cos(coneDeg * kDegree);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1 && !taken) break;
        int nearest = -1, looked = -1;
        float nearestCm = 0.0f, lookedDeg = 0.0f;
        float cosOf[2] = {};
        for (int i = 0; i < count; ++i) {
            float cm = 0.0f, c = 0.0f;
            if (!kunai::Toward(from, line, points[i], &cm, &c) || cm > rangeCm) continue;
            if (pass == 0) ++best.pick.inRange;
            if (c < cosCone - 1.0e-6f) continue;
            if (pass == 0) ++best.pick.inCone;
            if (cm < kNearestCm) {
                if (pass == 0) ++best.tooNear;
                continue;
            }
            if (!Reachable(speed, gravity, from, points[i])) {
                if (pass == 0) ++best.beyondReach;
                continue;
            }
            if (pass == 0 && taken && taken[i]) continue;
            if (nearest < 0 || cm < nearestCm) {
                nearest = i;
                nearestCm = cm;
                cosOf[0] = c;
            }
            float gazeCm = 0.0f, g = 0.0f;
            if (gazeKnown && kunai::Toward(look->eye, gaze, points[i], &gazeCm, &g)) {
                const float off = kunai::DegreesOf(g);
                if (off <= look->deg && (looked < 0 || off < lookedDeg)) {
                    looked = i;
                    lookedDeg = off;
                    cosOf[1] = c;
                }
            }
        }
        const int chosen = looked >= 0 ? looked : nearest;
        if (chosen >= 0) {
            best.pick.index = chosen;
            best.pick.cm = kunai::Dist(points[chosen], from);
            best.pick.offDeg = kunai::DegreesOf(looked >= 0 ? cosOf[1] : cosOf[0]);
            best.looked = looked >= 0;
            best.lookDeg = looked >= 0 ? lookedDeg : -1.0f;
            best.shared = pass == 1;
            return best;
        }
    }
    return best;
}

// Where an arrow aims on him: his head joint for `head` (the head's capsule runs from the neck
// joint through it), his chest's middle (between the chest and neck joints) for `chest`; with a
// joint not read (null) or not believable (over kBoneFarCm from his feet), that height over his
// `feet`. Returns true when his bones gave it.
inline bool AimPoint(Target target, const float* head, const float* neck, const float* chest,
                     const float feet[3], float out[3]) {
    auto believable = [&](const float* p) {
        return p && std::isfinite(p[0] + p[1] + p[2]) && kunai::Dist(p, feet) <= kBoneFarCm;
    };
    if (target == Target::Head && believable(head)) {
        for (int k = 0; k < 3; ++k) out[k] = head[k];
        return true;
    }
    if (target == Target::Chest && believable(chest)) {
        const bool mid = believable(neck);
        for (int k = 0; k < 3; ++k) out[k] = mid ? 0.5f * (chest[k] + neck[k]) : chest[k];
        return true;
    }
    for (int k = 0; k < 3; ++k) out[k] = feet[k];
    out[2] += target == Target::Head ? kHeadCm : kChestCm;
    return false;
}

// The arc of an arrow from `from` (where it is) along `dir` (its flight) at its own `speed`
// (cm/s) and `gravity` (cm/s^2 down) into `aim`: the kunai's (KunaiArc.h), always ending in him,
// the steer at most kMostSpeed times its speed.
inline bool MakeArc(const float from[3], const float dir[3], const float aim[3], float speed, float gravity,
                    kunai::Arc* out) {
    return kunai::MakeArc(from, dir, aim, speed, 1.0f, out, gravity, kMostSpeed);
}

// The nearest the segment from `a` to `b` (one update of the flight) comes to `p`.
inline float SweptDistance(const float a[3], const float b[3], const float p[3]) {
    const float seg[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float to[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float len2 = kunai::Dot(seg, seg);
    float u = len2 > 1.0e-6f ? kunai::Dot(to, seg) / len2 : 0.0f;
    u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
    const float on[3] = {a[0] + seg[0] * u, a[1] + seg[1] * u, a[2] + seg[2] * u};
    return kunai::Dist(on, p);
}

// --- 4. Given up ---------------------------------------------------------------------------
enum class Quit { None, Gone, Down, Left, Passed };
inline const char* QuitName(Quit q) {
    switch (q) {
        case Quit::Gone: return "its target is gone from the game";
        case Quit::Down: return "its target is down or dead";
        case Quit::Left: return "its target left the cone";
        case Quit::Passed: return "it passed its target";
        case Quit::None: return "none";
    }
    return "?";
}

struct State {
    bool known = true;      // the target is still a person
    bool down = false;      // he is down or dead
    float offDeg = 0.0f;    // his aim point now, off the arc's first line seen from its start
    float d = -1.0f;        // cm from the arrow to his aim point now (-1 not known)
    float closest = 1.0e9f; // cm, the nearest its sweep came to it so far
};

// Whether a steered arrow is let go now, and why (None: steered on). `coneDeg` its cone.
inline Quit GiveUp(const State& s, float coneDeg) {
    if (!s.known) return Quit::Gone;
    if (s.down) return Quit::Down;
    if (s.offDeg > coneDeg + kLeaveDeg) return Quit::Left;
    if (s.d >= 0.0f && s.closest < kHitCm && s.d > s.closest + 150.0f) return Quit::Passed;
    return Quit::None;
}

// --- The end -------------------------------------------------------------------------------
// Whether the game's hit place `impact` is on him: within kBodyCm of the upright line through his
// `feet`, from 30 cm below them to kTallCm over them. `over` gets its height over his feet.
inline bool OnHim(const float impact[3], const float feet[3], float* over) {
    const float up = impact[2] - feet[2];
    if (over) *over = up;
    return kunai::Flat(impact, feet) <= kBodyCm && up >= -30.0f && up <= kTallCm;
}

// The last 10 s of arrows, for the log.
struct Tally {
    int loosed = 0;   // queued at their launch
    int aimed = 0;    // a target taken, steered
    int none = 0;     // no target: their own flight
    int hit = 0;
    int missed = 0;
    int gaveUp = 0;
    int refused = 0;  // updates whose velocity the game's setter refused
    bool Any() const { return loosed + aimed + none + hit + missed + gaveUp + refused > 0; }
};

}  // namespace tsv::arrowaim
