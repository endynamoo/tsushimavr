#pragma once

// The shield brace (2026-12-18, the owner: "Shield held by a user should block bashes with strong
// impact reaction from the bash so it makes more sense physics wise").
//
// An enemy's bash, kick or heavy shove reaches the player as any hit does: the game's hit request
// on Jin (BlockHit.cpp Meets, +0x85AA40), its striker his gadget. The mod's guards meet a strike
// where his weapon's line crosses theirs (the blade, the forearms, a held shield's capsule:
// ShieldGuard.h); a shield bash or a kick has no such line, so it landed whatever the shield did.
// Now a held shield (ForeignWeapon.h MakeShield, in a hand) whose OUTER FACE is toward him BRACES:
//   - which attacks: those the game itself says no guard stops (its "can he block it", +0x87AA70:
//     -1, the red ones: kicks, shield bashes, a brute's smash; NoGlints.h), and any whose striker
//     is a shield (his own shield's blow). An ordinary strike stays the guards' (unchanged).
//   - the face toward him: its outer face (ShieldBash.h OuterFace) within kConeDeg of the way to
//     him on the ground, the face not lying flat (kFlatLeast of it on the ground), him within
//     kReach of its middle.
//   - then the hit is dropped (no damage) and the player takes the impact: the body shoved back
//     along the blow (`shield_brace_push` cm, more for a heavy one: PushCm; the attack lunge's push,
//     RoomMove.h Lunge), the shield arm knocked back (ArmCm, a quick shove that springs back:
//     Shove), a hard thump in that hand and both, and the shield's own block sound (ShieldSound.h).
//   - otherwise (no shield in a hand, its face away, him too far, noshield_brace), as before.
// enemy_weapons.txt's words (ShieldBash.h Config): `shield_brace_push <cm>` (40; 0 to 150; 0: no
// shove of the body), `noshield_brace`.
// No game or Windows code here (shield_bash_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::shieldbrace {

// --- Which attacks ---------------------------------------------------------------------------

enum class Kind : uint8_t {
    Plain,      // an ordinary strike: the guards' (not braced)
    Red,        // the game says no guard stops it (a kick, a shield bash, a brute's smash)
    ShieldBlow, // his striker is a shield
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Plain: return "an ordinary strike";
        case Kind::Red: return "an unblockable (red) bash, kick or smash";
        case Kind::ShieldBlow: return "a blow of his shield";
    }
    return "?";
}

// `canBlock` the game's answer (-1 no guard stops it, 0 or 1 it may be guarded, 99 not asked);
// `byShield` his striker is a shield (WeaponTypes.h).
inline Kind KindOf(int canBlock, bool byShield) {
    if (byShield) return Kind::ShieldBlow;
    return canBlock == -1 ? Kind::Red : Kind::Plain;
}

inline bool IsBash(Kind k) { return k != Kind::Plain; }

// --- The face toward him ---------------------------------------------------------------------

inline constexpr float kConeDeg = 65.0f;   // its outer face within this of the way to him
inline constexpr float kReach = 350.0f;    // cm from its middle to his feet, on the ground
inline constexpr float kFlatLeast = 0.5f;  // of its face's way on the ground: flat braces nothing

struct Facing {
    bool ok = false;
    float off = 180.0f;     // degrees between its outer face and the way to him (on the ground)
    float distance = -1.0f; // cm to him on the ground
    const char* why = "";   // when not ok, a literal
};

// Whether the shield's outer face (`normal`, unit or near it) at `centre` is toward `attacker` (his
// place; heights left out).
inline Facing Faces(const float normal[3], const float centre[3], const float attacker[3]) {
    Facing f;
    const float nl = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    const float flat = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1]);
    if (!(std::isfinite(nl) && nl > 0.5f && std::isfinite(flat))) {
        f.why = "its face is not known";
        return f;
    }
    const float d[2] = {attacker[0] - centre[0], attacker[1] - centre[1]};
    f.distance = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (!std::isfinite(f.distance)) {
        f.distance = -1.0f;
        f.why = "where he is is not known";
        return f;
    }
    if (flat < kFlatLeast * nl) {
        f.why = "its face is held flat (up or down), not toward him";
        return f;
    }
    if (f.distance > kReach) {
        f.why = "he is too far from it";
        return f;
    }
    if (f.distance < 1.0f) {
        f.off = 0.0f;  // on top of it: braced
        f.ok = true;
        return f;
    }
    float c = (normal[0] * d[0] + normal[1] * d[1]) / (flat * f.distance);
    c = c < -1.0f ? -1.0f : (c > 1.0f ? 1.0f : c);
    f.off = std::acos(c) * 57.2957795f;
    if (!(f.off <= kConeDeg)) {
        f.why = f.off > 90.0f ? "its face is away from him" : "its face is turned too far from him";
        return f;
    }
    f.ok = true;
    return f;
}

