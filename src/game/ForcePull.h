#pragma once

// The force pull as a mechanic of the weapon system (docs/WEAPON-SYSTEM.md): one choice of
// what a grip pulls, over every loose thing, by the hand's aim, the same for either hand. No
// game code here, so it can be tested on its own (force_pull_selftest).
//
// The owner, bout 226: "I'm trying to force pull and it's not working with the katana. I
// noticed something like this with the tanto too, so we should code this into the weapon
// system as a check as well". And: "it's easier to force pull with the right hand, and some
// things can't be force pulled with the left hand". The log (12:05 to 12:13) showed why:
//   - the katana was measured for the RIGHT hand only (Tanto.h ChoosePull's caller): the left
//     grip "took nothing" at 193 cm;
//   - within 45 cm a grip took the tanto whatever the hand pointed at (44 cm, 78 to 92
//     degrees off), and that claim made the katana's pick-up yield (g_tantoYield);
//   - the katana needed no aim and the tanto did, so the two were scored on different rules.
//
// The rule here, for every weapon and both hands alike:
//   - a thing within kTouch of the wrist is at the hand: taken whatever the aim, the nearest;
//   - beyond, up to the thing's `reach`, only a hand whose fingers point at it, within the
//     thing's `aimDeg` (within kNear the cone is at least kNearAimDeg: picking a blade up off
//     the floor is not a careful point);
//   - of those, the lowest score wins: the degrees off the fingers plus kDegPerCm for each cm
//     (2 m costs 10 degrees). There is no fixed order of weapons. A tie (kTie) goes nearer;
//   - the same thing is never claimed by both hands: the better score keeps it, the other hand
//     takes its own next best (ChooseBoth).
// Every refusal has a reason (Why), so a press's "pull:" line says, for each thing, why not.
//
// Always pullable (the owner, bout 229: "a loose weapon can ALWAYS be force pulled", lying,
// stuck in the ground or stuck in a tree, every weapon): being stuck never refuses a pull (the
// pull takes it out, and its fall is cleared as it comes), and the hand at Jin's body refuses
// only a re-grip there (AtBodyRegrip): the hand within kAtBodyClose of a handle on his body
// (the katana's hilt, the tanto's handle or sheath, a gadget) whose fingers do not clearly
// point at the loose thing (within kAtBodyAimDeg). Bout 229 had a 30 cm zone: aiming down at
// a tanto stuck at his feet puts the hand by the hip, near the hilt, and every press 59 to
// 135 cm away was refused. Bout 163's case (a re-grip at the belt after sheathing pulled the
// dropped tanto from 1.3 m) stays out: the hand on the belt, not pointing at it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tsv::weapon {

inline constexpr float kTouch = 20.0f;       // cm: at the hand
inline constexpr float kNear = 45.0f;        // cm: the old pick-up reach (nativedrop::kReach)
inline constexpr float kNearAimDeg = 60.0f;  // the least cone within kNear
inline constexpr float kReachDefault = 200.0f;  // cm (nativedrop::kPullReach)
inline constexpr float kAimDefaultDeg = 45.0f;
inline constexpr float kDegPerCm = 0.05f;
inline constexpr float kTie = 0.5f;          // of the score
inline constexpr int kMostItems = 8;
inline constexpr float kAtBodyClose = 12.0f;   // cm: the hand closing on a handle on his body
inline constexpr float kAtBodyAimDeg = 20.0f;  // a clear point beats the handle at his body
// The snap (the owner, 2026-12-07: "a little quicker when you hit the grab button ... it waits
// a little bit to actually start grabbing it"): a thing taken within kNear comes into the hand
// in kSnapLeast (at the hand) to kSnapMost (at kNear), not over the pull's law (as long from
// 68 cm as from nearer: 0.16 to 0.23 s). A catch's glide is as short (HandAttach.h kGlideMost).
inline constexpr float kSnapLeast = 0.05f;  // s
inline constexpr float kSnapMost = 0.08f;   // s
inline constexpr float kCatchAhead = 5.0f;  // cm: a toss this much beyond the catch reach

