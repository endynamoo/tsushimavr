// Offline checks for the global particle-system index (src/game/PsysIndex.h): the filter, the
// pass over memory words (rows of wanted names, psys by their own name), the index, and the walk
// from a row to its table's start.
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/EffectCatalogue.h"
#include "game/PsysIndex.h"

using namespace tsv::psysindex;

static int g_failed = 0, g_passed = 0;
static void Check(const char* what, bool ok) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL: %s\n", what);
    }
}

constexpr uint64_t kImageLo = 0x7FF600000000ull, kImageHi = 0x7FF603000000ull;
constexpr uint64_t kFireBlade = 0x1C1967A7C7053839ull, kArrowFire = 0xD18FED74256417E8ull;

struct TestSink {
    uintptr_t floor = 0;
    std::vector<uintptr_t> selfRes;
    std::vector<uint64_t> selfName;
    std::vector<uintptr_t> hitAt;
    std::vector<uint64_t> hitNext;
    bool InImage(uint64_t v) const { return v >= kImageLo && v < kImageHi; }
    void Self(uintptr_t res, uint64_t, uint64_t name) {
        selfRes.push_back(res);
        selfName.push_back(name);
    }
    void Hit(uintptr_t at, uint64_t, uint64_t next) {
        if (at < floor) return;
        hitAt.push_back(at);
        hitNext.push_back(next);
    }
};

static void TestHashes() {
    // The names the research matched in core_common's 72-row table.
    Check("fire_blade's hash", tsv::fxcat::NameHash("fire_blade") == kFireBlade);
    Check("arrow_fire's hash", tsv::fxcat::NameHash("arrow_fire") == kArrowFire);
    Check("BELL's hash (a row of the same table)", tsv::fxcat::NameHash("BELL") == 0x6148FBFull);
}

static void TestWanted() {
    Wanted w;
    Check("empty has nothing", !w.Has(kFireBlade));
    w.Add(kFireBlade);
    w.Add(kFireBlade);
    w.Add(0);
    Check("added once, 0 ignored", w.count == 1);
    Check("has it", w.Has(kFireBlade) && w.filter.Maybe(kFireBlade));
    Check("not another", !w.Has(kArrowFire));
    // Most words of memory miss the filter.
    int maybe = 0;
    for (uint64_t v = 0; v < 100000; ++v) maybe += w.filter.Maybe(v * 8 + 0x1000) ? 1 : 0;
    Check("the filter lets few through", maybe < 100);
    Wanted full;
    for (int i = 0; i < kMostWanted; ++i) full.Add(0x1000 + static_cast<uint64_t>(i));
    Check("full refuses more", !full.Add(0xFFFF0000ull) && full.count == kMostWanted);
}

static void TestScan() {
    std::vector<uint64_t> mem(64, 0);
    const uintptr_t base = 0x20000000;
    // A psys resource at word 8: vtable, refs, kind 0x3C8 (junk above it), its own name.
    mem[8] = kImageLo + 0x1188E40;
    mem[9] = 0x0000000100000002ull;
    mem[10] = 0xABCD000000000000ull | 0x3C8;
    mem[11] = kFireBlade;
    // Not a resource: kind there but no vtable in the image.
    mem[20] = 0x12345;
    mem[22] = 0x3C8;
    mem[23] = kArrowFire;
    // Not a resource: no name.
    mem[30] = kImageLo + 8;
    mem[32] = 0x3C8;
    mem[33] = 0;
    // A row of a wanted name: the hash, then a holder.
    mem[40] = kArrowFire;
    mem[41] = 0x30001000;
    // A wanted name in the last word: next is 0.
    mem[63] = kFireBlade;
    Wanted w;
    w.Add(kArrowFire);
    w.Add(kFireBlade);
    TestSink sink;
    ScanWords(mem.data(), mem.size(), base, &w, true, sink);
    Check("one psys by its own name", sink.selfRes.size() == 1 && sink.selfRes[0] == base + 8 * 8 &&
                                          sink.selfName[0] == kFireBlade);
    // Hits: word 11 (fire_blade, the resource's own name), word 23, word 40, word 63.
    Check("four wanted words", sink.hitAt.size() == 4);
    Check("the row and its holder", sink.hitAt.size() == 4 && sink.hitAt[2] == base + 40 * 8 &&
                                        sink.hitNext[2] == 0x30001000);
    Check("the last word's next is 0", sink.hitAt.size() == 4 && sink.hitNext[3] == 0);
    // No selves asked: none.
    TestSink plain;
    ScanWords(mem.data(), mem.size(), base, &w, false, plain);
    Check("selves off", plain.selfRes.empty() && plain.hitAt.size() == 4);
    // The overlap: hits below the floor were seen in the chunk before.
    TestSink later;
    later.floor = base + 41 * 8;
    ScanWords(mem.data(), mem.size(), base, &w, false, later);
    Check("hits below the floor left out", later.hitAt.size() == 1 && later.hitAt[0] == base + 63 * 8);
    // A resource cut by the chunk's start (kind in word 1: no vtable before it) is not found;
    // the next chunk starts three words back, so it is found there.
    std::vector<uint64_t> cut = {0x3C8, kFireBlade};
    TestSink none;
    ScanWords(cut.data(), cut.size(), base, nullptr, true, none);
    Check("a kind without its vtable in the chunk", none.selfRes.empty());
}

