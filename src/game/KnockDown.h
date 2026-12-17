#pragma once

// The game's own knock-down, for the head punch (the owner, 2026-12-09: "a hard head punch
// knocks an enemy DOWN, a fall to the ground and get up, not only stun + knock-back").
// No game or Windows code here (knockdown_selftest). The game side is KnockDownGame.cpp.
//
// How the game does it (static RE 2026-12-09, build v1053.9.1110.1020, docs/LIVE-RAGDOLL.md
// section 4):
//   - The damage step (+0x8524E9.., inside +0x8510EF) picks a stun kind for each hit from its
//     tags and the target (esi, -1 none, then the stun kinds 0 Flinch, 1 Stumble, 2 Throw,
//     3 Drown, 4 Immobilize, 5 Wounded, 6 Recover, 7 Dismount; names at +0x17BCAD0), and a
//     jump table (+0x8572C4) writes it into the HIT RECORD's flags (+0x90):
//       Flinch 0x800 (+0xB0 where, +0xC0), Stumble 0x1000 (+0xD0 the way, +0x85A6D0),
//       Throw/Drown/Wounded/Recover 0x2000 (+0xE0 a launch velocity in cm/s, +0xF0; +0x84C740
//       makes it from a speed range and a lift: 300/200, 800/0, 1000/300, 1500/300 cm/s),
//       Immobilize 0x8000, Dismount 0x10000. The victim's stun skill (CNewStunSkill, class
//       0x232, vtable +0x1271258) plays the clip and its get-up from that.
//   - The game's own knock-down CALL is +0x6A37A0(person, velocity): a pooled hit on him with
//     only the Throw flag and the velocity (+0x85A8D0), submitted at once (+0x85A960). Its
//     callers push a man 200 cm/s straight back (his local -X through +0x93FFD0); the script
//     has it too (+0xCF1880). RE-NOTES called it "the blocked-hit maker": 0x2000 is Throw,
//     not Blocked.
//   - Statuses ("affects", person +0x1DE0, 0x28 each; type i is bit 1 << i): 0 Staggered,
//     1 KnockedDown, 2 Bleeding, 3 Poisoned, 4 Burning ... A hit carries the ones its tags
//     give (+0x1C8, 0x18 each, count +0x1D0; tables of rows at +0x1205470): KnockedDown comes
//     from 0x103EB2580AC6116E (4.5 s; a guard break by a heavy, or a request with
//     0x1023BFA0A034D95D), 0xACD0FAFB23E5C4CE (4 s), 0xA48EFA4AA6A3FA70 (2.5 s),
//     0x1441DF03BEA0B39C (3.5 s), 0x1196A903B845BD70 (5 s, a blocked-tag hit). The status is
//     the AI's (who may be finished, who is down); the fall itself is the Throw flag.

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace tsv::knockdown {

// The hit record's stun flags (+0x90), as the damage step's jump table writes them.
inline constexpr uint32_t kFlinchFlag = 0x800;
inline constexpr uint32_t kStumbleFlag = 0x1000;
inline constexpr uint32_t kThrowFlag = 0x2000;
inline constexpr uint32_t kImmobilizeFlag = 0x8000;
inline constexpr uint32_t kDismountFlag = 0x10000;
inline constexpr uint32_t kStunFlags =
    kFlinchFlag | kStumbleFlag | kThrowFlag | kImmobilizeFlag | kDismountFlag;
inline constexpr uint32_t kStatusFlag = 0x100;    // the hit carries statuses (+0x1C8)
inline constexpr uint32_t kModHitFlag = 0x10000000;  // every hit the mod makes carries it

// Hit record fields.
inline constexpr uintptr_t kHitFlags = 0x90;
inline constexpr uintptr_t kHitWhere = 0xB0;     // Flinch
inline constexpr uintptr_t kHitStumble = 0xD0;   // Stumble: the way
inline constexpr uintptr_t kHitLaunch = 0xE0;    // Throw: the velocity, cm/s
inline constexpr uintptr_t kHitStatuses = 0x1C8;  // {type, ms, a, b, source} x 0x18
inline constexpr uintptr_t kHitStatusCount = 0x1D0;
inline constexpr uintptr_t kStatusSize = 0x18;
inline constexpr int kMostStatuses = 16;

// The stun kinds (the enum at +0x17BCAD0).
enum class Kind { None = -1, Flinch, Stumble, Throw, Drown, Immobilize, Wounded, Recover, Dismount };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::None: return "none";
        case Kind::Flinch: return "Flinch";
        case Kind::Stumble: return "Stumble";
        case Kind::Throw: return "Throw (knocked down)";
        case Kind::Drown: return "Drown";
        case Kind::Immobilize: return "Immobilize";
        case Kind::Wounded: return "Wounded";
        case Kind::Recover: return "Recover";
        case Kind::Dismount: return "Dismount";
    }
    return "?";
}

