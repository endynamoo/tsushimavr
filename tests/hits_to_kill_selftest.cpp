// Offline checks for hits to kill (src/game/HitsToKill.h): every class dies in exactly N average
// strikes from full health, the stacked divisors (the big battle's 1/3, a swapped Oni's `hits`
// 2.5 and the game's 1/3 on him, the tanto's 0.5) never take a strike under the floor, stronger
// strikes do more up to the bonus, the difficulty and the file's words.
//   build\bin\hits_to_kill_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/AnimalKind.h"
#include "game/HitsToKill.h"

using namespace tsv;
using hitskill::Kind;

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

const float kNan = std::numeric_limits<float>::quiet_NaN();

uint32_t FlagsOf(int32_t archetype) { return animal::kTable[archetype].flags; }

int Find(const char* name) {
    for (int i = 0; i < animal::kArchetypes; ++i) {
        if (std::strcmp(animal::kTable[i].name, name) == 0) return i;
    }
    return -1;
}

Kind KindOfName(const char* name) {
    const int a = Find(name);
    return hitskill::KindOf(FlagsOf(a), a);
}

// Strikes from `most` health, each `amount` after the chain (the divisors), raised by the rule,
// then at the damage step the game's `share` of it raised to the least again.
int StrikesToKill(const hitskill::Config& c, const char* name, float most, float amount,
                  float share, int difficulty = 1, float factor = 1.0f) {
    const int a = Find(name);
    const int n = hitskill::HitsFor(c, FlagsOf(a), a, difficulty);
    const float floor = hitskill::Floor(most, n);
    float health = most;
    for (int i = 1; i <= 100; ++i) {
        const float sent = hitskill::Strike(amount, floor, factor, c.bonus);
        const float least = hitskill::Least(floor, factor, c.bonus);
        const float landed = hitskill::AtLeast(-sent * share, least);
        health += landed;
        if (health <= 0.0f) return i;
    }
    return 999;
}

void TestClasses() {
    Check("Skirmisher normal", KindOfName("Skirmisher") == Kind::Normal);
    Check("Shieldman normal", KindOfName("Shieldman") == Kind::Normal);
    Check("Archer normal", KindOfName("Archer") == Kind::Normal);
    Check("Brute brute", KindOfName("Brute") == Kind::Brute);
    Check("HeavyShieldman brute", KindOfName("HeavyShieldman") == Kind::Brute);
    Check("HeavyShieldman2 brute", KindOfName("HeavyShieldman2") == Kind::Brute);
    Check("HeavyAxeman brute", KindOfName("HeavyAxeman") == Kind::Brute);
    Check("FireLancer brute", KindOfName("FireLancer") == Kind::Brute);
    Check("OniBerserker oni", KindOfName("OniBerserker") == Kind::Oni);
    Check("OniShieldman oni", KindOfName("OniShieldman") == Kind::Oni);
    Check("OniArcher oni", KindOfName("OniArcher") == Kind::Oni);
    Check("OniBrute oni_brute", KindOfName("OniBrute") == Kind::OniBrute);
    Check("EliteSwordman elite", KindOfName("EliteSwordman") == Kind::Elite);
    Check("OniBruteElite elite", KindOfName("OniBruteElite") == Kind::Elite);
    Check("Khan boss", KindOfName("Khan") == Kind::Boss);
    Check("Ronin boss", KindOfName("Ronin") == Kind::Boss);
    Check("OniLord boss", KindOfName("OniLord") == Kind::Boss);
    Check("WarlordShieldman boss", KindOfName("WarlordShieldman") == Kind::Boss);
    Check("BloodBrute boss", KindOfName("BloodBrute") == Kind::Boss);

    const hitskill::Config c;
    const auto n = [&](const char* name) {
        const int a = Find(name);
        return hitskill::HitsFor(c, FlagsOf(a), a, 1);
    };
    Check("N normal 5", n("Skirmisher") == 5);
    Check("N brute 6", n("Brute") == 6);
    Check("N oni 8", n("OniBerserker") == 8);
    Check("N oni brute 9", n("OniBrute") == 9);
    Check("N elite 8", n("EliteSwordman") == 8);
    Check("N oni brute elite 9 (its body's, more)", n("OniBruteElite") == 9);
    Check("N boss 6", n("Khan") == 6);
    Check("N boss OniLord 6", n("OniLord") == 6);
}

