// Offline checks for Jin's buffs (src/game/JinBuffs.h): jin_buffs.txt, the arithmetic each hook
// does, and the pieces of the game's code the hooks sit in.
//
//   build\bin\jin_buffs_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "game/JinBuffs.h"

using namespace tsv::jinbuffs;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void TestFile() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("file: no file is off", !s.on && !s.Changes() && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file changes nothing", s.on && !s.Changes() && bad == 0);
    s = Parse("damage_taken 0.6\nguard_taken 0.5\r\nresolve_gain 1.5 # more\n", true, &bad);
    Check("file: the three", s.on && Near(s.damageTaken, 0.6f) && Near(s.guardTaken, 0.5f) &&
                                 Near(s.resolveGain, 1.5f) && s.Changes() && bad == 0);
    s = Parse("damage_taken 5\nresolve_gain -1\nguard_taken x\n", true, &bad);
    Check("file: out of range is not understood", Near(s.damageTaken, 1.0f) &&
                                                      Near(s.resolveGain, 1.0f) &&
                                                      Near(s.guardTaken, 1.0f) && bad == 3);
    s = Parse("damage_taken 0.5\noff\n", true, &bad);
    Check("file: off", !s.on && !s.Changes() && bad == 0);
    s = Parse("log\n", true, &bad);
    Check("file: log", s.logAll && bad == 0);
    s = Parse("stat 0x55 + 0.5\nstat MaximumHealth x 1.25\nstat 37 = 0.1\n", true, &bad);
    Check("file: stats by hex, name and decimal",
          s.statCount == 3 && s.stats[0].id == 0x55 && s.stats[0].op == '+' &&
              Near(s.stats[0].value, 0.5f) && s.stats[1].id == 0x76 && s.stats[1].op == 'x' &&
              s.stats[2].id == 37 && s.stats[2].op == '=' && bad == 0);
    s = Parse("stat healingbonusscale X 2\nstat 0x55 + 1\n", true, &bad);
    Check("file: the last line for a stat wins", s.statCount == 1 && s.stats[0].op == '+' &&
                                                     Near(s.stats[0].value, 1.0f) && bad == 0);
    s = Parse("stat 0x55 * 2\nstat Nothing x 2\nstat 0x200 x 2\nstat 0x55 x\n", true, &bad);
    Check("file: bad stat lines", s.statCount == 0 && bad == 4);
    std::string many;
    for (int i = 0; i < kMostStats + 2; ++i) many += "stat " + std::to_string(i) + " x 2\n";
    s = Parse(many, true, &bad);
    Check("file: at most 16 stats", s.statCount == kMostStats && bad == 2);
    Check("file: names", StatId("DefenseScale") == 0x25 && StatId("0x25") == 0x25 &&
                             StatId("37") == 37 && StatId("x") == -1 && StatId("-1") == -1);
}

void TestArithmetic() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("damage: scaled", Near(ScaleDamage(50.0f, 0.6f), 30.0f));
    Check("damage: zero and below kept", ScaleDamage(0.0f, 0.5f) == 0.0f && ScaleDamage(-5.0f, 0.5f) == -5.0f);
    Check("damage: NaN kept", std::isnan(ScaleDamage(nan, 0.5f)));
    Check("damage: a bad factor keeps it", ScaleDamage(10.0f, -1.0f) == 10.0f && ScaleDamage(10.0f, nan) == 10.0f);
    Check("damage: none at 0", ScaleDamage(10.0f, 0.0f) == 0.0f);
    Check("resolve: a gain scaled", Near(ScaleGain(0.25f, 1.5f), 0.375f));
    Check("resolve: a spend kept", ScaleGain(-1.0f, 1.5f) == -1.0f && ScaleGain(0.0f, 2.0f) == 0.0f);
    StatRule r;
    r.op = 'x';
    r.value = 2.0f;
    Check("stat: times", Near(ApplyStat(r, 0.25f), 0.5f));
    r.op = '+';
    Check("stat: plus", Near(ApplyStat(r, 0.25f), 2.25f));
    r.op = '=';
    Check("stat: set", Near(ApplyStat(r, 0.25f), 2.0f));
    Check("stat: NaN kept", std::isnan(ApplyStat(r, nan)));
    Settings s = Parse("stat 0x25 x 1.1\n", true, nullptr);
    Check("stat: the rule for one", RuleFor(s, 0x25) != nullptr && RuleFor(s, 0x24) == nullptr);
    Check("describe", Describe(s).find("stat 0x25 (DefenseScale) x 1.100") != std::string::npos &&
                          Describe(Settings{}) == "off");
}