// What a hit record's flags say the game gave him. Throw, Drown, Wounded and Recover share
// one flag: it is reported as Throw, the knock-down.
inline Kind KindOf(uint32_t flags) {
    if (flags & kThrowFlag) return Kind::Throw;
    if (flags & kStumbleFlag) return Kind::Stumble;
    if (flags & kDismountFlag) return Kind::Dismount;
    if (flags & kImmobilizeFlag) return Kind::Immobilize;
    if (flags & kFlinchFlag) return Kind::Flinch;
    return Kind::None;
}

// The status types (bit 1 << type; names by +0x830270).
inline const char* StatusName(int type) {
    static const char* const kNames[] = {"Staggered", "KnockedDown", "Bleeding", "Poisoned",
                                         "Burning",   "Hallucinating", "Weakened", "Wary",
                                         "Blinded"};
    return type >= 0 && type < static_cast<int>(sizeof(kNames) / sizeof(kNames[0])) ? kNames[type]
                                                                                     : "other";
}
inline constexpr int kStaggered = 0;
inline constexpr int kKnockedDown = 1;

// The probe logs a hit on a person when the game gave him a Throw, Immobilize or Dismount, a
// Staggered/KnockedDown status, or a Stumble on a hit that is not the mod's. Not a Flinch:
// the game's own combo hits carry one each (03C00841), nor the mod's own hits' Stumble (every
// one of them carries 0x1000: 11C01041, the damage step's default kind for a hit without
// tags). `statuses` is the bit mask of the status types on the hit.
inline bool WorthLogging(uint32_t flags, uint32_t statuses) {
    if (flags & (kThrowFlag | kImmobilizeFlag | kDismountFlag)) {
        return true;
    }
    if (statuses & ((1u << kStaggered) | (1u << kKnockedDown))) {
        return true;
    }
    return (flags & kStumbleFlag) != 0 && (flags & kModHitFlag) == 0;
}

// Whether a game function's first bytes are the game's, or the jump of a hook of the mod's own
// (SafetyHook: E9 rel32, or FF 25 for a far one). HitLog.cpp hooks the knock-down's entry at every
// start, so a plain comparison refused every knock-down and stumble from 2026-12-09 to 2026-12-17.
// Only for a function whose later bytes are checked too.
enum class Entry { Wrong, Plain, Hooked };
inline Entry EntryOf(const uint8_t* got, const uint8_t* want, size_t size) {
    bool same = size > 0;
    for (size_t i = 0; i < size; ++i) {
        same = same && got[i] == want[i];
    }
    if (same) {
        return Entry::Plain;
    }
    const bool jump = size >= 5 && (got[0] == 0xE9 || (got[0] == 0xFF && got[1] == 0x25));
    return jump ? Entry::Hooked : Entry::Wrong;
}

// --- The head punch's request ----------------------------------------------------------------

// The throw's speed: the game's own knock-down call pushes 200 cm/s, its lightest tagged
// throw 300 with a 200 lift, its explosions up to 1500 with 300. A head punch at head_speed
// throws at 300, a faster fist up to 800; the lift is the light throw's.
inline constexpr float kThrowLeast = 300.0f;  // cm/s
inline constexpr float kThrowMost = 800.0f;
inline constexpr float kThrowLift = 200.0f;
inline constexpr float kThrowPerSpeed = 0.5f;  // cm/s of throw per cm/s of fist over head_speed

inline float ThrowSpeed(float fist, float least) {
    if (!std::isfinite(fist) || !std::isfinite(least)) {
        return kThrowLeast;
    }
    const float over = fist > least ? fist - least : 0.0f;
    const float s = kThrowLeast + kThrowPerSpeed * over;
    return s < kThrowMost ? s : kThrowMost;
}

// The punch's way on the ground: the fist's velocity, or (when it is too slow to tell, or not
// finite) from Jin to him. False if neither gives a way.
inline bool WayOf(const float fist[3], const float fromJin[2], float out[2]) {
    const auto unit = [&](float x, float y) {
        const float len = std::sqrt(x * x + y * y);
        if (!(std::isfinite(len) && len > 1e-3f)) {
            return false;
        }
        out[0] = x / len;
        out[1] = y / len;
        return true;
    };
    if (fist && std::isfinite(fist[0]) && std::isfinite(fist[1]) &&
        std::sqrt(fist[0] * fist[0] + fist[1] * fist[1]) >= 5.0f && unit(fist[0], fist[1])) {
        return true;
    }
    return fromJin && unit(fromJin[0], fromJin[1]);
}

// The Throw request's velocity (cm/s, world, w 0) along `way` (unit, on the ground).
inline void ThrowVelocity(const float way[2], float speed, float out[4]) {
    out[0] = way[0] * speed;
    out[1] = way[1] * speed;
    out[2] = kThrowLift;
    out[3] = 0.0f;
}

// The Stumble request's way (unit, world, w 0), as the damage step passes it.
inline void StumbleWay(const float way[2], float out[4]) {
    out[0] = way[0];
    out[1] = way[1];
    out[2] = 0.0f;
    out[3] = 0.0f;
}

}  // namespace tsv::knockdown
