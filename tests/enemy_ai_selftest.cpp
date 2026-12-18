// Offline checks for EnemyAI (src/game/EnemyAI.h, src/game/EnemyAITargets.h; docs/ENEMY-AI.md):
// who an enemy is by the game's archetype flags, his slot and what he is told, which thrown
// targets may be taken, and the kunai's pick (by aim, by tier, a volley's untaken first, and the
// old nearest rule exactly as KunaiArc.h PickTarget and MultiHold.h PickUntaken had it).
//
//   build\bin\enemy_ai_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "game/EnemyAI.h"
#include "game/EnemyAITargets.h"
#include "game/KunaiArc.h"
#include "game/MultiHold.h"

using namespace tsv;
using namespace tsv::enemyai;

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

// The archetype of a name in the game's table (AnimalKind.h), -1 if none.
int32_t A(const char* name) {
    for (int i = 0; i < animal::kArchetypes; ++i) {
        if (std::strcmp(animal::kTable[i].name, name) == 0) return i;
    }
    return -1;
}

Kind K(const char* name, animal::Class cls = animal::Class::Step) { return Classify(A(name), cls).kind; }

void TestClassify() {
    for (const char* bow : {"Archer", "Sniper", "Eaglemaster", "FireArcher", "PoisonArcher", "BanditArcher",
                            "OniArcher", "OniArcherElite", "PirateArcher"}) {
        Check(bow, K(bow) == Kind::Archer);
    }
    Check("every bow and only bows are archers", [] {
        int bows = 0;
        for (int i = 0; i < animal::kArchetypes; ++i) {
            if (Classify(i, animal::Class::Step).kind == Kind::Archer) ++bows;
        }
        return bows == 9;
    }());
    Check("Grenadier", K("Grenadier") == Kind::Grenadier);
    Check("FlashGrenadier", K("FlashGrenadier") == Kind::Grenadier);
    for (const char* heavy : {"Brute", "HeavyShieldman", "HeavyShieldman2", "FireLancer", "HeavyAxeman", "OniBrute",
                              "OniBruteElite", "BloodBrute"}) {
        Check(heavy, K(heavy) == Kind::Brute);
    }
    for (const char* blade : {"Skirmisher", "Shieldman", "Spearman", "DualSword", "Halberdman", "Ronin",
                              "OniBerserker", "Samurai", "Khan", "EliteSwordman"}) {
        Check(blade, K(blade) == Kind::Melee);
    }
    Check("Shaman has no fighting role", K("Shaman") == Kind::Unknown);
    for (const char* beast : {"Dog", "Wolf", "Bear", "Boar", "OniDog"}) Check(beast, K(beast) == Kind::Beast);
    Check("a bear is a CHorse and still a beast", K("Bear", animal::Class::Horse) == Kind::Beast);
    for (const char* wild : {"Deer", "Fox", "Monkey", "Serow", "Tanuki", "Snake", "Pheasant"}) {
        Check(wild, K(wild) == Kind::Wildlife);
    }
    Check("Horse", K("Horse", animal::Class::Horse) == Kind::Stock);
    Check("a horse as a CStep", K("Horse") == Kind::Stock);
    Check("Ox", K("Ox") == Kind::Stock);
    Check("a CHorse of no known archetype is a horse", Classify(-1, animal::Class::Horse).kind == Kind::Stock);
    Check("PedMale", K("PedMale") == Kind::Villager);
    Check("PedFemale", K("PedFemale") == Kind::Villager);
    Check("Hero", K("Hero") == Kind::Hero);
    Check("CHero", Classify(-1, animal::Class::Hero).kind == Kind::Hero);
    Check("not read", Classify(-1, animal::Class::Step).kind == Kind::Unknown);
    Check("Oni tribe", Classify(A("OniArcher"), animal::Class::Step).oni &&
                           !Classify(A("Archer"), animal::Class::Step).oni);
    Check("boss rank", Classify(A("Khan"), animal::Class::Step).rank == eliteboss::Rank::Boss);
    Check("elite rank", Classify(A("OniBruteElite"), animal::Class::Step).rank == eliteboss::Rank::Elite);
    Check("names", std::strcmp(KindName(Kind::Archer), "archer") == 0 &&
                       std::strcmp(KindName(Kind::Stock), "horse") == 0);
}

