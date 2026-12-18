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
                                                      s.archers == kDefaultArchers && !s.together);
        Check("no file text either", Parse(nullptr).melee == kDefaultMelee);
    }
    {
        const Settings s = Parse("5");
        Check("one number is the melee budget", s.melee == 5.0f, s.melee);
        Check("and the rest are the defaults", s.archers == kDefaultArchers && !s.together &&
                                                   s.atOnce == kDefaultAtOnce &&
                                                   s.often == kDefaultOften);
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
              kArchers + 0x10 == 0x1234A20 && kArcherCounts * 4 == 0x20);
        Check("the budget is 11 floats", kBudgets * 4 == 0x2C);
        Check("the one-archer jump", kOneArcher == 0xAE9EB8 && kJe == 0x74 && kJmp == 0xEB);
    }
    // Archers join (2026-12-18): the word decides <together>; without it the third number does.
    {
        const Settings join = Parse("11 8 0 1 11 3 8 4\narchers join\n");
        Check("archers join: together, the numbers kept", join.together && join.archersWord == 1 &&
                                                              join.melee == 11.0f && join.archers == kMostArchers &&
                                                              join.free && join.crowd == 11 && join.atOnce == 8);
        const Settings apart = Parse("11 8 1 1 11 3 8 4\narchers apart\n");
        Check("archers apart: not together, even with a third 1", !apart.together && apart.archersWord == 0 &&
                                                                     apart.free && apart.atOnce == 8);
        const Settings none = Parse("11 8 0 1 11 3 8 4\n");
        Check("no word: the third number, as before", !none.together && none.archersWord == -1);
        Check("no word, a third 1", Parse("11 8 1").together);
        Check("the last word counts", Parse("archers apart\narchers join").together);
        Check("archers 1 is still a number, not the word",
              Parse("melee 2.5\narchers 1\ntogether 1\n").archersWord == -1);
        Check("a word around it is not it", ArchersWord("xarchers join") == -1 && ArchersWord("archers joined") == -1);
        Check("with = and :", ArchersWord("archers=join") == 1 && ArchersWord("archers: apart") == 0);
        Check("beside the rescue's and the press's words",
              Parse("11 8 0 1 11 3 8 4\nrescue_count 5\npress on\narchers join\n").together &&
                  Parse("11 8 0 1 11 3 8 4\nrescue_count 5\npress on\narchers join\n").crowd == 11);
    }
    // Archers not counted.
    {
        Check("archers are not counted without a fourth number", Parse("20 4 1").free);
        Check("a fourth 0 counts them, as the game", !Parse("20 4 1 0").free);
        Check("and the others stay", Parse("20 4 1 0").melee == kMostMelee &&
                                         Parse("20 4 1 0").together);
        Check("the arrow wave's rule byte", kArrowRule == 0xAE956A &&
                                                kGameWaveRules[kArrowWave] == kOtherRule);
        Check("a melee wave has the melee rule", kGameWaveRules[0] == kMeleeRule);
        // Swordsmen against the player: one costs 2 + 1 = 3, four of one kind 2 + 4 = 6.
        // With 5 in the fight the game's budget is 6.
        const float big = 6.0f + kMostMelee;
        Check("+20 while an arrow wave runs: one attacker wins",
              GroupScore(big, 3.0f, 1, kOtherRule) < GroupScore(big, 6.0f, 4, kOtherRule),
              GroupScore(big, 3.0f, 1, kOtherRule));
        Check("+20 with archers not counted: four win",
              GroupScore(big, 6.0f, 4, kMeleeRule) < GroupScore(big, 3.0f, 1, kMeleeRule),
              GroupScore(big, 6.0f, 4, kMeleeRule));
        Check("+3 while an arrow wave runs: four already win",
              GroupScore(9.0f, 6.0f, 4, kOtherRule) < GroupScore(9.0f, 3.0f, 1, kOtherRule));
        Check("the game's own budget: three of one kind (cost 5) and one are even",
              GroupScore(6.0f, 5.0f, 3, kOtherRule) == GroupScore(6.0f, 3.0f, 1, kOtherRule));
        Check("no rule: the size does not count",
              GroupScore(big, 3.0f, 1, 2) == GroupScore(big, 6.0f, 4, 2));
    }
    // Crowds and the most attacks a wave.
    {
        const Settings none = Parse("8 8 1 1");
        Check("crowd: four numbers give the default crowd", none.crowd == kDefaultCrowd &&
                                                                none.attacks == kDefaultAttacks);
        const Settings eight = Parse("8 8 1 1 8 3");
        Check("crowd: a fifth and sixth number", eight.crowd == 8 && eight.attacks == 3.0f);
        Check("crowd: 0 turns it off", Parse("8 8 1 1 0").crowd == 0);
        Check("crowd: held to 16", Parse("8 8 1 1 99").crowd == kMostCrowd);
        Check("crowd: a part is dropped", Parse("8 8 1 1 6.7").crowd == 6);
        Check("attacks: under 1 is the game's", Parse("8 8 1 1 6 0.5").attacks == 1.0f);
        Check("attacks: held to 5", Parse("8 8 1 1 6 50").attacks == kMostTimes);
        Check("the first four stay", eight.melee == 8.0f && eight.archers == 6.0f &&
                                         eight.together && eight.free);

        uintptr_t list[kMostCrowd] = {0x10};
        const uintptr_t nearby[] = {0x20, 0x10, 0, 0x30, 0x40, 0x50, 0x60, 0x70};
        int n = TopUp(list, 1, kMostCrowd, nearby, 8, 6);
        Check("top up: to six", n == 6, n);
        Check("top up: nearest first, no twice, no nulls",
              list[0] == 0x10 && list[1] == 0x20 && list[2] == 0x30 && list[3] == 0x40 &&
                  list[4] == 0x50 && list[5] == 0x60);
        uintptr_t full[2] = {0x10, 0x20};
        Check("top up: never past the room", TopUp(full, 1, 2, nearby, 8, 6) == 2 &&
                                                 full[1] == 0x20);
        uintptr_t big[kMostCrowd] = {1, 2, 3, 4, 5, 6, 7};
        Check("top up: a list already big stays", TopUp(big, 7, kMostCrowd, nearby, 8, 6) == 7);
        uintptr_t empty[kMostCrowd] = {};
        Check("top up: from nothing", TopUp(empty, 0, kMostCrowd, nearby, 3, 4) == 2 &&
                                          empty[0] == 0x20 && empty[1] == 0x10);
        Check("top up: no candidates", TopUp(list, 1, kMostCrowd, nearby, 0, 6) == 1);

        Check("attacks: x1 is the game's", MostAttacks(6, 1.0f) == 6);
        Check("attacks: x2", MostAttacks(3, 2.0f) == 6 && MostAttacks(9, 2.0f) == 18);
        Check("attacks: rounds up", MostAttacks(3, 1.5f) == 5, MostAttacks(3, 1.5f));
        Check("attacks: never over 99", MostAttacks(40, 5.0f) == kMostAttacksEver);
        Check("attacks: not a number is the game's", MostAttacks(4, NAN) == 4);
        Check("attacks: none stays none", MostAttacks(0, 3.0f) == 0);
        Check("attacks: records", MostAttacksAt(0, 0) == 0x181D1B4 &&
                                      MostAttacksAt(1, 0) == 0x181D224 &&
                                      MostAttacksAt(7, 2) == 0x181D4C0 + 0x48 + 4);
        Check("attacks: the pointers follow the records",
              kMostAttacks + kDifficulties * kDifficultyStride <= kMostAttacksPointers);
    }
    // At once: how many of a melee wave's attackers swing at the same time.
    {
        const Settings six = Parse("8 8 1 1 8 3");
        Check("at once: six numbers give the defaults",
              six.atOnce == kDefaultAtOnce && six.often == kDefaultOften);
        const Settings eight = Parse("8 6 0 1 8 3 4 2");
        Check("at once: a seventh and eighth number", eight.atOnce == 4 && eight.often == 2.0f);
        Check("at once: the first six stay", eight.melee == 8.0f && eight.archers == 6.0f &&
                                                 !eight.together && eight.free &&
                                                 eight.crowd == 8 && eight.attacks == 3.0f);
        Check("at once: 0 is the game's one", Parse("8 6 0 1 8 3 0").atOnce == 1);
        Check("at once: held to 8", Parse("8 6 0 1 8 3 99").atOnce == kMostAtOnce);
        Check("at once: a part is dropped", Parse("8 6 0 1 8 3 2.9").atOnce == 2);
        Check("often: under 1 is the game's", Parse("8 6 0 1 8 3 3 0.5").often == 1.0f);
        Check("often: held to 4", Parse("8 6 0 1 8 3 3 50").often == kMostOften);
        Check("at once: the game's is 1 and 3", kGameAtOnce == 1 && kGameEngaged == 3);
        Check("engaged: three attackers and two closing in", Engaged(kGameEngaged, 3) == 5);
        Check("engaged: never fewer than the game's", Engaged(kGameEngaged, 1) == 3 &&
                                                          Engaged(kGameEngaged, 0) == 3);
        Check("engaged: eight", Engaged(kGameEngaged, kMostAtOnce) == 10);
        Check("gap: twice as often is half", Gap(0.6f, 2.0f) == 0.3f, Gap(0.6f, 2.0f));
        Check("gap: none stays none", Gap(0.0f, 2.0f) == 0.0f && Gap(-1.0f, 2.0f) == -1.0f);
        Check("gap: 1 and less change nothing", Gap(1.5f, 1.0f) == 1.5f && Gap(1.5f, 0.5f) == 1.5f);
        Check("gap: not a number changes nothing", Gap(1.5f, NAN) == 1.5f);
        Check("at once: the fields of a record",
              RecordAt(0, 0, kRecordAtOnce) == 0x181D1C4 &&
                  RecordAt(1, 2, kRecordEngaged) == 0x181D220 + 0x48 + 0x18 &&
                  RecordAt(7, 2, kRecordGap) == 0x181D4C0 + 0x48 + 0x1C);
        Check("at once: the last field is inside the last record",
              RecordAt(7, 2, kRecordGap) + 4 <= MostAttacksAt(7, 2) - kRecordMost + kRecordStride);
        Check("at once: the most and the at-once of a record are 0x10 apart",
              RecordAt(3, 1, kRecordAtOnce) - MostAttacksAt(3, 1) == 0x10);
        Check("gaps: difficulty 1 waits 0.5 to 2 s",
              kGameAttackGaps[0 * 4 + 1] == 0.5f && kGameAttackGaps[6 * 4 + 1] == 2.0f);
        Check("gaps: 7 kinds of 4 difficulties", kAttackGapCount == 7 * 4 &&
                                                    kAttackGaps == 0x122D2A0);
        Check("wave gaps: difficulty 1", kGameWaveGap[1][0] == 0.6f &&
                                             kGameWaveGap[1][1] == 0.15f &&
                                             kGameWaveGap[1][2] == 0.0f);
    }
    // Archers one after another: the ninth number, and when an archer of an arrow wave may
    // be told to shoot.
    {
        const Settings eight = Parse("8 6 0 1 8 3 4 2");
        Check("archers: eight numbers give the default gap", eight.archerGap == kDefaultArcherGap &&
                                                                 kDefaultArcherGap == 0.75f);
        const Settings nine = Parse("8 6 0 1 8 3 4 2 1.5");
        Check("archers: a ninth number", nine.archerGap == 1.5f, nine.archerGap);
        Check("archers: the first eight stay", nine.melee == 8.0f && nine.archers == 6.0f &&
                                                   !nine.together && nine.free &&
                                                   nine.crowd == 8 && nine.attacks == 3.0f &&
                                                   nine.atOnce == 4 && nine.often == 2.0f);
        Check("archers: 0 is the game's volleys", Parse("8 6 0 1 8 3 4 2 0").archerGap == 0.0f &&
                                                      GapTicks(0.0f) == 0);
        Check("archers: less than 0 is 0", Parse("8 6 0 1 8 3 4 2 -1").archerGap == 0.0f);
        Check("archers: held to 5 s", Parse("8 6 0 1 8 3 4 2 60").archerGap == kMostArcherGap);
        Check("archers: not a number is the default",
              Parse("8 6 0 1 8 3 4 2 nan").archerGap == kDefaultArcherGap);
        Check("archers: a tenth number is not read",
              Parse("8 6 0 1 8 3 4 2 1 7").archerGap == 1.0f);
        Check("archers: ticks", GapTicks(1.0f) == 1440 && GapTicks(0.75f) == 1080 &&
                                    GapTicks(9.0f) == 5 * 1440 && GapTicks(NAN) == 0,
              GapTicks(0.75f));
        Check("archers: the slot and its function",
              kArrowWaveVtable + kNotBeforeSlot == 0x12A7930 && kNoWaveLimit == 0x999890 &&
                  kNoLimit == static_cast<int32_t>(0xFFFFC7C0));

        const int32_t now = 200000, gap = 1440;
        const Archer none[1] = {{0, 0}};
        Turn t = ArcherTurn(0, none, 0, now, gap);
        Check("turn: the first archer may shoot at once", t.notBefore == kNoLimit && !t.waiting &&
                                                              t.drawing == 0);
        const Archer idle[3] = {{0, now - 50}, {2, now - 10}, {1, now - 5}};
        t = ArcherTurn(0, idle, 3, now, gap);
        Check("turn: others not told do not hold him", t.notBefore == kNoLimit && t.drawing == 0);
        const Archer told[2] = {{kTold, now}, {0, now}};
        t = ArcherTurn(0, told, 2, now, gap);
        Check("turn: one told this update holds the next (the same update)",
              t.waiting && t.notBefore == now + 1 && t.notBefore > now);
        const Archer waits[1] = {{kTold, now - 2 * 1440}};
        t = ArcherTurn(0, waits, 1, now, gap);
        Check("turn: one told 2 s ago and not drawing still holds him", t.waiting &&
                                                                         t.notBefore > now);
        const Archer stuck[1] = {{kTold, now - kWaitingMost}};
        t = ArcherTurn(0, stuck, 1, now, gap);
        Check("turn: one told 3 s ago and never drawing is stuck: no longer holds",
              !t.waiting && t.notBefore == now - kWaitingMost + gap && t.notBefore <= now);
        const Archer drawing[1] = {{kDrawing, now - 300}};
        t = ArcherTurn(0, drawing, 1, now, gap);
        Check("turn: one began to draw 0.2 s ago: wait the rest of the gap",
              !t.waiting && t.notBefore == now - 300 + gap && t.notBefore > now);
        const Archer drew[1] = {{kDrawing, now - 1500}};
        t = ArcherTurn(0, drew, 1, now, gap);
        Check("turn: one began 1.04 s ago with a 1 s gap: now", t.notBefore <= now);
        const Archer mixed[3] = {{kDrawing, now - 2000}, {kOther, now - 400}, {kShot, now - 10}};
        t = ArcherTurn(0, mixed, 3, now, gap);
        Check("turn: the last to begin counts, one who has shot does not",
              t.drawing == 2 && t.last == now - 400 && t.notBefore == now - 400 + gap);
        Check("turn: one told keeps it",
              ArcherTurn(kTold, told, 2, now, gap).notBefore == kNoLimit);
        Check("turn: one drawing keeps it",
              ArcherTurn(kDrawing, drawing, 1, now, gap).notBefore == kNoLimit &&
                  ArcherTurn(kShot, drawing, 1, now, gap).notBefore == kNoLimit &&
                  ArcherTurn(kOther, drawing, 1, now, gap).notBefore == kNoLimit);
        Check("turn: no gap is the game's",
              ArcherTurn(0, drawing, 1, now, 0).notBefore == kNoLimit &&
                  ArcherTurn(0, told, 2, now, 0).notBefore == kNoLimit);
        const Archer start[1] = {{kDrawing, kNoLimit - 300}};
        Check("turn: the clock's start", ArcherTurn(0, start, 1, kNoLimit, gap).notBefore ==
                                             kNoLimit - 300 + gap);
        const Archer far[1] = {{kDrawing, INT32_MAX - 10}};
        Check("turn: no overflow",
              ArcherTurn(0, far, 1, INT32_MAX - 5, gap).notBefore == INT32_MAX);
        const Archer early[1] = {{kDrawing, INT32_MIN}};
        Check("turn: never before the game's own", ArcherTurn(0, early, 1, 0, gap).notBefore ==
                                                       kNoLimit);
        // The wave's end: none new in its last 2 s while others draw.
        Check("ends: 5 s after the start", WaveEnds(1000, 5.0f) == 1000 + 5 * 1440 &&
                                               WaveEnds(1000, 0.5f) == 1000 + 720);
        Check("ends: not a sensible time is never", WaveEnds(1000, NAN) == INT32_MAX &&
                                                        WaveEnds(1000, 0.0f) == INT32_MAX &&
                                                        WaveEnds(1000, -1.0f) == INT32_MAX &&
                                                        WaveEnds(1000, 1e9f) == INT32_MAX);
        Check("ends: no overflow", WaveEnds(INT32_MAX - 10, 5.0f) == INT32_MAX);
        const int32_t ends = now + 1440;  // 1 s left
        t = ArcherTurn(0, drew, 1, now, gap, ends);
        Check("late: 1 s left while one draws: not in this wave",
              t.late && t.notBefore == ends && t.notBefore > now);
        t = ArcherTurn(0, drew, 1, now, gap, now - 10);
        Check("late: past the end: not now", t.late && t.notBefore == now + 1);
        t = ArcherTurn(0, drew, 1, now, gap, now + kLastTold);
        Check("late: exactly 2 s left is in time", !t.late && t.notBefore <= now);
        t = ArcherTurn(0, none, 0, now, gap, ends);
        Check("late: the first of a wave is left to the game", !t.late && t.notBefore == kNoLimit);
        t = ArcherTurn(0, told, 2, now, gap, ends);
        Check("late: one told still holds him", t.waiting && t.notBefore == now + 1);

        // Five archers that the game would tell in one update: with the slot, one after another.
        // Each begins to draw 0.25 s after he is told; 60 updates a second.
        auto Wave = [](int32_t gapTicks, int32_t endsAfter, int32_t* first, int32_t* second) {
            Archer wave[5] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
            const int32_t begin = 100000;
            const int32_t waveEnds = endsAfter == INT32_MAX ? INT32_MAX : begin + endsAfter;
            int turns = 0;
            for (int32_t clock = begin; clock < begin + 8 * 1440 && turns < 5; clock += 24) {
                for (int i = 0; i < 5; ++i) {  // the game's order: each in turn
                    if (wave[i].instruction == kTold && clock - wave[i].since >= 360) {
                        wave[i] = {kDrawing, clock};
                        continue;
                    }
                    if (wave[i].instruction != 0) {
                        continue;
                    }
                    Archer others[4];
                    int n = 0;
                    for (int j = 0; j < 5; ++j) {
                        if (j != i) others[n++] = wave[j];
                    }
                    if (clock >= ArcherTurn(0, others, n, clock, gapTicks, waveEnds).notBefore) {
                        wave[i] = {kTold, clock};
                        ++turns;
                        if (turns == 1) *first = clock;
                        if (turns == 2) *second = clock;
                    }
                }
            }
            return turns;
        };
        int32_t told1 = -1, told2 = -1;
        int turns = Wave(gap, INT32_MAX, &told1, &told2);
        Check("volley: five archers, all told within 6 s", turns == 5, turns);
        Check("volley: the second is told a gap after the first began to draw",
              told2 - told1 >= 360 + gap && told2 - told1 < 360 + gap + 48, told2 - told1);
        turns = Wave(GapTicks(kDefaultArcherGap), 5 * 1440, &told1, &told2);
        Check("volley: the default gap in a 5 s wave: four, the fifth in the next wave",
              turns == 4, turns);
        Check("volley: the default gap: 1 s from one order to the next",
              told2 - told1 >= 1440 && told2 - told1 < 1440 + 48, told2 - told1);
        turns = Wave(0, 5 * 1440, &told1, &told2);
        Check("volley: no gap is the game's: all five in the first update",
              turns == 5 && told2 == told1, turns);
    }
    // more_enemies.txt (MoreEnemies.h)
    {
        namespace en = tsv::enemies;
        const en::Settings none = en::Parse("");
        Check("enemies: defaults", none.often == en::kDefaultOften && none.many == en::kDefaultMany);
        Check("enemies: the mod's defaults are the tested triple (48 24 12 size 3 garrison 3; the "
              "war scale rolled back, fix/crash-2025)",
              en::kDefaultOften == 48.0f && en::kDefaultMany == 24.0f &&
                  en::kDefaultGroups == 12.0f && none.groups == en::kDefaultGroups &&
                  none.size == 3.0f && none.garrison == 3.0f && none.animals == 1.0f &&
                  none.cap == 48);
        const auto same = [](const en::Settings& a, const en::Settings& b) {
            return a.often == b.often && a.many == b.many && a.groups == b.groups &&
                   a.size == b.size && a.garrison == b.garrison && a.animals == b.animals &&
                   a.cap == b.cap && a.fps == b.fps;
        };
        Check("enemies: an empty file is the same as the shipped text",
              same(en::Parse(en::kShippedText), none));
        Check("war: the 2026-12-08 shipped text is read as today's",
              same(en::ParseFile("48 24 12 size 3 garrison 3\n"), none) &&
                  same(en::ParseFile("  48 24 12\r\nsize 3  garrison 3"), none));
        Check("crash-2025: the war text the mod wrote this evening is read as the tested triple",
              same(en::ParseFile("96 48 24 size 9 garrison 9 animals 3\n"), none) &&
                  same(en::ParseFile(" 96 48 24\r\nsize 9 garrison 9  animals 3"), none) &&
                  en::ParseFile("96 48 24 size 9 garrison 9 animals 3\n").size == 3.0f);
        Check("crash-2025: a player's own war text stays his",
              en::ParseFile("96 48 24 size 9 garrison 9 animals 3 cap 150").size == 9.0f &&
                  en::ParseFile("96 48 24 size 9 garrison 9 animals 3 cap 150").cap == 150 &&
                  en::ParseFile("96 48 24 size 9 garrison 9 animals 3 cap 150").animals == 3.0f &&
                  en::ParseFile("96 48 24 size 9 garrison 9").groups == 24.0f);
        Check("war: any other text stays the player's own",
              en::ParseFile("48 24 12 size 3 garrison 2").garrison == 2.0f &&
                  en::ParseFile("48 24 12 size 3 garrison 3 cap 30").size == 3.0f &&
                  en::ParseFile("48 24 12 size 3").size == 3.0f &&
                  en::ParseFile("16 8 4").often == 16.0f && same(en::ParseFile(""), none) &&
                  same(en::ParseFile(nullptr), none));
        Check("person: on by default and in the shipped text (docs/SPAWN-NEVER-APPEARS.md)",
              none.person && en::Parse(en::kShippedText).person && en::ParseFile("").person);
        Check("person: `person 0` turns it off, any other number keeps it on, a bare word does nothing",
              !en::Parse("48 24 12 size 3 garrison 3 person 0").person &&
                  !en::Parse("PERSON=0").person && en::Parse("person 1").person &&
                  en::Parse("person 2").person && en::Parse("person").person &&
                  !en::ParseFile("48 24 12 person 0").person &&
                  en::Parse("48 24 12 size 3 garrison 3 person 0").size == 3.0f &&
                  en::Parse("person 0 48 24 12").often == 48.0f);
        Check("war: same words", en::SameWords("a b", " a\tb\n") && !en::SameWords("a b", "a bc") &&
                                     !en::SameWords("a b", "a") && !en::SameWords("ab", "a b"));
        Check("war: animals, held to 1..12", en::Parse("animals 5").animals == 5.0f &&
                                                 en::Parse("animals 0").animals == 1.0f &&
                                                 en::Parse("animals 99").animals == en::kMostSize &&
                                                 en::Parse("animals nan").animals == en::kDefaultAnimals);
        Check("war: the limits raised", en::kMostSize == 12.0f && en::kMostOften == 100.0f &&
                                            en::kMostMany == 50.0f && en::kMostGroups == 24.0f &&
                                            en::kMostLive == 192 && en::kDefaultGroupCap == 48 &&
                                            en::kMostGroupCap == 300 &&
                                            en::groups::kMostAddedPerGroup == 60);
        Check("war: the cap fits the spawn registry",
              en::kMostGroupCap < tsv::spawnsys::Registry::kSize);
        const en::Settings two = en::Parse("8 3");
        Check("enemies: two numbers", two.often == 8.0f && two.many == 3.0f &&
                                          two.groups == en::kDefaultGroups);
        const en::Settings three = en::Parse("8 4 3\n");
        Check("enemies: three numbers", three.groups == 3.0f, three.groups);
        Check("enemies: groups are held to 1..24",
              en::Parse("8 4 0").groups == 1.0f && en::Parse("8 4 99").groups == en::kMostGroups);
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
        Check("cooldown: 8 times as often is an eighth",
              en::Cooldown(minute, now, 8.0f) == now + 60 * 1440 / 8);
        Check("cooldown: never under half a second",
              en::Cooldown(now + 2 * 1440, now, 20.0f) == now + 720);
        Check("cooldown: 4 to 5 s at 8 times is half a second to 0.6 s",
              en::Cooldown(now + 4 * 1440, now, 8.0f) == now + 720 &&
                  en::Cooldown(now + 5 * 1440, now, 8.0f) == now + 900);
        Check("cooldown: a game's wait under half a second stays",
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
        Check("live: x2", en::Live(2, 2.0f) == 4, en::Live(2, 2.0f));
        Check("live: rounds up", en::Live(3, 1.5f) == 5, en::Live(3, 1.5f));
        Check("live: 1 changes nothing", en::Live(6, 1.0f) == 6);
        Check("live: 0 and less stay", en::Live(0, 2.0f) == 0 && en::Live(-1, 2.0f) == -1);
        Check("live: no limit stays (no slots)", en::Live(INT32_MAX, 2.0f) == INT32_MAX);
        Check("live: held to the most", en::Live(20, 12.0f) == en::kMostLive);
        Check("live: a game's own above the most stays", en::Live(200, 2.0f) == 200);
        Check("live: 8 at x24 is 192, the most", en::Live(8, 24.0f) == 192 && en::kMostLive == 192);
        Check("live: 8 at x12 is 96", en::Live(8, 12.0f) == 96);
        Check("live: not a number changes nothing", en::Live(3, NAN) == 3);
        Check("enemies: pool hook", en::kPoolMadeAt == 0x9F2086);

        // "Triple everything" (2026-12-08): the tested 16 8 4, tripled, with bigger groups.
        const en::Settings triple = en::Parse("48 24 12 size 3 garrison 3\n");
        Check("triple: 48 24 12 are allowed", triple.often == 48.0f && triple.many == 24.0f &&
                                                  triple.groups == 12.0f, triple.groups);
        Check("triple: size and garrison 3", triple.size == 3.0f && triple.garrison == 3.0f);
        Check("triple: cap and fps their defaults",
              triple.cap == en::kDefaultGroupCap && triple.fps == en::kDefaultGroupFps);
        Check("groups: x3 by default", none.size == 3.0f && none.garrison == 3.0f);
        Check("groups: the old 16 8 4 keeps its numbers, groups x3",
              en::Parse("16 8 4").size == 3.0f && en::Parse("16 8 4").groups == 4.0f);
        Check("groups: size 1 is the game's own", en::Parse("size 1 garrison 1").size == 1.0f &&
                                                     en::Parse("size 1 garrison 1").garrison == 1.0f);
        Check("groups: the frame rate guard is 50", en::kDefaultGroupFps == 50.0f);
        const en::Settings words = en::Parse("size 2.5\r\ngarrison=2\ncap 30\nfps: 72\n");
        Check("groups: words alone leave the numbers alone",
              words.often == en::kDefaultOften && words.many == en::kDefaultMany &&
                  words.groups == en::kDefaultGroups, words.often);
        Check("groups: words, with = and :", words.size == 2.5f && words.garrison == 2.0f &&
                                               words.cap == 30 && words.fps == 72.0f, words.fps);
        Check("groups: words in any case and order, numbers after them",
              en::Parse("SIZE 3 16 8").size == 3.0f && en::Parse("SIZE 3 16 8").often == 16.0f &&
                  en::Parse("SIZE 3 16 8").many == 8.0f);
        Check("groups: size held to 1..12",
              en::Parse("size 0.2").size == 1.0f && en::Parse("size 99").size == en::kMostSize);
        Check("groups: cap held to 1..300",
              en::Parse("cap 0").cap == 1 && en::Parse("cap 1000").cap == en::kMostGroupCap);
        Check("groups: fps held to 0..144, 0 is no guard",
              en::Parse("fps -5").fps == 0.0f && en::Parse("fps 500").fps == en::kMostGroupFps);
        Check("groups: not a number is the default", en::Parse("size nan").size == en::kDefaultSize &&
                                                         en::Parse("cap inf").cap == en::kDefaultGroupCap);
        Check("groups: a word with no number is nothing",
              en::Parse("size garrison 3").size == en::kDefaultSize && en::Parse("size garrison 3").garrison == 3.0f);
        Check("groups: unknown words are passed over", en::Parse("hello 16 world 8").many == 8.0f);
        Check("groups: a note to the line's end", en::Parse("# size 1.5\n16").size == en::kDefaultSize &&
                                                      en::Parse("# size 1.5\n16").often == 16.0f);
        Check("groups: inf is still a number (the default)", en::Parse("8 inf").many == en::kDefaultMany);

        namespace gr = en::groups;
        Check("wanted: a group of 4, tripled, gets 8", gr::Wanted(4, 3.0f) == 8, gr::Wanted(4, 3.0f));
        Check("wanted: of 1, tripled, 2", gr::Wanted(1, 3.0f) == 2);
        Check("wanted: x1 is none", gr::Wanted(6, 1.0f) == 0);
        Check("wanted: no members, none", gr::Wanted(0, 3.0f) == 0 && gr::Wanted(-2, 3.0f) == 0);
        Check("wanted: x1.5 rounds", gr::Wanted(3, 1.5f) == 2 && gr::Wanted(2, 1.5f) == 1);
        Check("wanted: never over the most a group",
              gr::Wanted(40, 3.0f) == gr::kMostAddedPerGroup && gr::Wanted(40, 4.0f) == gr::kMostAddedPerGroup);
        Check("wanted: over x12 is x12", gr::Wanted(2, 50.0f) == 22, gr::Wanted(2, 50.0f));
        Check("war: a group of 5 at x9 gets 40", gr::Wanted(5, 9.0f) == 40, gr::Wanted(5, 9.0f));
        Check("war: a camp of 10 at x9 gets the most, 60", gr::Wanted(10, 9.0f) == 60);
        Check("war: a bear at x3 gets 2, a pack of 3 wolves 6",
              gr::Wanted(1, 3.0f) == 2 && gr::Wanted(3, 3.0f) == 6);
        Check("wanted: not a number is none", gr::Wanted(4, NAN) == 0);
        Check("batch: what is missing, at most a batch (2 every 0.75 s again, fix/crash-2025)",
              gr::Batch(8, 0, 0, 48, gr::kBatch) == 2 && gr::kBatch == 2 && gr::kGapMs == 750);
        Check("batch: the last one", gr::Batch(8, 7, 0, 48, 2) == 1);
        Check("batch: done", gr::Batch(8, 8, 0, 48, 2) == 0 && gr::Batch(8, 9, 0, 48, 2) == 0);
        Check("batch: the cap", gr::Batch(8, 0, 47, 48, 2) == 1 && gr::Batch(8, 0, 48, 48, 2) == 0);
        Check("batch: over the cap, none", gr::Batch(8, 0, 60, 48, 2) == 0);
        Check("batch: none left in this look", gr::Batch(8, 0, 0, 48, 0) == 0);
        Check("due: the first", gr::Due(true, 1000, 0));
        Check("due: the gap", !gr::Due(true, 1000 + gr::kGapMs - 1, 1000) &&
                                  gr::Due(true, 1000 + gr::kGapMs, 1000));
        Check("due: never without frame room", !gr::Due(false, 100000, 0));

        // The frame-rate guard (IntroHorde.h FrameRate, the same the horde uses).
        tsv::horde::FrameRate rate;
        Check("fps: not known yet, no room", !rate.Room(en::kDefaultGroupFps));
        Check("fps: 0 is no guard", rate.Room(0.0f));
        for (int i = 0; i < 40; ++i) rate.Add(1000.0 / 90.0);
        Check("fps: 90 fps has room over 50", rate.Room(en::kDefaultGroupFps), rate.Fps());
        for (int i = 0; i < 200; ++i) rate.Add(1000.0 / 40.0);
        Check("fps: 40 fps has none", !rate.Room(en::kDefaultGroupFps), rate.Fps());
        Check("fps: so no batch is due", !gr::Due(rate.Room(en::kDefaultGroupFps), 100000, 0));
        for (int i = 0; i < 20; ++i) rate.Add(5000.0);
        Check("fps: a load's long frames are left out", !rate.Room(en::kDefaultGroupFps));

        const uint64_t rises[4] = {0, 50000, 0, 0};
        Check("systemic: started as a pool's live count rose", gr::NearRise(52000, rises, 4) &&
                                                                    gr::NearRise(45000, rises, 4));
        Check("systemic: not long before or after", !gr::NearRise(50000 + gr::kSystemicWindowMs + 1, rises, 4) &&
                                                         !gr::NearRise(30000, rises, 4));
        const uint64_t none4[4] = {};
        Check("systemic: no rise, a garrison", !gr::NearRise(5000, none4, 4));
        Check("mult: by kind", gr::Mult(gr::Kind::Systemic, 3.0f, 2.0f) == 3.0f &&
                                   gr::Mult(gr::Kind::Garrison, 3.0f, 2.0f) == 2.0f &&
                                   gr::Mult(gr::Kind::Wildlife, 9.0f, 9.0f, 3.0f) == 3.0f &&
                                   gr::Mult(gr::Kind::Wildlife, 9.0f, 9.0f) == 1.0f);
        Check("kind names", std::strcmp(gr::KindName(gr::Kind::Systemic), "systemic") == 0 &&
                                std::strcmp(gr::KindName(gr::Kind::Garrison), "garrison") == 0 &&
                                std::strcmp(gr::KindName(gr::Kind::Wildlife), "wildlife") == 0);
        // The animals a wildlife group copies (AnimalKind.h: 4 Dog, 5 Deer, 6 Bear, 9 Boar,
        // 11 Horse, 24 Wolf, 54 OniDog; 0 Skirmisher, 14 PedMale).
        Check("wild: bears, wolves, boars, Oni dogs", gr::WildFighter(6) && gr::WildFighter(24) &&
                                                          gr::WildFighter(9) && gr::WildFighter(54));
        Check("wild: not the villages' dogs, deer, horses or people",
              !gr::WildFighter(4) && !gr::WildFighter(5) && !gr::WildFighter(11) &&
                  !gr::WildFighter(0) && !gr::WildFighter(14) && !gr::WildFighter(-1) &&
                  !gr::WildFighter(500));
        Check("enemies: hook sites", en::kCooldownAt == 0x9FD511 && en::kSuppressAt == 0x9FA63F &&
                                         en::kUnspawnAt == 0x9FF3D1);
    }
    {
        // The melee wave a new one replaces: why it would be done (logging only).
        WaveState w;
        w.now = 10 * kTicks;
        w.start = 9 * kTicks;
        w.most = 27;
        w.times[0] = 4.0f;
        w.times[1] = 10.0f;
        w.times[2] = 5.0f;
        w.health = 1.0f;
        Check("wave: 1 s old, no attack yet: still running", WhyEnded(w) == kStillRunning);
        w.start = 5 * kTicks;
        Check("wave: 5 s with no attack: done", WhyEnded(w) == kEndNoAttack);
        w.first = 8 * kTicks;
        w.last = 9 * kTicks;
        w.attacks = 2;
        Check("wave: attacks 2 and 1 s ago: running", WhyEnded(w) == kStillRunning);
        w.first = -1 * kTicks;
        Check("wave: 11 s after its first attack: done", WhyEnded(w) == kEndAfterFirst);
        w.first = 4 * kTicks;
        w.last = 4 * kTicks;
        Check("wave: 6 s after its last attack: done", WhyEnded(w) == kEndAfterLast);
        w.last = 9 * kTicks;
        w.attacks = 27;
        Check("wave: its most attacks: done", WhyEnded(w) == kEndMostAttacks);
        w.attacks = 3;
        w.mercy[1] = 0.3f;
        w.mercy[2] = 0.3f;
        w.health = 0.25f;
        Check("wave: no mercy before +0x734 counts", WhyEnded(w) == kStillRunning);
        w.mercyIndex = 1;
        Check("wave: Jin under the mercy share: spared", WhyEnded(w) == kEndMercy);
        w.mercyIndex = 7;
        w.mercy[2] = 0.2f;
        Check("wave: the mercy index is held to 2", WhyEnded(w) == kStillRunning);
        w.health = -1.0f;
        w.mercy[2] = 1.0f;
        Check("wave: Jin's health not known: no mercy", WhyEnded(w) == kStillRunning);
        w.most = 0;
        w.attacks = 0;
        Check("wave: no most (0) is not reached", WhyEnded(w) == kStillRunning);
        char text[200];
        EndText(kStillRunning, text, sizeof(text));
        Check("wave text: running", std::strstr(text, "still running") != nullptr);
        EndText(kEndNoAttack | kEndMercy, text, sizeof(text));
        Check("wave text: two reasons, in order",
              std::strstr(text, "no attack in its first seconds; spared Jin") != nullptr);
        char tiny[8];
        EndText(kEndMostAttacks | kEndAfterLast, tiny, sizeof(tiny));
        Check("wave text: cut to its room", std::strlen(tiny) == sizeof(tiny) - 1);
        EndText(kEndMercy, nullptr, 0);  // nothing to write into: nothing happens
        Check("wave: the melee wave's vtable", kMeleeWaveVtable == 0x12A75C0);
        Check("wave: its fields", kWaveTimes == 0x6D8 && kWaveMost == 0x6F8 &&
                                      kWaveMercy == 0x6FC && kWaveAttacks == 0x730 &&
                                      kWaveMercyIndex == 0x734 && kWaveFirst == 0x738 &&
                                      kWaveLast == 0x73C && kHealth == 0x1974 &&
                                      kMostHealth == 0x1970);
    }
    {
        // Melee in ranged waves (bout 124): the setting and what a melee attacker is told.
        Check("ranged: on by default", Parse("").ranged && Parse("8 8 0 1 8 3 6 4").ranged);
        Check("ranged: the tenth number turns it off", !Parse("8 8 0 1 8 3 6 4 0.75 0").ranged);
        Check("ranged: the tenth number 1 keeps it", Parse("8 8 0 1 8 3 6 4 0.75 1").ranged);
        Check("ranged: told to attack is kept", RangedOrder(kTold, 0, 6, true) == -1);
        Check("ranged: in an attack is kept", RangedOrder(kDrawing, 0, 6, true) == -1 &&
                                                  RangedOrder(kOther, 0, 6, true) == -1);
        Check("ranged: the game's 0 becomes attack when ready", RangedOrder(0, 2, 6, true) == kTold);
        Check("ranged: after his attack (5), again when ready", RangedOrder(kShot, 0, 6, true) == kTold);
        Check("ranged: not ready: close in", RangedOrder(0, 0, 6, false) == kCloseIn);
        Check("ranged: at once full: close in", RangedOrder(0, 6, 6, true) == kCloseIn);
        Check("ranged: closing in stays", RangedOrder(kCloseIn, 6, 6, true) == -1);
        Check("ranged: closing in attacks when there is room", RangedOrder(kCloseIn, 5, 6, true) == kTold);
        Check("ranged: at once 0 is held to 1", RangedOrder(0, 0, 0, true) == kTold &&
                                                    RangedOrder(0, 1, 0, true) == kCloseIn);
        Check("ranged: the sites", kRangedRoleAt == 0xCCE87B && kRangedNext == 0xCCE903 &&
                                       kSpecialWaveVtable == 0x12A7990 && kArrowWaveVtable == 0x12A78D0);
    }
    std::printf("more_attackers: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