void TestExactlyN() {
    const hitskill::Config c;
    struct Case {
        const char* name;
        float most;
        int n;
    };
    const Case cases[] = {{"Skirmisher", 138.0f, 5}, {"Skirmisher", 84.0f, 5},
                          {"Brute", 300.0f, 6},      {"HeavyShieldman", 200.0f, 6},
                          {"OniBerserker", 138.0f, 8}, {"OniShieldman", 138.0f, 8},
                          {"OniBrute", 200.0f, 9},   {"EliteSwordman", 400.0f, 8},
                          {"Khan", 1000.0f, 6},      {"Ronin", 777.7f, 6}};
    char name[128];
    for (const Case& k : cases) {
        // A weak strike after every divisor: a firm 26 cut, /3 big battle, x0.5 tanto, the
        // game's 1/3 on an Oni: never under the floor, so exactly N.
        for (const float amount : {0.5f, 4.3f, 8.7f, 13.0f}) {
            for (const float share : {1.0f, 0.77f, 1.0f / 3.0f, 0.4f / 2.5f}) {
                std::snprintf(name, sizeof(name), "%s %.0f: %d strikes of %.1f at share %.2f",
                              k.name, k.most, k.n, amount, share);
                Check(name, StrikesToKill(c, k.name, k.most, amount, share) == k.n);
            }
        }
        // N - 1 floors leave him alive (a crumb is not a kill), N kill.
        const float floor = hitskill::Floor(k.most, k.n);
        std::snprintf(name, sizeof(name), "%s: %d floors leave him alive", k.name, k.n - 1);
        Check(name, k.most - floor * static_cast<float>(k.n - 1) > 0.0f);
    }
}

void TestDivisorsNeverUnderFloor() {
    const float floor = hitskill::Floor(200.0f, 7);
    // The OniBrute of bout 237: a 33 cut, /3 big battle = 11, the game's 1/3 = 3.7, and the old
    // `hits` 2.5 on top: 1.5.
    const float chain = 33.0f / 3.0f / 2.5f * 0.5f;
    Check("stacked divisors raised to the floor", hitskill::Strike(chain, floor, 1.0f, 2.0f) == floor);
    Check("game's share raised at the damage step",
          hitskill::AtLeast(-chain / 3.0f, floor) == -floor);
    Check("a bigger landed amount is kept", hitskill::AtLeast(-floor * 1.5f, floor) == -floor * 1.5f);
    Check("a heal is kept", hitskill::AtLeast(5.0f, floor) == 5.0f);
    Check("no damage is kept (a block hit)", hitskill::AtLeast(0.0f, floor) == 0.0f);
    Check("the killing blow is kept", hitskill::AtLeast(-3.4e38f, floor) == -3.4e38f);
    Check("no floor: as it was", hitskill::AtLeast(-2.0f, 0.0f) == -2.0f);
    Check("most not known: no floor", hitskill::Floor(kNan, 4) == 0.0f);
    Check("most 0: no floor", hitskill::Floor(0.0f, 4) == 0.0f);
    Check("no floor: Strike as it was", hitskill::Strike(3.0f, 0.0f, 1.0f, 2.0f) == 3.0f);
    Check("a bigger chain amount is kept", hitskill::Strike(80.0f, floor, 1.0f, 2.0f) == 80.0f);
    Check("NaN chain: the floor", hitskill::Strike(kNan, floor, 1.0f, 2.0f) == floor);
}

void TestStronger() {
    const hitskill::Config c;
    const float floor = hitskill::Floor(138.0f, 4);
    Check("soft strike is still one strike", hitskill::Least(floor, 0.4f, c.bonus) == floor);
    Check("neck x1.6", std::fabs(hitskill::Least(floor, 1.6f, c.bonus) - floor * 1.6f) < 1e-3f);
    Check("heavy neck x3 capped at bonus 2", hitskill::Least(floor, 3.0f, c.bonus) == floor * 2.0f);
    Check("NaN factor: the floor", hitskill::Least(floor, kNan, c.bonus) == floor);
    Check("head strikes kill a normal in 3",
          StrikesToKill(c, "Skirmisher", 138.0f, 5.0f, 1.0f, 1, 2.0f) == 3);
    Check("neck strikes kill a normal in 4",
          StrikesToKill(c, "Skirmisher", 138.0f, 5.0f, 1.0f, 1, 1.6f) == 4);
    hitskill::Config flat;
    flat.bonus = 1.0f;
    Check("bonus 1: a head strike is the floor", hitskill::Least(floor, 2.0f, flat.bonus) == floor);
}

