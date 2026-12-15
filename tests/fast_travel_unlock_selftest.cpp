// Offline checks for unlock_fast_travel.txt (src/game/FastTravelUnlock.h): the file's words, which
// locations are shown, and the real value handed to the game's discovery ask, so the mod's bit never
// reaches the task graph (the save) unless the game itself discovers the place.
//
//   build\bin\fast_travel_unlock_selftest.exe

#include <cstdio>
#include <string>

#include "game/FastTravelUnlock.h"

using namespace tsv::fasttravel;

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

void TestFile() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("file: no file is off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file is on, every kind", s.on && !s.dry && s.kinds.empty() && s.skip.empty() && bad == 0);
    s = Parse("off\n", true, &bad);
    Check("file: off", !s.on && bad == 0);
    s = Parse("dry", true, &bad);
    Check("file: dry", s.on && s.dry && bad == 0);
    s = Parse("kinds Shrine FoxShrine 12 Haiku\nskip Lighthouse", true, &bad);
    Check("file: kinds by name and number", s.kinds.size() == 4 && s.kinds[0] == 7 && s.kinds[1] == 11 &&
                                                s.kinds[2] == 12 && s.kinds[3] == 10 && bad == 0);
    Check("file: skip", s.skip.size() == 1 && s.skip[0] == 32);
    s = Parse("kinds Nowhere 99 shrine", true, &bad);
    Check("file: unknown kinds are not understood (names as written)", s.kinds.empty() && bad == 3);
    s = Parse("Shrine", true, &bad);
    Check("file: a kind with no list before it is not understood", s.kinds.empty() && bad == 1);
    Check("kind names", KindByName("Onsen") == 12 && KindByName("BambooGame") == 13 &&
                            KindByName("SwordKitShrine") == 14 && KindByName("Lighthouse") == 32 &&
                            KindByName("47") == 47 && KindByName("48") == -1 && KindByName("") == -1);
    Check("describe", Describe(Parse("", false, &bad)) == "off" &&
                          Describe(Parse("kinds Shrine", true, &bad)).find("only Shrine") != std::string::npos);
}

void TestChoose() {
    int bad = 0;
    const Settings all = Parse("", true, &bad);
    Check("choose: a fresh shrine is shown", Choose(all, 7, true, true, 0, -1) == Pick::Show);
    Check("choose: a heard-of shrine (0x8) is shown", Choose(all, 7, true, true, 0x8, -1) == Pick::Show);
    Check("choose: discovered is the game's", Choose(all, 7, true, true, 0x13, -1) == Pick::Known);
    Check("choose: a kind with no fast travel", Choose(all, 15, false, true, 0, -1) == Pick::NotTravel);
    Check("choose: a kind that needs no discovery", Choose(all, 7, true, false, 0, -1) == Pick::NoGate);
    Check("choose: the other island", Choose(all, 7, true, true, 0, 3) == Pick::OtherIsland);
    Check("choose: island check failed", Choose(all, 7, true, true, 0, -2) == Pick::OtherIsland);
    Check("choose: kind out of range", Choose(all, 48, true, true, 0, -1) == Pick::BadKind &&
                                           Choose(all, -1, true, true, 0, -1) == Pick::BadKind);
    const Settings only = Parse("kinds Onsen", true, &bad);
    Check("choose: kinds leaves others out", Choose(only, 7, true, true, 0, -1) == Pick::NotAsked &&
                                                 Choose(only, 12, true, true, 0, -1) == Pick::Show);
    const Settings skip = Parse("skip Shrine", true, &bad);
    Check("choose: skip", Choose(skip, 7, true, true, 0, -1) == Pick::NotAsked &&
                              Choose(skip, 11, true, true, 0, -1) == Pick::Show);
}

