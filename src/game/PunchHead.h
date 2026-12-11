#pragma once

// Where a PUNCH met him: his head or not, by his own neck joint when it can be read (the live
// test of 2026-12-10, 14:10 to 14:12: the owner aimed at heads, and the punches met at 129 to
// 155 cm "to the body" on normal enemies; only one at 172 cm counted. The fixed 160 cm line of
// Damage.h PartAt is too high for a fist, and for shorter men).
//
// The rule (Decide), for punches only (the blade keeps Damage.h's and DamagePower.h's lines):
//   1. His neck joint known (DismemberGame.h NeckPoint: the joint of his rig named as Jin's neck,
//      the backstab's): the head if the fist met within `reach` cm of it (18), or above it and
//      within kOverFlat cm of it on the flat (a fist on the top or back of the skull).
//   2. Else: the head from `head_at` cm over his feet (140).
//   Below the head, the legs and the body are Damage.h's (kLegsBelow).
// The hit pipeline takes a height (HandWeapon.h StrikeAmount, HeadKnock.h, HeadLaunch.h all use
// Damage.h PartAt), so the part decided here is handed on as a height in that part
// (PipelineHeight): one rule, and the rest of the pipeline unchanged.
//
// hand_to_hand.txt (Unarmed.h Parse): `head_at <cm>` (100 to 200; 140), `head_reach <cm>` (5 to
// 40; 18), `head_joint on|off` (on: the neck joint first). No game or Windows code here
// (punch_head_selftest).

#include <cmath>

#include "game/Damage.h"

namespace tsv::punchhead {

inline constexpr float kAtDefault = 140.0f;     // cm over his feet, without his joint
inline constexpr float kReachDefault = 18.0f;   // cm from his neck joint
inline constexpr float kOverFlat = 25.0f;       // cm on the flat, a fist above his neck joint

struct Settings {
    bool joint = true;
    float at = kAtDefault;
    float reach = kReachDefault;
};

enum class Rule { Joint, Height };

struct Where {
    damage::Part part = damage::Part::Body;
    Rule rule = Rule::Height;
    float distance = NAN;  // cm from his neck joint (Rule::Joint)
};

// `height`: where the fist met him over his feet (cm; NaN unknown). `at`: that place (world);
// `neck`: his neck joint (world), `neckKnown` if it was read.
inline Where Decide(const Settings& s, float height, const float at[3], const float neck[3],
                    bool neckKnown) {
    Where w;
    const bool legs = std::isfinite(height) && height < damage::kLegsBelow;
    if (s.joint && neckKnown && std::isfinite(at[0] + at[1] + at[2]) &&
        std::isfinite(neck[0] + neck[1] + neck[2])) {
        const float dx = at[0] - neck[0], dy = at[1] - neck[1], dz = at[2] - neck[2];
        w.rule = Rule::Joint;
        w.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const bool over = dz >= 0.0f && std::sqrt(dx * dx + dy * dy) <= kOverFlat;
        w.part = w.distance <= s.reach || over ? damage::Part::Head
                 : legs                        ? damage::Part::Legs
                                               : damage::Part::Body;
        return w;
    }
    w.rule = Rule::Height;
    w.part = std::isfinite(height) && height >= s.at ? damage::Part::Head
             : legs                                  ? damage::Part::Legs
                                                     : damage::Part::Body;
    return w;
}

// A height that Damage.h PartAt reads as `part`, for the rest of the hit pipeline: the real
// height if it already reads so, else the nearest one that does.
inline float PipelineHeight(damage::Part part, float height) {
    if (std::isfinite(height) && damage::PartAt(height) == part) {
        return height;
    }
    switch (part) {
        case damage::Part::Head: return damage::kHeadAbove;
        case damage::Part::Legs: return damage::kLegsBelow - 1.0f;
        case damage::Part::Body: break;
    }
    return 0.5f * (damage::kLegsBelow + damage::kHeadAbove);
}

}  // namespace tsv::punchhead