void TestPieces() {
    for (const tsv::pieces::Piece& p : kPieces) {
        Check("pieces: the pattern parses", tsv::pieces::PatternSize(p.pattern) >= 6);
    }
    Check("pieces: the damage join is in its pattern",
          kDamageHookFrom + 5 <= tsv::pieces::PatternSize(kPieces[kDamageJoin].pattern));
    Check("pieces: the getter's hook is in its pattern",
          kStatHookFrom + 5 <= tsv::pieces::PatternSize(kPieces[kStatGetter].pattern));
    Check("pieces: the pinned places", kPieces[kDamageJoin].rva + kDamageHookFrom == 0x854533 &&
                                           kPieces[kStatGetter].rva + kStatHookFrom == 0x8EB23E &&
                                           kPieces[kResolveJoin].rva == 0x8E2A41);
    Check("names: the research's stats", std::strcmp(NameOfStat(0x55), "HealingBonusScale") == 0 &&
                                             NameOfStat(0x1FF) == nullptr);
}

}  // namespace

void TestCombine() {
    Settings file = Parse("damage_taken 0.5\nstat MaximumHealth x 2\nstat Defense + 1\nlog\n", true, nullptr);
    Settings extra;
    Check("combine: extra off is the file", Combine(file, extra).damageTaken == 0.5f);
    extra.on = true;
    extra.damageTaken = 0.5f;
    extra.resolveGain = 2.0f;
    extra.stats[0] = {0x76, 'x', 1.5f};
    extra.stats[1] = {0x24, 'x', 3.0f};
    extra.stats[2] = {0x55, '+', 0.25f};
    extra.statCount = 3;
    const Settings c = Combine(file, extra);
    Check("combine: on", c.on && c.Changes());
    Check("combine: scales multiply", c.damageTaken == 0.25f && c.resolveGain == 2.0f && c.guardTaken == 1.0f);
    Check("combine: x and x multiply", RuleFor(c, 0x76) && RuleFor(c, 0x76)->value == 3.0f);
    Check("combine: + and x: the file wins", RuleFor(c, 0x24) && RuleFor(c, 0x24)->op == '+' &&
                                                 RuleFor(c, 0x24)->value == 1.0f);
    Check("combine: a new stat follows", c.statCount == 3 && RuleFor(c, 0x55) && RuleFor(c, 0x55)->value == 0.25f);
    Check("combine: the file's log kept", c.logAll);
    const Settings alone = Combine(Settings{}, extra);
    Check("combine: no file, the extra alone", alone.on && alone.damageTaken == 0.5f && alone.statCount == 3);
    extra.damageTaken = 100.0f;
    Check("combine: kept in range", Combine(file, extra).damageTaken == kMostDamageScale);
}

void TestGuardOrder() {
    // Genjutsu's (0) in slot 0, the yard's (0) in slot 1, Gofu's ward (-100) in slot 2, slot 3 empty.
    const bool used[4] = {true, true, true, false};
    const int order[4] = {0, 0, -100, -5};
    int out[4] = {-1, -1, -1, -1};
    const int n = tsv::jinbuffs::GuardOrder(used, order, 4, out);
    Check("guard order: the used ones only", n == 3);
    Check("guard order: the ward first, then the rest as set", out[0] == 2 && out[1] == 0 && out[2] == 1);
    const bool none[2] = {false, false};
    const int zero[2] = {0, 0};
    Check("guard order: none", tsv::jinbuffs::GuardOrder(none, zero, 2, out) == 0);
    const bool all[3] = {true, true, true};
    const int later[3] = {5, -1, 5};
    Check("guard order: a later order after, ties as set",
          tsv::jinbuffs::GuardOrder(all, later, 3, out) == 3 && out[0] == 1 && out[1] == 0 && out[2] == 2);
}

int main() {
    TestCombine();
    TestFile();
    TestArithmetic();
    TestPieces();
    TestGuardOrder();
    std::printf("jin_buffs_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