void TestValues() {
    Check("shown: the bit added", Shown(0) == 0x10 && Shown(0x8) == 0x18 && Shown(0x3) == 0x13);
    Check("added: only what the real value lacks", Added(0) == 0x10 && Added(0x10) == 0);
    Check("still ours", StillOurs(0x8, 0x18) && !StillOurs(0x8, 0x8) && !StillOurs(0x8, 0) && !StillOurs(0x0, 0x0));
    // A new object's constructor leaves 0: never one of ours (every shown value has 0x10).
    for (uint32_t r = 0; r < 0x40; ++r) Check("still ours: never 0", !StillOurs(r, 0));

    // The callers seen in the game (static, +0x966160's callers): each computes from the field.
    const uint32_t real = 0x8, now = Shown(real);  // heard of, shown discovered
    // Completion (+0x963352): or 3.
    Check("ask: completion's |3 keeps the real level", RealAsk(real, now, now | 3, 0) == 0xB);
    // +0x9633C1: and ~3.
    Check("ask: &~3", RealAsk(0xB, Shown(0xB), Shown(0xB) & ~3u, 0) == 0x8);
    // CLEAR_IS_NEW_IN_MAP (+0x960E50): or 2.
    Check("ask: |2", RealAsk(real, now, now | 2, 0) == 0xA);
    // In range (+0x966504, +0x968C77): or 4.
    Check("ask: |4", RealAsk(real, now, now | 4, 0) == 0xC);
    // The discovery volume (+0x9612A4): or 0x10, meant: the game's own discovery goes through.
    Check("ask: a real discovery goes through", RealAsk(real, now, now | 0x10, kDiscovered) == 0x18);
    // The same ask from a caller that did not mean 0x10 (only read it): the mod's bit stays out.
    Check("ask: the mod's bit never leaks", (RealAsk(real, now, now | 2, 0) & kDiscovered) == 0);
    Check("ask: the mod's bit never leaks (no change asked)", RealAsk(real, now, now, 0) == real);
    // The script native (+0x9612D0): its own bits | the field.
    Check("ask: the script's 0x10", RealAsk(0, Shown(0), Shown(0) | 0x10, 0x10) == 0x10);
    Check("ask: the script's 0x2", RealAsk(0, Shown(0), Shown(0) | 0x2, 0x2) == 0x2);
    // A location the game already had discovered is never ours, but the rule keeps it anyway.
    Check("ask: a real 0x10 is kept", (RealAsk(0x10, Shown(0x10), 0x13, 0) & kDiscovered) != 0);
    // The game clears its own bits: they go.
    Check("ask: clears go through", RealAsk(0xC, Shown(0xC), Shown(0xC) & ~0x4u, 0) == 0x8);
}

void TestTally() {
    Tally t;
    t.Add(Pick::Show, 7);
    t.Add(Pick::Show, 7);
    t.Add(Pick::Show, 12);
    t.Add(Pick::Known, 7);
    t.Add(Pick::OtherIsland, 11);
    Check("tally: total", t.Total() == 5);
    const std::string line = TallyLine(t);
    Check("tally: line", line.find("3 shown") != std::string::npos && line.find("1 already discovered") != std::string::npos &&
                             line.find("1 other island") != std::string::npos &&
                             line.find("Shrine 2") != std::string::npos && line.find("Onsen 1") != std::string::npos);
    Check("tally: empty", TallyLine(Tally()) == "no locations");
}

}  // namespace

void TestLocks() {
    int bad = -1;
    Settings s = Parse("", true, &bad);
    Check("locks: open by default with the file", s.on && s.locks && bad == 0);
    s = Parse("keep_locks", true, &bad);
    Check("locks: keep_locks keeps them", s.on && !s.locks && bad == 0);
    s = Parse("keep_locks exile", true, &bad);
    Check("locks: exile asks them open again", s.locks && bad == 0);
    Check("locks: described", Describe(Parse("", true, &bad)).find("answered open") != std::string::npos &&
                                  Describe(Parse("keep_locks", true, &bad)).find("kept") != std::string::npos);
    // The game's names (the ability name table, index + 7).
    Check("locks: the exile and the Iki intro read not held",
          LockAnswer(true, 0xFC, 1) == 0 && LockAnswer(true, 0xFD, 1) == 0);
    Check("locks: fast travel and the horse read held",
          LockAnswer(true, 0x0B, 0) == 1 && LockAnswer(true, 0x18, 0) == 1 && LockAnswer(true, 0x1B, 0) == 1 &&
              LockAnswer(true, 0x1C, 0) == 1);
    Check("locks: other abilities are the game's", LockAnswer(true, 0x17, 0) == 0 && LockAnswer(true, 0x17, 1) == 1 &&
                                                       LockAnswer(true, 0xFA, 0) == 0 && LockAnswer(true, 0, 1) == 1);
    Check("locks: kept, every answer is the game's", LockAnswer(false, 0xFD, 1) == 1 && LockAnswer(false, 0x0B, 0) == 0);
    Check("locks: rows", kLockCount == 6 && LockIndex(0xFC) == 0 && LockIndex(0x1C) == 5 && LockIndex(0x17) == -1);
    for (int i = 0; i < kLockCount; ++i) Check("locks: in the set", kLocks[i].ability >= 0 && kLocks[i].ability < kAbilities);
}

int main() {
    TestFile();
    TestLocks();
    TestChoose();
    TestValues();
    TestTally();
    std::printf("fast_travel_unlock_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
