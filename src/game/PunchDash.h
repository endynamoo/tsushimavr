#pragma once

// The punch dash (hand_to_hand.txt `dash`, `dash_reach`, `dash_speed`, `dash_cone`, `dash_chain`).
// The owner, 2026-12-11: "The punches are too weak right now. That magnetic effect, we need to
// strengthen it by like 300% so we could just punch and dash towards people. To replicate
// something similar to Mushin, but it's punches. And it's in real time."
//
// A punch whose peak reaches `speed`, aimed at an enemy (within `cone` degrees either side of the
// gaze, or of the fist's own way across the ground) who stands between kNear and `reach` away,
// dashes Jin to him: Mushin's own dash (OwnDash.h: Jin alone pulled to him at up to 22 m/s, in
// real time, no game move), and the punch lands as he arrives (RealHit.cpp PunchDashStep: the
// fist's own hit, its damage by the punch's peak and the hand's closure as any punch, a full
// fist's stagger, knock-down and launch kept). A landed dash punch opens the chain: the next
// punch within `chain` seconds dashes to ANOTHER enemy in the cone if there is one.
//
// Never while the arm sprint drives his steps, in a game's move or pair (a finisher, a grab),
// while another dash runs (Mushin, the challenge, Hachiman's Fury, Kage-Kubi), off his feet, or
// with nobody in the cone. Nearer than kNear the punch itself (and the magnet, PunchAssist.h,
// three times its old volume since this) reaches him.
//
// No game or Windows code here, so it can be tested on its own (punch_dash_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::punchdash {

inline constexpr float kNear = 120.0f;          // cm on the ground: nearer, the fist reaches him
inline constexpr float kReachDefault = 500.0f;  // cm ("dash_reach 5")
inline constexpr float kSpeedDefault = 300.0f;  // cm/s: the slowest punch peak that dashes
inline constexpr float kConeDefault = 40.0f;    // degrees either side
inline constexpr float kChainDefault = 1.5f;    // s after a landed dash punch
inline constexpr float kWayLeast = 150.0f;      // cm/s across the ground: the fist's way counts

struct Settings {
    bool on = true;
    float reach = kReachDefault;
    float speed = kSpeedDefault;
    float cone = kConeDefault;
    float chain = kChainDefault;
};

struct Foe {
    uint64_t who = 0;
    float at[3] = {};  // his feet (cm, the world)
};

// Why a punch does not dash (or None: it does).
enum class No : uint8_t {
    None,
    Off,         // hand_to_hand.txt `dash off`
    Slow,        // its peak is under `speed`
    Landed,      // this punch already hit someone
    Tried,       // this punch already asked (one dash a punch)
    ArmSprint,   // the arm sprint drives his steps
    GameMove,    // a game's move or pair has Jin (a finisher, a grab, a counter)
    Dashing,     // a dash runs already (this one, Mushin's, the challenge's, Kage-Kubi's)
    NotOnFoot,   // on a horse, climbing, swimming
    NoTarget,    // nobody in the cone within reach (or all within kNear)
};

inline const char* Name(No no) {
    switch (no) {
        case No::None: return "it dashes";
        case No::Off: return "dash off";
        case No::Slow: return "slower than dash_speed";
        case No::Landed: return "the punch already landed";
        case No::Tried: return "this punch already asked";
        case No::ArmSprint: return "the arm sprint drives his steps";
        case No::GameMove: return "a game's move or pair has Jin";
        case No::Dashing: return "a dash runs already";
        case No::NotOnFoot: return "Jin is not on his feet";
        case No::NoTarget: return "nobody in the cone within dash_reach";
    }
    return "?";
}

// What the punch's state allows, before a target is looked for.
struct Gate {
    bool on = true;
    float peak = 0.0f;
    float speed = kSpeedDefault;
    bool landed = false;
    bool tried = false;
    bool armSprint = false;
    bool gameMove = false;
    bool dashing = false;
    bool onFoot = true;
};
inline No Check(const Gate& g) {
    if (!g.on) return No::Off;
    if (g.armSprint) return No::ArmSprint;
    if (g.tried) return No::Tried;
    if (g.landed) return No::Landed;
    if (!(g.peak >= g.speed)) return No::Slow;
    if (g.gameMove) return No::GameMove;
    if (g.dashing) return No::Dashing;
    if (!g.onFoot) return No::NotOnFoot;
    return No::None;
}

