// Offline checks for Legends enemies in single player (src/game/LegendsEnemies.h,
// docs/LEGENDS-ENEMIES.md): legends_enemies.txt, every swap against the game's real flags, the
// chance, the killing blow, and the book of swaps to undo.
//
//   build\bin\legends_enemies_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "game/LegendsEnemies.h"

using namespace tsv;
using namespace tsv::legends;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void TestFile() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("file: no file is off", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file is on, half swapped", s.on && Near(s.chance, 0.5f) &&
                                                         s.only == -1 && !s.probe && bad == 0);
    s = Parse("chance 1\nonly Brute\r\nprobe # the probes\n", true, &bad);
    Check("file: the words", s.on && Near(s.chance, 1.0f) && s.only == kBrute && s.probe &&
                                 bad == 0);
    s = Parse("only onibrute\n", true, &bad);
    Check("file: only, any case, the Oni side", s.only == kOniBrute && bad == 0);
    s = Parse("only 51\n", true, &bad);
    Check("file: only by number", s.only == kOniBrute && bad == 0);
    s = Parse("chance 7\n", true, &bad);
    Check("file: chance at most 1", Near(s.chance, 1.0f) && bad == 0);
    s = Parse("chance -2\n", true, &bad);
    Check("file: chance at least 0", Near(s.chance, 0.0f) && bad == 0);
    s = Parse("chance x\nonly Samurai\nonly Nobody\nswap Brute\nchance 0.2 0.3\n", true, &bad);
    Check("file: not understood", s.on && Near(s.chance, 0.5f) && s.only == -1 && bad == 5);
    s = Parse("probe\noff\n", true, &bad);
    Check("file: off", !s.on && s.probe && bad == 0);
    s = Parse("tough 2\n", true, &bad);
    Check("file: tough", Near(s.tough, 2.0f) && bad == 0 && Near(Parse("", true).tough, 1.25f));
    Check("file: tough from 1 to 4", Near(Parse("tough 0.5", true).tough, 1.0f) &&
                                          Near(Parse("tough 9", true).tough, 4.0f));
    s = Parse("kind 0x52857740718947E9\nkind 4c1d7fee503f5016\nkind 0\nkind zz\n", true, &bad);
    Check("file: kinds", s.kindCount == 2 && s.kinds[0] == 0x52857740718947E9ull &&
                             s.kinds[1] == 0x4C1D7FEE503F5016ull && bad == 2);
    s = Parse("kind 1\nkind 2\nkind 3\nkind 4\nkind 5\nkind 6\nkind 7\nkind 8\nkind 9\n", true,
              &bad);
    Check("file: at most 8 kinds", s.kindCount == kMostKinds && s.kinds[7] == 8 && bad == 1);
    Check("file: kinds differ", !SameSettings(Parse("kind 1", true), Parse("kind 2", true)) &&
                                    SameSettings(Parse("kind 1", true), Parse("kind 0x1", true)));
    Check("file: same", SameSettings(Parse("probe", true), Parse("probe\n", true)) &&
                            !SameSettings(Parse("probe", true), Parse("", true)));
}

