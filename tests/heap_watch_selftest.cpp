// Offline checks for the small-block heap's tripwire (src/game/HeapWatch.h): which links are a
// page's blocks (with the 10:08 dump's own numbers), the event ring and the per-bin gate.
//
//   build\bin\heap_watch_selftest.exe

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>

#include "game/HeapWatch.h"

using namespace tsv::heapwatch;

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

// The 10:08 dump: the 0x200 bin's page descriptor and a block of its local free list.
constexpr uintptr_t kPage = 0x2E0CC005108, kBlock = 0x2E0CD006C00;

void TestLayout() {
    Check("segment of the page", SegmentOf(kPage) == 0x2E0CC000000);
    Check("segment of its block", SegmentOf(kBlock) == 0x2E0CC000000);
    Check("the block's slice is the page", SliceEntryOf(kBlock) == kPage);
    Check("a segment's last byte stays in it", SegmentOf(0x2E0CE000000) == 0x2E0CC000000);
    Check("512 slices a segment", kSlicesPerSegment == 512);
}

void TestClassify() {
    std::map<uintptr_t, uint32_t> offsets;  // descriptor -> its +4
    offsets[kPage] = 0;
    offsets[kPage + kSliceStride] = 0x50;   // the page's second slice points back to it
    offsets[kPage + 2 * kSliceStride] = 0;  // another page
    auto read = [&](uintptr_t entry, uint32_t* out) {
        const auto it = offsets.find(entry);
        if (it == offsets.end()) return false;
        *out = it->second;
        return true;
    };
    Check("0 ends the list", Classify(0, kPage, read) == Link::End);
    Check("the dump's block is the page's", Classify(kBlock, kPage, read) == Link::Ok);
    Check("a block in the page's second slice", Classify(kBlock + 0x10000, kPage, read) == Link::Ok);
    Check("10:08's -1: not an address", Classify(~uintptr_t{0}, kPage, read) == Link::Low);
    Check("17:23's 0xD900: not an address", Classify(0xD900, kPage, read) == Link::Low);
    Check("17:02's 0x3009400A800: another segment", Classify(0x3009400A800, kPage, read) == Link::OtherSegment);
    Check("misaligned", Classify(kBlock + 1, kPage, read) == Link::Misaligned);
    Check("a block of another page", Classify(kBlock + 0x20000, kPage, read) == Link::OtherPage);
    Check("unreadable descriptor", Classify(kBlock + 0x30000, kPage, read) == Link::Unreadable);
    Check("bad and fine", Bad(Link::Low) && Bad(Link::OtherPage) && !Bad(Link::Ok) && !Bad(Link::End));
    Check("names", std::strcmp(LinkName(Link::Low), "not an address") == 0);
}

void TestRing() {
    static EventRing ring;
    const char* name = nullptr;
    uint32_t thread = 0;
    uint64_t ms = 0;
    Check("ring: empty", !ring.Latest(0, &name, &thread, &ms));
    ring.Add("a", 1, 10);
    ring.Add("b", 2, 20);
    Check("ring: the last first", ring.Latest(0, &name, &thread, &ms) && std::strcmp(name, "b") == 0 && thread == 2);
    Check("ring: then the one before", ring.Latest(1, &name, &thread, &ms) && std::strcmp(name, "a") == 0 && ms == 10);
    Check("ring: no third", !ring.Latest(2, &name, &thread, &ms));
    for (int i = 0; i < 40; ++i) ring.Add(i == 39 ? "last" : "x", 3, 100 + i);
    Check("ring: wraps, the last kept", ring.Latest(0, &name, &thread, &ms) && std::strcmp(name, "last") == 0);
    Check("ring: at most its size back", ring.Latest(EventRing::kSize - 1, &name, &thread, &ms) &&
                                             !ring.Latest(EventRing::kSize, &name, &thread, &ms));
}

void TestGate() {
    static BinGate gate;
    uint64_t seen = 0;
    Check("gate: the first of a bin is said", gate.Say(0x200, 1000, &seen) && seen == 1);
    Check("gate: again soon, not said", !gate.Say(0x200, 2000, &seen) && seen == 2);
    Check("gate: another bin is said", gate.Say(0x20, 2000, &seen) && seen == 1);
    Check("gate: 10 s later, said again", gate.Say(0x200, 11000, &seen) && seen == 3);
}

}  // namespace

int main() {
    TestLayout();
    TestClassify();
    TestRing();
    TestGate();
    std::printf("heap_watch_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
