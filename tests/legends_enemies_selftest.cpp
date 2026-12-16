// Offline checks for Legends enemies in single player (src/game/LegendsEnemies.h,
// docs/LEGENDS-ENEMIES.md): legends_enemies.txt, every swap against the game's real flags, the
// chance, the killing blow, and the book of swaps to undo.
//
//   build\bin\legends_enemies_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "game/LegendsEnemies.h"
#include "game/OniAbilities.h"
#include "game/OniMasks.h"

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
    Check("file: an empty file is on, none swapped (2026-12-09)", s.on && Near(s.chance, 0.0f) &&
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
    Check("file: not understood", s.on && Near(s.chance, 0.0f) && s.only == -1 && bad == 5);
    s = Parse("probe\noff\n", true, &bad);
    Check("file: off", !s.on && s.probe && bad == 0);
    s = Parse("hits 3\n", true, &bad);
    Check("file: hits", Near(s.hits, 3.0f) && bad == 0 && Near(Parse("", true).hits, 2.5f));
    Check("file: hits from 1 to 8", Near(Parse("hits 0.5", true).hits, 1.0f) &&
                                         Near(Parse("hits 99", true).hits, 8.0f));
    Check("file: tough is read as hits", Near(Parse("tough 2", true).hits, 2.0f));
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

void TestHits() {
    // Bout 229: the mod's 23.7 landed as 7.9 on an Oni (a third); 138 health.
    const float share = kOniShare;
    Check("hits: the mod's hit, 2.5 times the hits",
          Near(ByHits(-7.9f, 23.7f, share, 138.0f, 2.5f), -23.7f / 2.5f));
    Check("hits: 1 is the plain enemy's", Near(ByHits(-7.9f, 23.7f, share, 138.0f, 1.0f), -23.7f));
    Check("hits: the game's own hit undoes the Oni share",
          Near(ByHits(-10.0f, NAN, share, 138.0f, 2.0f), -15.0f) &&
              Near(ByHits(-10.0f, NAN, 0.5f, 138.0f, 2.0f), -10.0f));
    Check("hits: a share that makes no sense is the Oni's",
          Near(ByHits(-10.0f, NAN, 0.0f, 138.0f, 1.0f), -30.0f) &&
              Near(ByHits(-10.0f, NAN, NAN, 138.0f, 1.0f), -30.0f));
    Check("hits: the mod's hit meant to kill still kills",
          KillingBlow(20.0f, ByHits(-7.0f, 21.0f, share, 20.0f, 2.5f)));
    Check("hits: the game's kill stays as it is", ByHits(-50.0f, NAN, share, 40.0f, 3.0f) == -50.0f &&
                                                       ByHits(-3.4e38f, 5.0f, share, 100.0f, 2.0f) == -3.4e38f);
    Check("hits: a mod hit short of his health never kills",
          !KillingBlow(60.0f, ByHits(-19.0f, 59.0f, share, 60.0f, 2.5f)));
    Check("hits: a heal, no damage, nonsense",
          ByHits(10.0f, 5.0f, share, 50.0f, 2.0f) == 10.0f &&
              ByHits(0.0f, 5.0f, share, 50.0f, 2.0f) == 0.0f &&
              std::isnan(ByHits(NAN, 5.0f, share, 50.0f, 2.0f)) &&
              ByHits(-5.0f, 5.0f, share, 50.0f, NAN) == -5.0f);
    Check("hits: health not read: still by hits", Near(ByHits(-5.0f, 20.0f, share, NAN, 2.0f), -10.0f));
    // The owner's target: an Oni of 138 health and real hits of about 23: 6 for the plain, 14
    // (the last hit, its amount at least the health left, kills as a real hit meant).
    Check("hits: hits to kill", HitsToKill(138.0f, 23.7f, 1.0f) == 6 &&
                                    HitsToKill(138.0f, 23.7f, 2.5f) == 14 &&
                                    HitsToKill(100.0f, 25.0f, 2.0f) == 7 &&
                                    HitsToKill(20.0f, 25.0f, 2.0f) == 1 &&
                                    HitsToKill(0.0f, 25.0f, 2.0f) == 0);
    // Bout 229 played with the fix: the plain DualSword's 6 hits become 14, not about 26 (50
    // with the tanto).
    float health = 138.0f;
    int n = 0;
    while (health > 0.0f && n < 100) {
        health += ByHits(-23.7f * share, 23.7f, share, health, 2.5f);
        ++n;
    }
    Check("hits: 138 health by hits of 23.7 at 2.5", n == HitsToKill(138.0f, 23.7f, 2.5f) && n == 14);

    float s = 0.0f;
    Check("share: of a sent hit", ShareOf(-7.9f, 23.7f, &s) && Near(s, 7.9f / 23.7f));
    Check("share: not one that makes no sense",
          !ShareOf(-0.1f, 23.7f, &s) && !ShareOf(-50.0f, 23.7f, &s) && !ShareOf(5.0f, 23.7f, &s) &&
              !ShareOf(-5.0f, NAN, &s) && !ShareOf(-5.0f, 0.0f, &s));
    Check("share: learned slowly", Near(LearnShare(kOniShare, 1.0f), kOniShare * 0.75f + 0.25f) &&
                                       Near(LearnShare(0.5f, 9.0f), 0.5f) &&
                                       Near(LearnShare(NAN, 0.5f), kOniShare * 0.75f + 0.125f));

    static Sent sent;
    float a = 0.0f;
    sent.Note(0x1000, 20.0f, 100);
    sent.Note(0x1000, 30.0f, 150);
    sent.Note(0x2000, 40.0f, 160);
    Check("sent: the oldest of his first", sent.Take(0x1000, 200, &a) && Near(a, 20.0f) &&
                                               sent.Take(0x1000, 200, &a) && Near(a, 30.0f) &&
                                               !sent.Take(0x1000, 200, &a));
    Check("sent: too old is gone", !sent.Take(0x2000, 160 + kSentMs + 1, &a));
    sent.Note(0x3000, 0.0f, 100);
    sent.Note(0x3000, NAN, 100);
    Check("sent: no amount, not noted", !sent.Take(0x3000, 100, &a));
    for (int i = 0; i < Sent::kSize + 4; ++i) sent.Note(0x5000 + i, 1.0f + i, 1000 + i);
    Check("sent: full, the oldest go", !sent.Take(0x5000, 1100, &a) &&
                                           sent.Take(0x5000 + Sent::kSize + 3, 1100, &a) &&
                                           Near(a, 1.0f + Sent::kSize + 3));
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
    Record x{0x1000, kBrute, kOniBrute, 0, false, 0};
    Check("fate: in the world, still swapped: restore",
          FateOf(x, true, true, kOniBrute, 5000) == Fate::Restore && x.outSince == 0);
    Check("fate: freed (another vtable): drop", FateOf(x, false, true, kOniBrute, 5000) == Fate::Drop);
    Check("fate: set by the game since: drop", FateOf(x, true, true, kBrute, 5000) == Fate::Drop);
    Check("fate: out of the world: kept, not written",
          FateOf(x, true, false, kOniBrute, 5000) == Fate::Keep && x.outSince == 5000);
    Check("fate: still out a while: kept", FateOf(x, true, false, kOniBrute, 5000 + kOutMs) == Fate::Keep &&
                                                x.outSince == 5000);
    Check("fate: out too long: drop", FateOf(x, true, false, kOniBrute, 5001 + kOutMs) == Fate::Drop);
    Record y{0x1000, kBrute, kOniBrute, 0, false, 0};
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

// Phase 2 (LegendsLooks.h): the game's name hash, the words, the flavor table, the ids.
void TestPhase2() {
    // The hashes the exe holds (MaySpawn's "hero", ApplyFlavors' "random" and "default", the
    // horses' "black", the mode mask's "iki") and the research's mission and task.
    Check("hash: hero", NameHash("hero") == kHeroKind && NameHash("HERO") == kHeroKind);
    Check("hash: random, default", NameHash("random") == kRandomFlavor &&
                                       NameHash("default") == kDefaultFlavor);
    Check("hash: black, iki", NameHash("black") == 0x266890931ull && NameHash("iki") == 0x1082A1ull);
    Check("hash: soul link", NameHash("m_lm_soul_link") == 0x6F5D0EB465DCABA8ull &&
                                 NameHash("t_roadblock_x1_oni_brutes") == 0x52857740718947E9ull);
    Check("hash: the title", NameHash("ghost_title") == 0x0362F519A3D60AEAull);

    // A word: hex or a name.
    Check("word: hex", KindOrName("0x672E5CE") == kHeroKind && KindOrName("0X672e5ce") == kHeroKind);
    Check("word: name", KindOrName("hero") == kHeroKind && KindOrName("mongols_oni") == NameHash("mongols_oni"));
    Check("word: neither", KindOrName("") == 0 && KindOrName("0x") == 0 && KindOrName("0xZZ") == 0 &&
                               KindOrName("a b") == 0 && KindOrName(nullptr) == 0);

    // The dictionary names what it holds, and nothing else.
    Check("dictionary: oni", GuessName(NameHash("oni")) && std::strcmp(GuessName(NameHash("oni")), "oni") == 0);
    Check("dictionary: a two", GuessName(NameHash("oni_mask")) != nullptr &&
                                   GuessName(NameHash("mongols_oni_brute")) != nullptr);
    Check("dictionary: random", GuessName(kRandomFlavor) &&
                                    std::strcmp(GuessName(kRandomFlavor), "random") == 0);
    Check("dictionary: not a name", GuessName(0x1234567890ABCDEFull) == nullptr);

    // The prefab's table (sorted as the game compares, signed).
    const uint64_t rows[] = {0x8000000000000005ull, 0x9000000000000001ull, 3, 7, 100};
    // signed order: the two high-bit ids are negative, so first
    Check("table: found", HasFlavor(rows, 5, 7) && HasFlavor(rows, 5, 100) &&
                              HasFlavor(rows, 5, 0x9000000000000001ull));
    Check("table: not found", !HasFlavor(rows, 5, 8) && !HasFlavor(rows, 0, 7) &&
                                  !HasFlavor(nullptr, 5, 7));
    const uint64_t unsorted[] = {50, 3, 9};
    Check("table: unsorted still found", HasFlavor(unsorted, 3, 9));
    const uint64_t wanted[] = {8, 100, 7};
    Check("first look: the file's order", FirstLook(rows, 5, wanted, 3) == 100);
    Check("first look: none", FirstLook(rows, 5, wanted, 1) == 0);

    // The ids handed to the game.
    uint64_t out[kMostIds] = {};
    const uint64_t given[] = {kDefaultFlavor, 42};
    Check("ids: added after the game's", LookIds(given, 2, 77, false, out, kMostIds) == 3 &&
                                              out[0] == kDefaultFlavor && out[1] == 42 && out[2] == 77);
    Check("ids: instead", LookIds(given, 2, 77, true, out, kMostIds) == 1 && out[0] == 77);
    Check("ids: already asked", LookIds(given, 2, 42, false, out, kMostIds) == 0);
    Check("ids: no room", LookIds(given, 2, 77, false, out, 2) == 0);
    Check("ids: none given", LookIds(nullptr, 0, 77, false, out, kMostIds) == 1 && out[0] == 77);
    Check("ids: no look", LookIds(given, 2, 0, false, out, kMostIds) == 0);
    Check("ids: too many given", LookIds(given, kMostIds + 1, 77, false, out, kMostIds) == 0);

    // When `spawn` may make one.
    Check("spawn: due", SpawnDue(0, 0, 2, kSpawnGapMs));
    Check("spawn: too soon", !SpawnDue(0, 0, 2, kSpawnGapMs - 1));
    Check("spawn: enough this fight", !SpawnDue(2, 0, 2, kSpawnGapMs) && !SpawnDue(0, 2, 2, kSpawnGapMs));
    Check("spawn: none asked", !SpawnDue(0, 0, 0, kSpawnGapMs));

    // The file's new words.
    int bad = -1;
    Settings s = Parse("looks oni_mask\nlooks 0x1234\nlooks_replace\nlooks_all\n"
                       "spawn mongols_oni_brute\nspawn 0xABC\nspawns 3\n", true, &bad);
    Check("words: looks", s.lookCount == 2 && s.looks[0] == NameHash("oni_mask") &&
                              s.looks[1] == 0x1234 && s.lookReplace && s.looksAll && bad == 0);
    Check("words: spawn", s.spawnCount == 2 && s.spawn[0] == NameHash("mongols_oni_brute") &&
                              s.spawn[1] == 0xABC && s.spawns == 3);
    s = Parse("spawns 99\nlooks\nspawn a b\n", true, &bad);
    Check("words: spawns capped, bad lines", s.spawns == kMostSpawns && s.lookCount == 0 &&
                                                 s.spawnCount == 0 && bad == 2);
    s = Parse("spawns -1\nlooks a\nlooks b\nlooks c\nlooks d\nlooks e\n", true, &bad);
    Check("words: at most four looks", s.spawns == 0 && s.lookCount == kMostSpawnKinds && bad == 1);
    Check("words: defaults", Parse("", true).spawns == kDefaultSpawns &&
                                 !Parse("", true).lookReplace && !Parse("", true).looksAll);
    s = Parse("looks OniShieldman oni_shieldman_mask\nlooks Archer oni_archer_mask\nlooks oni_mask\n"
              "looks Nobody oni_mask\nlooks Brute oni_mask extra\n", true, &bad);
    Check("words: looks for an archetype", s.lookCount == 3 && s.lookFor[0] == kOniShieldman &&
                                               s.looks[0] == NameHash("oni_shieldman_mask") &&
                                               s.lookFor[1] == kArcher && s.lookFor[2] == -1 &&
                                               bad == 2);
    Check("look for: anyone", LookFor(-1, kBrute, kOniBrute) && LookFor(-1, kHero, -1));
    Check("look for: either side", LookFor(kOniShieldman, kShieldman, kOniShieldman) &&
                                       LookFor(kShieldman, kShieldman, kOniShieldman));
    Check("look for: another", !LookFor(kOniArcher, kShieldman, kOniShieldman));
    Check("dictionary: the found names", GuessName(NameHash("brute_oni")) &&
                                             GuessName(NameHash("archer_tribe1_legends")) &&
                                             GuessName(NameHash("oni_shieldman_mask")));
    // The Oni looks of the Mongol models (docs/LEGENDS-LOOKS.md 1.3): their hashes as found in
    // core_common's option lists, and the probe's word.
    Check("oni looks: the found hashes",
          NameHash("mongols_melee_oni_mask_01") == 0xEC1B32F005982C3Aull &&
              NameHash("mongols_melee_oni_mask_02") == 0xEC1B32F005982C3Bull &&
              NameHash("mongols_ranged_oni_mask_01") == 0x5CAED1779BF78727ull &&
              NameHash("mongols_heavy_oni_mask") == 0x6C110FB2F5DEDEBFull &&
              NameHash("mongols_heavy_oni_hair") == 0x6C110FB2F5903FC3ull &&
              NameHash("oni_mask") == 0x002AB2D6756B2329ull);
    Check("oni looks: named", GuessName(NameHash("mongols_heavy_oni_mask")) &&
                                  GuessName(NameHash("mongols_ranged_oni_mask_02_hair")) &&
                                  GuessName(NameHash("mongols_facial_hair_v3")));
    {
        uint64_t table[] = {NameHash("mongols_heavy_oni_mask"), 5, NameHash("oni_mask"), 9};
        std::sort(table, table + 4, [](uint64_t x, uint64_t y) {
            return static_cast<int64_t>(x) < static_cast<int64_t>(y);
        });
        const uint32_t bits = OniLooksCarried(table, 4);
        Check("oni looks: carried bits", bits == ((1u << 4) | (1u << 18)) &&
                                             OniLooksCarried(table, 0) == 0 &&
                                             kOniLookCount <= 32);
    }
    Check("words: looks_probe", Parse("looks_probe\n", true).looksProbe &&
                                    !Parse("probe\n", true).looksProbe &&
                                    !SameSettings(Parse("looks_probe\n", true), Parse("", true)));
    Settings a = Parse("looks oni\n", true), b = Parse("looks oni\n", true);
    Check("words: same", SameSettings(a, b));
    b = Parse("looks oni_mask\n", true);
    Check("words: a look differs", !SameSettings(a, b));
    b = Parse("looks oni\nspawn oni\n", true);
    Check("words: a spawn differs", !SameSettings(a, b));
}

}  // namespace

void TestStoryBattle() {
    // Bout 237: a swapped Oni in the intro's big battle took the battle's 1/3 and his hits'
    // 1/2.5 both. Only one of them now: his own.
    Check("story battle: a plain Mongol takes 1/3", StoryBattleDivisor(true, false, 3.0f) == 3.0f);
    Check("story battle: a swapped Oni does not", StoryBattleDivisor(true, true, 3.0f) == 1.0f);
    Check("story battle: not a big battle", StoryBattleDivisor(false, false, 3.0f) == 1.0f);
    Check("story battle: nonsense is 1", StoryBattleDivisor(true, false, NAN) == 1.0f &&
                                             StoryBattleDivisor(true, false, 0.5f) == 1.0f);
    // A firm katana cut of 33 on the 200-health OniBrute with hits 2.5: 13.2 a hit, not 4.4.
    const float landed = -ByHits(-11.0f, 33.0f / StoryBattleDivisor(true, true, 3.0f), kOniShare,
                                 115.6f, 2.5f);
    Check("story battle: the brute takes 13.2 of a 33 cut", std::fabs(landed - 13.2f) < 0.01f);
    Check("story battle: about 15 such cuts for 200", HitsToKill(200.0f, 33.0f, 2.5f) <= 16);
}

// Enemies in different armour (EnemyCostumes.h, `costumes on|off`).
void TestCostumes() {
    int bad = -1;
    Check("costumes: on by default", Parse("", true, &bad).costumes && bad == 0);
    Check("costumes: on by default in the shipped text", Parse(kShippedText, true).costumes);
    Check("costumes off", !Parse("costumes off\n", true, &bad).costumes && bad == 0);
    Check("costumes on", Parse("costumes off\ncostumes on\n", true, &bad).costumes && bad == 0);
    Parse("costumes maybe\n", true, &bad);
    Check("costumes: a wrong word is not understood", bad == 1);
    Check("costumes: a change is a change", !SameSettings(Parse("costumes off", true), Parse("", true)));

    // Who is dressed, on the game's real flags.
    Check("costumes: a Skirmisher is melee", CostumeClassOf(kSkirmisher) == CostumeClass::Melee);
    Check("costumes: a Shieldman is melee", CostumeClassOf(kShieldman) == CostumeClass::Melee);
    Check("costumes: an Archer is ranged", CostumeClassOf(kArcher) == CostumeClass::Ranged);
    Check("costumes: a Sniper is ranged", CostumeClassOf(kSniper) == CostumeClass::Ranged);
    Check("costumes: a Brute is heavy", CostumeClassOf(kBrute) == CostumeClass::Heavy);
    Check("costumes: a HeavyAxeman is heavy", CostumeClassOf(kHeavyAxeman) == CostumeClass::Heavy);
    Check("costumes: never the Oni", CostumeClassOf(kOniBrute) == CostumeClass::None &&
                                         CostumeClassOf(kOniArcher) == CostumeClass::None &&
                                         CostumeClassOf(kOniBerserker) == CostumeClass::None);
    Check("costumes: never Jin, samurai, ronin", CostumeClassOf(kHero) == CostumeClass::None &&
                                                     CostumeClassOf(kSamurai) == CostumeClass::None &&
                                                     CostumeClassOf(kRonin) == CostumeClass::None);
    Check("costumes: never bandits or pirates", CostumeClassOf(kBanditArcher) == CostumeClass::None &&
                                                    CostumeClassOf(kPirateShieldman) == CostumeClass::None);
    Check("costumes: never a warlord or the Khan", CostumeClassOf(33) == CostumeClass::None &&
                                                       CostumeClassOf(7) == CostumeClass::None);
    Check("costumes: never an animal", CostumeClassOf(4) == CostumeClass::None &&
                                           CostumeClassOf(animal::kHorse) == CostumeClass::None);
    Check("costumes: never an unknown archetype", CostumeClassOf(-1) == CostumeClass::None &&
                                                      CostumeClassOf(999) == CostumeClass::None);
    int dressed = 0;
    for (int32_t a = 0; a < animal::kArchetypes; ++a) dressed += CostumeClassOf(a) != CostumeClass::None;
    Check("costumes: a good share of the archetypes are dressed", dressed >= 15 && dressed <= 40);

    // The rotation's names hash to the catalogue's (docs/armour-catalogue.csv).
    Check("costumes: melee tribe 01's hash", NameHash(kMeleeCostumes[0]) == 0x3D1008EA6F689672ull);
    Check("costumes: ranged tribe 05's hash", NameHash(kRangedCostumes[4]) == 0x36CABA66D7E60767ull);
    Check("costumes: heavy tribe 03's hash", NameHash(kHeavyCostumes[2]) == 0xA6FFF0FC37477319ull);
    Check("costumes: the heavy tribe 06 helmet's hash", NameHash(kHeavyHelmets[1]) == 0x7451E1CA6FCA492Eull);

    // Only ids the model carries; random among them.
    const uint64_t t2 = NameHash(kHeavyCostumes[1]), t4 = NameHash(kHeavyCostumes[3]);
    const auto two = [&](uint64_t h) { return h == t2 || h == t4; };
    int seen2 = 0, seen4 = 0, other = 0;
    for (int i = 0; i < 1000; ++i) {
        const CostumeChoice c = ChooseCostume(kBrute, (i + 0.5) / 1000.0, 0.9, 0.0, two);
        if (c.costume == t2) ++seen2;
        else if (c.costume == t4) ++seen4;
        else ++other;
        if (c.costumesCarried != 2) ++other;
    }
    Check("costumes: only carried ids are chosen", other == 0);
    Check("costumes: both carried ones are chosen, about evenly", seen2 > 400 && seen4 > 400);
    const auto none = [](uint64_t) { return false; };
    const CostumeChoice refused = ChooseCostume(kArcher, 0.3, 0.0, 0.0, none);
    Check("costumes: none carried is refused", refused.cls == CostumeClass::Ranged && refused.costume == 0 &&
                                                   refused.costumesCarried == 0 && refused.helmet == 0);
    const auto all = [](uint64_t) { return true; };
    const CostumeChoice c1 = ChooseCostume(kSkirmisher, 0.0, 0.1, 0.99, all);
    Check("costumes: the roll's ends", c1.costume == NameHash(kMeleeCostumes[0]) && c1.costumeIndex == 0 &&
                                           ChooseCostume(kSkirmisher, 0.9999, 0.9, 0.0, all).costumeIndex == 4);
    Check("costumes: a helmet under the chance", c1.helmetRolled && c1.helmet == NameHash(kMeleeHelmets[2]));
    Check("costumes: no helmet over it", ChooseCostume(kSkirmisher, 0.0, 0.5, 0.0, all).helmet == 0);
    Check("costumes: nothing for the Oni", ChooseCostume(kOniBrute, 0.0, 0.0, 0.0, all).costume == 0);

    // The ids handed to the game.
    const uint64_t game[2] = {kDefaultFlavor, 0x1234};
    uint64_t out[kMostIds] = {};
    const uint64_t extras[3] = {0, t2, 0};
    int n = ComposeIds(game, 2, extras, 3, false, out, kMostIds);
    Check("compose: the game's, then the costume", n == 3 && out[0] == kDefaultFlavor && out[1] == 0x1234 && out[2] == t2);
    const uint64_t both[3] = {0x77, t2, t4};
    n = ComposeIds(game, 2, both, 3, false, out, kMostIds);
    Check("compose: a look, a costume and a helmet", n == 5 && out[2] == 0x77 && out[3] == t2 && out[4] == t4);
    n = ComposeIds(game, 2, both, 3, true, out, kMostIds);
    Check("compose: replace leaves the game's out", n == 3 && out[0] == 0x77);
    const uint64_t again[3] = {0x1234, 0, 0};
    Check("compose: one already asked for adds nothing", ComposeIds(game, 2, again, 3, false, out, kMostIds) == 0);
    Check("compose: nothing to add", ComposeIds(game, 2, extras, 0, false, out, kMostIds) == 0);
    Check("compose: no room", ComposeIds(game, 2, both, 3, false, out, 3) == 0);
    Check("compose: a bad count", ComposeIds(game, -1, extras, 3, false, out, kMostIds) == 0 &&
                                      ComposeIds(game, kMostIds + 1, extras, 3, false, out, kMostIds) == 0);
}

// Oni called by name (oni.txt's groups, the fortress): the calls kept, and what each becomes.
void TestCalled() {
    Called c;
    Check("called: add", c.Add(0x10, 1000) && c.Has(0x10) && c.count() == 1);
    Check("called: twice is once", c.Add(0x10, 2000) && c.count() == 1);
    Check("called: never 0", !c.Add(0, 1000));
    uintptr_t out[Called::kSize] = {};
    Check("called: taken", c.Take(out, Called::kSize, 1000 + kCalledMs) == 1 && out[0] == 0x10);
    Check("called: expired", c.Take(out, Called::kSize, 1000 + kCalledMs + 1) == 0 && c.count() == 0);
    for (int i = 0; i < Called::kSize; ++i) c.Add(0x100 + static_cast<uintptr_t>(i) * 8, 5);
    Check("called: full refuses", !c.Add(0x9999, 5) && c.count() == Called::kSize);
    c.Remove(0x100);
    Check("called: room after a removal", c.Add(0x9999, 5));
    c.Clear();
    Check("called: cleared", c.count() == 0);

    Check("call: a brute seen a second swaps",
          CallFateOf(true, true, true, false, kBrute, kSwapAfterMs) == CallFate::Swap);
    Check("call: seen too briefly waits", CallFateOf(true, true, true, false, kBrute, 10) == CallFate::Wait);
    Check("call: not in the world waits", CallFateOf(true, false, true, false, kBrute, 5000) == CallFate::Wait);
    Check("call: not a person yet waits", CallFateOf(false, false, false, false, -1, 0) == CallFate::Wait);
    Check("call: dead is done", CallFateOf(true, true, false, false, kBrute, 5000) == CallFate::Done);
    Check("call: booked is done", CallFateOf(true, true, true, true, kOniBrute, 5000) == CallFate::Done);
    Check("call: already Oni is done", CallFateOf(true, true, true, false, kOniArcher, 5000) == CallFate::Done);
    Check("call: an archer becomes an Oni archer",
          CallFateOf(true, true, true, false, kArcher, 5000) == CallFate::Swap && TargetFor(kArcher, -1) == kOniArcher);
    Check("call: Una has no counterpart", CallFateOf(true, true, true, false, kUna, 5000) == CallFate::NoCounterpart);
}

// oni.txt `masks` (OniMasks.h): the groups found in the player's own core_common (2026-12-14).
void TestMasks() {
    using namespace tsv::onimasks;
    Check("masks: a group is \"<mesh>_grp\" (the Halberdman's head, proved in game)",
          GroupHash("mongols_06_head") == 0xF4AEE7C1FBD7F609ull);
    Check("masks: melee 01", GroupHash("mongols_melee_oni_mask_01") == 0xACEF56F712819C96ull);
    Check("masks: heavy", GroupHash("mongols_heavy_oni_mask") == 0x4089E2AAC61754CBull);
    Check("masks: ranged 01 hair", GroupHash("mongols_ranged_oni_mask_01_hair") == 0x2135C60FB996A15Eull);
    Check("masks: melee 02 rope", GroupHash("mongols_melee_oni_mask_02_rope") == 0xB6667D98DF4DD918ull);
    const int32_t kOniArcherA = 63, kOniBerserkerA = 64, kOniBruteA = 51;
    Check("masks: the Oni archer is ranged", Ranged(kOniArcherA) && !Ranged(kOniBerserkerA) && !Ranged(-1));
    bool all[kSetCount] = {true, true, true, true, true};
    bool light[kSetCount] = {false, true, true, true, true};
    bool melee[kSetCount] = {false, true, true, false, false};
    bool none[kSetCount] = {};
    Check("masks: the heavies' model gets the heavy mask", Choose(all, kOniBruteA, 7) == 0);
    bool sawArcher[kSetCount] = {}, sawMelee[kSetCount] = {};
    for (uint64_t seed = 0x10000; seed < 0x10000 + 64 * 0x40; seed += 0x40) {
        sawArcher[Choose(light, kOniArcherA, seed)] = true;
        sawMelee[Choose(light, kOniBerserkerA, seed)] = true;
    }
    Check("masks: archers get the ranged masks, both kinds", sawArcher[3] && sawArcher[4] && !sawArcher[1] &&
                                                               !sawArcher[2] && !sawArcher[0]);
    Check("masks: the swords get the melee masks, both kinds", sawMelee[1] && sawMelee[2] && !sawMelee[3] &&
                                                                 !sawMelee[4] && !sawMelee[0]);
    Check("masks: an archer whose model has only melee masks gets one", Choose(melee, kOniArcherA, 99) == 1 ||
                                                                            Choose(melee, kOniArcherA, 99) == 2);
    Check("masks: none carried, none", Choose(none, kOniBerserkerA, 1) == -1);
    Check("masks: a helmet goes under", HideUnder(1, 0xD60E54F580744EE2ull) && HideUnder(1, 0xABC4760E3FFFF9E1ull));
    Check("masks: the long hair goes under", HideUnder(1, 0x89A217CAA12162DEull));
    Check("masks: the head stays", !HideUnder(1, GroupHash("mongols_06_head")));
    Check("masks: the mask's own hair stays", !HideUnder(3, GroupHash("mongols_ranged_oni_mask_01_hair")) &&
                                                  !HideUnder(0, GroupHash("mongols_heavy_oni_hair")));
    Check("masks: another mask's hair goes under", HideUnder(1, GroupHash("mongols_ranged_oni_mask_01_hair")));
    Check("masks: a body part stays", !HideUnder(1, GroupHash("mongols_body_torso")) && !HideUnder(1, 12345));
    // The decapitation's log names the mask that flies with a head (fix/decap-masked-heads).
    Check("masks: a mask group named by its hash",
          MaskGroupName(0xB664888F370610FEull) != nullptr &&
              std::strcmp(MaskGroupName(0xB664888F370610FEull), "mongols_melee_oni_mask_02_mask") == 0 &&
              std::strcmp(MaskGroupName(GroupHash("mongols_heavy_oni_hair")), "mongols_heavy_oni_hair") == 0);
    Check("masks: other groups not named", MaskGroupName(GroupHash("mongols_06_head")) == nullptr &&
                                               MaskGroupName(0) == nullptr);
}

// The Legends Oni's abilities (OniAbilities.h, 2026-12-15).
void TestAbilities() {
    namespace ab = tsv::oniabilities;
    Check("abilities: the Oni archer's mortar", ab::AbilityOf(ab::kOniArcher) == ab::Ability::ArrowMortar &&
                                                    ab::AbilityOf(ab::kOniArcherElite) == ab::Ability::ArrowMortar);
    Check("abilities: the Oni shieldman's molotov", ab::AbilityOf(ab::kOniShieldman) == ab::Ability::ShieldMolotov &&
                                                        ab::AbilityOf(ab::kOniShieldmanElite) == ab::Ability::ShieldMolotov);
    Check("abilities: the archetype names", std::strcmp(tsv::animal::Name(ab::kOniArcher), "OniArcher") == 0 &&
                                               std::strcmp(tsv::animal::Name(ab::kOniShieldman), "OniShieldman") == 0);
    Check("abilities: none for a Mongol or an Oni brute", ab::AbilityOf(0) == ab::Ability::None &&
                                                              ab::AbilityOf(-1) == ab::Ability::None);
    Check("abilities: the Legends ammo", ab::LegendsAmmo(ab::Ability::ArrowMortar) == 5 &&
                                            ab::LegendsAmmo(ab::Ability::ShieldMolotov) == 26);
    Check("abilities: the stand-ins", ab::StandInAmmo(ab::Ability::ArrowMortar) == 1 &&
                                         ab::StandInAmmo(ab::Ability::ShieldMolotov) == 16 &&
                                         ab::AmmoFor(ab::Ability::None, true) == -1);
    const uint64_t never = UINT64_MAX;
    using W = ab::Why;
    const auto m = ab::Ability::ArrowMortar;
    Check("abilities: the mortar at 25 m on a targeting archer", ab::May(m, 25.0f, true, never, never, 10000) == W::Yes);
    Check("abilities: not too near", ab::May(m, 5.0f, true, never, never, 10000) == W::Near);
    Check("abilities: not too far", ab::May(m, 60.0f, true, never, never, 10000) == W::Far);
    Check("abilities: only targeting the samurai", ab::May(m, 25.0f, false, never, never, 10000) == W::NotTargeting);
    Check("abilities: resting after a use", ab::May(m, 25.0f, true, 5000, never, 10000) == W::Resting &&
                                               ab::May(m, 25.0f, true, 15000, never, 10000) == W::Yes);
    Check("abilities: a gap after anyone's", ab::May(m, 25.0f, true, never, 1000, 10000) == W::Gap);
    Check("abilities: not at once after becoming Oni", ab::May(m, 25.0f, true, never, never, 1000) == W::Waking);
    Check("abilities: the molotov at 10 m", ab::May(ab::Ability::ShieldMolotov, 10.0f, true, never, never, 10000) == W::Yes &&
                                               ab::May(ab::Ability::ShieldMolotov, 25.0f, true, never, never, 10000) == W::Far);
    Check("abilities: none without one", ab::May(ab::Ability::None, 10.0f, true, never, never, 10000) == W::NoAbility);
    // The lob lands where asked: from + v t + g t^2 / 2.
    const float from[3] = {0.0f, 0.0f, 170.0f}, to[3] = {2500.0f, 1000.0f, 0.0f};
    float v[3] = {};
    const float t = 2.4f, g = -980.0f;
    const bool lob = ab::Lob(from, to, g, t, v);
    float end[3];
    for (int k = 0; k < 3; ++k) end[k] = from[k] + v[k] * t + (k == 2 ? 0.5f * g * t * t : 0.0f);
    Check("abilities: the lob lands on the samurai", lob && std::fabs(end[0] - to[0]) < 0.5f &&
                                                       std::fabs(end[1] - to[1]) < 0.5f && std::fabs(end[2] - to[2]) < 0.5f);
    Check("abilities: the lob goes up first (a mortar)", lob && v[2] > 0.0f);
    Check("abilities: no lob in no time or no gravity", !ab::Lob(from, to, g, 0.0f, v) && !ab::Lob(from, to, 0.0f, 1.0f, v));
    float l0[3], l1[3], l2[3];
    ab::LandingOf(to, 0, 3, 250.0f, 0.3f, l0);
    ab::LandingOf(to, 1, 3, 250.0f, 0.3f, l1);
    ab::LandingOf(to, 2, 3, 250.0f, 0.3f, l2);
    Check("abilities: the first lands on the samurai", l0[0] == to[0] && l0[1] == to[1]);
    Check("abilities: the others round him at the spread", std::fabs(std::hypot(l1[0] - to[0], l1[1] - to[1]) - 250.0f) < 0.5f &&
                                                             std::fabs(std::hypot(l2[0] - to[0], l2[1] - to[1]) - 250.0f) < 0.5f &&
                                                             std::hypot(l1[0] - l2[0], l1[1] - l2[1]) > 100.0f);
    const float oni[3] = {0.0f, 0.0f, 0.0f}, samurai[3] = {1000.0f, 0.0f, 0.0f};
    float hand[3];
    ab::HandOf(oni, samurai, hand);
    Check("abilities: thrown from his raised hand toward the samurai", hand[0] > 0.0f && hand[1] == 0.0f && hand[2] == ab::kHandUpCm);
}

int main() {
    TestAbilities();
    TestMasks();
    TestCalled();
    TestCostumes();
    TestStoryBattle();
    TestPhase2();
    TestFile();
    TestNames();
    TestSwaps();
    TestChance();
    TestKillingBlow();
    TestHits();
    TestBook();
    std::printf("legends_enemies_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
