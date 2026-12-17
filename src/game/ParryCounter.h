#pragma once

// The dash-kill after a perfect parry or a perfect dodge (2026-12-11). No game code here, so it is
// tested on its own (parry_counter_selftest).
//
// First (2b2f1e8a): the mod's perfect parry that the game refused (red attacks, poles: no slow
// motion, so no counter window) opened the mod's own window, and a swing made the Iai Flash's own
// cut on him. The owner's headset test, 13:10:51 to 13:11:00: "The parry felt good, but the attack
// didn't want to connect ... It should just always hit the enemy. Maybe we do it like how we
// handled Mushin, where if we slash after a perfect parry, you just dash towards the enemy and
// just automatically kill him ... take into account the dismemberment angles and the decapitation
// angles ... let's do the same thing for perfect dodges". The log: the game's counter needed swing
// 894 to MEET him and landed 704 ms after it; the own cut did 50 into 56 health (no kill).
//
// Now (dodge_counter.txt `parry_counter own`, `dodge_dash own`, the defaults): the counter window
// is any of
//   - the game's own counter window (its slow motion) after a perfect parry or a perfect dodge;
//   - the mod's perfect parry with the katana (the defense bus), from kWaitMs to kWindowMs after
//     it, whether the game honoured it or not;
// and in it the first swing of `counter_speed` (400 cm/s) or more, in any direction, not the swing
// that made the parry, is the counter: Jin dashes (Mushin's own dash, RealHit.cpp OwnDash: pulled
// to him in real time, no game move) to the attacker if he is within reach, else the nearest enemy
// within reach in the view, and the mod's hit as he arrives kills him (through his guard). An elite
// or a boss takes `parry_counter_damage` times the katana's hit instead (heavy damage, no guard
// break: the mod knows no sure guard break of the game's). The game's window is spent at once
// (blockhit::CounterUsed), so its own X counter never doubles it.
//
// 2026-12-17 (the owner, bout 370: "Make the magnetic attacking need a higher threshold, when I
// parry with sparks, it triggers a magnetic attack and kills the enemies too easily"): the window
// above is now the perfect's slow motion (PerfectSlow.h), whose counter is the player's own blade.
// This dash-kill is off after a parry without its word (`parry_counter own`), stays after a dodge,
// and either way only by a FRESH swing (PerfectSlow.h FreshSwing), not away from him, at an enemy
// the blade does not reach by itself (kBladeReaches).
//
// The cut is the player's: the swing's place on Jin's body (its height above his feet, its side)
// is put on the enemy's, and its blade and motion go to the dismemberment and decapitation tests
// (dismember.txt's `across` and `head_across`), as a full-power cut: a level slash at the neck's
// height takes the head, a diagonal through a limb takes the limb, along it nothing.

#include <cmath>
#include <cstdint>

#include "game/DefenseEvents.h"
#include "game/DodgeCounter.h"

namespace tsv::parrycounter {

inline constexpr char kName[] = "parry counter";

// After the mod's perfect parry: past the parry's own follow-through, then long enough for an
// attack the mod met late (live: 537 ms after the guard) and a swing after it.
inline constexpr uint32_t kWaitMs = 150;
inline constexpr uint32_t kWindowMs = 1500;
inline constexpr float kBladeReaches = 170.0f;  // cm from you to him: no dash, the blade lands
inline constexpr float kCone = 70.0f;  // degrees of the view, for an enemy other than the attacker

// Whether the window reads this event: the mod's perfect parries with a katana, either hand. The
// tanto has its own (TantoImpale.h), the bare hands the parry kick, an enemy's weapon none; the
// game's own perfects are read live from its slow motion.
inline bool Reads(const defense::Event& e) {
    return e.source == defense::Source::Mod && e.kind == defense::Kind::PerfectParry &&
           e.weapon == defense::Weapon::Katana;
}

// Where a counter comes from, for the log and the choice.
enum class Source : uint8_t { None, ModParry, GameParry, GameDodge };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::None: return "none";
        case Source::ModParry: return "the mod's perfect parry";
        case Source::GameParry: return "the perfect parry's slow motion";
        case Source::GameDodge: return "the perfect dodge's slow motion";
    }
    return "?";
}

// The counter window: the mod's perfect parry armed (with its attacker and the swing that made
// it), and the game's window read each image.
class Window {
public:
    void Arm(uint64_t at, uintptr_t attacker, uint32_t swingAtParry) {
        armed_ = true;
        used_ = false;
        at_ = at;
        attacker_ = attacker;
        swingAtParry_ = swingAtParry;
        ++count_;
    }
    // The window for `swing` now, or None. `gameWindow`: the game's slow motion is open,
    // `gameDodge` a dodge's.
    Source Live(uint64_t now, const dodgecounter::Config& c, bool gameWindow, bool gameDodge,
                uint32_t swing) const {
        const bool parrySwing = armed_ && swing == swingAtParry_;
        if (gameWindow) {
            if (gameDodge) return c.dodgeDash == dodgecounter::ParryCounter::Own ? Source::GameDodge : Source::None;
            if (c.parryCounter != dodgecounter::ParryCounter::Own || parrySwing) return Source::None;
            return Source::GameParry;
        }
        if (!armed_ || used_ || parrySwing || now < at_) return Source::None;
        if (c.parryCounter != dodgecounter::ParryCounter::Own) return Source::None;
        const uint64_t since = now - at_;
        return since >= kWaitMs && since <= kWindowMs ? Source::ModParry : Source::None;
    }
    // Armed, unused, and past its end.
    bool Expired(uint64_t now) const { return armed_ && !used_ && now >= at_ && now - at_ > kWindowMs; }
    // The attacker, while the mod's parry is recent (else 0: the nearest is struck).
    uintptr_t AttackerFor(uint64_t now) const {
        return armed_ && now >= at_ && now - at_ <= kWindowMs ? attacker_ : 0;
    }
    void Use() { used_ = true; }
    void Disarm() { armed_ = false; }
    bool armed() const { return armed_; }
    bool used() const { return used_; }
    uint64_t at() const { return at_; }
    uint32_t count() const { return count_; }

private:
    bool armed_ = false;
    bool used_ = false;
    uint64_t at_ = 0;
    uintptr_t attacker_ = 0;
    uint32_t swingAtParry_ = 0;
    uint32_t count_ = 0;
};

