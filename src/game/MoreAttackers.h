#pragma once

// More enemies attack at once (more_attackers.txt). The game's encounter director lets a
// few melee enemies attack at a time, by a budget, and a few archers, by a count. This
// raises both, lets archers shoot while the melee enemies attack, and keeps archers out
// of the melee attack slots. See "Enemies who attack" in docs/RE-NOTES.md. No game or Windows code here, so the logic can be tested on its own
// (more_attackers_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace tsv::attackers {

// .rdata, floats. Each has only the users named, so a change affects nothing else.
// The melee budget against the player, by how many are in the fight (0 to 10). Used at
// +0xAE8D22 and +0xAEBB7A (the cost of a group of attackers is compared with it).
inline constexpr uintptr_t kMeleeBudget = 0x1222760;
inline constexpr int kBudgets = 11;
inline constexpr float kGameBudget[kBudgets] = {5, 5, 5, 5, 6, 6, 7, 7, 8, 8, 9};
// The most archers that shoot at once, by difficulty (0 to 3); the second table when
// +0x51F320 is true. Read at +0xAE9932 and +0xAE994C only. The count is the smaller of
// this and the archers' distance weights (1 near, 0 at 60 m), rounded at random.
inline constexpr uintptr_t kArchers = 0x12228C0;  // and +0x10 for the second table
inline constexpr int kArcherCounts = 8;
inline constexpr float kGameArchers[kArcherCounts] = {1.5f, 1.75f, 2.5f, 4.0f,
                                                       2.5f, 2.75f, 3.5f, 5.0f};
// `test al,al; je +0x13` at +0xAE99C6: with a settings byte (+0xA0) on, only one archer
// may shoot at the player. The je becomes a jmp, so that rule is skipped.
inline constexpr uintptr_t kOneArcher = 0xAE99C8;
inline constexpr uint8_t kJe = 0x74, kJmp = 0xEB;

// Archers not counted. The melee chooser (+0xAE8AC0) scores each group by a rule that
// depends on the kind of wave now running: a byte per kind at +0xAE9078 (0 to 17), read
// at +0xAE8B5C, picks it. 0 (a melee wave runs) prefers groups of 4 and new faces; 1 (an arrow wave and most
// others) prefers one attacker, and may give the last wave's attackers again (+0xAE8EA6).
// So while archers shoot, the next melee wave is one enemy: an archer takes the slots.
// The byte of the arrow wave (kind 2) becomes 0, the melee wave's rule.
inline constexpr uintptr_t kWaveRules = 0xAE9078;
inline constexpr int kWaveKinds = 18;
inline constexpr uint8_t kGameWaveRules[kWaveKinds] = {0, 2, 1, 2, 1, 1, 2, 1, 1,
                                                       1, 2, 1, 2, 1, 2, 2, 2, 0};
inline constexpr int kArrowWave = 2;
inline constexpr uintptr_t kArrowRule = kWaveRules + kArrowWave;
inline constexpr uint8_t kMeleeRule = 0, kOtherRule = 1;

// Crowds. A melee wave's attackers are a list that the script (SET_MELEE_ATTACK_WAVE) or
// the game gives SetMeleeWave (+0xAF2B00): the list gets role 0 (attack), every other
// member role 2 (wait, circling). The game's chooser makes groups of 1 to 4 (+0xAEC53D),
// and the script's waves in bouts 17 to 19 had one attacker. The mod adds the nearest
// melee members that the game's own candidate search (+0xAE9DB0 MeleeCandidates, the chooser's first
// step: melee kinds only, within about 10 m of the nearest) gives, up to this many.
inline constexpr int kDefaultCrowd = 6;
inline constexpr int kMostCrowd = 16;

// A melee wave ends when its attackers have made this many attacks (+0xCC70D6, wave
// +0x6F8 against +0x730), or 10 s after the first, 5 s after the last, 4 s with none
// (+0x1222208). The most is a table by difficulty (8 of 3 records, +0x1808140, 0x70
// apart; each 0x24 bytes, the int at +4), through the pointers at +0x1808C60 (read only at
// +0xAF2BC4), and the wave reads it again every update (+0xCD3120), between the records
// by a number from +0xAE7230 (their keys are 2, 3 and 5; what it counts is not known). With one attacker the
// wave ended after 3 to 6 attacks, about every 3 s, and every enemy waited while the
// script chose the next. More attackers would end it sooner: the most is multiplied.
inline constexpr uintptr_t kMostAttacks = 0x1808140;
inline constexpr uintptr_t kMostAttacksPointers = 0x1808C60;
inline constexpr int kDifficulties = 8, kAttackRecords = 3;
inline constexpr uintptr_t kDifficultyStride = 0x70, kRecordStride = 0x24, kRecordMost = 4;
inline constexpr int32_t kGameMostAttacks[kDifficulties][kAttackRecords] = {
    {3, 4, 6}, {3, 6, 9}, {4, 6, 9}, {5, 7, 9}, {3, 4, 6}, {3, 6, 9}, {6, 8, 10}, {7, 9, 12}};
inline constexpr float kDefaultAttacks = 2.0f;
inline constexpr float kMostTimes = 5.0f;
inline constexpr int32_t kMostAttacksEver = 99;

inline constexpr uintptr_t MostAttacksAt(int difficulty, int record) {
    return kMostAttacks + difficulty * kDifficultyStride + record * kRecordStride + kRecordMost;
}

// What more_attackers.txt asks for: "<melee> <archers> <together> <free archers> <crowd>
// <attacks>", all optional.
inline constexpr float kDefaultMelee = 3.0f;    // added to each budget
inline constexpr float kDefaultArchers = 2.0f;  // added to each archer count
inline constexpr float kMostMelee = 20.0f;      // 20 or more lets any group of 4 attack
inline constexpr float kMostArchers = 6.0f;
inline constexpr float kMostBudget = 99.0f;
inline constexpr float kMostCount = 10.0f;

