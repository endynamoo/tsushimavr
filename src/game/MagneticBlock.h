#pragma once

// Magnetic blocks (physical_blocks.txt's words; the owner 2026-12-16, in the headset: "The
// blocking should feel a little more connected and magnetic. Right now it feels like I'm trying
// to block and sometimes I get a reaction, or a good block, or a hit, when they should really
// come to collide and get that visual feedback that the force is pushing your own hand. And the
// sparks."). No game code here, so it can be tested on its own (magnetic_block_selftest).
//
// The session before it (2026-12-16 08:37 to 09:48, the logs' "block: an attack by" lines): 27
// strikes met the mod's guard check; 5 were parried, 21 hit Jin. 16 of those hits had the blade
// near the attack's path but held or moved slowly (5.7 to 58.5 cm apart): parries only
// (ParriesOnly.h) let them through, while a parry 56 cm away counted. So the same guard gave a
// parry, a hit or nothing, by speed alone, and nothing on screen showed the blades meet.
//
// The rules here:
// - The capture: the player's blade within `radius` cm of the attacking weapon (the segments'
//   nearest places), and roughly across it (no more than kAcross degrees from a right angle to
//   the attack's way), while its attack is live. A held or slow guard captures further out (up
//   to kHeldScale times the radius): the guard is set, the attack comes to it.
// - Captured, the blades MEET: the drawn blade (only what is shown, never the controller) is
//   pulled to the contact over a few frames (Pull), and a guard held in the path blocks (`hold`):
//   a block, with its push and a little damage through (`chip`). Parries stay as they were, by
//   the swing's speed and timing (BladeBlock.h ClassifySwing, Against).
// - The push (PushCm): the drawn hand and blade go back along the attack by its weight and the
//   grade (`push` cm for a sword's block; heavier for brutes, less for a perfect parry), within
//   half and one and a half times it, and spring back in kPushSettle s.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/BladeBlock.h"

namespace tsv::magblock {

inline constexpr float kRadius = 25.0f;        // cm: magnet_radius
inline constexpr float kStrength = 1.0f;       // magnet_strength: the share of the gap closed
inline constexpr float kPush = 8.0f;           // cm: push_cm, a sword's block
inline constexpr float kChip = 4.0f;           // % of Jin's most health through a held block
inline constexpr float kAcross = 55.0f;        // degrees from a right angle, at most
inline constexpr float kHeldScale = 1.4f;      // a still guard's capture, times the radius
inline constexpr float kPushSettle = 0.15f;    // s until the push is nearly back (Recoil.h)
inline constexpr float kPushTurn = 20.0f * 0.01745329f;  // rad: the blade's turn with it, at most
inline constexpr float kPullIn = 0.035f;       // s: the pull's ease toward the contact
inline constexpr float kPullOut = 0.08f;       // s: and back to the player's hand
inline constexpr float kTouchGap = 1.5f;       // cm left between the blades' middle lines
inline constexpr float kMostRadius = 60.0f;    // cm: magnet_radius at most (BladeBlock.h kNear)
inline constexpr float kMostPush = 20.0f;      // cm: push_cm at most
inline constexpr float kMostChip = 25.0f;      // %: chip at most

struct Settings {
    float radius = kRadius;
    float strength = kStrength;
    float push = kPush;
    bool hold = true;  // hold_blocks
    float chip = kChip;
    bool operator==(const Settings& o) const {
        return radius == o.radius && strength == o.strength && push == o.push && hold == o.hold &&
               chip == o.chip;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

inline float Within(float value, float least, float most, float fallback) {
    return std::isfinite(value) ? std::fmin(most, std::fmax(least, value)) : fallback;
}

// physical_blocks.txt's words: "magnet_radius 25", "magnet_strength 1", "push_cm 8",
// "hold_blocks on" (or off, yes, no, 1, 0), "chip 4". Any order, any case; other words (guard,
// parries_only) are ParriesOnly.h's. A number that is not one keeps the default.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string words[2];
    int have = 0;
    std::string word;
    auto value = [](const std::string& w, float* out) {
        if (w.empty()) return false;
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) return false;
        *out = v;
        return true;
    };
    auto take = [&]() {
        if (word.empty()) return;
        if (have == 2) {
            words[0] = words[1];
            have = 1;
        }
        words[have++] = word;
        word.clear();
        if (have < 2) return;
        const std::string& name = words[0];
        const std::string& arg = words[1];
        float v = 0.0f;
        bool used = true;
        if (name == "magnet_radius" && value(arg, &v)) {
            s.radius = Within(v, 0.0f, kMostRadius, kRadius);
        } else if (name == "magnet_strength" && value(arg, &v)) {
            s.strength = Within(v, 0.0f, 1.0f, kStrength);
        } else if (name == "push_cm" && value(arg, &v)) {
            s.push = Within(v, 0.0f, kMostPush, kPush);
        } else if (name == "chip" && value(arg, &v)) {
            s.chip = Within(v, 0.0f, kMostChip, kChip);
        } else if (name == "hold_blocks" && (arg == "on" || arg == "yes" || arg == "1")) {
            s.hold = true;
        } else if (name == "hold_blocks" && (arg == "off" || arg == "no" || arg == "0")) {
            s.hold = false;
        } else {
            used = false;
        }
        if (used) have = 0;  // the pair is taken: its value is no name
    };
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '_' || c == '.' || c == '-' || c == '+') {
            word += static_cast<char>(std::tolower(u));
        } else {
            take();
        }
    }
    take();
    return s;
}

