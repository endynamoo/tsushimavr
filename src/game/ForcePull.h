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
inline constexpr float kNearAimDeg = 70.0f;  // the least cone within kNear (bout 232: 60 was tight)
inline constexpr float kReachDefault = 250.0f;  // cm (nativedrop::kPullReach; bout 232: 211 cm missed)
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
// The press (bout 232, 12:56:22-27: "ready ... 40 deg off", then the press itself 42 to 50 deg
// off): squeezing the grip turns the controller a little. A thing this hand's pull claimed
// within kPressGraceMs before the press keeps a cone kPressGraceDeg wider for it.
inline constexpr uint64_t kPressGraceMs = 300;
inline constexpr float kPressGraceDeg = 10.0f;
// A holster take (the katana's scabbard or the tanto's sheath at his hip) yields to a pull
// claim on a loose weapon unless the hand is this near its grip spot (bout 232, 12:58:53-58:
// pointing the left hand down at the katana took the scabbard instead, and refused the pull as
// "the hand is busy").
inline constexpr float kOnGripSpot = 6.0f;  // cm
// The reach (bout 243, 09:36:33-58: "I have to force my hands into specific orientations to pull
// the weapon in: up, down, left, right. It should work at ANY orientation - the complete unit
// circle, 0 to 2 pi"). The pointing ray (PointingAxis) turns only about itself; a wrist rolls
// about the forearm, which on these controllers lies some 30 to 60 degrees off that ray, and a
// force pull is made with the palm open at the thing, the wrist bent, so the ray swept a cone
// round the forearm: 52 to 77 degrees off at 138 to 246 cm, "aim too wide" every press. So a
// second way is measured that no turn of the hand changes at all: from the shoulder through the
// wrist (ReachWay). A thing is aimed at by the better of the two (BestOff); both are logged.
// The arm must be out at least kReachArmLeast (a hand hanging at his side does not reach).
inline constexpr float kReachArmLeast = 30.0f;  // cm from the shoulder to the wrist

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
    float reachAim = -2.0f; // cosine from the reach (shoulder through wrist) to it; ditto
    float reach = kReachDefault;
    float aimDeg = kAimDefaultDeg;
    float nearAimDeg = kNearAimDeg;  // the least cone within kNear
    bool recent = false;  // this hand claimed it a moment ago (kPressGraceMs): the press's grace
};

// --- Each weapon class's pull: its data, one rule (Judge) for all --------------------------
// The owner, bout 232: "There will be other situations like that, so clearly identify the
// break and add that case to each class of weapon ... decouple it, so each weapon class can
// call it." A class gives only its numbers; what a hand may hold, whether it is busy, the aim,
// the cone, the reach, the grace and the order are the same code for all of them.
struct PullSpec {
    const char* name = "";
    float aimDeg = kAimDefaultDeg;
    float nearAimDeg = kNearAimDeg;
    float reach = kReachDefault;
    bool pull = true;  // beyond kNear (tanto.txt nopull: false)
};

// The classes. One cone for all (bout 232: the tanto's 40 against the katana's 45 refused
// presses 42 to 50 degrees off); a config may still set the tanto's (tanto.txt `aim`).
inline PullSpec KatanaPull() { return PullSpec{"the katana"}; }
inline PullSpec ScabbardPull() { return PullSpec{"the katana's scabbard"}; }
inline PullSpec TantoPull(float aimDeg = kAimDefaultDeg, bool pull = true) {
    PullSpec s{"the tanto"};
    s.aimDeg = aimDeg;
    s.pull = pull;
    return s;
}
inline PullSpec SheathPull(float aimDeg = kAimDefaultDeg, bool pull = true) {
    PullSpec s{"the tanto's sheath"};
    s.aimDeg = aimDeg;
    s.pull = pull;
    return s;
}
inline PullSpec ForeignWeaponPull() { return PullSpec{"an enemy weapon"}; }
// A hand weapon worn on the hand (HandWeapon.h: iron claws, a gauntlet): the same pull, when
// one can lie loose.
inline PullSpec HandWeaponPull() { return PullSpec{"a hand weapon"}; }

