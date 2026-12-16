#pragma once

// One haptics policy for the controllers (docs/HAPTICS.md). No game or OpenXR code here, so
// it can be tested on its own (haptics_selftest).
//
// Every pulse has a category. Menu and Interaction (the VR menu, the bow, the gadgets, the
// reins, the sword's draw) are as they were. Telegraph (a buzz that warns of an attack) is
// never felt in play: the owner's rule of 2026-12-04, "in combat, playing Jin, focus on
// sensory connection, not telegraphs". Combat is Contact (the blade in the hand: its edge
// turning, its swing through the air, what it brushes) and Impact (blocks, clashes, hits
// landed, damage taken), each as strong and as long as the physical thing that made it:
//   - a block: the worse the guard (its angle to the attack, where on the blade it met, the
//     blade's swing into it, one hand or two, the grade), and the heavier the attack, the
//     stronger and longer the shake;
//   - damage taken: a short heavy thud in both hands, by the damage;
//   - a hit landed: by the share of the target's health it took, with a tail on a kill.
// haptics.txt tunes it: the words `contact <0..2>`, `impact <0..2>`, `damage <0..2>`, and
// `off` (no Contact or Impact at all). No file: all 1.

#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

#include "game/BladeBlock.h"
#include "game/Clash.h"

namespace tsv::haptics {

enum class Category { Menu, Interaction, Contact, Impact, Telegraph };

inline const char* Name(Category category) {
    switch (category) {
        case Category::Menu: return "menu";
        case Category::Interaction: return "interaction";
        case Category::Contact: return "contact";
        case Category::Impact: return "impact";
        case Category::Telegraph: return "telegraph";
    }
    return "?";
}

inline constexpr float kMostGain = 2.0f;
inline constexpr float kLeast = 0.02f;  // weaker than this is nothing

struct Settings {
    bool on = true;        // `off`: no Contact and no Impact
    float contact = 1.0f;  // the blade in the hand
    float impact = 1.0f;   // blocks, clashes and hits landed
    float damage = 1.0f;   // damage taken
};

inline float ValidGain(float gain, float fallback = 1.0f) {
    return std::isfinite(gain) ? std::fmin(kMostGain, std::fmax(0.0f, gain)) : fallback;
}

// haptics.txt's words, in any order; `#` starts a comment. A word with no number, or a number
// that is not one, leaves its default.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string clean;
    bool comment = false;
    for (char c : text) {
        comment = c == '#' ? true : c == '\n' ? false : comment;
        clean += comment ? ' ' : c;
    }
    std::istringstream in(clean);
    std::string word;
    while (in >> word) {
        for (char& c : word) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        float* gain = word == "contact" ? &s.contact
                      : word == "impact" ? &s.impact
                      : word == "damage" ? &s.damage
                                         : nullptr;
        if (word == "off") {
            s.on = false;
        } else if (word == "on") {
            s.on = true;
        } else if (gain) {
            const std::streampos at = in.tellg();
            float number = 0.0f;
            if (in >> number) {
                *gain = ValidGain(number, *gain);
            } else {
                in.clear();
                in.seekg(at);
            }
        }
    }
    return s;
}

struct Pulse {
    float amplitude = 0.0f;  // 0 to 1; 0 is none
    uint64_t ns = 0;
};

// The gain of a category: Telegraph is never felt, Menu and Interaction always as asked.
// `taken`: an Impact from damage Jin took (haptics.txt `damage`, not `impact`).
inline float GainOf(Category category, const Settings& s, bool taken = false) {
    switch (category) {
        case Category::Telegraph: return 0.0f;
        case Category::Menu:
        case Category::Interaction: return 1.0f;
        case Category::Contact: return s.on ? ValidGain(s.contact) : 0.0f;
        case Category::Impact: return s.on ? ValidGain(taken ? s.damage : s.impact) : 0.0f;
    }
    return 0.0f;
}

// What the controller does for a pulse asked for. Over 1, a gain lengthens it as well (the
// amplitude cannot go past 1).
inline Pulse Shape(Category category, float amplitude, uint64_t ns, const Settings& s,
                   bool taken = false) {
    const float gain = GainOf(category, s, taken);
    if (!(amplitude > 0.0f) || !std::isfinite(amplitude) || !(gain > 0.0f) || ns == 0) {
        return {};
    }
    Pulse p;
    p.amplitude = std::fmin(1.0f, amplitude * gain);
    p.ns = gain > 1.0f ? static_cast<uint64_t>(static_cast<double>(ns) * (1.0 + 0.5 * (gain - 1.0f)))
                       : ns;
    return p.amplitude < kLeast ? Pulse{} : p;
}

// --- Impact: a block or a clash, by how bad the guard was and how heavy the attack ---------