void TestSlots() {
    Check("role 0", SlotOf(0) == Slot::MeleeAttacker);
    Check("role 2", SlotOf(2) == Slot::Waiting);
    Check("role 3", SlotOf(3) == Slot::Shooting);
    Check("role 4 (the grenadier's wave)", SlotOf(4) == Slot::Shooting);
    Check("not read", SlotOf(-9) == Slot::None);
    Check("role 7", SlotOf(7) == Slot::Other);
    Check("told", DoingOf(3) == Doing::Told && DoingOf(4) == Doing::Attacking && DoingOf(2) == Doing::CloseIn);
    Check("not read", DoingOf(-9) == Doing::Unknown);
}

void TestTiers() {
    const Who wolf = Classify(A("Wolf"), animal::Class::Step);
    const Who deer = Classify(A("Deer"), animal::Class::Step);
    const Who horse = Classify(A("Horse"), animal::Class::Horse);
    const Who archer = Classify(A("Eaglemaster"), animal::Class::Step);
    const Who bear = Classify(A("Bear"), animal::Class::Horse);
    Check("a wolf as any enemy", ThrownTier(wolf, true, false) == Tier::First);
    Check("a bear as any enemy", ThrownTier(bear, true, false) == Tier::First);
    Check("an archer as any enemy", ThrownTier(archer, true, false) == Tier::First);
    Check("a deer only last", ThrownTier(deer, true, false) == Tier::Last);
    Check("never a horse", ThrownTier(horse, true, false) == Tier::Never);
    Check("never Jin's own horse", ThrownTier(horse, true, true) == Tier::Never);
    Check("never the one he rides, whatever it is", ThrownTier(bear, true, true) == Tier::Never);
    Check("never a dead one", ThrownTier(wolf, false, false) == Tier::Never);
    Check("never a villager", ThrownTier(Classify(A("PedMale"), animal::Class::Step), true, false) == Tier::Never);
    Check("never Jin", ThrownTier(Classify(A("Hero"), animal::Class::Hero), true, false) == Tier::Never);
    Check("a person's chest", AimHeightCm(archer, A("Eaglemaster")) == kunai::kChestCm);
    Check("a dog's lower", AimHeightCm(Classify(A("Dog"), animal::Class::Step), A("Dog")) < 70.0f);
    Check("a bear's higher than a dog's",
          AimHeightCm(bear, A("Bear")) > AimHeightCm(Classify(A("Dog"), animal::Class::Step), A("Dog")));
}