// Where one loose thing is, as one hand sees it.
struct PullSeen {
    bool loose = false;
    bool held = false;
    bool handMay = true;
    bool stuck = false;
    bool recent = false;
    float cooldown = 0.0f;
    float distance = 1.0e9f;
    float aim = -2.0f;
    float reachAim = -2.0f;
};

inline PullItem MakeItem(const PullSpec& spec, const PullSeen& seen) {
    PullItem p;
    p.name = spec.name;
    p.loose = seen.loose;
    p.held = seen.held;
    p.handMay = seen.handMay;
    p.pull = spec.pull;
    p.stuck = seen.stuck;
    p.cooldown = seen.cooldown;
    p.distance = seen.distance;
    p.aim = seen.aim;
    p.reachAim = seen.reachAim;
    p.reach = spec.reach;
    p.aimDeg = spec.aimDeg;
    p.nearAimDeg = spec.nearAimDeg;
    p.recent = seen.recent;
    return p;
}

// What THIS hand holds (never the other hand's: bout 232, the left pull with the katana in the
// right hand). Any of them makes the hand busy: it pulls nothing.
struct HandHolds {
    bool untracked = false;
    bool weapon = false;    // a blade: the katana, the tanto, an enemy's
    bool holster = false;   // the katana's scabbard or the tanto's sheath
    bool gadget = false;
    bool bow = false;
    bool fakeGrip = false;  // the second, posed grip on a weapon in the other hand (TwoHand.h)
    bool onHilt = false;    // the left hand on the katana's hilt in its scabbard
    bool riding = false;
};

inline bool Busy(const HandHolds& h) {
    return h.untracked || h.weapon || h.holster || h.gadget || h.bow || h.fakeGrip || h.onHilt ||
           h.riding;
}

// Each hand's claim a moment ago, for the press's grace.
struct PullMemory {
    int target = -1;
    uint64_t at = 0;
    void Note(int claim, uint64_t nowMs) {
        if (claim >= 0) {
            target = claim;
            at = nowMs;
        }
    }
    bool Recent(int i, uint64_t nowMs) const {
        return i >= 0 && i == target && at != 0 && nowMs >= at && nowMs - at <= kPressGraceMs;
    }
};

// Whether a holster take at his hip (the katana's scabbard, the tanto's sheath) yields to this
// hand's pull: its claim is a loose weapon and the hand is not on the holster's grip spot
// (`toGripSpot` cm; below 0 not known).
inline bool HolsterYields(bool claimIsLooseWeapon, float toGripSpot) {
    return claimIsLooseWeapon && !(toGripSpot >= 0.0f && toGripSpot <= kOnGripSpot);
}

// The hand's pointing axis, for the aim (bout 232: "palm up or palm down, the force pull should
// work"). The controller's aim pose's -Z (its pointing ray), given in the grip pose's axes
// (`aimInGrip`, the runtime's fixed offset between the two), turned by the grip's axes now: it
// does not move as the hand rolls about it. Without the aim pose, the fingers' way (-Y of the
// grip), which swings round the pointing ray as the hand rolls (palm up against palm down: twice
// the angle between them).
inline bool PointingAxis(const float* aimInGrip, const float gx[3], const float gy[3],
                         const float gz[3], float out[3]) {
    float a[3] = {0.0f, -1.0f, 0.0f};
    if (aimInGrip) {
        const float n = std::sqrt(aimInGrip[0] * aimInGrip[0] + aimInGrip[1] * aimInGrip[1] +
                                  aimInGrip[2] * aimInGrip[2]);
        if (std::isfinite(n) && n > 0.5f) {
            for (int k = 0; k < 3; ++k) {
                a[k] = aimInGrip[k] / n;
            }
        }
    }
    float size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        out[k] = a[0] * gx[k] + a[1] * gy[k] + a[2] * gz[k];
        size += out[k] * out[k];
    }
    size = std::sqrt(size);
    if (!std::isfinite(size) || size < 1.0e-6f) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] /= size;
    }
    return true;
}

