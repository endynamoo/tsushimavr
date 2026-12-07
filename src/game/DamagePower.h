#pragma once

// Damage by power and body part (damage_power.txt, 2026-12-06): a real hit does the game's own
// melee damage, so it grows with Jin's sword upgrades, times how hard the swing was and where
// it landed. No game code here, so it is tested on its own (tests/damage_power_selftest.cpp);
// the game's side is DamagePowerGame.cpp, and RealHit uses it for the amount of each hit.
//
// [static, build v1053.9.1110.1020] The game's MeleeDamage is the hero's stat 0x77 (119). The
// hero's stats are floats at +0x43A8 + 4 * stat (RE-NOTES "Jin's Resolve"); the getter
// +0x8EB220(person, id) is `call +0x846CE0` (a check whose answer it drops) and then `movss
// xmm0, [rdi + rbx*4 + 0x43A8]`, so reading the float is what the getter does. The stat names'
// pointers at .data +0x17C57A0 name 0x76 MaximumHealth, 0x77 MeleeDamage and 0x78
// MeleeDamageScale. Every sword upgrade adds to MeleeDamage; the game's own light cut and Stone
// heavy each do it, and its Piercing Strike three times it (a reviewer's notes from another
// mod: facts, no code). It has not been read in the game yet: each hit logs it.
//
// How much (the owner's earlier tuning, Damage.h and docs/STATUS.md): real swings come more
// often than X, so a firm cut does kStrength (half) of the game's MeleeDamage. In our logs
// (bouts 13 to 38) the game's own X and Y hits did 63 to full-health enemies, and a firm real
// cut 25: about half. At 1.5 to 3 times that, the player found Jin far too strong.
//   - Power: the blade's speed where it met. A soft cut or poke does kSoft of it (never the
//     whole), a firm one all of it, a hard one kMost. Thrusts are slower than cuts (23 logged
//     thrusts: 486 cm/s in the middle, 730 at the 90th percentile), so they have their own scale.
//     Both hands on the hilt add kTwoHandGain; Jin's heavy swing (HeavySwing.h) at least
//     kHeavyLeast and up to kHeavyMost.
//   - Part: the height above his feet. The head (kHeadAbove and up) twice, the neck (from
//     kNeckAbove; the blade meets the neck and shoulders at 148 to 153 cm) kNeck, the legs
//     (below kLegsBelow) kLegs, the rest of the body once.
//   - Power times part is at most kCap.
// Without the game's number (other bytes in the getter, no Jin, not a sane value) the weapon's
// own amount is the base, as before. damage_by_hit.txt has to be on; this file is on without
// it, and `off` in it turns it off.

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace tsv::damagepower {

// --- The game's MeleeDamage ------------------------------------------------------------------
inline constexpr uint32_t kStatsAt = 0x43A8;
inline constexpr uint32_t kMeleeDamage = 0x77;
inline constexpr uint32_t kMeleeDamageScale = 0x78;
inline constexpr uint32_t kMeleeDamageAt = kStatsAt + 4 * kMeleeDamage;            // 0x4584
inline constexpr uint32_t kMeleeDamageScaleAt = kStatsAt + 4 * kMeleeDamageScale;  // 0x4588
// The stat getter, up to and with its read: `mov [rsp+8], rbx; push rdi; sub rsp, 0x20;
// movsxd rbx, edx; mov rdi, rcx; call +0x846CE0; movss xmm0, [rdi + rbx*4 + 0x43A8]`.
inline constexpr uint32_t kGetter = 0x8EB220;
inline constexpr uint8_t kGetterBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63, 0xDA, 0x48, 0x8B,
    0xF9, 0xE8, 0xAB, 0xBA, 0xF5, 0xFF, 0xF3, 0x0F, 0x10, 0x84, 0x9F, 0xA8, 0x43, 0x00, 0x00};
// A MeleeDamage outside this is not one.
inline constexpr float kMeleeLeast = 1.0f;
inline constexpr float kMeleeMost = 2000.0f;

inline bool SaneMelee(float v) { return std::isfinite(v) && v >= kMeleeLeast && v <= kMeleeMost; }