// The rules as they are for the blade in the main hand: the tanto's own counter (`tanto_counter`)
// is the dash-kill after both, in the perfect's slow motion only.
inline dodgecounter::Config ForBlade(dodgecounter::Config c, bool tanto) {
    if (!tanto) return c;
    c.parryCounter = c.dodgeDash = c.tantoCounter;
    return c;
}

// Whether the dash is not made for an enemy `apart` cm away: the blade lands by itself. Never the
// tanto: short, and a stab in slow motion read as a poke.
inline bool BladeLands(float apart, bool tanto) { return !tanto && apart <= kBladeReaches; }

// Whom the counter strikes: the attacker when he can be struck within reach, else the nearest
// in the view within reach, else nobody. `attackerApart`: cm on the flat, below 0 if he cannot
// be struck or read.
enum class Target : uint8_t { Attacker, Nearest, None };

inline Target Choose(float attackerApart, float reach, bool nearestFound) {
    if (attackerApart >= 0.0f && attackerApart <= reach) return Target::Attacker;
    return nearestFound ? Target::Nearest : Target::None;
}

// Why a swing in the window starts the dash-kill or not.
enum class Why : uint8_t { Strike, Slow, TantoInHand, Moving, DashOut };

// `tantoInHand`: the tanto with its own counter not asked for (`tanto_counter game`).
inline Why Gate(float speed, float needed, bool tantoInHand, bool movingOrDead, bool dashOut) {
    if (tantoInHand) return Why::TantoInHand;  // the tanto impale answers its windows
    if (movingOrDead) return Why::Moving;
    if (dashOut) return Why::DashOut;
    if (!(speed >= needed)) return Why::Slow;
    return Why::Strike;
}

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Strike: return "strike";
        case Why::Slow: return "the swing is too slow";
        case Why::TantoInHand: return "the tanto is in the hand: its own counter";
        case Why::Moving: return "a game move has Jin's body, or he is dead";
        case Why::DashOut: return "a dash is already out";
    }
    return "?";
}

// The hit: a sure kill (his health and one more) on a normal enemy; on an elite (rank 1) or a
// boss (rank 2) `times` the weapon's `plain` hit (a kill only if that is enough).
inline float Amount(float plain, float health, int rank, float times) {
    if (!(health > 0.0f)) return plain > 0.0f ? plain : 1.0f;
    if (rank <= 0) return health + 1.0f;
    const float heavy = (plain > 0.0f ? plain : 25.0f) * times;
    return heavy > 0.0f ? heavy : health + 1.0f;
}

// The swing as a cut on him. Taken from the swing's image: `point` a place on the blade, `feet`
// Jin's, `toward` the flat way from Jin to him (need not be unit). Its height above Jin's feet
// (kept between kLowest and kHighest) and its side (cm along Jin's right of `toward`, at most
// kSideMost) are put on him, from his feet.
inline constexpr float kLowest = 30.0f;
inline constexpr float kHighest = 185.0f;
inline constexpr float kSideMost = 40.0f;

struct Cut {
    float height = 120.0f;  // cm above his feet
    float side = 0.0f;      // cm to Jin's right (as he faces him)
};

inline Cut CutOf(const float point[3], const float feet[3], const float toward[2]) {
    Cut c;
    const float h = point[2] - feet[2];
    c.height = std::isfinite(h) ? std::fmin(std::fmax(h, kLowest), kHighest) : 120.0f;
    const float len = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1]);
    if (len > 1e-3f && std::isfinite(len)) {
        // Jin's right of the way to him: (y, -x) of the unit way (z up, the game's frame).
        const float rx = toward[1] / len, ry = -toward[0] / len;
        const float s = (point[0] - feet[0]) * rx + (point[1] - feet[1]) * ry;
        c.side = std::isfinite(s) ? std::fmin(std::fmax(s, -kSideMost), kSideMost) : 0.0f;
    }
    return c;
}

// The cut's place on him: his feet, the side along Jin's right of `toward`, the height up.
inline void PlaceOn(const Cut& c, const float hisFeet[3], const float toward[2], float out[3]) {
    out[0] = hisFeet[0];
    out[1] = hisFeet[1];
    out[2] = hisFeet[2] + c.height;
    const float len = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1]);
    if (len > 1e-3f && std::isfinite(len)) {
        out[0] += toward[1] / len * c.side;
        out[1] += -toward[0] / len * c.side;
    }
}

// A full-power cut: at least `need` (dismember.txt's power for that part), a little over.
inline float FullPower(float power, float need) {
    const float full = (std::isfinite(need) ? need : 1.0f) * 1.05f + 0.01f;
    return std::isfinite(power) && power > full ? power : full;
}

}  // namespace tsv::parrycounter