// What the block code knows about the guard. Below 0: not known (counts as middling).
struct GuardFeel {
    blade::Guard guard = blade::Guard::Block;
    float off = -1.0f;    // degrees from a right angle to the attack: 0 is square
    float along = -1.0f;  // where on the blade they met: 0 its hilt, 1 its tip
    float swing = -1.0f;  // cm/s of the player's blade into the attack
    bool twoHands = false;
};

inline constexpr float kWorstOff = blade::kBlock;  // degrees: a block no worse than this
inline constexpr float kStrongAlong = 0.3f;         // nearer the guard than this is strong
inline constexpr float kWeakAlong = 0.95f;          // at the tip
inline constexpr float kFirmSwing = blade::kPerfectSwing;  // cm/s: a firm swing into it
// How much each part counts for the guard's badness (they add up to 1).
inline constexpr float kGradeShare = 0.30f;
inline constexpr float kAngleShare = 0.25f;
inline constexpr float kPlaceShare = 0.20f;
inline constexpr float kSwingShare = 0.10f;
inline constexpr float kHandsShare = 0.15f;

inline float Clamp01(float x) { return std::isfinite(x) ? std::fmin(1.0f, std::fmax(0.0f, x)) : 0.5f; }

// How bad the guard was, 0 (a square, firm, two-handed perfect parry near the hilt) to 1.
inline float Badness(const GuardFeel& g) {
    const float grade = g.guard == blade::Guard::Perfect ? 0.0f
                        : g.guard == blade::Guard::Soft  ? 0.35f
                        : g.guard == blade::Guard::Block ? 0.7f
                                                         : 1.0f;
    const float angle = g.off >= 0.0f ? Clamp01(g.off / kWorstOff) : 0.5f;
    const float place =
        g.along >= 0.0f ? Clamp01((g.along - kStrongAlong) / (kWeakAlong - kStrongAlong)) : 0.5f;
    const float swing = g.swing >= 0.0f ? 1.0f - Clamp01(g.swing / kFirmSwing) : 0.5f;
    const float hands = g.twoHands ? 0.0f : 1.0f;
    return Clamp01(kGradeShare * grade + kAngleShare * angle + kPlaceShare * place +
                   kSwingShare * swing + kHandsShare * hands);
}

// What met the blade. A sword's cut at an ordinary speed is 1.
struct Attack {
    float mass = 1.0f;          // Recoil.h Mass: a sword 1, a pole 1.25, a shield 1.35, heavy 1.7
    float speed = 0.0f;         // cm/s of the enemy's weapon where they met, 0 if not known
    float blockDamage = -1.0f;  // the game's block damage of the hit (hit +0x98), below 0 not known
    bool heavy = false;         // the game's heavy attack
    bool unblockable = false;   // a red-glint attack
    float push = 0.0f;          // cm the drawn hand is pushed back (MagneticBlock.h PushCm), 0 none
};

inline constexpr float kCutSpeed = 800.0f;     // cm/s: an ordinary cut (Recoil.h kSpeed)
inline constexpr float kBlockDamage = 25.0f;   // the game's block damage of an ordinary hit
inline constexpr float kLightest = 0.5f;
inline constexpr float kHeaviest = 2.5f;

// How heavy the attack was, 0.5 to 2.5 (1: an ordinary sword cut).
inline float Weight(const Attack& a) {
    float w = std::isfinite(a.mass) && a.mass > 0.0f ? a.mass : 1.0f;
    if (a.speed >= blade::kMoving && std::isfinite(a.speed)) {
        w *= std::fmin(1.5f, std::fmax(0.75f, 0.5f + 0.5f * a.speed / kCutSpeed));
    }
    if (a.blockDamage >= 0.0f && std::isfinite(a.blockDamage)) {
        // 62.5 for a heavy attack in the recordings (Broken.h): a big hit.
        w = std::fmax(w, a.blockDamage / kBlockDamage);
    }
    if (a.heavy) w *= 1.4f;
    if (a.unblockable) w = std::fmax(w, 2.0f);
    return std::fmin(kHeaviest, std::fmax(kLightest, w));
}

// The clash's ring (Clash.h): a worse guard and a heavier attack are a harder hit, a stronger
// ring that fades slower, and longer in all.
inline clash::Ring ImpactRing(const GuardFeel& g, float weight) {
    const float b = Badness(g);
    const float d = Clamp01((std::fmin(kHeaviest, std::fmax(kLightest, weight)) - kLightest) /
                            (kHeaviest - kLightest));
    clash::Ring ring{};
    ring.hit = std::fmin(1.0f, 0.45f + 0.35f * b + 0.30f * d);
    ring.strength = std::fmin(1.0f, 0.25f + 0.45f * b + 0.30f * d);
    ring.fade = 0.05f + 0.10f * b + 0.08f * d;
    ring.length = 0.15f + 0.30f * b + 0.25f * d;
    return ring;
}

