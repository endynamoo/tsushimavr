#pragma once

// The push that the drawn blade, and the hand that holds it, get when the blade meets an
// attack. No game code here, so it can be tested on its own (block_selftest). Only what is
// shown: the player's own hands are never moved, and it always comes back to them.
//
// Without recoil.txt only the blade turns, round the middle of the grip, by the guard alone
// (Legacy). With it, the push is by what met the blade (Plan): the enemy's weapon (a sword,
// a pole, a heavy club or axe, a shield), how fast it moved where they met and which way,
// how good the guard was, where on the blade they met, and whether both hands hold it. The
// blade turns and the right hand goes back with it, sharply, and comes back on a critically
// damped spring, in 0.3 s unless recoil.txt says otherwise. The left hand holds the blade,
// so it goes along.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/BladeBlock.h"
#include "game/NativeWeight.h"

namespace tsv::recoil {

inline constexpr float kDegree = 0.01745329f;
inline constexpr float kAngle = 30.0f * kDegree;  // was 18: too weak (2026-12-02)
//  // a block with one hand: the most a sword gives
inline constexpr float kShift = 12.0f;             // cm the hand goes back then
inline constexpr float kMost = 45.0f * kDegree;    // rad, also for several pushes
inline constexpr float kMostShift = 25.0f;         // cm, the same
inline constexpr float kStep = 0.001f;             // s, so that the frame rate does not matter
inline constexpr float kBothHands = 0.75f;          // of the push
inline constexpr float kSpeed = 800.0f;  // cm/s of the enemy's weapon where they meet: a cut
inline constexpr float kLever = 45.0f;   // cm from the middle of the grip to where they meet
inline constexpr float kSettle = 0.4f;   // s until it is nearly back (recoil.txt)
inline constexpr float kSettleTimes = 5.75f;  // spring times s: back to 5% of its most then

// The old push: only the blade, a little springy (it passes the middle by 1.5%).
inline constexpr float kSpring = 16.0f;  // rad/s
inline constexpr float kDamping = 0.8f;

// How far a push turns the blade (rad), the old way. A perfect parry is nearly solid.
inline float AngleFor(blade::Guard guard, bool twoHands) {
    const float degrees = guard == blade::Guard::Block     ? 18.0f
                          : guard == blade::Guard::Soft    ? 12.0f
                          : guard == blade::Guard::Perfect ? 5.0f
                                                           : 0.0f;
    return degrees * kDegree * (twoHands ? 0.6f : 1.0f);  // the old push, without recoil.txt
}

enum class Weapon { Sword, Pole, Heavy, Shield };

inline const char* Name(Weapon weapon) {
    return weapon == Weapon::Pole     ? "pole"
           : weapon == Weapon::Heavy  ? "heavy weapon"
           : weapon == Weapon::Shield ? "shield"
                                      : "sword";
}

// From the game's type of the thing (EnemyGuard.h), and its length (cm) when the type is not
// known (-1).
inline Weapon ClassOf(int32_t type, float length) {
    switch (type) {
        case 17:  // round shield
        case 18:  // tall shield
        case 56:  // buckler
            return Weapon::Shield;
        case 33:  // mace
        case 50:  // heavy axe
            return Weapon::Heavy;
        case 15:  // spear
        case 16:  // halberd
        case 48:  // pike
        case 53:  // glaive
        case 59:  // staff with blades
            return Weapon::Pole;
        case 7:   // katana
        case 8:   // sabers
        case 9:
        case 44:  // hook swords
        case 45:
        case 49:  // elite sword
            return Weapon::Sword;
        default:
            return length > 150.0f ? Weapon::Pole : Weapon::Sword;
    }
}

// How hard each kind pushes, a sword's being 1.
inline float Mass(Weapon weapon) {
    return weapon == Weapon::Heavy    ? 1.7f
           : weapon == Weapon::Shield ? 1.35f
           : weapon == Weapon::Pole   ? 1.25f
                                      : 1.0f;
}

// Of a block's push. A perfect parry is nearly solid.
inline float GradeShare(blade::Guard guard) {
    return guard == blade::Guard::Block     ? 1.0f
           : guard == blade::Guard::Soft    ? 12.0f / 18.0f
           : guard == blade::Guard::Perfect ? 5.0f / 18.0f
                                            : 0.0f;
}

// Of the time back: a better guard snaps back sooner.
inline float SettleShare(blade::Guard guard) {
    return guard == blade::Guard::Perfect ? 0.6f : guard == blade::Guard::Soft ? 0.85f : 1.0f;
}

// By the enemy's weapon's speed where they met (cm/s). Not known (slower than a move): 1.
inline float SpeedShare(float speed) {
    if (!(speed >= blade::kMoving) || !std::isfinite(speed)) {
        return 1.0f;
    }
    return std::fmin(1.5f, std::fmax(0.75f, 0.5f + 0.5f * speed / kSpeed));
}

// By where on the blade they met (cm from the middle of the grip): far out it turns more and
// moves the hand less. Not known (below 0, or not a number): 1.
inline float TurnShare(float lever) {
    return lever >= 0.0f ? std::fmin(1.4f, std::fmax(0.5f, lever / kLever)) : 1.0f;
}
inline float ShiftShare(float lever) {
    return lever >= 0.0f ? std::fmin(1.4f, std::fmax(0.6f, 2.0f - lever / kLever)) : 1.0f;
}

// recoil.txt's numbers, where they make sense: it never takes the hand from the player for
// long.
inline float ValidStrength(float strength) {
    return std::isfinite(strength) ? std::fmin(3.0f, std::fmax(0.0f, strength)) : 1.0f;
}
inline float ValidSettle(float settle) {
    return std::isfinite(settle) ? std::fmin(0.6f, std::fmax(0.15f, settle)) : kSettle;
}

struct Hit {
    blade::Guard guard = blade::Guard::None;
    bool twoHands = false;
    Weapon weapon = Weapon::Sword;
    float speed = 0.0f;   // cm/s of the enemy's weapon where they met, or 0
    float lever = -1.0f;  // cm from the middle of the grip to there, or below 0
};

struct Kick {
    float angle = 0.0f;   // rad that the blade turns, at the most
    float shift = 0.0f;   // cm that the hand goes back, at the most
    float spring = 0.0f;  // rad/s
    float damping = 1.0f;
    float settle = 0.0f;  // s until it is nearly back, for the log
    float felt = 1.0f;    // times the clash in the controllers (Clash.h Scaled)
};

// The push for a hit. `strength` and `settle` are recoil.txt's. Nothing for no guard.
inline Kick Plan(const Hit& hit, float strength = 1.0f, float settle = kSettle) {
    Kick kick;
    strength = ValidStrength(strength);
    if (hit.guard == blade::Guard::None || !(strength > 0.0f)) {
        return kick;
    }
    const float hard = Mass(hit.weapon) * SpeedShare(hit.speed);
    const float force =
        hard * GradeShare(hit.guard) * (hit.twoHands ? kBothHands : 1.0f) * strength;
    kick.angle = std::fmin(kMost, kAngle * force * TurnShare(hit.lever));
    kick.shift = std::fmin(kMostShift, kShift * force * ShiftShare(hit.lever));
    kick.settle = ValidSettle(settle) * SettleShare(hit.guard);
    kick.spring = kSettleTimes / kick.settle;
    kick.damping = 1.0f;
    kick.felt = std::fmin(1.6f, std::fmax(0.6f, hard));
    return kick;
}

// The old push, without recoil.txt.
inline Kick Legacy(blade::Guard guard, bool twoHands) {
    Kick kick;
    kick.angle = AngleFor(guard, twoHands);
    kick.spring = kSpring;
    kick.damping = kDamping;
    return kick;
}

// How far a spring goes after a push of 1 per s, times its spring: 1/e when critically
// damped, more when it is less damped.
inline float PeakOf(float damping) {
    if (!(damping < 0.999f)) {
        return 0.36787944f;
    }
    const float rest = std::sqrt(1.0f - damping * damping);
    return std::exp(-damping * std::atan2(rest, damping) / rest);
}

class Recoil {
public:
    // `way` is where the blade points, and `push` the way it is pushed (any length), both in
    // the world. The blade turns that way (it cannot along itself), and the hand goes that
    // way. False if nothing could be pushed.
    bool Push(const float way[3], const float push[3], const Kick& kick) {
        if (!(kick.angle >= 0.0f && kick.angle <= kMost) ||
            !(kick.shift >= 0.0f && kick.shift <= kMostShift) ||
            !(kick.spring > 0.0f && kick.spring <= 200.0f) ||
            !(kick.damping > 0.1f && kick.damping <= 2.0f) ||
            !(kick.angle > 0.0f || kick.shift > 0.0f)) {
            return false;
        }
        const float wayLength = std::sqrt(nativeweight::Dot(way, way));
        const float pushLength = std::sqrt(nativeweight::Dot(push, push));
        if (!std::isfinite(wayLength + pushLength) || !(wayLength > 1.0e-3f) ||
            !(pushLength > 1.0e-3f)) {
            return false;
        }
        const float gain = kick.spring / std::fmin(PeakOf(kick.damping), 1.0f);
        bool pushed = false;
        float axis[3];
        nativeweight::Cross(way, push, axis);
        const float size = std::sqrt(nativeweight::Dot(axis, axis));
        // Along the blade there is no way for it to turn.
        if (kick.angle > 0.0f && size > 0.05f * wayLength * pushLength) {
            for (int k = 0; k < 3; ++k) {
                spin_[k] += axis[k] / size * kick.angle * gain;
            }
            pushed = true;
        }
        if (kick.shift > 0.0f) {
            for (int k = 0; k < 3; ++k) {
                slide_[k] += push[k] / pushLength * kick.shift * gain;
            }
            pushed = true;
        }
        if (pushed) {
            spring_ = kick.spring;
            damping_ = kick.damping;
        }
        return pushed;
    }