// Why a thing is not what a grip pulls.
enum class Why : uint8_t {
    Target,      // it is the one
    NotLoose,    // in its sheath or scabbard, or not there
    Held,        // in a hand
    HandMayNot,  // this hand never holds this thing (the katana's scabbard: the left only)
    HandBusy,    // the hand holds something, or is not tracked
    OutOfReach,
    AimWide,     // the fingers point too far from it
    AimUnknown,  // beyond the touch, and the fingers' way is not known
    AtBody,      // the hand is on a handle at Jin's body, not pointing: a re-grip (bout 163)
    Realistic,   // realistic_grab.txt: within kNear only
    NoPull,      // that thing's pull is off (tanto.txt nopull)
    Cooldown,    // it left a hand a moment ago
    GateClosed,  // no pulls now (Jin dead, riding, the switch)
    Beaten,      // pullable, but another scored better
    OtherHand,   // pullable, but the other hand claims it with a better score
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Target: return "the target";
        case Why::NotLoose: return "not loose";
        case Why::Held: return "in a hand";
        case Why::HandMayNot: return "not for this hand";
        case Why::HandBusy: return "the hand is busy";
        case Why::OutOfReach: return "out of reach";
        case Why::AimWide: return "aim too wide";
        case Why::AimUnknown: return "aim not known";
        case Why::AtBody: return "the hand is at his body";
        case Why::Realistic: return "realistic grab: within 45 cm only";
        case Why::NoPull: return "its pull is off";
        case Why::Cooldown: return "cooldown";
        case Why::GateClosed: return "the gate is closed";
        case Why::Beaten: return "another scores better";
        case Why::OtherHand: return "the other hand takes it";
    }
    return "?";
}

// One thing that could be pulled, as one hand sees it.
struct PullItem {
    const char* name = "";
    bool loose = false;     // on the ground or in the air
    bool held = false;      // in a hand (for the log)
    bool handMay = true;    // this hand may hold it at all
    bool pull = true;       // beyond kTouch it may be pulled (tanto.txt nopull: false)
    bool stuck = false;     // stuck in the ground or a tree: pulled out all the same (the log)
    float cooldown = 0.0f;  // s before it may be pulled again
    float distance = 1.0e9f;  // cm from the wrist to its handle
    float aim = -2.0f;      // cosine from the fingers' way to it; below -1: not known
    float reach = kReachDefault;
    float aimDeg = kAimDefaultDeg;
};

// What holds for the hand as a whole.
struct PullGate {
    bool open = true;          // false: no pull at all (`closed` says why)
    const char* closed = "";
    bool busy = false;
    // cm from the wrist to the nearest handle it could take on his body (the katana's hilt,
    // the tanto's handle or sheath, a gadget); below 0: none (AtBodyRegrip).
    float bodyDistance = -1.0f;
    bool realistic = false;
};

struct PullVerdict {
    int target = -1;
    Why why[kMostItems] = {};
    float score[kMostItems] = {};
    float offDeg[kMostItems] = {};  // NAN when not known
};

inline float OffDegrees(float aim) {
    if (!(aim >= -1.0f)) {
        return NAN;
    }
    return std::acos(std::fmin(1.0f, aim)) * 57.2957795f;
}

// Whether a press of a hand `bodyDistance` cm from a handle on his body (below 0: none) is a
// re-grip there rather than a pull of a loose thing `offDeg` off its fingers (NAN: not known):
// only within kAtBodyClose, and only when the fingers do not point within kAtBodyAimDeg of it.
inline bool AtBodyRegrip(float bodyDistance, float offDeg) {
    if (!(bodyDistance >= 0.0f) || bodyDistance > kAtBodyClose) {
        return false;
    }
    return !(offDeg <= kAtBodyAimDeg);
}

// How long a thing `distance` cm from the wrist takes to snap into the hand (within kNear).
inline float SnapSeconds(float distance) {
    const float d = std::isfinite(distance) ? std::fmax(0.0f, std::fmin(kNear, distance)) : kNear;
    return kSnapLeast + (kSnapMost - kSnapLeast) * d / kNear;
}