// A magnetic block's push on the drawn hand (MagneticBlock.h, `push` cm): the hit is a thud as
// strong as the push (0.7 at the least, full at kThudPush cm), and the ring lasts at least as long
// as the hand takes to come back (kThudLength s). No push: the ring as it was.
inline constexpr float kThudPush = 12.0f;    // cm
inline constexpr float kThudLength = 0.16f;  // s
inline clash::Ring Thud(clash::Ring ring, float push) {
    if (!(push > 0.0f) || !std::isfinite(push)) {
        return ring;
    }
    const float p = Clamp01(push / kThudPush);
    ring.hit = std::fmax(ring.hit, 0.7f + 0.3f * p);
    ring.strength = std::fmax(ring.strength, 0.35f + 0.35f * p);
    ring.length = std::fmax(ring.length, kThudLength);
    return ring;
}

// The hand that does not hold the hilt's share: with both hands on it nearly all, with one
// (the right holds the katana) a little, through the body.
inline constexpr float kOtherTwoHands = 0.85f;
inline constexpr float kOtherOneHand = 0.3f;
inline float OtherHand(bool twoHands) { return twoHands ? kOtherTwoHands : kOtherOneHand; }

// --- Impact: damage taken -------------------------------------------------------------------

inline constexpr float kBigDamage = 0.3f;  // of Jin's most health: the heaviest thud

// A short heavy thud in both hands. `most`: Jin's most health (below 1 or not known: 100).
inline Pulse DamageThud(float amount, float most) {
    if (!(amount > 0.0f) || !std::isfinite(amount)) {
        return {};
    }
    const float share = amount / (most >= 1.0f && std::isfinite(most) ? most : 100.0f);
    const float big = Clamp01(share / kBigDamage);
    Pulse p;
    p.amplitude = 0.5f + 0.5f * big;
    p.ns = static_cast<uint64_t>((40.0f + 60.0f * big) * 1.0e6f);
    return p;
}

// --- Impact: a hit landed -------------------------------------------------------------------

struct HitFeel {
    Pulse hit;
    Pulse tail;  // after the hit, on a kill
};

inline constexpr uint64_t kHitNs = 60000000;  // the old hit pulse's length
inline constexpr float kHitLeast = 0.6f;
inline constexpr float kBigHit = 0.5f;  // of the target's health: the strongest

// `share`: of the target's health the hit took (below 0: not known, middling).
inline HitFeel Landed(float share, bool kill) {
    HitFeel f;
    const float big = kill ? 1.0f : share >= 0.0f ? Clamp01(share / kBigHit) : 0.5f;
    f.hit.amplitude = kHitLeast + (1.0f - kHitLeast) * big;
    f.hit.ns = kHitNs;
    if (kill) {
        f.tail.amplitude = 0.45f;
        f.tail.ns = 110000000;
    }
    return f;
}

// --- Contact: the blade in the hand -------------------------------------------------------

// The controller's turn (rad/s, the world's axes) from two orientations (x y z w) `dt` s
// apart. False if either is not one, or dt is not sensible.
inline bool SpinOf(const float q0[4], const float q1[4], float dt, float spin[3]) {
    spin[0] = spin[1] = spin[2] = 0.0f;
    if (!(dt > 1.0e-4f && dt <= 0.1f)) {
        return false;
    }
    // d = q1 * conj(q0): the turn in the world's axes from q0 to q1.
    const float ax = -q0[0], ay = -q0[1], az = -q0[2], aw = q0[3];
    const float bx = q1[0], by = q1[1], bz = q1[2], bw = q1[3];
    float x = bw * ax + bx * aw + by * az - bz * ay;
    float y = bw * ay - bx * az + by * aw + bz * ax;
    float z = bw * az + bx * ay - by * ax + bz * aw;
    float w = bw * aw - bx * ax - by * ay - bz * az;
    if (!std::isfinite(x + y + z + w)) {
        return false;
    }
    if (w < 0.0f) {
        x = -x, y = -y, z = -z, w = -w;
    }
    const float size = std::sqrt(x * x + y * y + z * z);
    if (size < 1.0e-7f) {
        return true;
    }
    const float angle = 2.0f * std::atan2(size, w);
    for (int k = 0; k < 3; ++k) {
        spin[k] = (k == 0 ? x : k == 1 ? y : z) / size * angle / dt;
    }
    return true;
}