// Degrees between the flat way to `to` from `from` and the heading `way` (radians), or 180 when
// either is unknown.
inline float OffHeading(const float from[3], const float to[3], float way) {
    const float dx = to[0] - from[0], dy = to[1] - from[1];
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1.0f) || !std::isfinite(way)) return 180.0f;
    const float c = (dx * std::cos(way) + dy * std::sin(way)) / len;
    return std::acos(c < -1.0f ? -1.0f : (c > 1.0f ? 1.0f : c)) * 57.29578f;
}

struct Pick {
    int index = -1;
    float gap = 0.0f;     // cm on the ground
    float off = 180.0f;   // degrees from the nearer of the gaze and the fist's way
    bool byGaze = false;  // the gaze's cone took him (else the fist's way)
};

// The enemy the punch dashes to: within `reach` and beyond kNear on the ground, within `cone`
// of the gaze (`gazeKnown`, `gaze` radians) or of the fist's flat way (`fistWay`, cm/s, used
// when it moves kWayLeast or more across the ground). The best is the one nearest the aim,
// then the nearest. `avoid` (the chain's last target): another one is taken if there is one.
inline Pick Choose(const Settings& s, const float jin[3], bool gazeKnown, float gaze,
                   const float fistWay[3], const Foe* foes, int n, uint64_t avoid = 0) {
    Pick best, fallback;
    if (!foes || n <= 0) return best;
    const float flat = fistWay ? std::sqrt(fistWay[0] * fistWay[0] + fistWay[1] * fistWay[1]) : 0.0f;
    const bool wayKnown = std::isfinite(flat) && flat >= kWayLeast;
    const float way = wayKnown ? std::atan2(fistWay[1], fistWay[0]) : 0.0f;
    const auto better = [](const Pick& a, float off, float gap) {
        if (a.index < 0) return true;
        // Nearest the aim first (within 10 degrees the nearer one).
        if (std::fabs(off - a.off) > 10.0f) return off < a.off;
        return gap < a.gap;
    };
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who) continue;
        const float dx = foes[i].at[0] - jin[0], dy = foes[i].at[1] - jin[1];
        const float gap = std::sqrt(dx * dx + dy * dy);
        if (!std::isfinite(gap) || gap < kNear || gap > s.reach) continue;
        const float byGaze = gazeKnown ? OffHeading(jin, foes[i].at, gaze) : 180.0f;
        const float byWay = wayKnown ? OffHeading(jin, foes[i].at, way) : 180.0f;
        const float off = std::fmin(byGaze, byWay);
        if (!(off <= s.cone)) continue;
        Pick& into = foes[i].who == avoid ? fallback : best;
        if (better(into, off, gap)) {
            into.index = i;
            into.gap = gap;
            into.off = off;
            into.byGaze = byGaze <= byWay;
        }
    }
    return best.index >= 0 ? best : fallback;
}

// The chain: open for `chain` seconds after a landed dash punch.
class Chain {
public:
    void Landed(uint64_t who, uint64_t nowMs) {
        last_ = who;
        at_ = nowMs;
        ++links_;
    }
    void Missed() { links_ = 0; last_ = 0; at_ = 0; }
    bool Open(uint64_t nowMs, float chainS) const {
        return at_ != 0 && nowMs >= at_ && static_cast<float>(nowMs - at_) <= chainS * 1000.0f;
    }
    // The last target while the chain is open (the next dash prefers another), else 0. A closed
    // chain starts again from nothing.
    uint64_t Avoid(uint64_t nowMs, float chainS) {
        if (!Open(nowMs, chainS)) {
            links_ = 0;
            return 0;
        }
        return last_;
    }
    int links() const { return links_; }

private:
    uint64_t last_ = 0;
    uint64_t at_ = 0;
    int links_ = 0;
};

// A dash punch's hit velocity: toward him (`to` minus `from`, flat and up as given) at `peak`.
inline void Toward(const float from[3], const float to[3], float peak, float out[3]) {
    float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (int k = 0; k < 3; ++k) out[k] = len > 1e-3f && std::isfinite(len) ? d[k] / len * peak : 0.0f;
}

}  // namespace tsv::punchdash