// --- Power -----------------------------------------------------------------------------------
// cm/s where the blade met: soft (and slower), firm (the whole) and hard (the most).
inline constexpr float kCutSoft = 1000.0f;
inline constexpr float kCutFirm = 2500.0f;
inline constexpr float kCutHard = 5000.0f;
inline constexpr float kThrustSoft = 300.0f;
inline constexpr float kThrustFirm = 600.0f;
inline constexpr float kThrustHard = 1000.0f;
inline constexpr float kSoft = 0.4f;          // of the base, for a soft cut or poke
inline constexpr float kMost = 1.5f;          // for a hard one
inline constexpr float kTwoHandGain = 1.15f;  // both hands on the hilt
inline constexpr float kTwoHandMost = 1.75f;
inline constexpr float kHeavyGain = 1.25f;    // Jin's heavy swing (HeavySwing.h)
inline constexpr float kHeavyLeast = 1.25f;
inline constexpr float kHeavyMost = 2.0f;

// --- Part ------------------------------------------------------------------------------------
inline constexpr float kLegsBelow = 85.0f;  // cm above his feet
inline constexpr float kNeckAbove = 145.0f;
inline constexpr float kHeadAbove = 160.0f;
inline constexpr float kLegs = 0.7f;
inline constexpr float kNeck = 1.6f;
inline constexpr float kHead = 2.0f;

// --- All -------------------------------------------------------------------------------------
inline constexpr float kStrength = 0.5f;  // of the game's MeleeDamage, for a firm body cut
inline constexpr float kCap = 3.0f;       // power times part at most

enum class Part { Legs, Body, Neck, Head };

inline const char* Name(Part part) {
    switch (part) {
        case Part::Legs: return "legs";
        case Part::Neck: return "neck";
        case Part::Head: return "head";
        default: return "body";
    }
}

inline Part PartAt(float height) {
    if (!std::isfinite(height)) {
        return Part::Body;
    }
    return height >= kHeadAbove   ? Part::Head
           : height >= kNeckAbove ? Part::Neck
           : height < kLegsBelow  ? Part::Legs
                                  : Part::Body;
}

// damage_power.txt. Its words may be on any line: "off", "strength 0.5", "soft 0.4",
// "most 1.5", "heavy 2", "head 2", "neck 1.6", "legs 0.7", "cap 3". A number out of its range
// is left at the default.
struct Config {
    bool on = true;
    float strength = kStrength;  // 0.05 to 3
    float soft = kSoft;          // 0 to 1
    float most = kMost;          // 1 to 3
    float heavy = kHeavyMost;    // 1 to 4
    float head = kHead;          // 1 to 5
    float neck = kNeck;          // 1 to 5
    float legs = kLegs;          // 0.1 to 1
    float cap = kCap;            // 1 to 6
};

inline bool operator==(const Config& a, const Config& b) {
    return a.on == b.on && a.strength == b.strength && a.soft == b.soft && a.most == b.most &&
           a.heavy == b.heavy && a.head == b.head && a.neck == b.neck && a.legs == b.legs &&
           a.cap == b.cap;
}

inline Config Parse(const std::string& text) {
    Config c;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "strength") {
            number(i + 1, 0.05f, 3.0f, &c.strength);
        } else if (w == "soft") {
            number(i + 1, 0.0f, 1.0f, &c.soft);
        } else if (w == "most") {
            number(i + 1, 1.0f, 3.0f, &c.most);
        } else if (w == "heavy") {
            number(i + 1, 1.0f, 4.0f, &c.heavy);
        } else if (w == "head") {
            number(i + 1, 1.0f, 5.0f, &c.head);
        } else if (w == "neck") {
            number(i + 1, 1.0f, 5.0f, &c.neck);
        } else if (w == "legs") {
            number(i + 1, 0.1f, 1.0f, &c.legs);
        } else if (w == "cap") {
            number(i + 1, 1.0f, 6.0f, &c.cap);
        }
    }
    return c;
}

// The swing as it met him.
struct Swing {
    float speed = 0.0f;   // cm/s of the blade where it met
    float height = 0.0f;  // cm above his feet
    bool thrust = false;
    bool heavy = false;     // Jin's heavy swing (never a thrust)
    bool twoHands = false;  // both hands held the hilt in the stroke
};