// Whether a grip press now is a catch of a blade in the air (so the hand's other claims, a
// handle the grab hovers at his body, a gadget's reach, never take it): the toss is in the air
// and its handle within the catch `reach` (and kCatchAhead: it is coming) of a hand that holds
// nothing.
inline bool CatchTakesPress(bool flying, float distance, float reach, bool handHolds) {
    return flying && !handHolds && std::isfinite(distance) && distance >= 0.0f &&
           std::isfinite(reach) && distance <= reach + kCatchAhead;
}

// The cone for a thing at `distance` (degrees).
inline float ConeDegrees(const PullItem& t) {
    const float cone = std::isfinite(t.aimDeg) ? std::fmax(1.0f, std::fmin(179.0f, t.aimDeg))
                                               : kAimDefaultDeg;
    return t.distance <= kNear ? std::fmax(cone, kNearAimDeg) : cone;
}

// Why this one thing alone could not be pulled (Why::Target when it could), and its score.
inline Why Judge(const PullItem& t, const PullGate& g, float* score) {
    *score = 1.0e9f;
    if (t.held) {
        return Why::Held;
    }
    if (!t.loose || !std::isfinite(t.distance)) {
        return Why::NotLoose;
    }
    if (!g.open) {
        return Why::GateClosed;
    }
    if (!t.handMay) {
        return Why::HandMayNot;
    }
    if (g.busy) {
        return Why::HandBusy;
    }
    if (t.cooldown > 0.0f) {
        return Why::Cooldown;
    }
    if (t.distance <= kTouch) {
        *score = -1000.0f + t.distance;  // at the hand beats any pull; the nearest first
        return Why::Target;
    }
    if (g.realistic && t.distance > kNear) {
        return Why::Realistic;
    }
    const float reach = std::isfinite(t.reach) && t.reach > kTouch ? t.reach : kReachDefault;
    if (t.distance > reach) {
        return Why::OutOfReach;
    }
    if (!t.pull && t.distance > kNear) {
        return Why::NoPull;
    }
    const float off = OffDegrees(t.aim);
    if (t.distance > kNear && AtBodyRegrip(g.bodyDistance, off)) {
        return Why::AtBody;
    }
    if (!std::isfinite(off)) {
        return Why::AimUnknown;
    }
    if (off > ConeDegrees(t)) {
        return Why::AimWide;
    }
    *score = off + kDegPerCm * t.distance;
    return Why::Target;
}

// What one hand's grip pulls, of `count` things (at most kMostItems).
inline PullVerdict Choose(const PullItem* items, int count, const PullGate& gate) {
    PullVerdict v;
    count = count < 0 ? 0 : count > kMostItems ? kMostItems : count;
    for (int i = 0; i < count; ++i) {
        v.why[i] = Judge(items[i], gate, &v.score[i]);
        v.offDeg[i] = OffDegrees(items[i].aim);
        if (v.why[i] != Why::Target) {
            continue;
        }
        if (v.target < 0) {
            v.target = i;
            continue;
        }
        const float b = v.score[v.target], s = v.score[i];
        const bool better = s < b - kTie ||
                            (std::fabs(s - b) <= kTie && items[i].distance < items[v.target].distance);
        if (better) {
            v.why[v.target] = Why::Beaten;
            v.target = i;
        } else {
            v.why[i] = Why::Beaten;
        }
    }
    return v;
}

// Both hands at once: the same thing (by index) is never claimed by both. The better score
// keeps it (a tie: the nearer hand); the other hand chooses again without it.
inline void ChooseBoth(const PullItem (&items)[2][kMostItems], int count, const PullGate (&gates)[2],
                       PullVerdict (&out)[2]) {
    out[0] = Choose(items[0], count, gates[0]);
    out[1] = Choose(items[1], count, gates[1]);
    if (out[0].target < 0 || out[0].target != out[1].target) {
        return;
    }
    const int t = out[0].target;
    const float s0 = out[0].score[t], s1 = out[1].score[t];
    const bool firstKeeps = s0 < s1 - kTie ||
                            (std::fabs(s0 - s1) <= kTie && items[0][t].distance <= items[1][t].distance);
    const int loser = firstKeeps ? 1 : 0;
    PullItem again[kMostItems];
    for (int i = 0; i < count && i < kMostItems; ++i) {
        again[i] = items[loser][i];
    }
    again[t].loose = false;
    PullVerdict v = Choose(again, count, gates[loser]);
    v.why[t] = Why::OtherHand;
    v.score[t] = out[loser].score[t];
    v.offDeg[t] = out[loser].offDeg[t];
    out[loser] = v;
}