// For the log: "magnet 25 cm (held 35), strength 1.00, push 8 cm, hold_blocks on, chip 4%".
inline std::string Text(const Settings& s) {
    char line[160];
    std::snprintf(line, sizeof(line),
                  "magnet %.0f cm (a held guard %.0f), strength %.2f, push %.0f cm, hold_blocks %s, chip %.1f%%",
                  s.radius, s.radius * kHeldScale, s.strength, s.push, s.hold ? "on" : "off", s.chip);
    return line;
}

// How far out the blade captures an attack (cm): the radius for a swing at the soft parry's speed
// (`soft`, cm/s) or faster, up to kHeldScale times it for a guard held still (below
// blade::kMoving), in a straight line between.
inline float CaptureRadius(float radius, float swing, float soft) {
    if (!(radius > 0.0f) || !std::isfinite(radius)) return 0.0f;
    if (!(soft > blade::kMoving) || !std::isfinite(soft)) soft = blade::kSoftSwing;
    const float s = std::isfinite(swing) ? std::fmax(0.0f, swing) : 0.0f;
    const float still = std::fmin(1.0f, std::fmax(0.0f, (soft - s) / (soft - blade::kMoving)));
    return radius * (1.0f + (kHeldScale - 1.0f) * still);
}

enum class Why : uint8_t { Captured, Far, Along, NoBlade, Off };

inline const char* WhyName(Why why) {
    return why == Why::Captured ? "captured"
           : why == Why::Far    ? "too far from its path"
           : why == Why::Along  ? "not across it"
           : why == Why::NoBlade ? "no crossing"
                                 : "the magnet is off";
}

struct Capture {
    Why why = Why::Off;
    float radius = 0.0f;  // cm, CaptureRadius
    bool met() const { return why == Why::Captured; }
};

// The capture test: `distance` cm between the blade's segment and the attack's (BladeBlock.h
// Cross), `off` degrees from a right angle to the attack's way, `swing` cm/s of the blade.
inline Capture Captures(float distance, float off, float swing, float radius, float soft) {
    Capture c;
    c.radius = CaptureRadius(radius, swing, soft);
    if (!(c.radius > 0.0f)) {
        c.why = Why::Off;
    } else if (!(distance >= 0.0f) || !(distance < 1.0e8f)) {
        c.why = Why::NoBlade;
    } else if (distance > c.radius) {
        c.why = Why::Far;
    } else if (!(off >= 0.0f && off <= kAcross)) {
        c.why = Why::Along;
    } else {
        c.why = Why::Captured;
    }
    return c;
}

// What a grade at the hit becomes (BlockHit.cpp Meets), with parries only (ParriesOnly.h) on:
// a parry stays; a block, or nothing, is a block when the blade captured the attack and held
// guards block (`hold`); else nothing. Without parries only, the grade is kept (and a capture
// makes nothing a block).
inline blade::Guard AtTheHit(blade::Guard graded, bool parriesOnly, bool hold, const Capture& c) {
    if (graded == blade::Guard::Soft || graded == blade::Guard::Perfect) return graded;
    if (c.met() && (hold || !parriesOnly)) return blade::Guard::Block;
    if (parriesOnly) return blade::Guard::None;
    return graded;
}

// Where the drawn blade is pulled (cm, in the world): toward the attack's blade along `gap` (from
// the player's blade's nearest place to the attack's), all of it but kTouchGap, times `strength`,
// and never more than `most` cm.
inline void PullToward(const float gap[3], float strength, float most, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    const float size = std::sqrt(gap[0] * gap[0] + gap[1] * gap[1] + gap[2] * gap[2]);
    if (!std::isfinite(size) || !(size > kTouchGap) || !(strength > 0.0f) || !(most > 0.0f)) return;
    const float want = std::fmin(most, (size - kTouchGap) * std::fmin(1.0f, strength));
    for (int k = 0; k < 3; ++k) out[k] = gap[k] / size * want;
}