void TestDifficulty() {
    using hitskill::Difficulty;
    using hitskill::DifficultyStep;
    Check("easier: easy -1", DifficultyStep(Difficulty::Easier, 0) == -1);
    Check("easier: normal 0", DifficultyStep(Difficulty::Easier, 1) == 0);
    Check("easier: hard 0 (4 max for now)", DifficultyStep(Difficulty::Easier, 2) == 0);
    Check("easier: lethal 0", DifficultyStep(Difficulty::Easier, 3) == 0);
    Check("on: hard +1", DifficultyStep(Difficulty::On, 2) == 1);
    Check("on: lethal +1", DifficultyStep(Difficulty::On, 3) == 1);
    Check("on: easy -1", DifficultyStep(Difficulty::On, 0) == -1);
    Check("off: easy 0", DifficultyStep(Difficulty::Off, 0) == 0);
    Check("not known: 0", DifficultyStep(Difficulty::On, -1) == 0);
    const hitskill::Config c;
    const int a = Find("Skirmisher");
    Check("easy normal 4", hitskill::HitsFor(c, FlagsOf(a), a, 0) == 4);
    Check("lethal normal 5 by default", hitskill::HitsFor(c, FlagsOf(a), a, 3) == 5);
    hitskill::Config on;
    on.difficulty = Difficulty::On;
    Check("lethal normal 6 with difficulty on", hitskill::HitsFor(on, FlagsOf(a), a, 3) == 6);
    hitskill::Config one;
    one.hits[0] = 1;
    Check("never under 1", hitskill::HitsFor(one, FlagsOf(a), a, 0) == 1);
    Check("easy: 4 strikes kill a normal", StrikesToKill(c, "Skirmisher", 138.0f, 2.0f, 1.0f, 0) == 4);
}

// 2026-12-15: weak strikes, the sure kills on the tough classes, the finisher's "would kill".
void TestTougher() {
    const float floor = hitskill::Floor(70.0f, 5);
    Check("least: a x0.40 tap is 0.6 of a strike", std::fabs(hitskill::Least(floor, 0.4f, 2.0f, 0.6f) - floor * 0.6f) < 1e-3f);
    Check("least: x0.8 is 0.8", std::fabs(hitskill::Least(floor, 0.8f, 2.0f, 0.6f) - floor * 0.8f) < 1e-3f);
    Check("least: x1 is a whole strike", hitskill::Least(floor, 1.0f, 2.0f, 0.6f) == floor);
    Check("least: 1 is the old rule", hitskill::Least(floor, 0.4f, 2.0f, 1.0f) == floor);
    Check("least: nonsense is the old rule", hitskill::Least(floor, 0.4f, 2.0f, kNan) == floor &&
                                                 hitskill::Least(floor, 0.4f, 2.0f, 0.0f) == floor);
    Check("least: Strike follows", std::fabs(hitskill::Strike(1.0f, floor, 0.5f, 2.0f, 0.6f) - floor * 0.6f) < 1e-3f);
    // Firm swings still kill a normal in N; taps take more.
    hitskill::Config c;
    int taps = 0;
    for (float h = 70.0f; h > 0.0f && taps < 99; ++taps) h -= hitskill::Strike(1.0f, floor, 0.4f, c.bonus, c.least);
    Check("least: taps kill a normal in 9", taps == 9);
    // The sure kills.
    const float oni = hitskill::Floor(120.0f, 8);
    Check("special: a normal keeps the sure kill", hitskill::SureAmount(Kind::Normal, 71.0f, floor, 3) == 71.0f);
    Check("special: an Oni takes 3 strikes' worth", std::fabs(hitskill::SureAmount(Kind::Oni, 121.0f, oni, 3) - oni * 3.0f) < 1e-3f);
    Check("special: a low Oni still dies", hitskill::SureAmount(Kind::Oni, 31.0f, oni, 3) == 31.0f);
    Check("special: brute, elite, boss held", hitskill::SureAmount(Kind::Brute, 500.0f, 10.0f, 3) == 30.0f &&
                                                  hitskill::SureAmount(Kind::Elite, 500.0f, 10.0f, 3) == 30.0f &&
                                                  hitskill::SureAmount(Kind::Boss, 500.0f, 10.0f, 3) == 30.0f);
    Check("special 0: no limit", hitskill::SureAmount(Kind::Oni, 121.0f, oni, 0) == 121.0f);
    Check("special: no floor, no limit", hitskill::SureAmount(Kind::Oni, 121.0f, 0.0f, 3) == 121.0f);
    // The finisher: an Oni of 75 at 22 health, a strike of 10.4: not a kill any more.
    Check("finisher: under the weapon's 25 is not a kill with a floor", !hitskill::FinisherKills(22.0f, 10.4f, 25.0f, true));
    Check("finisher: without a floor it is, as before", hitskill::FinisherKills(22.0f, 10.4f, 25.0f, false));
    Check("finisher: a strike that kills", hitskill::FinisherKills(9.0f, 9.4f, 25.0f, true) &&
                                               hitskill::FinisherKills(9.4f, 9.4f, 25.0f, true));
    Check("finisher: high health no", !hitskill::FinisherKills(60.0f, 14.0f, 25.0f, false));
}

