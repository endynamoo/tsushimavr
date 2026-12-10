// Offline checks for the people section of battlefield.txt's probe (src/game/NpcTrace.h): the
// known spawn functions, the add log, the owner's words and lines, and the summary line.
//
//   build\bin\npc_trace_selftest.exe

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "game/NpcTrace.h"

using namespace tsv::npctrace;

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

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

void TestKnown() {
    std::set<uint32_t> seen;
    bool unique = true, named = true;
    for (const KnownFn& k : kKnown) {
        unique = unique && seen.insert(k.rva).second;
        const std::string sys = k.system;
        named = named && k.name && *k.name && (sys == "roster" || sys == "systemic" || sys == "instance");
    }
    Check("known: each function once", unique);
    Check("known: each named, of a known system", named);
    Check("known: the roster start", Known(0xB4A890) && std::string(Known(0xB4A890)->system) == "roster");
    Check("known: the systemic spawn", Known(0x9FA9F0) && std::string(Known(0x9FA9F0)->system) == "systemic");
    Check("known: not add-to-world itself", !Known(0x6984B0));
    Check("known: nothing for 0", !Known(0));
}

Added Make(uintptr_t person, uint64_t tick, std::vector<std::pair<uint32_t, uint32_t>> frames) {
    Added a;
    a.person = person;
    a.tickMs = tick;
    a.frames = static_cast<int>(frames.size());
    for (size_t i = 0; i < frames.size() && i < kFrames; ++i) {
        a.ret[i] = frames[i].first;
        a.fn[i] = frames[i].second;
    }
    return a;
}

void TestAddLog() {
    static AddLog log;  // big: not on the stack
    Added out;
    Check("log: empty finds nothing", !log.Find(0x1000, &out) && log.Total() == 0);
    log.Note(Make(0, 1, {}));
    Check("log: no person is not kept", log.Total() == 0);
    log.Note(Make(0x1000, 5, {{0x6A0011, 0x69FF00}, {0x9FAB12, 0x9FA9F0}}));
    Check("log: found", log.Find(0x1000, &out) && out.frames == 2 && out.fn[1] == 0x9FA9F0 && out.tickMs == 5);
    Check("log: the first known is the systemic spawn",
          FirstKnown(out) && std::string(FirstKnown(out)->name) == "systemic manager spawn");
    const std::string st = StackText(out);
    Check("log: stack text", Has(st, "+0x6A0011 in +0x69FF00 <- +0x9FAB12 in +0x9FA9F0 systemic manager spawn"));
    // The same address reused: the newest is the one alive.
    log.Note(Make(0x1000, 9, {{0xB4A9C8, 0xB4A890}}));
    Check("log: the newest of a reused address", log.Find(0x1000, &out) && out.tickMs == 9 && out.frames == 1);
    // Wrapped: the oldest go.
    for (int i = 0; i < AddLog::kSize; ++i) log.Note(Make(0x2000 + i * 8, 100 + i, {{1, 0}}));
    Check("log: wrapped, the first is gone", !log.Find(0x1000, &out));
    Check("log: wrapped, the newest is there", log.Find(0x2000 + (AddLog::kSize - 1) * 8, &out));
    // Frames past the most are cut; a frame with no function prints its address only.
    Added big = Make(0x7FFF0, 1, {});
    big.frames = 99;
    log.Note(big);
    Check("log: frames held to the most", log.Find(0x7FFF0, &out) && out.frames == kFrames);
    Check("log: a frame with no function", StackText(Make(1, 1, {{0x1234, 0}})) == "+0x1234");
    Check("log: no frames", StackText(Make(1, 1, {})) == "(no frames)");
    // Writers on two threads and a reader: what is read is whole (its frames are its own).
    std::thread w1([] {
        for (int i = 0; i < 20000; ++i) log.Note(Make(0x9000, 1, {{0x111, 0x111}, {0x111, 0x111}}));
    });
    std::thread w2([] {
        for (int i = 0; i < 20000; ++i) log.Note(Make(0x9008, 1, {{0x222, 0x222}}));
    });
    bool whole = true;
    for (int i = 0; i < 2000; ++i) {
        Added r;
        if (log.Find(0x9000, &r)) whole = whole && r.frames == 2 && r.ret[0] == 0x111 && r.ret[1] == 0x111;
    }
    w1.join();
    w2.join();
    Check("log: concurrent writers, whole reads", whole);
}

