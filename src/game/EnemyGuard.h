#pragma once

// What stops a swing of the player's blade: a shield, or the target's own weapon. No game
// code here, so it can be tested on its own (block_selftest).
//
// A weapon guards by the player's own rule, the other way round: it is near the blade, and
// not more than 45 degrees from a right angle to the swing. The difficulty does not matter.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/BladeBlock.h"
#include "game/WeaponTypes.h"

namespace tsv::enemyguard {

inline constexpr float kNear = 25.0f;  // cm between the blade and the weapon
inline constexpr float kStep = 5.0f;   // cm past something that does not guard
inline constexpr int kMostThings = 4;  // that a ray looks past or at
inline constexpr float kLongest = 400.0f;  // cm: a longer weapon is not read right
inline constexpr float kShortest = 30.0f;
// A pole held in the middle (spear, halberd) guards only near the hands: its place is
// there, and its ends reach far past them. Longer than kPole, only this far from it counts.
inline constexpr float kPole = 150.0f;
inline constexpr float kHands = 80.0f;

// The game's types of carried things: one table (WeaponTypes.h).
inline bool IsShield(int32_t type) {
    return weapontypes::IsShield(type);  // round, tall, buckler
}

// Long enough to guard with: swords, poles, heavy ones, the grenadier's dagger, the torch. Not
// bows, or what is thrown.
inline bool IsWeapon(int32_t type) { return weapontypes::Guards(type); }

// The two ends of a weapon, from its matrix (rows X, Y, Z and the place) and the ends of its
// box along Z (cm). False if they cannot be right.
inline bool Ends(const float matrix[16], float low, float high, float a[3], float b[3]) {
    const float size = std::sqrt(matrix[8] * matrix[8] + matrix[9] * matrix[9] +
                                 matrix[10] * matrix[10]);
    const float length = high - low;
    if (!(size > 0.5f && size < 2.0f) || !(length >= kShortest && length <= kLongest) ||
        !std::isfinite(matrix[12] + matrix[13] + matrix[14])) {
        return false;
    }
    if (length > kPole) {
        low = std::fmax(low, -kHands);
        high = std::fmin(high, kHands);
        if (!(high - low >= kShortest)) {
            return false;
        }
    }
    for (int k = 0; k < 3; ++k) {
        a[k] = matrix[12 + k] + matrix[8 + k] * low;
        b[k] = matrix[12 + k] + matrix[8 + k] * high;
    }
    return true;
}

// Whether the weapon from `a` to `b` is in the way of a blade that goes from `hilt` to `at`,
// where it would hit, and moves by `move` there. `out` is set either way, for the log: its
// `off` is how far the weapon is from a right angle to the swing.
inline bool Guards(const float a[3], const float b[3], const float hilt[3], const float at[3],
                   const float move[3], blade::Crossing* out) {
    *out = blade::Cross(a, b, hilt, at);
    out->off = blade::OffMove(move, a, b);
    return out->distance <= kNear && out->off <= blade::kBlock;
}

// Where to look on from `at`, on the way from `from` to `to`. False if that is past `to`.
inline bool Next(const float from[3], const float to[3], const float at[3], float out[3]) {
    float size = 0.0f, gone = 0.0f;
    for (int k = 0; k < 3; ++k) {
        size += (to[k] - from[k]) * (to[k] - from[k]);
        gone += (at[k] - from[k]) * (to[k] - from[k]);
    }
    size = std::sqrt(size);
    if (!(size > 0.001f) || !std::isfinite(size + gone)) {
        return false;
    }
    const float next = std::fmax(0.0f, gone / size) + kStep;
    if (next >= size) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = from[k] + (to[k] - from[k]) / size * next;
    }
    return true;
}

// A guard stops only what comes from in front of him. The first row of a person's matrix
// (+0x150) is where he faces: in 4,762 recorded moments of a fight (2026-12-02) it pointed
// within 30 degrees of Jin 76% of the time, and within 90 degrees 90%. Seen from above,
// `from` (the blade's hilt) must be within kFront of it, around `place` (his +0x180).
// Unreadable: in front, as before.
inline constexpr float kFront = 100.0f;  // degrees either side

inline bool FromFront(const float forward[3], const float place[3], const float from[3],
                      float most = kFront) {
    const float fx = forward[0], fy = forward[1];
    const float dx = from[0] - place[0], dy = from[1] - place[1];
    const float f = std::sqrt(fx * fx + fy * fy), d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(f + d) || !(f > 0.1f) || !(d > 1.0f)) {
        return true;
    }
    const float cosine = (fx * dx + fy * dy) / (f * d);
    return cosine >= std::cos(most * 3.14159265f / 180.0f);
}