    // How it is turned now (an axis times an angle) and moved (cm), in the world. False if it
    // is neither.
    bool Update(float dt, float turn[3], float shift[3]) {
        turn[0] = turn[1] = turn[2] = 0.0f;
        shift[0] = shift[1] = shift[2] = 0.0f;
        if (!(dt >= 0.0f && dt <= 0.1f)) {
            *this = Recoil();  // a gap: a menu or a load
            return false;
        }
        const int steps = static_cast<int>(std::ceil(dt / kStep));
        const float h = steps > 0 ? dt / static_cast<float>(steps) : 0.0f;
        for (int n = 0; n < steps; ++n) {
            Step(h, turn_, spin_, kMost);
            Step(h, shift_, slide_, kMostShift);
        }
        // Back, to within 0.06 degrees and half a millimetre: too little to see it stop.
        if (nativeweight::Dot(turn_, turn_) < 1.0e-6f &&
            nativeweight::Dot(spin_, spin_) < 4.0e-4f &&
            nativeweight::Dot(shift_, shift_) < 2.5e-3f &&
            nativeweight::Dot(slide_, slide_) < 0.25f) {
            *this = Recoil();
            return false;
        }
        std::memcpy(turn, turn_, sizeof(turn_));
        std::memcpy(shift, shift_, sizeof(shift_));
        return true;
    }

