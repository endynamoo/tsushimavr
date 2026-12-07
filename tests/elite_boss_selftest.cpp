// Offline checks for who is an elite or a boss (src/game/EliteBoss.h): every one of the game's 82
// archetypes on its real flags (AnimalKind.h's table), and the charge punch's health cap.
//
//   build\bin\elite_boss_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/AnimalKind.h"
#include "game/EliteBoss.h"

using namespace tsv;
using namespace tsv::eliteboss;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

Rank Expected(int32_t a) {
    switch (a) {
        // The Duelist flag, and the Legends bosses without it.
        case 7: case 13: case 33: case 35: case 36: case 40: case 45: case 46: case 73: case 75:
        case 76: case 53: case 56: case 57: case 62:
            return Rank::Boss;
        // OniElite, and the story's elites without it.
        case 69: case 70: case 71: case 72: case 41: case 58:
            return Rank::Elite;
        default:
            return Rank::Normal;
    }
}

void TestTable() {
    bool all = true;
    int elites = 0, bosses = 0;
    for (int32_t a = 0; a < animal::kArchetypes; ++a) {
        const Rank r = RankOf(animal::Flags(a), a);
        if (r != Expected(a)) {
            all = false;
            std::printf("  %d %s is %s\n", a, animal::Name(a), RankName(r));
        }
        elites += r == Rank::Elite ? 1 : 0;
        bosses += r == Rank::Boss ? 1 : 0;
        if (IsEliteOrBoss(animal::Flags(a), a) != (r != Rank::Normal)) all = false;
    }
    Check("table: every archetype as the research says", all);
    Check("table: 6 elites, 15 bosses", elites == 6 && bosses == 15);
    Check("table: the flags decide", RankOf(kOniElite, 10) == Rank::Elite &&
                                         RankOf(kDuelist, 10) == Rank::Boss &&
                                         RankOf(kDuelist | kOniElite, 10) == Rank::Boss);
    Check("table: the list decides without flags",
          RankOf(0, 41) == Rank::Elite && RankOf(0, 62) == Rank::Boss && RankOf(0, 10) == Rank::Normal);
    Check("table: a swap is judged by the new one",
          !IsEliteOrBoss(animal::Flags(10), 10) && !IsEliteOrBoss(animal::Flags(51), 51) &&
              IsEliteOrBoss(animal::Flags(69), 69));
    Check("table: plain foes", !IsEliteOrBoss(animal::Flags(0), 0) &&
                                   !IsEliteOrBoss(animal::Flags(44), 44) &&
                                   !IsEliteOrBoss(animal::Flags(64), 64) &&
                                   !IsEliteOrBoss(0, -1));
    Check("names", RankName(Rank::Boss)[0] == 'b' && RankName(Rank::Elite)[0] == 'e' &&
                       RankName(Rank::Normal)[0] == 'n');
}

void TestCap() {
    Check("cap: the heavy axeman (300) may be one-shot", !OneHitProof(animal::Flags(44), 44, 300.0f));
    Check("cap: more than 300 may not", OneHitProof(animal::Flags(44), 44, 301.0f));
    Check("cap: an elite never, whatever his health", OneHitProof(animal::Flags(41), 41, 50.0f));
    Check("cap: health not read does not count", !OneHitProof(animal::Flags(0), 0, NAN) &&
                                                     !OneHitProof(animal::Flags(0), 0, 0.0f) &&
                                                     !OneHitProof(animal::Flags(0), 0, INFINITY));
    Check("cap: another cap", OneHitProof(animal::Flags(0), 0, 200.0f, 150.0f));
}

}  // namespace

int main() {
    TestTable();
    TestCap();
    std::printf("elite_boss_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