// The pull on the drawn blade: eased toward its target over a few frames (kPullIn), and back when
// there is none (kPullOut). Only what is shown.
class Pull {
public:
    // `target` (cm, in the world) or null for none; `most` cm at the most. The pull now in `out`.
    void Update(float dt, const float* target, float most, float out[3]) {
        if (!(dt >= 0.0f && dt <= 0.1f)) {
            *this = Pull();  // a gap: a menu or a load
        } else {
            const float a = 1.0f - std::exp(-dt / (target ? kPullIn : kPullOut));
            for (int k = 0; k < 3; ++k) {
                const float goal = target && std::isfinite(target[k]) ? target[k] : 0.0f;
                at_[k] += (goal - at_[k]) * a;
            }
            const float size = Size();
            if (size > most && most >= 0.0f) {
                for (float& v : at_) v *= most / size;
            }
            if (!target && Size() < 0.05f) *this = Pull();
        }
        for (int k = 0; k < 3; ++k) out[k] = at_[k];
    }
    float Size() const { return std::sqrt(at_[0] * at_[0] + at_[1] * at_[1] + at_[2] * at_[2]); }

private:
    float at_[3] = {};
};

// The push on the drawn hand and blade (cm), along the attack: `push` for a sword's block, by the
// attack's weight (`mass`, Recoil.h Mass: a sword 1, a pole 1.25, a shield 1.35, heavy 1.7) and
// the grade (a soft parry 0.75, a perfect one 0.5), within half and one and a half times `push`.
// 0 for no guard or no push.
inline float GradeShare(blade::Guard guard) {
    return guard == blade::Guard::Block     ? 1.0f
           : guard == blade::Guard::Soft    ? 0.75f
           : guard == blade::Guard::Perfect ? 0.5f
                                            : 0.0f;
}
inline float PushCm(float push, blade::Guard guard, float mass) {
    if (!(push > 0.0f) || !std::isfinite(push) || guard == blade::Guard::None) return 0.0f;
    const float m = std::isfinite(mass) && mass > 0.0f ? mass : 1.0f;
    return std::fmin(1.5f * push, std::fmax(0.5f * push, push * m * GradeShare(guard)));
}

// The damage a held block lets through (health): `chip` % of Jin's most health, by the attack's
// weight, and never his last point of health. 0 for a parry, or nothing to take.
inline float ChipDamage(float chip, float mass, float most, float health) {
    if (!(chip > 0.0f) || !(most > 0.0f) || !(health > 1.0f) || !std::isfinite(chip + most + health)) {
        return 0.0f;
    }
    const float m = std::isfinite(mass) && mass > 0.0f ? mass : 1.0f;
    return std::fmin(health - 1.0f, most * chip / 100.0f * m);
}

// Every 10 s: the attacks that came to the guard, and what became of them.
struct Counts {
    unsigned attacks = 0;
    unsigned blocks = 0;
    unsigned soft = 0;
    unsigned perfect = 0;
    unsigned through = 0;
    unsigned toGame = 0;    // LB went to the game's own guard for it
    unsigned captured = 0;  // blocks that only the magnet made (held guards in the path)
    unsigned pulls = 0;     // times the drawn blade was pulled to an attack
    float mostPull = 0.0f;  // cm
    float mostPush = 0.0f;  // cm
    float chip = 0.0f;      // health through held blocks
    void Add(blade::Guard g) {
        ++attacks;
        if (g == blade::Guard::Block) ++blocks;
        else if (g == blade::Guard::Soft) ++soft;
        else if (g == blade::Guard::Perfect) ++perfect;
        else ++through;
    }
    unsigned Met() const { return blocks + soft + perfect; }
    bool Any() const { return attacks > 0 || pulls > 0 || toGame > 0; }
};

inline std::string CountsText(const Counts& c) {
    char line[320];
    std::snprintf(line, sizeof(line),
                  "%u attack(s) on the guard: %u met (%u blocked, %u of them by the magnet; %u parried, "
                  "%u perfect), %u through; %u to the game's guard; pulled %u time(s), up to %.1f cm; "
                  "pushed up to %.1f cm; chip %.1f health",
                  c.attacks, c.Met(), c.blocks, c.captured, c.soft + c.perfect, c.perfect, c.through,
                  c.toGame, c.pulls, c.mostPull, c.mostPush, c.chip);
    return line;
}

}  // namespace tsv::magblock