void TestNames() {
    Check("names: Brute", ArchetypeOf("Brute") == kBrute && ArchetypeOf("bRuTe") == kBrute);
    Check("names: OniBerserker", ArchetypeOf("OniBerserker") == kOniBerserker);
    Check("names: a number", ArchetypeOf("3") == kArcher && ArchetypeOf("81") == kPirateArcher);
    Check("names: none", ArchetypeOf("82") == -1 && ArchetypeOf("Brut") == -1 &&
                             ArchetypeOf("") == -1 && ArchetypeOf(nullptr) == -1);
    // The constants are the table's names.
    struct Named {
        int32_t id;
        const char* name;
    };
    const Named named[] = {
        {kSkirmisher, "Skirmisher"}, {kShieldman, "Shieldman"}, {kSpearman, "Spearman"},
        {kArcher, "Archer"}, {kBrute, "Brute"}, {kHero, "Hero"}, {kSamurai, "Samurai"},
        {kDualSword, "DualSword"}, {kHalberdman, "Halberdman"},
        {kHeavyShieldman, "HeavyShieldman"}, {kDualSword2, "DualSword2"},
        {kHeavyShieldman2, "HeavyShieldman2"}, {kSniper, "Sniper"},
        {kEaglemaster, "Eaglemaster"}, {kFireShieldman, "FireShieldman"},
        {kFireLancer, "FireLancer"}, {kFireArcher, "FireArcher"}, {kPikeman, "Pikeman"},
        {kPoisonArcher, "PoisonArcher"}, {kHeavyAxeman, "HeavyAxeman"}, {kRonin, "Ronin"},
        {kBanditSkirmisher, "BanditSkirmisher"}, {kBanditShieldman, "BanditShieldman"},
        {kBanditSpearman, "BanditSpearman"}, {kBanditArcher, "BanditArcher"},
        {kOniBrute, "OniBrute"}, {kOniShieldman, "OniShieldman"}, {kUna, "Una"},
        {kSpikeShieldman, "SpikeShieldman"}, {kPikeman2, "Pikeman2"},
        {kSpikeShieldman2, "SpikeShieldman2"}, {kOniArcher, "OniArcher"},
        {kOniBerserker, "OniBerserker"}, {kShaman, "Shaman"},
        {kPirateSkirmisher, "PirateSkirmisher"}, {kPirateDualSwordman, "PirateDualSwordman"},
        {kPirateShieldman, "PirateShieldman"}, {kPirateSpearman, "PirateSpearman"},
        {kPirateArcher, "PirateArcher"},
    };
    bool all = true;
    for (const Named& n : named) {
        if (std::strcmp(animal::Name(n.id), n.name) != 0) {
            all = false;
            std::printf("  %d is %s, not %s\n", n.id, animal::Name(n.id), n.name);
        }
    }
    Check("names: the constants are the game's", all);
}

void TestSwaps() {
    // Every pair passes, on the real flags (AnimalKind.h is the game's table, checked at start).
    bool all = true;
    for (const Swap& s : kSwaps) {
        if (!SameRole(s.from, s.to) || TargetFor(s.from) != s.to) {
            all = false;
            std::printf("  %s -> %s refused\n", animal::Name(s.from), animal::Name(s.to));
        }
    }
    Check("swaps: every pair has the same role", all);
    // The research's four.
    Check("swaps: Brute -> OniBrute", TargetFor(kBrute) == kOniBrute);
    Check("swaps: Shieldman -> OniShieldman", TargetFor(kShieldman) == kOniShieldman);
    Check("swaps: Archer -> OniArcher", TargetFor(kArcher) == kOniArcher);
    Check("swaps: swords -> OniBerserker",
          TargetFor(kSkirmisher) == kOniBerserker && TargetFor(kDualSword) == kOniBerserker);
    // Each from once.
    bool once = true;
    for (size_t i = 0; i < std::size(kSwaps); ++i) {
        for (size_t j = i + 1; j < std::size(kSwaps); ++j) {
            once = once && kSwaps[i].from != kSwaps[j].from;
        }
    }
    Check("swaps: each archetype has one swap", once);
    // Never swapped: none of these is a from, and every refused pair is refused.
    for (int32_t a = 0; a < animal::kArchetypes; ++a) {
        const uint32_t f = animal::Flags(a);
        const bool never = (f & kAnimal) || !(f & kHuman) || (f & (kDuelist | kHeroFlag)) ||
                           (f & (kTribeOni | kTribeIntro | kTribeJapanese | kOniElite)) ||
                           Untouchable(a);
        if (never && TargetFor(a) >= 0) {
            all = false;
            std::printf("  %s is swapped\n", animal::Name(a));
        }
    }
    Check("swaps: animals, villagers, duelists, the Oni and the intro's never", all);
    Check("swaps: the elites and grenadiers never",
          TargetFor(41) == -1 && TargetFor(58) == -1 && TargetFor(26) == -1 &&
              TargetFor(31) == -1);
    Check("swaps: Una, Shaman, Samurai, Ronin, Hero never, either way",
          !SameRole(kUna, kOniBerserker) && !SameRole(kSkirmisher, kUna) &&
              !SameRole(kShaman, kOniBerserker) && !SameRole(kSkirmisher, kShaman) &&
              !SameRole(kSamurai, kOniBerserker) && !SameRole(kRonin, kOniBerserker) &&
              !SameRole(kHero, kOniBerserker));
    Check("swaps: refused pairs",
          !SameRole(kBrute, kOniShieldman) && !SameRole(kArcher, kOniBerserker) &&
              !SameRole(kSkirmisher, kOniArcher) && !SameRole(kShieldman, kOniBrute) &&
              !SameRole(kBrute, kBrute) && !SameRole(kBrute, 54) &&  // OniDog
              !SameRole(4, 54) &&                                    // Dog -> OniDog
              !SameRole(kOniBrute, kOniBrute) && !SameRole(kSkirmisher, kDualSword) &&
              !SameRole(-1, kOniBrute) && !SameRole(kBrute, 82));
    bool plain = true;
    for (const Swap& s : kSwaps) plain = plain && !(animal::Flags(s.to) & kOniElite);
    Check("swaps: never to an elite (phase 1)", plain);
    Check("swaps: only",
          TargetFor(kBrute, kBrute) == kOniBrute && TargetFor(kBrute, kOniBrute) == kOniBrute &&
              TargetFor(kHeavyAxeman, kOniBrute) == kOniBrute &&
              TargetFor(kHeavyAxeman, kBrute) == -1 && TargetFor(kArcher, kOniBrute) == -1);
    Check("swaps: in the swaps", InSwaps(kBrute) && InSwaps(kOniBerserker) && !InSwaps(kSamurai) &&
                                     !InSwaps(-1));
}

