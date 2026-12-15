#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/AnimalKind.h"

// The Legends Oni's abilities on our Oni (oni.txt `abilities`; 2026-12-15, feat/legends-oni-real;
// the research: docs/LEGENDS-ENEMIES.md "Phase 4"). Pure: which Oni has which ability, when he may
// use it, and the lob that lands it on the samurai. The game's side: OniAbilitiesGame.cpp.
//
// What the game has [static, build v1053.9.1110.1020]:
// - **OniArrowMortar** (ammo 5) and **OniShieldMolotov** (ammo 26) are ammo kinds of the game's one
//   ammo spawn (+0xBABA70, SmokeAtPoint.h): the Oni archer's arrow shot high that rains fragments
//   (`OniArrowMortarFragment`, ammo 6), and the Oni shieldman's fire bottle (`OniShieldMolotovFire`
//   its fire). The spawn makes them from the game's global object slots (0xF and 0x2E), which a
//   script fills: in single player they may be empty, so each has a story stand-in that is
//   (the Mongols' fire arrow, ammo 1; their fire bottle, ammo 16).
// - **OniCharge** / **OniChargeBackDash** / **OniTeleportDash** are bits of an AI action mask
//   (0x20000, 0x10000, 0x4: +0x82EC00 names them beside Nock, Pull, GrenadePrime, DaggerThrow).
//   They are moves of the Legends Oni's own move sets (their behaviour data), not code the mod can
//   call: not built.
// - **OniAura** is only a name in the game's list of effect-script names (beside
//   GhostParticleSystem and ShamanBuffReactEffect); no code reads it and no resident particle
//   system is called that (the psys index found none). The red tone (legends_world.txt) stays the
//   aura: not built.
namespace tsv::oniabilities {

inline constexpr const char* kName = "oni";

enum class Ability : uint8_t { None, ArrowMortar, ShieldMolotov };

inline const char* AbilityName(Ability a) {
    switch (a) {
        case Ability::ArrowMortar: return "arrow mortar (OniArrowMortar)";
        case Ability::ShieldMolotov: return "shield molotov (OniShieldMolotov)";
        default: return "none";
    }
}

// The ammo kinds (TorsoGadgets.h AmmoName).
inline constexpr int kAmmoFireArrow = 1;
inline constexpr int kAmmoOniArrowMortar = 5;
inline constexpr int kAmmoBottleMongol = 16;
inline constexpr int kAmmoOniShieldMolotov = 26;

// The ammo an ability throws: the Legends one, else its story stand-in (the template not loaded).
inline int AmmoFor(Ability a, bool legendsLoaded) {
    switch (a) {
        case Ability::ArrowMortar: return legendsLoaded ? kAmmoOniArrowMortar : kAmmoFireArrow;
        case Ability::ShieldMolotov: return legendsLoaded ? kAmmoOniShieldMolotov : kAmmoBottleMongol;
        default: return -1;
    }
}
inline int LegendsAmmo(Ability a) { return AmmoFor(a, true); }
inline int StandInAmmo(Ability a) { return AmmoFor(a, false); }

namespace detail {
constexpr bool Same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
constexpr int32_t ArchetypeOf(const char* name) {
    for (int i = 0; i < animal::kArchetypes; ++i) {
        if (Same(animal::kTable[i].name, name)) return i;
    }
    return -1;
}
}  // namespace detail

inline constexpr int32_t kOniArcher = detail::ArchetypeOf("OniArcher");
inline constexpr int32_t kOniArcherElite = detail::ArchetypeOf("OniArcherElite");
inline constexpr int32_t kOniShieldman = detail::ArchetypeOf("OniShieldman");
inline constexpr int32_t kOniShieldmanElite = detail::ArchetypeOf("OniShieldmanElite");
static_assert(kOniArcher >= 0 && kOniArcherElite >= 0 && kOniShieldman >= 0 && kOniShieldmanElite >= 0,
              "the Oni archetypes are in AnimalKind.h's table");

// Which ability an Oni archetype has (the Legends roles: the archer's mortar, the shieldman's
// molotov); the brutes and berserkers none the mod can give.
inline Ability AbilityOf(int32_t archetype) {
    if (archetype == kOniArcher || archetype == kOniArcherElite) return Ability::ArrowMortar;
    if (archetype == kOniShieldman || archetype == kOniShieldmanElite) return Ability::ShieldMolotov;
    return Ability::None;
}

// When an ability is used: the samurai between `nearM` and `farM` (flat) of him, the Oni targeting
// the samurai, at most once each `everyMs` an Oni, and no Oni's ability within `gapMs` of the last
// one (anyone's), so a group never throws all at once.
struct Rule {
    float nearM;
    float farM;
    uint32_t everyMs;
    float seconds;  // the lob's flight time
    int shots;      // projectiles a use (the stand-in mortar's arrows fall round the samurai)
    float spreadCm; // how far round the samurai each lands (the first on him)
};
inline constexpr Rule kMortar{12.0f, 45.0f, 14000, 2.4f, 3, 250.0f};
inline constexpr Rule kMolotov{5.0f, 18.0f, 16000, 1.1f, 1, 0.0f};
inline constexpr uint32_t kGapMs = 3000;
inline constexpr uint32_t kFirstMs = 4000;  // an Oni waits this long after he became one
inline constexpr float kHandUpCm = 170.0f;  // the throw leaves from about his hand raised
inline constexpr float kHandForwardCm = 60.0f;
inline constexpr float kArrowDamage = 20.0f;  // a stand-in arrow's hit when its template sets none

inline const Rule& RuleOf(Ability a) { return a == Ability::ArrowMortar ? kMortar : kMolotov; }

enum class Why : uint8_t { Yes, NoAbility, Near, Far, NotTargeting, Resting, Gap, Waking, Count };

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Yes: return "yes";
        case Why::NoAbility: return "no ability";
        case Why::Near: return "the samurai too near";
        case Why::Far: return "the samurai too far";
        case Why::NotTargeting: return "not targeting the samurai";
        case Why::Resting: return "used it lately";
        case Why::Gap: return "another Oni's just now";
        case Why::Waking: return "just became Oni";
        default: return "?";
    }
}

