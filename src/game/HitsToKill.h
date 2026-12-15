#pragma once

// Hits to kill (damage.txt, 2026-12-08): a weapon strike that lands does at least a set share of
// the enemy's most health, so that every enemy dies in a known number of strikes. The owner,
// after bout 240: "It takes too many weapon strikes to kill enemies. It should take 4 max, no
// matter what the mode is ... maybe 5 for the brutes and 6 or 7 for the Oni", and "even bosses
// should be like 5 hits because they're going to be so difficult to actually hit (they guard)".
// No game code here, so it is tested on its own (tests/hits_to_kill_selftest.cpp); the game's
// side is HitsToKillGame.cpp, and RealHit and the damage hook use it.
//
// Before (the logs of 2026-12-08, every real hit's "went from X to Y health" over the enemy's
// most): a plain 138-health enemy lost 0.044 of it a hit (about 23 strikes), a 75 or 84 one in
// the intro's big battle (its 1/3) 0.08 (about 12); an OniBerserker 0.043 (23), an OniShieldman
// 0.020 (50), an OniBrute 0.021 (47). The divisors stack: the big battle's 1/3, the tanto's 0.5,
// the swapped Oni's `hits` 2.5 and the game's own share of a hit on him (1/3, legends).
//
// The rule: a strike's amount is at least `floor` = most health / N, N by the enemy's class:
//   normal 5; brute 6 (the game's heavy body: Brute, HeavyShieldman(2), HeavyAxeman,
//   FireLancer); oni 8 (the Oni tribe: OniBerserker, OniShieldman, OniArcher, UnaThrall);
//   oni_brute 9 (Oni and heavy: OniBrute); elite 8, or the class's own if more (OniBruteElite
//   9); boss 6 (the duelists, warlords and Legends bosses: they guard, so a strike is hard won).
//   (0.2: x1.25 of 4 5 6 7 6 5, halves rounded up.)
// Shieldmen without the heavy body count as normal. Swapped Oni are judged by their new
// archetype. Stronger strikes do more: the floor times the strike's power and part (DamagePower
// factor: a heavy swing, the neck, the head), up to `bonus` (2: never fewer than half of N); a
// weak strike that passed the gates is still one strike (the floor). Whatever the divisors made
// of it, never less than the floor. The game's damage step then lands at least the floor too
// (its own share on an Oni and its armour are made up there).
//
// Difficulty (the game's index, +0x51F3A0: 0 easy, 1 normal, 2 hard, 3 lethal): easy one strike
// fewer. Harder ones would be one more, but the owner asked for "4 max for now", so that is only
// with `difficulty on`; `difficulty off` ignores it.
//
// The owner, 2026-12-15 (headset, hard): "I can hit enemies too easily and they die too
// quickly." The log (08:56 to 09:06): 11 kills, 8 of them one-hit sure kills (6 perfect-parry
// dash-kills, 1 challenge flash on an OniBerserker 17.5 m away, 1 Iai dash), the other 3 by the
// game's finisher once his health was under the weapon's 25 (an OniArcher of 75 after 6 strikes,
// not 8; a Shieldman of 70 after 4, not 5); and swings at x0.40 power did a full strike. Now:
//   - `least` (0.6): a strike under power x1 does the floor times its power, never under `least`
//     of it (a tap at x0.40 is 0.6 of a strike, a firm swing at x1 a whole one; `least 1` is the
//     old rule, every strike that passed the gates the whole floor);
//   - `special` (3): the sure kills (the perfect parry's or dodge's dash-kill, the challenge's
//     flashes and chain) kill a normal enemy outright, but a brute, an Oni, an elite or a boss
//     takes at most `special` strikes' worth (SureAmount; 0: no limit, as before);
//   - the finisher's "would kill" follows N (RealHit.cpp, FinisherKills), not the weapon's 25.
//
// damage.txt: on without it. Its words, on any line: "hits off" (or "off"), "hits normal 4",
// "hits brute 5", "hits oni 6", "hits oni_brute 7", "hits elite 6", "hits boss 5" (1 to 20),
// "bonus 2" (1 to 4; 1: every strike the floor), "difficulty on|easier|off" (easier by default),
// "least 0.6" (0.1 to 1), "special 3" (0 to 20; 0 no limit).

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/EliteBoss.h"

