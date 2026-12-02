#pragma once

// More enemies attack at once (more_attackers.txt). The game's encounter director lets a
// few melee enemies attack at a time, by a budget, and a few archers, by a count. This
// raises both, and lets archers shoot while the melee enemies attack. See "Attackers" in
// docs/RE-NOTES.md. No game or Windows code here, so the logic can be tested on its own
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

// What more_attackers.txt asks for: "<melee> <archers> <together>", all optional.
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
    float read[3] = {};
    int n = 0;
    while (n < 3 && *at) {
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
    return s;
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
