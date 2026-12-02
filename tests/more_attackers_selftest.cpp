// Offline checks for more attackers at once (src/game/MoreAttackers.h): what
// more_attackers.txt asks for, the tables written, and the archers of a mixed wave.

#include "game/MoreAttackers.h"
#include "game/MoreEnemies.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace tsv::attackers;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, double value = 0.0) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}
}  // namespace

int main() {
    {
        const Settings s = Parse("");
        Check("an empty file gives the defaults", s.melee == kDefaultMelee &&
                                                      s.archers == kDefaultArchers && s.together);
        Check("no file text either", Parse(nullptr).melee == kDefaultMelee);
    }
    {
        const Settings s = Parse("5");
        Check("one number is the melee budget", s.melee == 5.0f, s.melee);
        Check("and the rest are the defaults", s.archers == kDefaultArchers && s.together);
    }
    {
        const Settings s = Parse("4 3 0\r\n");
        Check("three numbers", s.melee == 4.0f && s.archers == 3.0f && !s.together);
    }
    {
        const Settings s = Parse("melee 2.5\narchers 1\ntogether 1\n");
        Check("words are skipped", s.melee == 2.5f && s.archers == 1.0f && s.together,
              s.melee);
    }
    {
        const Settings s = Parse("-3 100 7");
        Check("less than 0 is 0", s.melee == 0.0f, s.melee);
        Check("too many archers is the most", s.archers == kMostArchers, s.archers);
        Check("any number but 0 is together", s.together);
    }
    {
        const Settings s = Parse("1000 nan");
        Check("too much melee is the most", s.melee == kMostMelee, s.melee);
        Check("not a number is the default", s.archers == kDefaultArchers, s.archers);
    }
    {
        float out[kBudgets];
        Budgets(kGameBudget, 0.0f, out);
        Check("0 keeps the game's budget", std::memcmp(out, kGameBudget, sizeof(out)) == 0);
        Budgets(kGameBudget, 3.0f, out);
        const float want[kBudgets] = {8, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12};
        Check("+3 is 8 to 12", std::memcmp(out, want, sizeof(out)) == 0, out[0]);
        // A group's cost against the player: kinds 2 4 6 8, and 1 2 3 4 for swordsmen.
        // Three swordsmen of one kind cost 2 + 3 = 5, four cost 6, and a swordsman with a
        // spearman 4 + 1 + 1 = 6. With 3 in the fight the budget was 5.
        Check("four swordsmen can attack with 3 more", out[3] >= 6.0f, out[3]);
        Check("and a swordsman with a spearman", out[2] >= 6.0f, out[2]);
        Budgets(kGameBudget, kMostMelee, out);
        Check("the most is 99 at most", out[10] <= kMostBudget && out[0] == 25.0f, out[10]);
    }
    {
        float out[kArcherCounts];
        ArcherCounts(kGameArchers, 0.0f, out);
        Check("0 keeps the game's archers", std::memcmp(out, kGameArchers, sizeof(out)) == 0);
        ArcherCounts(kGameArchers, 2.0f, out);
        Check("+2 on the easiest", out[0] == 3.5f, out[0]);
        Check("+2 on the hardest of the second table", out[7] == 7.0f, out[7]);
        ArcherCounts(kGameArchers, kMostArchers, out);
        Check("never more than 10", out[7] == kMostCount, out[7]);
    }
    {
        uintptr_t archers[6] = {10, 20, 0, 30, 40, 20};
        const uintptr_t melee[2] = {20, 40};
        const int n = RemoveShared(archers, 6, melee, 2);
        Check("melee attackers and nulls are taken out", n == 2, n);
        Check("in order", archers[0] == 10 && archers[1] == 30);
        uintptr_t none[2] = {20, 40};
        Check("all of them", RemoveShared(none, 2, melee, 2) == 0);
        uintptr_t keep[3] = {1, 2, 3};
        Check("no melee keeps all", RemoveShared(keep, 3, nullptr, 0) == 3);
    }
    {
        Gate gate;
        Check("the first wave may be mixed", gate.May(0x1000, 5000));
        gate.Mixed(0x1000, 5000);
        Check("the same fight asks again soon: melee", !gate.May(0x1000, 5000 + kAgainMs - 1));
        Check("later it may be mixed again", gate.May(0x1000, 5000 + kAgainMs));
        Check("another fight may be mixed at once", gate.May(0x2000, 5001));
    }
    {
        // The tables are where the game reads them, and do not overlap.
        Check("the archer tables follow each other",
              kArchers + 0x10 == 0x12228D0 && kArcherCounts * 4 == 0x20);
        Check("the budget is 11 floats", kBudgets * 4 == 0x2C);
        Check("the one-archer jump", kOneArcher == 0xAE99C8 && kJe == 0x74 && kJmp == 0xEB);
    }
    // more_enemies.txt (MoreEnemies.h)
    {
        namespace en = tsv::enemies;
        const en::Settings none = en::Parse("");
        Check("enemies: defaults", none.often == en::kDefaultOften && none.many == en::kDefaultMany);
        const en::Settings two = en::Parse("8 3");
        Check("enemies: two numbers", two.often == 8.0f && two.many == 3.0f);
        const en::Settings low = en::Parse("0.5 -2");
        Check("enemies: less than 1 is the game's own", low.often == 1.0f && low.many == 1.0f);
        const en::Settings high = en::Parse("1e9 inf");
        Check("enemies: too much is the most, and infinity the default",
              high.often == en::kMostOften && high.many == en::kDefaultMany, high.many);

        const int32_t now = 100000;
        const int32_t minute = now + 60 * 1440;
        Check("cooldown: 1 changes nothing", en::Cooldown(minute, now, 1.0f) == minute);
        Check("cooldown: 4 times as often is a quarter",
              en::Cooldown(minute, now, 4.0f) == now + 15 * 1440, en::Cooldown(minute, now, 4.0f));
        Check("cooldown: never under a second",
              en::Cooldown(now + 2 * 1440, now, 20.0f) == now + 1440);
        Check("cooldown: a game's wait under a second stays",
              en::Cooldown(now + 144, now, 20.0f) == now + 144);
        Check("cooldown: one already over stays", en::Cooldown(now - 5, now, 4.0f) == now - 5);
        Check("cooldown: the clock's start (-14400)",
              en::Cooldown(-14400 + 4 * 1440, -14400, 2.0f) == -14400 + 2 * 1440);
        Check("cooldown: no overflow", en::Cooldown(INT32_MAX, INT32_MIN, 2.0f) == 0);
        Check("cooldown: not a number changes nothing", en::Cooldown(minute, now, NAN) == minute);

        Check("threshold: x2", en::Threshold(20, 2.0f) == 40, en::Threshold(20, 2.0f));
        Check("threshold: rounds up", en::Threshold(15, 1.5f) == 23, en::Threshold(15, 1.5f));
        Check("threshold: no limit stays", en::Threshold(INT32_MAX, 2.0f) == INT32_MAX);
        Check("threshold: 0 stays", en::Threshold(0, 2.0f) == 0);
        Check("threshold: 1 changes nothing", en::Threshold(20, 1.0f) == 20);
        Check("threshold: never wraps", en::Threshold(2000000000, 10.0f) == INT32_MAX);
        Check("enemies: hook sites", en::kCooldownAt == 0x9FD021 && en::kSuppressAt == 0x9FA14F &&
                                         en::kUnspawnAt == 0x9FEEE1);
    }
    std::printf("more_attackers: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