void TestChance() {
    Check("chance: the same each time", Roll(0x12345670, 99) == Roll(0x12345670, 99));
    Check("chance: in [0, 1)", Roll(0, 0) >= 0.0 && Roll(0, 0) < 1.0);
    int chosen = 0, again = 0;
    for (uint64_t who = 0x20000000; who < 0x20000000 + 4000 * 0x4070; who += 0x4070) {
        const bool c = Chosen(who, 12345, 0.5f);
        chosen += c ? 1 : 0;
        again += Chosen(who, 12345, 0.5f) == c ? 1 : 0;
    }
    Check("chance: half of 4000 people, about", chosen > 1800 && chosen < 2200);
    Check("chance: each decided the same way again", again == 4000);
    int other = 0;
    for (uint64_t who = 0x20000000; who < 0x20000000 + 4000 * 0x4070; who += 0x4070) {
        other += Chosen(who, 12345, 0.5f) != Chosen(who, 777, 0.5f) ? 1 : 0;
    }
    Check("chance: another run, other people", other > 1500);
    Check("chance: 0 and 1", !Chosen(0x1000, 1, 0.0f) && Chosen(0x1000, 1, 1.0f) &&
                                 !Chosen(0x1000, 1, NAN));
}

void TestKillingBlow() {
    Check("kill: more than his health", KillingBlow(50.0f, -60.0f) && KillingBlow(50.0f, -50.0f));
    Check("kill: less", !KillingBlow(50.0f, -49.0f));
    Check("kill: the game's killing blow", KillingBlow(1000.0f, -3.4e38f) &&
                                               KillingBlow(NAN, -3.4e38f));
    Check("kill: no damage, a heal, nonsense",
          !KillingBlow(50.0f, 0.0f) && !KillingBlow(50.0f, 10.0f) && !KillingBlow(50.0f, NAN) &&
              !KillingBlow(NAN, -10.0f));
}