static void TestIndex() {
    std::vector<Entry> room(8);
    Index index;
    index.entries = room.data();
    index.room = 6;
    Entry self;
    self.hash = kFireBlade;
    self.res = 0x5000;
    self.way = Way::Self;
    Entry row = self;
    row.way = Way::Row;
    row.row = 0x7000;
    row.holder = 0x6000;
    Entry other;
    other.hash = kArrowFire;
    other.res = 0x5100;
    other.way = Way::Self;
    Entry copy = other;
    copy.res = 0x5200;
    index.Add(self);
    index.Add(other);
    index.Add(row);
    index.Add(copy);
    index.Sort();
    Check("merged by hash", index.count == 2);
    const Entry* f = index.Find(kFireBlade);
    Check("a row beats its own name", f && f->way == Way::Row && f->holder == 0x6000);
    Check("the same resource by its own name: agrees", f && f->agrees && f->copies == 1);
    const Entry* a = index.Find(kArrowFire);
    Check("two resources of one name: the first, 2 copies", a && a->res == 0x5100 && a->copies == 2);
    Check("not there", index.Find(0x1234) == nullptr);
    for (int i = 0; i < 5; ++i) index.Add(other);
    Check("past the room: dropped", index.count == 6 && index.dropped == 1);
}

static void TestRows() {
    // Five rows sorted signed (negatives first), then junk (a holder of 0).
    struct R {
        uint64_t hash, holder;
    };
    const uintptr_t base = 0x40000000;
    std::vector<R> rows = {{0xFFFF000000000000ull, 0x10000}, {0x82C7F2F92B9125BCull, 0x9000},  // not sorted: before
                           {0x82C7F2F92B9125BCull, 0xE78A70}, {0xD18FED74256417E8ull, 0xE78BC0},
                           {0x0000000006148FBFull, 0xE78BD8}, {0x1C1967A7C7053839ull, 0xE78C18},
                           {0x760C5DDD1B59242Aull, 0xE78AC8}, {0x10, 0}};
    auto read = [&](uintptr_t at, uint64_t* h, uint64_t* holder) {
        if (at < base || at >= base + rows.size() * 16) return false;
        const R& r = rows[(at - base) / 16];
        *h = r.hash;
        *holder = r.holder;
        return true;
    };
    int index = -1;
    const uintptr_t start = RowsStart(base + 5 * 16, kFireBlade, 4096, read, &index);
    Check("the rows' start (a repeated hash ends the walk back)", start == base + 2 * 16 && index == 3);
    Check("the rows' count (a holder of 0 ends it)", RowsCount(start, 4096, read) == 5);
    Check("bounded", RowsCount(start, 2, read) == 2);
}

int main() {
    TestHashes();
    TestWanted();
    TestScan();
    TestIndex();
    TestRows();
    std::printf("psys_index_selftest: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