// --- enemy_guards.txt's words (2026-12-15) ---------------------------------------------------
//
// The owner, 2026-12-15 (headset): "I can hit enemies too easily". The log: every one of 25
// swings that met an enemy landed; enemy_guards.txt was absent (his weapon and shield stopped
// nothing), and the guard cut (no_guard_cut.txt absent) cut through them anyway. Now the mod
// ships enemy_guards.txt, and the guard cut asks a firm swing: a swing of `cut` power or more
// (DamagePower.h: x1 is a cut at 2500 cm/s of the blade, two hands and the heavy swing lift it)
// cuts through his weapon or shield; a softer one is stopped (sparks, recoil, no damage, and
// with guard_break.txt it wears his guard down). `cut 0`: every swing cuts through, as before.
// Mushin's focus always cuts through (Mushin.h DecideGuard); no_guard_cut.txt: none does.
// Reverted 2026-12-15 (the owner: "guarding unrealistically, between two states"): 0, every
// swing cuts through a guard as before; a `cut` word still asks a firm one.
inline constexpr float kCutDefault = 0.0f;
inline constexpr float kCutMost = 3.0f;

// The guard rework (`ai`, 2026-12-15; docs/ENEMY-DEFEND.md "The guard rework"): his guard is the
// game's. A swing is stopped only while his guard window is up (the game's guard animation) and
// the blade meets his weapon or shield; never by his weapon outside a guard, and the mod forces
// no pose on him. With `ai` and no `cut` word, a firm swing (x1) cuts through his raised guard.
inline constexpr float kAiCutDefault = 1.0f;
// A guard window seen open is still up this long after (ms): a frame or two of a closed tag
// does not flip the decision (the flicker of 2026-12-15).
inline constexpr uint64_t kAiHoldMs = 400;

struct Settings {
    float cut = kCutDefault;  // the power that cuts through a guard; 0: any swing
    bool ai = false;          // the rework: only his raised guard stops the blade
    bool operator==(const Settings& o) const { return cut == o.cut && ai == o.ai; }
};

// Whether his guard is up for the rework: his window open now (1), or seen open within
// kAiHoldMs (`sinceOpenMs`, ~0 if never). -1 (not known) or a window closed longer: down.
inline bool AiUp(int window, uint64_t sinceOpenMs) {
    if (window == 1) {
        return true;
    }
    return window >= 0 && sinceOpenMs <= kAiHoldMs;
}

// What the rework does with a swing that reaches him. `mayGuard`: he can guard at all (not an
// animal, not down, not in slow motion, his guard not broken). `met`: the blade meets his weapon
// or shield from in front (the collision rays). `up`: AiUp. `cutsThrough`: the guard cut's say
// for this swing (Mushin.h DecideGuard with its power and `cut`).
enum class AiVerdict { Lands, GuardDown, Stopped, CutThrough };
inline AiVerdict DecideAi(bool mayGuard, bool met, bool up, bool cutsThrough) {
    if (!mayGuard || !met) {
        return AiVerdict::Lands;
    }
    if (!up) {
        return AiVerdict::GuardDown;
    }
    return cutsThrough ? AiVerdict::CutThrough : AiVerdict::Stopped;
}
inline const char* AiName(AiVerdict v) {
    switch (v) {
        case AiVerdict::Lands: return "it lands";
        case AiVerdict::GuardDown: return "his guard is down: it lands";
        case AiVerdict::Stopped: return "his raised guard stops it";
        case AiVerdict::CutThrough: return "it cuts through his raised guard";
    }
    return "?";
}

// Words on any line: "cut <power>" (0 to 3), "ai" (the rework). Anything else is left alone (the
// file's presence is the switch, SwitchOn).
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string words[16];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 16; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == '=') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    bool cutGiven = false;
    for (int i = 0; i < count; ++i) {
        if (words[i] == "ai") {
            s.ai = true;
        }
        if (words[i] != "cut" || i + 1 >= count) continue;
        char* end = nullptr;
        const float v = std::strtof(words[i + 1].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= 0.0f && v <= kCutMost) {
            s.cut = v;
            cutGiven = true;
        }
    }
    if (s.ai && !cutGiven) {
        s.cut = kAiCutDefault;
    }
    return s;
}

}  // namespace tsv::enemyguard