void TestTough() {
    Check("tough: a hit that does not kill", Near(Tough(-50.0f, 100.0f, 1.25f), -40.0f));
    Check("tough: a hit that kills still kills", Near(Tough(-50.0f, 40.0f, 1.25f), -50.0f) &&
                                                     Near(Tough(-50.0f, 50.0f, 2.0f), -50.0f));
    Check("tough: never a kill that was not",
          !KillingBlow(60.0f, Tough(-59.0f, 60.0f, 1.25f)));
    Check("tough: the game's killing blow as it is", Tough(-3.4e38f, 100.0f, 2.0f) == -3.4e38f);
    Check("tough: a heal, no damage, nonsense",
          Tough(10.0f, 50.0f, 2.0f) == 10.0f && Tough(0.0f, 50.0f, 2.0f) == 0.0f &&
              std::isnan(Tough(NAN, 50.0f, 2.0f)));
    Check("tough: 1 is the game's own", Tough(-50.0f, 100.0f, 1.0f) == -50.0f &&
                                            Tough(-50.0f, 100.0f, NAN) == -50.0f);
    Check("tough: health not read: still less", Near(Tough(-50.0f, NAN, 2.0f), -25.0f));
}

void TestBook() {
    static Book book;  // large: not on the stack
    Check("book: empty", book.count() == 0 && !book.Find(0x1000));
    Check("book: add", book.Add(0x1000, kBrute, kOniBrute) && book.count() == 1);
    Check("book: once", !book.Add(0x1000, kBrute, kOniBrute) && book.count() == 1);
    Check("book: never 0", !book.Add(0, kBrute, kOniBrute));
    const Record* r = book.Find(0x1000);
    Check("book: find", r && r->from == kBrute && r->to == kOniBrute);
    book.Add(0x2000, kArcher, kOniArcher);
    Record all[Book::kSize];
    Check("book: snapshot", book.Snapshot(all, Book::kSize) == 2 && book.Snapshot(all, 1) == 1);
    Check("book: remove", book.Remove(0x1000) && !book.Find(0x1000) && book.count() == 1);
    Check("book: remove again", !book.Remove(0x1000));
    for (uintptr_t w = 1; w <= Book::kSize; ++w) book.Add(0x100000 + w * 0x10, kBrute, kOniBrute);
    Check("book: full", book.Full() && !book.Add(0x9990, kBrute, kOniBrute));
    book.Clear();
    Check("book: clear", book.count() == 0);

    // The fate of each record.
    Record x{0x1000, kBrute, kOniBrute, 0, false};
    Check("fate: in the world, still swapped: restore",
          FateOf(x, true, true, kOniBrute, 5000) == Fate::Restore && x.outSince == 0);
    Check("fate: freed (another vtable): drop", FateOf(x, false, true, kOniBrute, 5000) == Fate::Drop);
    Check("fate: set by the game since: drop", FateOf(x, true, true, kBrute, 5000) == Fate::Drop);
    Check("fate: out of the world: kept, not written",
          FateOf(x, true, false, kOniBrute, 5000) == Fate::Keep && x.outSince == 5000);
    Check("fate: still out a while: kept", FateOf(x, true, false, kOniBrute, 5000 + kOutMs) == Fate::Keep &&
                                                x.outSince == 5000);
    Check("fate: out too long: drop", FateOf(x, true, false, kOniBrute, 5001 + kOutMs) == Fate::Drop);
    Record y{0x1000, kBrute, kOniBrute, 0, false};
    FateOf(y, true, false, kOniBrute, 5000);
    Check("fate: back in the world: restore, in again",
          FateOf(y, true, true, kOniBrute, 9000) == Fate::Restore && y.outSince == 0);

    // The classes named once each.
    static Classes classes;
    Check("classes: first", classes.First(kBrute) && classes.First(kOniBrute));
    Check("classes: once", !classes.First(kBrute) && !classes.First(kOniBrute));
    Check("classes: not the table's", !classes.First(-1) && !classes.First(82));

    // The seen list: swapped a second after he is first seen.
    static Seen seen;
    Check("seen: first", seen.Note(0x1000, 100) == 100);
    Check("seen: again", seen.Note(0x1000, 600) == 100);
    Check("seen: due", 1100 - seen.Note(0x1000, 1100) >= kSwapAfterMs);
    seen.Prune(1100 + kForgetMs + 1, kForgetMs);
    Check("seen: forgotten", seen.count() == 0 && seen.Note(0x1000, 9000) == 9000);
}

}  // namespace

int main() {
    TestFile();
    TestNames();
    TestSwaps();
    TestChance();
    TestKillingBlow();
    TestTough();
    TestBook();
    std::printf("legends_enemies_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
