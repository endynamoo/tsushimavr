#pragma once

// Genjutsu (幻術), the illusion (2026-12-11). The owner: "One jutsu that I want to add is
// genjutsu. I want to do it in a way where you cast the jutsu, and if you die, you and the enemy
// switch places, and you're stabbing him in the back when he stabs you in the back, and you keep
// fighting after that."
//
// The spell (Jutsu.h Spell::Genjutsu, its sign both hands tipped forward, L+90R+90; 2 keys of Ki,
// no cooldown) puts Jin under the illusion until it triggers: no time limit, the sign again ends
// it (no refund), and a cutscene, a menu, a load or a death by another way end it too.
//
// The trigger: a hit that would kill Jin while it is armed. The game's damage step is hooked at
// its join after Jin's Defense and before the lethal checks (JinBuffs.h, +0x854533: xmm7 the
// health damage); there the damage is cut so that Jin keeps a share of his most health
// (SpareDamage), the spell is spent, and for kGraceMs after it every other lethal hit is cut the
// same way (the swap must not be killed in its middle). Then, on the game's thread (the camera
// update, GenjutsuGame.cpp):
//   - the killer: the last attacker of Jin the mod saw (RealHit's NoteAttackerOfJin: the game's
//     hit request on Jin, or a hit the game blocked), if he was seen within kAttackerFreshMs, is
//     alive, not an ally, and within kMostSwapCm (Judge);
//   - a killer: the two swap (PlanSwap): he goes to Jin's old spot facing the way he struck, and
//     Jin to kBehindCm behind him, facing his back; the smoke at both spots, the world slowed
//     (Kage-Kubi's), the banner "Genjutsu"; kStrikeAfterMs later Jin's stab: the game's own
//     stealth kill (the hidden tanto's 0F2E52D49C0F3A98, then 0F2E52D4830016D5) asked at him,
//     else the mod's own killing hit, through his guard;
//   - none (an arrow from far, a fall, fire, a stale or dead attacker): Jin survives, the smoke at
//     his spot, and he blinks kBlinkCm away (PlanBlink: away from the attacker when one is known,
//     else back from the way he faces); logged.
// The fight goes on after it.
//
// Pure: no game or Windows code (tests/genjutsu_selftest.cpp).

#include <cmath>
#include <cstdint>

namespace tsv::genjutsu {

inline constexpr const char* kName = "genjutsu";

inline constexpr float kKeepShare = 0.25f;           // of his most health, kept by a spared hit
inline constexpr float kKeepLeast = 1.0f;            // at least this much health kept
inline constexpr uint64_t kGraceMs = 2000;           // after a trigger: no lethal hit lands
inline constexpr uint64_t kAttackerFreshMs = 1500;   // the last attacker counts this long
inline constexpr float kMostSwapCm = 600.0f;         // a killer further than this: no swap
inline constexpr float kBehindCm = 90.0f;            // Jin behind him, his back in reach
inline constexpr float kBlinkCm = 400.0f;            // the fallback's blink
inline constexpr uint64_t kStrikeAfterMs = 300;      // the swap, then the stab (real time)
inline constexpr uint64_t kTriggerFreshMs = 2000;    // a trigger the camera update never took

// --- The hit that would kill ----------------------------------------------------------------

// The hit kills him: he has health and the damage takes all of it.
inline bool Lethal(float health, float damage) {
    return std::isfinite(health) && std::isfinite(damage) && health > 0.0f && damage >= health;
}

// The health a spared hit leaves him: a share of his most (his health now when he has less, never
// under kKeepLeast unless he has less than that).
inline float Keep(float health, float most) {
    float keep = std::isfinite(most) && most > 0.0f ? most * kKeepShare : kKeepLeast;
    if (keep < kKeepLeast) keep = kKeepLeast;
    if (std::isfinite(health) && keep > health) keep = health;
    return keep;
}

// The damage the spared hit does instead: what takes him down to Keep, 0 if he is at it already.
// A hit that does not kill is the game's own, unchanged.
inline float SpareDamage(float health, float most, float damage) {
    if (!Lethal(health, damage)) return damage;
    const float d = health - Keep(health, most);
    return d > 0.0f ? d : 0.0f;
}

// An empowered cast (Jutsu.h PowerOf, two hands): after the spared hit Jin is healed up to
// `share` of his most health (kKeepShare x the power: half). The health to write, or `health`
// itself when he has that much already (or nothing is read).
inline float HealTo(float health, float most, float share) {
    if (!std::isfinite(health) || !std::isfinite(most) || !(most > 0.0f) || !std::isfinite(share)) {
        return health;
    }
    if (share > 1.0f) share = 1.0f;
    const float to = most * share;
    return to > health ? to : health;
}

// --- The spell's state ----------------------------------------------------------------------

enum class Verdict : uint8_t {
    Pass,     // not armed, no grace: the game's hit as it is
    Trigger,  // armed: the hit is spared, the spell spent, the illusion starts
    Grace,    // the illusion is under way: spared, nothing spent
};

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Pass: return "pass";
        case Verdict::Trigger: return "TRIGGER";
        case Verdict::Grace: return "grace";
    }
    return "?";
}