struct TwistConfig {
    float detent = 25.0f * 0.01745329f;  // rad of twist about the blade: one tick of the edge
    float detentRate = 1.5f;             // rad/s of twist, at least, for the ticks
    float jerk = 60.0f;                  // rad/s per s: a quick change of the twist, a burst
    float whoosh = 600.0f;               // cm/s of the tip: a swing through the air
    float rearm = 0.7f;                  // of `whoosh`: slower than this, the next swing counts
    float bladeCm = 90.0f;               // hand to tip
    float smooth = 0.03f;                // s, of the twist (the tracking's noise)
    float gap = 0.06f;                   // s between two pulses, at least: never constant
    float airMost = 0.2f;                // s of air ticks in one swing, at the most
    // Faint, but felt: 0.15 for 12 ms was not felt in the headset (bout 66).
    Pulse tick{0.22f, 15000000};
    Pulse burst{0.30f, 20000000};
    Pulse air{0.22f, 18000000};
};

// What the drawn katana feels like in the hand: a faint tick as its edge turns (each
// `detent` of twist about its long axis), a short burst when the twist changes quickly, and
// a few ticks as a fast swing cuts the air. Never constant: at least `gap` between pulses,
// and the air's only at the start of a swing.
class TwistFeel {
public:
    enum class Kind { None, Tick, Burst, Air };

    // `dt` s since the last; `spin` the hand's turn (rad/s), `axis` the blade's way from hilt to
    // tip (1 long), `move` the hand's speed (cm/s; nullptr: not known), all in the world.
    Pulse Update(float dt, const float spin[3], const float axis[3], const float* move,
                 const TwistConfig& c = TwistConfig()) {
        last_ = Kind::None;
        if (!(dt > 0.0f && dt <= 0.1f) || !std::isfinite(spin[0] + spin[1] + spin[2]) ||
            !std::isfinite(axis[0] + axis[1] + axis[2])) {
            Reset();
            return {};
        }
        const float twist = spin[0] * axis[0] + spin[1] * axis[1] + spin[2] * axis[2];
        // The tip's speed: the hand's, and the turn across the blade.
        float tip[3];
        const float across[3] = {spin[0] - twist * axis[0], spin[1] - twist * axis[1],
                                 spin[2] - twist * axis[2]};
        tip[0] = (across[1] * axis[2] - across[2] * axis[1]) * c.bladeCm;
        tip[1] = (across[2] * axis[0] - across[0] * axis[2]) * c.bladeCm;
        tip[2] = (across[0] * axis[1] - across[1] * axis[0]) * c.bladeCm;
        if (move && std::isfinite(move[0] + move[1] + move[2])) {
            for (int k = 0; k < 3; ++k) tip[k] += move[k];
        }
        tipSpeed_ = std::sqrt(tip[0] * tip[0] + tip[1] * tip[1] + tip[2] * tip[2]);
        const float was = twist_;
        const float a = started_ ? std::fmin(1.0f, dt / std::fmax(1.0e-4f, c.smooth)) : 1.0f;
        twist_ += a * (twist - twist_);
        change_ = started_ ? std::fabs(twist_ - was) / dt : 0.0f;
        started_ = true;
        since_ += dt;
        if (std::fabs(twist_) >= c.detentRate) {
            turned_ += twist_ * dt;
        } else {
            turned_ = 0.0f;
        }
        if (tipSpeed_ < c.whoosh * c.rearm) {
            air_ = 0.0f;  // the next fast swing counts again
        }
        const bool may = since_ >= c.gap;
        if (change_ >= c.jerk && may) {
            since_ = 0.0f;
            turned_ = 0.0f;
            last_ = Kind::Burst;
            Pulse p = c.burst;
            p.amplitude *= std::fmin(1.5f, 0.5f + 0.5f * change_ / c.jerk);
            return p;
        }
        if (std::fabs(turned_) >= c.detent) {
            turned_ -= std::copysign(c.detent, turned_);
            if (may) {
                since_ = 0.0f;
                last_ = Kind::Tick;
                return c.tick;
            }
        }
        if (tipSpeed_ >= c.whoosh && air_ < c.airMost) {
            air_ += dt;
            if (may) {
                since_ = 0.0f;
                last_ = Kind::Air;
                Pulse p = c.air;
                p.amplitude *= std::fmin(1.5f, tipSpeed_ / c.whoosh);
                return p;
            }
        }
        return {};
    }

    void Reset() { *this = TwistFeel(); }

    Kind last() const { return last_; }
    float twist() const { return twist_; }
    float tipSpeed() const { return tipSpeed_; }

private:
    bool started_ = false;
    float twist_ = 0.0f;    // rad/s, smoothed
    float change_ = 0.0f;   // rad/s per s
    float turned_ = 0.0f;   // rad of twist since the last tick
    float since_ = 1.0f;    // s since the last pulse
    float air_ = 0.0f;      // s of this swing's air ticks
    float tipSpeed_ = 0.0f;
    Kind last_ = Kind::None;
};

}  // namespace tsv::haptics