struct Settings {
    float melee = kDefaultMelee;
    float archers = kDefaultArchers;
    bool together = true;  // archers shoot during the melee enemies' attacks
    bool free = true;      // archers are not counted in the melee attack slots
    int crowd = kDefaultCrowd;        // a melee wave gets up to this many attackers (0, 1: off)
    float attacks = kDefaultAttacks;  // times as many attacks before a melee wave ends
};

// A number from the file, or the default when there is none or it is not a number. Out of
// range is held to the range.
inline float Valid(float value, float fallback, float most) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < 0.0f ? 0.0f : (value > most ? most : value);
}

// The file's text, which may be empty. Numbers are separated by spaces or new lines.
inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* at = text;
    float read[6] = {};
    int n = 0;
    while (n < 6 && *at) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;  // not a number here: a separator, or a word
            continue;
        }
        read[n++] = value;
        at = end;
    }
    if (n > 0) s.melee = Valid(read[0], kDefaultMelee, kMostMelee);
    if (n > 1) s.archers = Valid(read[1], kDefaultArchers, kMostArchers);
    if (n > 2) s.together = read[2] != 0.0f;
    if (n > 3) s.free = read[3] != 0.0f;
    if (n > 4) s.crowd = static_cast<int>(Valid(read[4], kDefaultCrowd, kMostCrowd));
    if (n > 5) s.attacks = std::fmax(Valid(read[5], kDefaultAttacks, kMostTimes), 1.0f);
    return s;
}

// The melee chooser's score of a group, lower is better [static, +0xAEB5A0], without the
// distance and the two smaller terms: how far its cost is from the budget (0 within 2,
// up to 3 at 5 or more away, curve .data +0x18090C8) and its size (+0x1222710 under the
// "other" rule, +0x1222740 under the melee rule). Only for the tests: it shows why a big
// budget alone gives one attacker while an arrow wave runs, and groups of 4 after the fix.
inline float GroupScore(float budget, float cost, int size, uint8_t rule) {
    const float gap = std::fabs(budget - cost);
    const float off = gap <= 2.0f ? 0.0f : (gap >= 5.0f ? 3.0f : gap - 2.0f);
    static constexpr float kOther[4] = {0.0f, 0.5f, 1.0f, 1.5f};
    static constexpr float kMelee[4] = {0.0f, -0.5f, -1.0f, -2.0f};
    const int i = size < 0 ? 0 : (size > 3 ? 3 : size);
    return off + (rule == kMeleeRule ? kMelee[i] : (rule == kOtherRule ? kOther[i] : 0.0f));
}

// The tables to write. `game` is what the game has (kGameBudget, kGameArchers).
inline void Budgets(const float* game, float add, float* out) {
    for (int i = 0; i < kBudgets; ++i) {
        out[i] = std::fmin(game[i] + add, kMostBudget);
    }
}

inline void ArcherCounts(const float* game, float add, float* out) {
    for (int i = 0; i < kArcherCounts; ++i) {
        out[i] = std::fmin(game[i] + add, kMostCount);
    }
}

// Takes out of `list` every actor that is also in `other` (a melee attacker may not shoot in
// the same wave: the game refuses the wave then), and nulls. Keeps the order. Returns how
// many are left.
inline int RemoveShared(uintptr_t* list, int count, const uintptr_t* other, int others) {
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        bool shared = list[i] == 0;
        for (int j = 0; j < others && !shared; ++j) {
            shared = other[j] == list[i];
        }
        if (!shared) {
            list[kept++] = list[i];
        }
    }
    return kept;
}

// Adds to `list` (count long, room for `room`) the actors of `more` that are not in it
// yet, in their order (nearest first), until it holds `want`. Nulls are skipped. Returns
// the new count.
inline int TopUp(uintptr_t* list, int count, int room, const uintptr_t* more, int n, int want) {
    const int most = want < room ? want : room;
    for (int i = 0; i < n && count < most; ++i) {
        bool there = more[i] == 0;
        for (int j = 0; j < count && !there; ++j) {
            there = list[j] == more[i];
        }
        if (!there) {
            list[count++] = more[i];
        }
    }
    return count;
}

// The most attacks of a melee wave, `times` the game's, rounded up, never fewer than the
// game's and never more than 99.
inline int32_t MostAttacks(int32_t game, float times) {
    if (!std::isfinite(times) || times <= 1.0f || game <= 0) {
        return game;
    }
    const double most = std::ceil(static_cast<double>(game) * times - 1e-6);
    return most >= kMostAttacksEver ? (game > kMostAttacksEver ? game : kMostAttacksEver)
                                     : static_cast<int32_t>(most);
}

// A fight's script may ask for a melee wave again when it finds an arrow wave instead.
// Then the second ask, soon after, gets the melee wave it asked for, so that it never
// goes round and round.
inline constexpr uint64_t kAgainMs = 2000;

class Gate {
public:
    bool May(uintptr_t director, uint64_t now) const {
        return director != last_ || now - when_ >= kAgainMs;
    }
    void Mixed(uintptr_t director, uint64_t now) {
        last_ = director;
        when_ = now;
    }

private:
    uintptr_t last_ = 0;
    uint64_t when_ = 0;
};

// In the mod (MoreAttackers.cpp). base: the game's image. If any of the game's code or
// tables is not as expected, the part that needs it is never changed.
void Install(uintptr_t base);
void Remove();  // gives the game its own tables back
// From the control thread: whether more_attackers.txt is there, and what it asks for.
void Set(bool on, const Settings& settings);

}  // namespace tsv::attackers