class Illusion {
public:
    // The cast. False if it was armed already (the caller's sign then cancels it instead).
    bool Arm(uint64_t now) {
        if (armed_) return false;
        armed_ = true;
        armedAt_ = now ? now : 1;
        return true;
    }
    // The sign again, a cutscene, a menu, a load, a death another way. False if it was not armed.
    bool Cancel() {
        const bool was = armed_;
        armed_ = false;
        armedAt_ = 0;
        return was;
    }
    // A lethal hit on Jin at `now` (the damage step).
    Verdict OnLethal(uint64_t now) {
        if (triggeredAt_ && now >= triggeredAt_ && now - triggeredAt_ < kGraceMs) {
            return Verdict::Grace;
        }
        if (!armed_) return Verdict::Pass;
        armed_ = false;
        armedAt_ = 0;
        triggeredAt_ = now ? now : 1;
        ++triggers_;
        return Verdict::Trigger;
    }
    bool armed() const { return armed_; }
    uint64_t armedAt() const { return armedAt_; }
    uint64_t triggeredAt() const { return triggeredAt_; }
    int triggers() const { return triggers_; }
    bool InGrace(uint64_t now) const {
        return triggeredAt_ && now >= triggeredAt_ && now - triggeredAt_ < kGraceMs;
    }

private:
    bool armed_ = false;
    uint64_t armedAt_ = 0;
    uint64_t triggeredAt_ = 0;
    int triggers_ = 0;
};

// --- The killer -----------------------------------------------------------------------------

enum class Killer : uint8_t { Swap, None, Stale, TooFar, Down, Ally, NoPlace };

inline const char* KillerName(Killer k) {
    switch (k) {
        case Killer::Swap: return "the killer: the swap";
        case Killer::None: return "no attacker seen (a fall, fire?)";
        case Killer::Stale: return "the last attacker is stale (an arrow, a fall, fire?)";
        case Killer::TooFar: return "the attacker is too far (an arrow from far?)";
        case Killer::Down: return "the attacker is dead or down";
        case Killer::Ally: return "the attacker is on Jin's side";
        case Killer::NoPlace: return "a place could not be read";
    }
    return "?";
}

struct KillerIn {
    uintptr_t who = 0;      // the last attacker of Jin seen, 0 none
    uint64_t seenAt = 0;    // when
    uint64_t now = 0;       // the trigger's time
    bool placed = false;    // both places read
    float apartCm = 0.0f;   // on the flat
    bool alive = false;     // life state 0 and health
    bool ally = false;
};