// `sinceOwnMs`: since this Oni's last use (UINT64_MAX never); `sinceAnyMs` since anyone's;
// `sinceOniMs` since he became Oni.
inline Why May(Ability a, float distM, bool targeting, uint64_t sinceOwnMs, uint64_t sinceAnyMs,
               uint64_t sinceOniMs) {
    if (a == Ability::None) return Why::NoAbility;
    const Rule& r = RuleOf(a);
    if (sinceOniMs < kFirstMs) return Why::Waking;
    if (!(distM >= r.nearM)) return Why::Near;
    if (distM > r.farM) return Why::Far;
    if (!targeting) return Why::NotTargeting;
    if (sinceOwnMs < r.everyMs) return Why::Resting;
    if (sinceAnyMs < kGapMs) return Why::Gap;
    return Why::Yes;
}

// The lob from `from` to `to` (cm, z up) in `seconds` under gravity `gz` (cm/s^2, negative): the
// launch velocity. False if not sane.
inline bool Lob(const float from[3], const float to[3], float gz, float seconds, float out[3]) {
    if (!(seconds > 0.05f) || !std::isfinite(gz) || !(gz < 0.0f)) return false;
    for (int k = 0; k < 2; ++k) out[k] = (to[k] - from[k]) / seconds;
    out[2] = (to[2] - from[2] - 0.5f * gz * seconds * seconds) / seconds;
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// Where shot `i` of a use lands: the first on the samurai, the others round him at `spreadCm`,
// turned by `turn` (radians: a different ring each use).
inline void LandingOf(const float target[3], int i, int shots, float spreadCm, float turn, float out[3]) {
    std::memcpy(out, target, sizeof(float) * 3);
    if (i <= 0 || shots <= 1 || !(spreadCm > 0.0f)) return;
    const float a = turn + 6.2831853f * static_cast<float>(i - 1) / static_cast<float>(shots - 1);
    out[0] += spreadCm * std::cos(a);
    out[1] += spreadCm * std::sin(a);
}

// Where the throw leaves: his place raised to about the hand and a little toward the samurai.
inline void HandOf(const float oni[3], const float samurai[3], float out[3]) {
    const float dx = samurai[0] - oni[0], dy = samurai[1] - oni[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    out[0] = oni[0] + (d > 1.0f ? dx / d * kHandForwardCm : 0.0f);
    out[1] = oni[1] + (d > 1.0f ? dy / d * kHandForwardCm : 0.0f);
    out[2] = oni[2] + kHandUpCm;
}

}  // namespace tsv::oniabilities