// The wrist's distance to a handle from `from` to `to` (world points), and the cosine from
// the fingers' way (unit; null: not known) to the nearest point of it.
inline void Measure(const float wrist[3], const float fingers[3], const float from[3],
                    const float to[3], float* distance, float* aim) {
    float d[3], w[3];
    for (int k = 0; k < 3; ++k) {
        d[k] = to[k] - from[k];
        w[k] = wrist[k] - from[k];
    }
    const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    float t = dd > 1.0e-6f ? (w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / dd : 0.0f;
    t = std::fmax(0.0f, std::fmin(1.0f, t));
    float way[3];
    for (int k = 0; k < 3; ++k) {
        way[k] = from[k] + d[k] * t - wrist[k];
    }
    const float size = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    *distance = std::isfinite(size) ? size : 1.0e9f;
    *aim = -2.0f;
    if (fingers && size > 1.0e-3f) {
        const float f = std::sqrt(fingers[0] * fingers[0] + fingers[1] * fingers[1] +
                                  fingers[2] * fingers[2]);
        if (f > 1.0e-6f && std::isfinite(f)) {
            *aim = (way[0] * fingers[0] + way[1] * fingers[1] + way[2] * fingers[2]) / (size * f);
        }
    }
}

// The pull check's line for one hand's press: "-> the katana (153 cm, 12 deg off) | the
// tanto: aim too wide (62 deg, over 45) | ...", or "-> no pull | ...". `out` gets it.
inline void Describe(const PullItem* items, int count, const PullVerdict& v, char* out,
                     size_t size, float body = -1.0f) {
    if (!out || size == 0) {
        return;
    }
    out[0] = '\0';
    size_t at = 0;
    const auto add = [&](const char* text) {
        const size_t n = std::strlen(text);
        if (at + n + 1 > size) {
            return;
        }
        std::memcpy(out + at, text, n + 1);
        at += n;
    };
    char part[160];
    if (v.target >= 0) {
        const PullItem& t = items[v.target];
        if (std::isfinite(v.offDeg[v.target])) {
            std::snprintf(part, sizeof(part), "-> %s (%.0f cm, %.0f deg off%s)", t.name, t.distance,
                          v.offDeg[v.target], t.stuck ? ", stuck: pulled out" : "");
        } else {
            std::snprintf(part, sizeof(part), "-> %s (%.0f cm, aim not known%s)", t.name,
                          t.distance, t.stuck ? ", stuck: pulled out" : "");
        }
    } else {
        std::snprintf(part, sizeof(part), "-> no pull");
    }
    add(part);
    for (int i = 0; i < count && i < kMostItems; ++i) {
        if (i == v.target) {
            continue;
        }
        const PullItem& t = items[i];
        const Why w = v.why[i];
        if (w == Why::NotLoose || w == Why::Held) {
            std::snprintf(part, sizeof(part), " | %s: %s", t.name, WhyName(w));
        } else if (w == Why::AimWide) {
            std::snprintf(part, sizeof(part), " | %s: %s (%.0f cm, %.0f deg, over %.0f)", t.name,
                          WhyName(w), t.distance, v.offDeg[i], ConeDegrees(t));
        } else if (w == Why::AtBody) {
            std::snprintf(part, sizeof(part), " | %s: %s (%.0f cm, %.0f deg; the hand %.0f cm from "
                          "a handle on his body)", t.name, WhyName(w), t.distance, v.offDeg[i],
                          body);
        } else if (w == Why::OutOfReach) {
            std::snprintf(part, sizeof(part), " | %s: %s (%.0f cm, over %.0f)", t.name, WhyName(w),
                          t.distance, t.reach);
        } else {
            std::snprintf(part, sizeof(part), " | %s: %s (%.0f cm)", t.name, WhyName(w),
                          t.distance);
        }
        add(part);
    }
}

}  // namespace tsv::weapon