// Why a bash is not braced (a literal), or null when it is. `on` the brace's word (noshield_brace:
// false); `held` a shield in a hand this image.
inline const char* WhyNot(bool on, bool held, Kind kind, const Facing& f) {
    if (!IsBash(kind)) return "not a bash (an ordinary strike stays the guards')";
    if (!on) return "noshield_brace";
    if (!held) return "no shield in a hand";
    if (!f.ok) return f.why && f.why[0] ? f.why : "its face is not toward him";
    return nullptr;
}

// --- The impact --------------------------------------------------------------------------------

inline constexpr float kPushDefault = 40.0f;  // cm the body goes back (shield_brace_push)
inline constexpr float kMostPush = 150.0f;
inline constexpr float kPushSeconds = 0.2f;   // over this, eased out (Lunge.h Profile)
inline constexpr float kArmCm = 14.0f;        // cm the shield arm is knocked back, a sword's blow
inline constexpr float kMostArm = 25.0f;      // Recoil.h kMostShift
inline constexpr float kArmPeak = 0.05f;      // s to its farthest
inline constexpr float kArmSettle = 0.45f;    // s until it is back

// By his weapon's weight (Recoil.h Mass: a sword 1, a shield 1.35, a heavy weapon 1.7), held to
// 0.8..1.8 of it; a weight not known is a sword's.
inline float Weight(float mass) {
    if (!std::isfinite(mass) || !(mass > 0.0f)) return 1.0f;
    return mass < 0.8f ? 0.8f : (mass > 1.8f ? 1.8f : mass);
}

// How far the body is shoved (cm): `base` (shield_brace_push) times the weight, at most kMostPush.
inline float PushCm(float base, float mass) {
    if (!std::isfinite(base) || !(base > 0.0f)) return 0.0f;
    const float cm = base * Weight(mass);
    return cm > kMostPush ? kMostPush : cm;
}

// How far the shield arm is knocked back (cm), by the weight.
inline float ArmCm(float mass) {
    const float cm = kArmCm * Weight(mass);
    return cm > kMostArm ? kMostArm : cm;
}

// The way the blow goes (unit, on the ground): from him to the player; false when they are on
// top of each other or it is not known.
inline bool Away(const float attacker[3], const float player[3], float out[2]) {
    const float d[2] = {player[0] - attacker[0], player[1] - attacker[1]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (!(std::isfinite(len) && len > 1.0f)) return false;
    out[0] = d[0] / len;
    out[1] = d[1] / len;
    return true;
}

// The arm's knock-back over time: out to its farthest in kArmPeak, back by kArmSettle, with no
// overshoot ((t/peak) e^(1 - t/peak): 1 at the peak). Times are seconds of any one clock.
class Shove {
public:
    void Start(const float way[3], float cm, double now) {
        const float len = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        if (!(std::isfinite(len) && len > 1e-3f) || !std::isfinite(cm) || !(cm > 0.0f)) {
            live_ = false;
            return;
        }
        const float c = cm > kMostArm ? kMostArm : cm;
        for (int k = 0; k < 3; ++k) way_[k] = way[k] / len * c;
        start_ = now;
        live_ = true;
    }
    // Its offset now (cm, the world's); false (and zeros) when none.
    bool At(double now, float out[3]) const {
        out[0] = out[1] = out[2] = 0.0f;
        if (!live_) return false;
        const double t = now - start_;
        if (!(t >= 0.0) || t > kArmSettle) return false;
        const float x = static_cast<float>(t) / kArmPeak;
        const float f = x * std::exp(1.0f - x);
        for (int k = 0; k < 3; ++k) out[k] = way_[k] * f;
        return true;
    }
    bool live(double now) const { return live_ && now >= start_ && now - start_ <= kArmSettle; }

private:
    bool live_ = false;
    double start_ = 0.0;
    float way_[3] = {};
};

}  // namespace tsv::shieldbrace