void TestPick() {
    const float hand[3] = {0.0f, 0.0f, 150.0f};
    const float ahead[3] = {1.0f, 0.0f, 0.0f};
    // Bout 378 13:33:30: a shieldman near and far off the throw, an archer the throw points at.
    // 15 m at 64 deg off; the archer 22 m at 3 deg.
    const float d = kunai::kDegree;
    float chests[4][3] = {
        {1500.0f * std::cos(64.0f * d), 1500.0f * std::sin(64.0f * d), 150.0f},
        {2200.0f * std::cos(3.0f * d), 2200.0f * std::sin(3.0f * d), 150.0f},
    };
    Picked p = PickThrown(hand, ahead, chests, nullptr, 2, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("aim: the archer the throw points at", p.pick.index == 1 && p.tier == Tier::First);
    Check("aim: both counted", p.pick.inRange == 2 && p.pick.inCone == 2);
    p = PickThrown(hand, ahead, chests, nullptr, 2, 2500.0f, 90.0f, nullptr, PickRule::Nearest);
    Check("nearest: the shieldman, as before", p.pick.index == 0);
    // A near one almost in line still wins over a far one in line.
    float near[2][3] = {{300.0f * std::cos(10.0f * d), 300.0f * std::sin(10.0f * d), 150.0f},
                        {2000.0f, 0.0f, 150.0f}};
    p = PickThrown(hand, ahead, near, nullptr, 2, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("aim: a near one 10 deg off beats a far one in line", p.pick.index == 0);
    Check("aim score", std::fabs(AimScore(10.0f, 300.0f) - 13.0f) < 1e-4f);
    // Tiers: a deer in line, a wolf off to the side: the wolf. Only the deer: the deer.
    chests[0][0] = 500.0f; chests[0][1] = 0.0f;                       // the deer, in line
    chests[1][0] = 500.0f * std::cos(40.0f * d); chests[1][1] = 500.0f * std::sin(40.0f * d);  // the wolf
    Tier tiers[4] = {Tier::Last, Tier::First};
    p = PickThrown(hand, ahead, chests, tiers, 2, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("tiers: an enemy before wildlife", p.pick.index == 1 && p.tier == Tier::First);
    tiers[1] = Tier::Never;
    p = PickThrown(hand, ahead, chests, tiers, 2, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("tiers: wildlife when nothing else", p.pick.index == 0 && p.tier == Tier::Last);
    Check("tiers: never ones are not counted", p.pick.inRange == 1);
    tiers[0] = Tier::Never;
    p = PickThrown(hand, ahead, chests, tiers, 2, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("tiers: none to take", p.pick.index < 0 && p.pick.inRange == 0);
    // A volley: untaken first, then shared.
    float two[2][3] = {{800.0f, 0.0f, 150.0f}, {800.0f, 300.0f, 150.0f}};
    bool taken[2] = {true, false};
    p = PickThrown(hand, ahead, two, nullptr, 2, 2500.0f, 90.0f, taken, PickRule::Aim);
    Check("volley: the untaken one", p.pick.index == 1 && !p.shared);
    taken[1] = true;
    p = PickThrown(hand, ahead, two, nullptr, 2, 2500.0f, 90.0f, taken, PickRule::Aim);
    Check("volley: all taken, shared", p.pick.index == 0 && p.shared);
    // Out of the cone and out of range.
    float behind[1][3] = {{-800.0f, 0.0f, 150.0f}};
    p = PickThrown(hand, ahead, behind, nullptr, 1, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("behind: not taken", p.pick.index < 0 && p.pick.inRange == 1 && p.pick.inCone == 0);
    float far[1][3] = {{3000.0f, 0.0f, 150.0f}};
    p = PickThrown(hand, ahead, far, nullptr, 1, 2500.0f, 90.0f, nullptr, PickRule::Aim);
    Check("beyond kunai_range: not taken (an archer at 30 m)", p.pick.index < 0 && p.pick.inRange == 0);
    // `kunai_pick nearest` is exactly the old picks, single and volley.
    float many[6][3];
    for (int i = 0; i < 6; ++i) {
        const float a = (-80.0f + 30.0f * i) * d, r = 400.0f + 350.0f * ((i * 7) % 6);
        many[i][0] = r * std::cos(a);
        many[i][1] = r * std::sin(a);
        many[i][2] = 100.0f + 20.0f * i;
    }
    const kunai::Pick old = kunai::PickTarget(hand, ahead, many, 6, 2500.0f, 90.0f);
    p = PickThrown(hand, ahead, many, nullptr, 6, 2500.0f, 90.0f, nullptr, PickRule::Nearest);
    Check("nearest = KunaiArc PickTarget", p.pick.index == old.index && p.pick.inRange == old.inRange &&
                                               p.pick.inCone == old.inCone);
    bool t6[6] = {false, false, true, false, true, false};
    t6[old.index] = true;
    const kunai::Pick oldVolley = multihold::PickUntaken(hand, ahead, many, 6, 2500.0f, 90.0f, t6);
    p = PickThrown(hand, ahead, many, nullptr, 6, 2500.0f, 90.0f, t6, PickRule::Nearest);
    Check("nearest = MultiHold PickUntaken", p.pick.index == oldVolley.index);
}

void TestWords() {
    Check("the default: aim, animals", ParseKunai("").rule == PickRule::Aim && ParseKunai("").animals);
    Check("kunai_pick nearest", ParseKunai("1 2 3\nkunai_pick nearest\n").rule == PickRule::Nearest);
    Check("kunai_animals no", !ParseKunai("kunai_animals no").animals);
    Check("kunai_animals off", !ParseKunai("kunai_animals off").animals);
    Check("another word is not it", ParseKunai("xkunai_pick nearest").rule == PickRule::Aim);
    Check("arrows: animals by default", ParseArrowAnimals(""));
    Check("arrow_aim_animals no", !ParseArrowAnimals("arrow_aim on\narrow_aim_animals no\n"));
}

}  // namespace

int main() {
    TestClassify();
    TestSlots();
    TestTiers();
    TestPick();
    TestWords();
    std::printf("enemy_ai: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