    bool Update(float dt, float turn[3]) {
        float shift[3];
        return Update(dt, turn, shift);
    }

private:
    // One step of the spring, and no further than `most`: what goes on outward stops there.
    void Step(float h, float at[3], float speed[3], float most) const {
        for (int k = 0; k < 3; ++k) {
            speed[k] += (-spring_ * spring_ * at[k] - 2.0f * damping_ * spring_ * speed[k]) * h;
            at[k] += speed[k] * h;
        }
        const float size = std::sqrt(nativeweight::Dot(at, at));
        if (size > most) {
            float outward = 0.0f;
            for (int k = 0; k < 3; ++k) {
                at[k] *= most / size;
                outward += speed[k] * at[k] / most;
            }
            for (int k = 0; k < 3 && outward > 0.0f; ++k) {
                speed[k] -= outward * at[k] / most;
            }
        }
    }

    float turn_[3] = {};
    float spin_[3] = {};   // rad/s
    float shift_[3] = {};  // cm
    float slide_[3] = {};  // cm/s
    float spring_ = kSpring;
    float damping_ = kDamping;
};

// Turns a sword (rows X, Y, Z along the blade, place) round where the hand holds it.
inline void Apply(const float turn[3], float pivotZ, float sword[16]) {
    const float hold[3] = {0.0f, 0.0f, pivotZ};
    float pivot[3];
    nativedraw::ToModel(hold, sword, pivot);
    for (int row = 0; row < 3; ++row) {
        nativeweight::Turn(turn, sword + row * 4);
    }
    for (int k = 0; k < 3; ++k) {
        sword[12 + k] = pivot[k] - pivotZ * sword[8 + k];
    }
}

// How far along the blade (cm from `pivotZ`, the middle of the grip) a place in the world
// is, on a sword in the world (rows X, Y, Z along the blade, place).
inline float LeverOf(const float sword[16], float pivotZ, const float at[3]) {
    float lever = 0.0f;
    for (int k = 0; k < 3; ++k) {
        lever += (at[k] - sword[12 + k] - sword[8 + k] * pivotZ) * sword[8 + k];
    }
    return std::isfinite(lever) ? lever : -1.0f;
}

}  // namespace tsv::recoil