void TestOwner() {
    Links none;
    Check("owner: unknown", OwnerKey(none) == "owner unknown");
    Check("owner: unknown's line", Has(OwnerText(none), "owner: unknown"));

    Links guess;
    guess.pool = 3;
    guess.poolKinds = "Japanese";
    guess.poolHow = "its live slot 2 is 9 m from the person, no pointer between them";
    Check("owner: a near pool is a guess", OwnerKey(guess) == "pool 3 Japanese?");
    Check("owner: the guess says so", Has(OwnerText(guess), "[GUESSED: its live slot 2"));
    Check("owner: a guess is not unknown", !Has(OwnerText(guess), "owner: unknown"));

    Links enc = guess;
    enc.roster = 0x10;
    enc.encounter = 0x20;
    enc.encounterClass = 0xB2;
    Check("owner: a verified encounter beats a guessed pool", OwnerKey(enc) == "encounter");
    Links ros;
    ros.roster = 0x10;
    Check("owner: a roster with no encounter", OwnerKey(ros) == "roster (no encounter)");
    Check("owner: its line says no encounter", Has(OwnerText(ros), "encounter: none lists this roster"));

    Links pool = enc;
    pool.poolVerified = true;
    pool.poolHow = "live slot 2: roster+0x1A8 == slot instance";
    Check("owner: a verified pool beats the encounter", OwnerKey(pool) == "pool 3 Japanese");
    Check("owner: verified line", Has(OwnerText(pool), "[verified: live slot 2: roster+0x1A8 == slot instance]"));

    Links mod = pool;
    mod.modMade = true;
    mod.modCaller = "overrun";
    Check("owner: the mod beats all", OwnerKey(mod) == "mod overrun");
    Check("owner: the mod's line", Has(OwnerText(mod), "owner: the MOD (spawn system, caller overrun)"));

    Links live;
    live.liveSystemic = 4;
    live.liveHow = "live object+0x30 == person";
    Check("owner: a live systemic object", OwnerKey(live) == "systemic object");
    Check("owner: its line", Has(OwnerText(live), "live object 4 [verified: live object+0x30 == person]"));

    Links added;
    added.added = true;
    added.addedBy = "systemic (systemic manager spawn)";
    Check("owner: by the add stack", OwnerKey(added) == "added by systemic (systemic manager spawn)");
}

void TestSummary() {
    Check("summary: nobody", SummaryLine({}, 0, 40.0f) == "people near Jin (40 m): 0 alive, 0 dead");
    Check("summary: the owner's example",
          SummaryLine({"owner unknown", "pool 3 Japanese?"}, 8, 40.0f) ==
              "people near Jin (40 m): 2 alive (1 owner unknown, 1 pool 3 Japanese?), 8 dead");
    Check("summary: counted, most first",
          SummaryLine({"encounter", "owner unknown", "encounter"}, 1, 25.0f) ==
              "people near Jin (25 m): 3 alive (2 encounter, 1 owner unknown), 1 dead");
}

void TestWords() {
    const uint64_t w[] = {0, 0x50, 0x1234, 0x50};
    Check("words: the first offset", OffsetOf(w, 4, 0x50) == 8);
    Check("words: none", OffsetOf(w, 4, 0x99) == -1);
    Check("words: 0 is never found", OffsetOf(w, 4, 0) == -1);
    std::vector<uintptr_t> sorted = {3, 5, 9};
    Check("holds", Holds(sorted, 5) && !Holds(sorted, 4) && !Holds(sorted, 0));
}

}  // namespace

int main() {
    TestKnown();
    TestAddLog();
    TestOwner();
    TestSummary();
    TestWords();
    std::printf("npc_trace_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
