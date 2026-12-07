#pragma once

// Who is an elite or a boss, by the game's own archetype (the int at person +0x3E84) and its
// flags (the table at +0x1821E80, read by +0xB3E4B0; AnimalKind.h). For the charge punch, which
// must not kill an elite or a boss with one hit (HAND-TO-HAND H4), and for legends_enemies.txt's
// log (LegendsEnemiesGame.cpp). No game code here: tested on its own (elite_boss_selftest).
// Research: captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md section 4.
//
// [static, build v1053.9.1110.1020] The flag bits are named by the 32 strings after the 82
// archetype names (+0x17CA880):
//   OniElite 0x400000   OniBruteElite, OniShieldmanElite, OniLordElite, OniArcherElite (69-72)
//   Duelist  0x1000000  Khan 7, Samurai 13, the WarlordShieldman family (33, 35, 36, 40, 45),
//                       Ronin 46, WeaponMaster 73, BloodBrute 75, IkiFinalBoss 76: the game's
//                       boss and duel flag
// Some carry neither and are named here: the story's elites EliteSwordman 41 and EliteSwordman2
// 58, and the Legends bosses Crowmaster 53, Una 56, Uchitsune 57 and OniLord 62.

#include <cmath>
#include <cstdint>

namespace tsv::eliteboss {

inline constexpr uint32_t kOniElite = 0x400000;
inline constexpr uint32_t kDuelist = 0x1000000;

inline constexpr int32_t kEliteSwordman = 41, kEliteSwordman2 = 58;
inline constexpr int32_t kCrowmaster = 53, kUna = 56, kUchitsune = 57, kOniLord = 62;

enum class Rank : uint8_t { Normal, Elite, Boss };

inline const char* RankName(Rank r) {
    return r == Rank::Boss ? "boss" : r == Rank::Elite ? "elite" : "normal";
}

// `flags`: the game's flags of `archetype` (read from its table at the time, so a swapped enemy
// is judged by his new archetype). A boss before an elite.
inline Rank RankOf(uint32_t flags, int32_t archetype) {
    if ((flags & kDuelist) || archetype == kCrowmaster || archetype == kUna ||
        archetype == kUchitsune || archetype == kOniLord) {
        return Rank::Boss;
    }
    if ((flags & kOniElite) || archetype == kEliteSwordman || archetype == kEliteSwordman2) {
        return Rank::Elite;
    }
    return Rank::Normal;
}

// The rule itself: an elite or a boss, by the flags or by the list.
inline bool IsEliteOrBoss(uint32_t flags, int32_t archetype) {
    return RankOf(flags, archetype) != Rank::Normal;
}

// The charge punch's whole rule (research section 4): never one hit on an elite or a boss, or on
// anyone whose most health is over `cap`. 300 still lets the heavy axeman (300) be one-shot. A
// most health not read (NaN, 0 or less) does not count.
inline constexpr float kHealthCap = 300.0f;
inline bool OneHitProof(uint32_t flags, int32_t archetype, float mostHealth,
                        float cap = kHealthCap) {
    return IsEliteOrBoss(flags, archetype) ||
           (std::isfinite(mostHealth) && mostHealth > 0.0f && mostHealth > cap);
}

}  // namespace tsv::eliteboss