void TestParse() {
    using hitskill::Parse;
    Check("empty: defaults", Parse("") == hitskill::Config{});
    Check("hits off", !Parse("hits off").on);
    Check("off", !Parse("off\n").on);
    const hitskill::Config c =
        Parse("hits normal 3\nhits brute 6\nhits oni 5\nhits oni_brute 8\nhits elite 9\n"
              "hits boss 4\nbonus 1.5\ndifficulty on\n");
    Check("normal 3", c.hits[static_cast<int>(Kind::Normal)] == 3);
    Check("brute 6", c.hits[static_cast<int>(Kind::Brute)] == 6);
    Check("oni 5", c.hits[static_cast<int>(Kind::Oni)] == 5);
    Check("oni_brute 8", c.hits[static_cast<int>(Kind::OniBrute)] == 8);
    Check("elite 9", c.hits[static_cast<int>(Kind::Elite)] == 9);
    Check("boss 4", c.hits[static_cast<int>(Kind::Boss)] == 4);
    Check("bonus 1.5", c.bonus == 1.5f);
    Check("difficulty on", c.difficulty == hitskill::Difficulty::On);
    Check("on still", c.on);
    Check("difficulty off", Parse("difficulty off").difficulty == hitskill::Difficulty::Off);
    Check("out of range kept", Parse("hits normal 0 hits brute 99").hits[0] == 5 &&
                                   Parse("hits brute 99").hits[1] == 6);
    Check("not a number kept", Parse("hits oni six").hits[2] == 8);
    Check("unknown class ignored", Parse("hits dragon 2") == hitskill::Config{});
    Check("bonus out of range kept", Parse("bonus 9").bonus == hitskill::kDefaultBonus);
    Check("least 0.5", Parse("least 0.5").least == 0.5f);
    Check("least out of range kept", Parse("least 2").least == hitskill::kDefaultLeast &&
                                         Parse("least 0").least == hitskill::kDefaultLeast);
    Check("special 4, 0", Parse("special 4").special == 4 && Parse("special 0").special == 0);
    Check("special out of range kept", Parse("special 99").special == hitskill::kDefaultSpecial);
    Check("defaults: least 0.6, special 3", hitskill::Config{}.least == 0.6f && hitskill::Config{}.special == 3);
    Check("defaults", hitskill::Config{}.hits[5] == 6 && hitskill::Config{}.hits[0] == 5 &&
                          hitskill::Config{}.hits[3] == 9);
}

}  // namespace

int main() {
    TestClasses();
    TestExactlyN();
    TestDivisorsNeverUnderFloor();
    TestStronger();
    TestDifficulty();
    TestTougher();
    TestParse();
    std::printf("hits_to_kill_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