// The reach's way (ForcePull.h kReachArmLeast): from the shoulder through the wrist, unit.
// False when either is not known or the arm is not out kReachArmLeast.
inline bool ReachWay(const float shoulder[3], const float wrist[3], float out[3]) {
    float d[3];
    for (int k = 0; k < 3; ++k) {
        d[k] = wrist[k] - shoulder[k];
    }
    const float size = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!std::isfinite(size) || size < kReachArmLeast) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = d[k] / size;
    }
    return true;
}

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
    float offDeg[kMostItems] = {};    // the better of the two below; NAN when not known
    float pointDeg[kMostItems] = {};  // off the pointing ray; NAN when not known
    float reachDeg[kMostItems] = {};  // off the reach (shoulder through wrist); NAN ditto
};

inline float OffDegrees(float aim) {
    if (!(aim >= -1.0f)) {
        return NAN;
    }
    return std::acos(std::fmin(1.0f, aim)) * 57.2957795f;
}

// The degrees off a thing by the better of the pointing ray and the reach (NAN: neither known).
// Neither changes as the hand rolls about any axis through the wrist.
inline float BestOff(const PullItem& t) {
    const float point = OffDegrees(t.aim), reach = OffDegrees(t.reachAim);
    if (!std::isfinite(point)) {
        return reach;
    }
    return std::isfinite(reach) ? std::fmin(point, reach) : point;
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
    const float nearCone = std::isfinite(t.nearAimDeg) ? std::fmin(179.0f, t.nearAimDeg) : kNearAimDeg;
    return t.distance <= kNear ? std::fmax(cone, nearCone) : cone;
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
    const float off = BestOff(t);
    if (t.distance > kNear && AtBodyRegrip(g.bodyDistance, off)) {
        return Why::AtBody;
    }
    if (!std::isfinite(off)) {
        return Why::AimUnknown;
    }
    if (off > ConeDegrees(t) + (t.recent ? kPressGraceDeg : 0.0f)) {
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
        v.offDeg[i] = BestOff(items[i]);
        v.pointDeg[i] = OffDegrees(items[i].aim);
        v.reachDeg[i] = OffDegrees(items[i].reachAim);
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
    v.pointDeg[t] = out[loser].pointDeg[t];
    v.reachDeg[t] = out[loser].reachDeg[t];
    out[loser] = v;
}

// Both hands, with who PRESSES this image (2026-12-10, the owner: "Force pull needs to be as
// good in the right hand as it is in the left hand ... there are some angles where it'll still
// fight with you"). The log (13:30:12 to 13:30:20): six right presses at an enemy's saber 108 to
// 157 cm away, each "the other hand takes it": the LEFT hand, not pressing, pointed at it a
// little better, so the plain contest gave it the left and the right press took nothing. A hand
// that does not press never takes anything, so it must never beat one that does:
//   - exactly one hand presses: it keeps its target; the other chooses again without it;
//   - neither presses: each keeps its own best (a shared claim is harmless: no press takes it,
//     and the next press is the presser's, so a claim read one image late is the right one);
//   - both press: the plain contest (ChooseBoth).
// `pressing` null: the plain contest, as before.
inline void ChooseBoth(const PullItem (&items)[2][kMostItems], int count, const PullGate (&gates)[2],
                       PullVerdict (&out)[2], const bool* pressing) {
    if (!pressing || (pressing[0] && pressing[1])) {
        ChooseBoth(items, count, gates, out);
        return;
    }
    out[0] = Choose(items[0], count, gates[0]);
    out[1] = Choose(items[1], count, gates[1]);
    if (!pressing[0] && !pressing[1]) {
        return;
    }
    const int presser = pressing[0] ? 0 : 1, other = 1 - presser;
    const int t = out[presser].target;
    if (t < 0 || out[other].target != t) {
        return;
    }
    PullItem again[kMostItems];
    for (int i = 0; i < count && i < kMostItems; ++i) {
        again[i] = items[other][i];
    }
    again[t].loose = false;
    PullVerdict v = Choose(again, count, gates[other]);
    v.why[t] = Why::OtherHand;
    v.score[t] = out[other].score[t];
    v.offDeg[t] = out[other].offDeg[t];
    v.pointDeg[t] = out[other].pointDeg[t];
    v.reachDeg[t] = out[other].reachDeg[t];
    out[other] = v;
}

// The nearest handle on Jin's body a hand could take there (AtBodyRegrip), from that hand's
// distances (below 0: not there). One list for both hands, so neither hand is "at his body"
// near handles the other hand never counts (before: the right hand counted the katana's hilt,
// the tanto's handle, its sheath and the gadgets; the left only its scabbard, the sheath and
// the gadgets).
inline float NearestOnBody(const float* distances, int count) {
    float best = -1.0f;
    for (int i = 0; distances && i < count; ++i) {
        const float d = distances[i];
        if (std::isfinite(d) && d >= 0.0f && (best < 0.0f || d < best)) {
            best = d;
        }
    }
    return best;
}

// Where a press FIGHTS the player (the owner, 2026-12-10: "log a line with the hand, the angle
// and the decision when a pull is refused"): a press that pulled nothing while some loose thing
// in reach was refused for the aim, the body, or the other hand. One part per such thing:
// "an enemy's saber: aim too wide (154 cm; pointing 52, reach 48, best 48 over 45)". False when
// the press pulled something or nothing near was refused that way.
inline bool Fights(const PullItem* items, int count, const PullVerdict& v, char* out, size_t size) {
    if (!out || size == 0) {
        return false;
    }
    out[0] = '\0';
    if (v.target >= 0) {
        return false;
    }
    size_t at = 0;
    bool any = false;
    for (int i = 0; i < count && i < kMostItems; ++i) {
        const Why w = v.why[i];
        if (w != Why::AimWide && w != Why::AimUnknown && w != Why::AtBody && w != Why::OtherHand) {
            continue;
        }
        const PullItem& t = items[i];
        char part[200];
        std::snprintf(part, sizeof(part), "%s%s: %s (%.0f cm; pointing %.0f, reach %.0f, best %.0f over %.0f)",
                      any ? " | " : "", t.name, WhyName(w), t.distance,
                      std::isfinite(v.pointDeg[i]) ? v.pointDeg[i] : -1.0f,
                      std::isfinite(v.reachDeg[i]) ? v.reachDeg[i] : -1.0f,
                      std::isfinite(v.offDeg[i]) ? v.offDeg[i] : -1.0f, ConeDegrees(t));
        const size_t n = std::strlen(part);
        if (at + n + 1 > size) {
            break;
        }
        std::memcpy(out + at, part, n + 1);
        at += n;
        any = true;
    }
    return any;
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
    char part[200];
    // Both ways each thing was measured by: "pointing 61, reach 12" (-1: not known).
    const auto ways = [&](int i, char* text, size_t n) {
        std::snprintf(text, n, "pointing %.0f, reach %.0f",
                      std::isfinite(v.pointDeg[i]) ? v.pointDeg[i] : -1.0f,
                      std::isfinite(v.reachDeg[i]) ? v.reachDeg[i] : -1.0f);
    };
    char both[48];
    if (v.target >= 0) {
        const PullItem& t = items[v.target];
        if (std::isfinite(v.offDeg[v.target])) {
            ways(v.target, both, sizeof(both));
            std::snprintf(part, sizeof(part), "-> %s (%.0f cm, %.0f deg off%s; %s)", t.name,
                          t.distance, v.offDeg[v.target], t.stuck ? ", stuck: pulled out" : "", both);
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
            ways(i, both, sizeof(both));
            std::snprintf(part, sizeof(part), " | %s: %s (%.0f cm, %.0f deg, over %.0f; %s)", t.name,
                          WhyName(w), t.distance, v.offDeg[i], ConeDegrees(t), both);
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