namespace tsv::hitskill {

enum class Kind : uint8_t { Normal, Brute, Oni, OniBrute, Elite, Boss, Count };
inline constexpr int kKinds = static_cast<int>(Kind::Count);

inline const char* Name(Kind k) {
    switch (k) {
        case Kind::Brute: return "brute";
        case Kind::Oni: return "oni";
        case Kind::OniBrute: return "oni_brute";
        case Kind::Elite: return "elite";
        case Kind::Boss: return "boss";
        default: return "normal";
    }
}

// The game's flags (AnimalKind.h's table, LegendsEnemies.h's names).
inline constexpr uint32_t kBodyHeavy = 0x10;
inline constexpr uint32_t kTribeOni = 0x8000;

inline constexpr int kDefaultHits[kKinds] = {5, 6, 8, 9, 8, 6};  // x1.25, half up (owner 2026-12-09): was 4 5 6 7 6 5
inline constexpr int kLeastHits = 1, kMostHits = 20;
inline constexpr float kDefaultBonus = 2.0f;
// The weakest strike's share of the floor (2026-12-15): power x0.40 (a tap) did a whole strike.
inline constexpr float kDefaultLeast = 0.6f;
inline constexpr float kLeastLow = 0.1f;
// The sure kills on the tough classes: at most this many strikes' worth (2026-12-15).
inline constexpr int kDefaultSpecial = 3;

enum class Difficulty : uint8_t { Easier, On, Off };

struct Config {
    bool on = true;
    int hits[kKinds] = {kDefaultHits[0], kDefaultHits[1], kDefaultHits[2],
                        kDefaultHits[3], kDefaultHits[4], kDefaultHits[5]};
    float bonus = kDefaultBonus;
    Difficulty difficulty = Difficulty::Easier;
    float least = kDefaultLeast;   // the weakest strike's share of the floor (1: the floor)
    int special = kDefaultSpecial;  // the sure kills on brutes, Oni, elites, bosses (0: no limit)
};

inline bool operator==(const Config& a, const Config& b) {
    for (int i = 0; i < kKinds; ++i) {
        if (a.hits[i] != b.hits[i]) return false;
    }
    return a.on == b.on && a.bonus == b.bonus && a.difficulty == b.difficulty &&
           a.least == b.least && a.special == b.special;
}

inline Config Parse(const std::string& text) {
    Config c;
    std::string words[96];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 96; ++i) {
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
        if (at >= count) return false;
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v) || v < low || v > high) return false;
        *out = v;
        return true;
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "hits" && i + 1 < count) {
            const std::string& k = words[i + 1];
            if (k == "off") {
                c.on = false;
                continue;
            }
            int kind = -1;
            for (int j = 0; j < kKinds; ++j) {
                if (k == Name(static_cast<Kind>(j))) kind = j;
            }
            if (k == "onibrute" || k == "oni-brute") kind = static_cast<int>(Kind::OniBrute);
            float v = 0.0f;
            if (kind >= 0 && number(i + 2, static_cast<float>(kLeastHits),
                                    static_cast<float>(kMostHits), &v)) {
                c.hits[kind] = static_cast<int>(std::lround(v));
            }
        } else if (w == "bonus") {
            number(i + 1, 1.0f, 4.0f, &c.bonus);
        } else if (w == "least") {
            number(i + 1, kLeastLow, 1.0f, &c.least);
        } else if (w == "special") {
            float v = 0.0f;
            if (number(i + 1, 0.0f, static_cast<float>(kMostHits), &v)) {
                c.special = static_cast<int>(std::lround(v));
            }
        } else if (w == "difficulty" && i + 1 < count) {
            const std::string& k = words[i + 1];
            if (k == "on") c.difficulty = Difficulty::On;
            else if (k == "off") c.difficulty = Difficulty::Off;
            else if (k == "easier") c.difficulty = Difficulty::Easier;
        }
    }
    return c;
}

// The class by the body and tribe alone (no rank).
inline Kind BodyKind(uint32_t flags) {
    const bool heavy = (flags & kBodyHeavy) != 0, oni = (flags & kTribeOni) != 0;
    return oni ? (heavy ? Kind::OniBrute : Kind::Oni) : heavy ? Kind::Brute : Kind::Normal;
}