// kSoft at a soft speed and slower, rising to 1 at a firm one and kMost at a hard one.
inline float PowerOf(const Config& c, float speed, bool thrust) {
    const float soft = thrust ? kThrustSoft : kCutSoft;
    const float firm = thrust ? kThrustFirm : kCutFirm;
    const float hard = thrust ? kThrustHard : kCutHard;
    if (!std::isfinite(speed) || speed <= soft) {
        return c.soft;
    }
    if (speed <= firm) {
        return c.soft + (1.0f - c.soft) * (speed - soft) / (firm - soft);
    }
    if (speed >= hard) {
        return c.most;
    }
    return 1.0f + (c.most - 1.0f) * (speed - firm) / (hard - firm);
}

// The power with the hands and the heavy swing: a heavy one is at least kHeavyLeast and at
// most `heavy`; two hands lift it a little, to kTwoHandMost at most (never lower).
inline float Power(const Config& c, const Swing& s) {
    float p = PowerOf(c, s.speed, s.thrust);
    if (s.heavy && !s.thrust) {
        p = std::fmin(std::fmax(p * kHeavyGain, kHeavyLeast), std::fmax(c.heavy, kHeavyLeast));
    } else if (s.twoHands) {
        p = std::fmax(p, std::fmin(p * kTwoHandGain, kTwoHandMost));
    }
    return p;
}

inline float PartScale(const Config& c, Part part) {
    switch (part) {
        case Part::Legs: return c.legs;
        case Part::Neck: return c.neck;
        case Part::Head: return c.head;
        default: return 1.0f;
    }
}

struct Result {
    bool melee = false;  // the base is the game's MeleeDamage (else the weapon's amount)
    float base = 0.0f;   // what a firm body cut does
    float power = 0.0f;
    Part part = Part::Body;
    float partScale = 1.0f;
    float factor = 0.0f;  // power times part, capped
    bool capped = false;
    float amount = 1.0f;  // at least 1, so that a hit always counts
};

// `melee`: the game's MeleeDamage, or not a number. `weapon`: the weapon's own amount (25 for
// the katana), the base without the game's number.
inline Result Compute(const Config& c, float melee, float weapon, const Swing& s) {
    Result r;
    r.melee = SaneMelee(melee);
    r.base = r.melee ? melee * c.strength
                     : (std::isfinite(weapon) && weapon > 0.0f ? weapon : 1.0f);
    r.power = Power(c, s);
    r.part = PartAt(s.height);
    r.partScale = PartScale(c, r.part);
    const float factor = r.power * r.partScale;
    r.capped = !(factor <= c.cap);
    r.factor = r.capped ? c.cap : factor;
    const float out = r.base * r.factor;
    r.amount = std::isfinite(out) && out >= 1.0f ? out : 1.0f;
    return r;
}

// "power 1.21 (cut 3100 cm/s, both hands), neck at 150 cm x1.60: 1.94 of 31.5 (0.50 of the
// game's MeleeDamage 63.0) = 61.0", for the log.
inline int Describe(const Config& c, const Swing& s, const Result& r, float melee, char* out,
                    size_t size) {
    char base[96];
    if (r.melee) {
        std::snprintf(base, sizeof(base), "%.2f of the game's MeleeDamage %.1f", c.strength, melee);
    } else {
        std::snprintf(base, sizeof(base), "the weapon's own; the game's MeleeDamage %.1f is not known",
                      melee);
    }
    return std::snprintf(out, size, "power %.2f (%s %.0f cm/s%s%s), %s at %.0f cm x%.2f: %.2f%s of "
                         "%.1f (%s) = %.1f",
                         r.power, s.thrust ? "thrust" : "cut", s.speed,
                         s.heavy && !s.thrust ? ", heavy" : "", s.twoHands ? ", both hands" : "",
                         Name(r.part), s.height, r.partScale, r.factor, r.capped ? " (capped)" : "",
                         r.base, base, r.amount);
}

}  // namespace tsv::damagepower