inline Killer Judge(const KillerIn& in) {
    if (!in.who) return Killer::None;
    if (!in.seenAt || in.now < in.seenAt || in.now - in.seenAt > kAttackerFreshMs) return Killer::Stale;
    if (!in.placed || !std::isfinite(in.apartCm)) return Killer::NoPlace;
    if (in.ally) return Killer::Ally;
    if (!in.alive) return Killer::Down;
    if (in.apartCm > kMostSwapCm) return Killer::TooFar;
    return Killer::Swap;
}

// --- Where they go --------------------------------------------------------------------------
// The game's world, cm, Z up; a yaw in degrees about +Z, 0 facing +X (PlaceJin.h).

inline constexpr float kPi = 3.14159265358979f;

struct Swap {
    float jinTo[3] = {};
    float jinYaw = 0.0f;  // facing the killer's back
    float foeTo[3] = {};
    float foeYaw = 0.0f;  // the way he struck: from his spot to Jin's
};

// `jin` and `foe` their feet; `foeYawDeg` the way he faces, used only when they stand on one
// spot (then the way he struck is not known from the places). False if a number is not finite.
inline bool PlanSwap(const float jin[3], const float foe[3], float foeYawDeg, Swap* out) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(jin[k]) || !std::isfinite(foe[k])) return false;
    }
    float dx = jin[0] - foe[0], dy = jin[1] - foe[1];
    float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1.0f)) {
        if (!std::isfinite(foeYawDeg)) foeYawDeg = 0.0f;
        dx = std::cos(foeYawDeg * kPi / 180.0f);
        dy = std::sin(foeYawDeg * kPi / 180.0f);
        len = 1.0f;
    }
    dx /= len;
    dy /= len;
    const float yaw = std::atan2(dy, dx) * 180.0f / kPi;
    // He stands where Jin stood, still facing the way he struck...
    out->foeTo[0] = jin[0];
    out->foeTo[1] = jin[1];
    out->foeTo[2] = jin[2];
    out->foeYaw = yaw;
    // ...and Jin behind him, facing his back, at the height of the ground between.
    out->jinTo[0] = jin[0] - dx * kBehindCm;
    out->jinTo[1] = jin[1] - dy * kBehindCm;
    const float t = len > kBehindCm ? kBehindCm / len : 1.0f;
    out->jinTo[2] = jin[2] + (foe[2] - jin[2]) * t;
    out->jinYaw = yaw;
    return true;
}

// The fallback's blink: kBlinkCm away from `from` (the attacker's place) when it is given and
// apart from Jin, else straight back from the way Jin faces (`jinYawDeg`). He keeps facing the
// way he did, or toward `from`. False if a number is not finite.
inline bool PlanBlink(const float jin[3], const float* from, float jinYawDeg, float to[3],
                      float* yaw) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(jin[k])) return false;
    }
    float dx = 0.0f, dy = 0.0f;
    bool away = false;
    if (from && std::isfinite(from[0]) && std::isfinite(from[1])) {
        dx = jin[0] - from[0];
        dy = jin[1] - from[1];
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len > 1.0f) {
            dx /= len;
            dy /= len;
            away = true;
        }
    }
    if (!std::isfinite(jinYawDeg)) jinYawDeg = 0.0f;
    if (!away) {
        dx = -std::cos(jinYawDeg * kPi / 180.0f);
        dy = -std::sin(jinYawDeg * kPi / 180.0f);
    }
    to[0] = jin[0] + dx * kBlinkCm;
    to[1] = jin[1] + dy * kBlinkCm;
    to[2] = jin[2];
    *yaw = away ? std::atan2(-dy, -dx) * 180.0f / kPi : jinYawDeg;
    return true;
}

// --- The run after a trigger (the camera update) --------------------------------------------

// When the stab goes: kStrikeAfterMs after the swap (the smoke and the slowed world first).
inline bool StrikeDue(uint64_t swappedAt, uint64_t now) {
    return swappedAt && now >= swappedAt && now - swappedAt >= kStrikeAfterMs;
}

}  // namespace tsv::genjutsu