// The class: a boss or an elite by EliteBoss.h's rank, else by the body. `flags`: the game's
// flags of `archetype` now (a swapped enemy by his new one).
inline Kind KindOf(uint32_t flags, int32_t archetype) {
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    if (rank == eliteboss::Rank::Boss) return Kind::Boss;
    if (rank == eliteboss::Rank::Elite) return Kind::Elite;
    return BodyKind(flags);
}

// What the game's difficulty index (0 easy, 1 normal, 2 hard, 3 lethal; -1 not known) adds.
inline int DifficultyStep(Difficulty mode, int difficulty) {
    if (mode == Difficulty::Off || difficulty < 0 || difficulty > 3) return 0;
    const int step = difficulty == 0 ? -1 : difficulty >= 2 ? 1 : 0;
    return mode == Difficulty::Easier && step > 0 ? 0 : step;
}

// N: how many average strikes kill him. An elite takes the more of `elite` and his body's.
inline int HitsFor(const Config& c, uint32_t flags, int32_t archetype, int difficulty,
                   Kind* kind = nullptr) {
    const Kind k = KindOf(flags, archetype);
    if (kind) *kind = k;
    int n = c.hits[static_cast<int>(k)];
    if (k == Kind::Elite) {
        const int body = c.hits[static_cast<int>(BodyKind(flags))];
        n = body > n ? body : n;
    }
    n += DifficultyStep(c.difficulty, difficulty);
    return n < kLeastHits ? kLeastHits : n > kMostHits ? kMostHits : n;
}

// The least a strike does on an enemy of `most` health: N of them kill him (a hair over most / N,
// so that float sums do not leave him a crumb). 0 when his most health is not known.
inline float Floor(float most, int n) {
    if (!std::isfinite(most) || !(most > 0.0f) || n < 1) return 0.0f;
    return most / static_cast<float>(n) * 1.0005f;
}

// A strike's amount: what the chain made of it (`amount`, after every divisor), raised to the
// floor times its power and part (`factor`, DamagePower's power times part; 1 when not known),
// that times at most `bonus` and never under `weakest` (Config::least; 1: never under the floor).
inline float Least(float floor, float factor, float bonus, float weakest = 1.0f) {
    if (!(floor > 0.0f)) return 0.0f;
    float f = std::isfinite(factor) ? factor : 1.0f;
    const float most = std::isfinite(bonus) && bonus >= 1.0f ? bonus : 1.0f;
    const float low = std::isfinite(weakest) && weakest >= kLeastLow
                          ? (weakest > 1.0f ? 1.0f : weakest)
                          : 1.0f;
    f = f < low ? low : f > most ? most : f;
    return floor * f;
}
inline float Strike(float amount, float floor, float factor, float bonus, float weakest = 1.0f) {
    const float least = Least(floor, factor, bonus, weakest);
    if (!(least > 0.0f)) return amount;
    return std::isfinite(amount) && amount > least ? amount : least;
}

// A sure kill's amount (`amount`: his health and more) on a `kind` whose floor is `floor`: a
// normal enemy keeps it; a brute, an Oni, an elite or a boss takes at most `special` floors (a
// kill only when he is that low). `special` 0 or no floor: as it was.
inline float SureAmount(Kind kind, float amount, float floor, int special) {
    if (kind == Kind::Normal || special <= 0 || !(floor > 0.0f) || !std::isfinite(amount)) {
        return amount;
    }
    const float most = floor * static_cast<float>(special);
    return amount > most ? most : amount;
}

// Whether a landed strike is a killing one, for the game's finisher (RealHit.cpp): the strike
// itself (`amount`) kills him; or, only when no floor was set for this hit (`floored` false:
// hits to kill off, or his most health not known), the game's own attack (`plain`) would.
// Before 2026-12-15 the weapon's 25 counted always: an Oni of 75 died to the finisher at 22.
inline bool FinisherKills(float before, float amount, float plain, bool floored) {
    if (!(before > amount)) return true;
    return !floored && !(before > plain);
}

// At the game's damage function: `amount` (below 0 is damage) raised so that at least `floor`
// (the strike's Least) lands. A heal, no damage, the game's killing blow and nonsense stay as they are.
inline constexpr float kKillAmount = -1.0e6f;
inline float AtLeast(float amount, float floor) {
    if (!std::isfinite(amount) || !(amount < 0.0f) || amount <= kKillAmount || !(floor > 0.0f)) {
        return amount;
    }
    return -amount < floor ? -floor : amount;
}

}  // namespace tsv::hitskill
