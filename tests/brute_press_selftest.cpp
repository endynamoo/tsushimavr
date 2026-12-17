// Offline checks for the brutes' press and the dodge shares by kind (src/game/BrutePress.h): who is
// heavy or bears a shield, the words in enemy_dodge.txt and more_attackers.txt (and that the
// attackers' numbers ignore them), and who presses when.
#include <cstdio>

#include "game/BrutePress.h"
#include "game/MoreAttackers.h"

using namespace tsv::brutepress;
namespace animal = tsv::animal;

namespace {
int g_checks = 0, g_failures = 0;
void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAILED: %s\n", what);
    }
}
int32_t Find(const char* name) {
    for (int32_t i = 0; i < animal::kArchetypes; ++i) {
        if (std::strcmp(animal::kTable[i].name, name) == 0) return i;
    }
    return -1;
}
Heavy At(uintptr_t who, uint64_t ms, float m, bool fit = true) { return Heavy{who, ms, m * 100.0f, fit}; }
}  // namespace

int main() {
    for (const char* n : {"Brute", "HeavyShieldman", "HeavyShieldman2", "HeavyAxeman", "FireLancer", "OniBrute",
                          "OniBruteElite", "BloodBrute"}) {
        Check(KindOf(Find(n)) == Kind::Heavy, n);
    }
    for (const char* n : {"Shieldman", "SpikeShieldman", "BanditShieldman", "OniShieldman", "WarlordShieldman"}) {
        Check(KindOf(Find(n)) == Kind::Shield, n);
    }
    for (const char* n : {"Skirmisher", "Halberdman", "Archer", "Spearman", "DualSword", "Samurai", "OniLord", "Bear"}) {
        Check(KindOf(Find(n)) == Kind::Light, n);
    }
    Check(KindOf(-1) == Kind::Light, "an unknown archetype is light");
    Check(Presses(Find("Brute")) && Presses(Find("OniBrute")), "brutes press");
    Check(!Presses(Find("BloodBrute")) && !Presses(Find("Shieldman")), "no boss, no plain shield bearer");

    Shares s = ParseShares("0.93 900 0\n");
    Check(s.Of(Kind::Heavy) == kBruteDodge && s.Of(Kind::Shield) == kShieldDodge && s.Of(Kind::Light) == 1.0f,
          "the numbers alone: the defaults");
    s = ParseShares("1 900 0 1\nbrute 0.2\nshield 0\nlight 0.5\n");
    Check(s.Of(Kind::Heavy) == 0.2f && s.Of(Kind::Shield) == 0.0f && s.Of(Kind::Light) == 0.5f, "the shares' words");
    s = ParseShares("1 900 0 brute 7 shield x light -1");
    Check(s.Of(Kind::Heavy) == 1.0f && s.Of(Kind::Shield) == kShieldDodge && s.Of(Kind::Light) == 0.0f,
          "held to the range; not a number: the default");

    const char* file = "11 8 0 1 11 3 8 4\nrescue_count 5\npress on\npress_range 12\npress_turn 5\n";
    Settings p = Parse(file);
    Check(p.on && p.rangeM == 12.0f && p.turnS == 5.0f, "the press's words");
    Check(!Parse("press off\npress_range 12").on, "press off");
    Check(Parse("") == Settings{}, "no words: the defaults");
    const tsv::attackers::Settings a = tsv::attackers::Parse(file);
    Check(a.crowd == 11 && a.atOnce == 8 && a.often == 4.0f && a.archerGap == tsv::attackers::kDefaultArcherGap,
          "the attackers' numbers do not read the press's");
    Check(tsv::attackers::Parse("press_range 12\n3 2\n").melee == 3.0f, "nor when it stands first");

    Settings set;  // 20 m, 12 s
    bool changed = false;
    Turns t;
    Check(t.Update(1000, set, &changed) == 0 && !changed, "nobody: nobody presses");
    t.See(At(0x10, 1000, 8.0f));
    t.See(At(0x20, 1000, 5.0f));
    t.See(At(0x30, 1000, 2.0f, false));
    Check(t.Update(1000, set, &changed) == 0x20 && changed, "the nearest fit one presses");
    t.See(At(0x10, 2000, 1.0f));
    t.See(At(0x20, 2000, 9.0f));
    Check(t.Update(2000, set, &changed) == 0x20 && !changed, "he keeps his turn though another is nearer");
    t.See(At(0x10, 13000, 4.0f));
    t.See(At(0x20, 13000, 3.0f));
    Check(t.Update(13000, set, &changed) == 0x10 && changed, "his turn over: the other's");
    t.See(At(0x10, 14000, 4.0f, false));
    t.See(At(0x20, 14000, 3.0f));
    Check(t.Update(14000, set, &changed) == 0x20 && changed, "a broken guard ends the press at once");
    t.See(At(0x10, 15000, 4.0f, false));
    t.See(At(0x20, 15000, 24.0f));
    Check(t.Update(15000, set, &changed) == 0x20, "a little past the range he still comes");
    t.See(At(0x20, 15500, 26.0f));
    Check(t.Update(15500, set, &changed) == 0 && changed, "far past it he does not");
    t.See(At(0x20, 16000, 10.0f));
    Check(t.Update(16000, set, &changed) == 0x20, "back in range: he presses again");
    t.See(At(0x20, 40000, 10.0f));
    Check(t.Update(40000, set, &changed) == 0x20 && !changed, "alone he presses on past his turn");
    Check(t.Update(42000, set, &changed) == 0 && changed, "not seen for 2 s: gone");
    t.See(At(0x20, 43000, 10.0f));
    set.on = false;
    Check(t.Update(43000, set, &changed) == 0, "off: nobody");
    set.on = true;
    for (uintptr_t i = 1; i <= 40; ++i) t.See(At(0x100 + i, 50000 + i, 10.0f));
    Check(t.Update(50050, set, &changed) != 0, "more of them than the table holds");

    Check(Lifts(Wave::Melee, 2) && Lifts(Wave::Ranged, 2), "one told to wait is made an attacker");
    Check(!Lifts(Wave::Melee, 0) && !Lifts(Wave::Melee, 7) && !Lifts(Wave::Ranged, 3), "no other role is touched");
    Check(!Lifts(Wave::Other, 2) && !Lifts(Wave::None, 2), "no other kind of wave");

    std::printf("brute_press: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
