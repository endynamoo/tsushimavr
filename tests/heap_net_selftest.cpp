// Offline checks for the small-block heap's net (src/game/HeapNet.h): its three sites, and when
// it drops a bin's list (the three crashes of 2026-12-11/12, and what it must leave alone).
//
//   build\bin\heap_net_selftest.exe

#include <cstdint>
#include <cstdio>

#include "game/HeapNet.h"

using namespace tsv::heapnet;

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

void TestSites() {
    Check("three sites", sizeof(kSites) / sizeof(kSites[0]) == 3);
    Check("17:02's pop", SiteAt(0xE944B5) && SiteAt(0xE944B5)->bin == Reg::R8 && SiteAt(0xE944B5)->head == Reg::Rax);
    Check("17:23's pop", SiteAt(0xE944F6) && SiteAt(0xE944F6)->bin == Reg::Rdx && SiteAt(0xE944F6)->head == Reg::Rbx);
    Check("10:08's pop", SiteAt(0xE949B5) && SiteAt(0xE949B5)->bin == Reg::Rdi && SiteAt(0xE949B5)->head == Reg::Rbx);
    Check("no other offset", !SiteAt(0) && !SiteAt(0xE949B4) && !SiteAt(0xE949B8) && !SiteAt(0xE944B8));
    for (const Site& s : kSites) {
        // The checked code runs from the function's start through the faulting read, 3 bytes:
        // mov rcx,[rax] (48 8B 08), mov rax,[rbx] (48 8B 03).
        const uint8_t* end = s.code + s.codeSize - 3;
        Check("code ends at the fault", s.start + s.codeSize == s.fault + 3);
        Check("the fault is a read of the head", end[0] == 0x48 && end[1] == 0x8B && (end[2] == 0x08 || end[2] == 0x03));
        // Before it: inc dword [bin+0x18] (41 FF 40 18 / FF 42 18 / FF 47 18).
        const uint8_t* inc = end - 3;
        Check("the count is raised just before", inc[0] == 0xFF && inc[2] == 0x18 &&
                                                     (inc[1] == 0x40 || inc[1] == 0x42 || inc[1] == 0x47));
        // The empty path lies inside the checked code, before the pop.
        Check("the empty path is the function's own", s.emptyPath > s.start && s.emptyPath < s.fault - 3);
        // It starts with xor r9d,r9d (45 33 C9).
        const uint8_t* path = s.code + (s.emptyPath - s.start);
        Check("the empty path clears r9", path[0] == 0x45 && path[1] == 0x33 && path[2] == 0xC9);
    }
}

void TestDrop() {
    // The three crashes: the read of the head's link faulted at the head's own address.
    Check("10:08 (-1)", ShouldDrop(true, ~0ull, ~0ull, ~0ull, 0x200));
    Check("17:23 (0xD900)", ShouldDrop(true, 0xD900, 0xD900, 0xD900, 0x18));
    Check("17:02 (a byte zeroed)", ShouldDrop(true, 0x3009400A800ull, 0x3009400A800ull, 0x3009400A800ull, 0x20));
    // A non-canonical head faults as a read of -1.
    Check("non-canonical", ShouldDrop(true, ~0ull, 0x4141414141414141ull, 0x4141414141414141ull, 0x40));
    Check("canonical head, other address", !ShouldDrop(true, ~0ull, 0x3009400A800ull, 0x3009400A800ull, 0x20));
    // Not this crash: a write, another address, the bin moved on, no head, a size not a block's.
    Check("a write", !ShouldDrop(false, 0xD900, 0xD900, 0xD900, 0x18));
    Check("another address", !ShouldDrop(true, 0xD908, 0xD900, 0xD900, 0x18));
    Check("the bin has another head", !ShouldDrop(true, 0xD900, 0xD900, 0x2E0CD006200ull, 0x18));
    Check("no head", !ShouldDrop(true, 0, 0, 0, 0x18));
    Check("size 0", !ShouldDrop(true, 0xD900, 0xD900, 0xD900, 0));
    Check("size past the small blocks", !ShouldDrop(true, 0xD900, 0xD900, 0xD900, 0x408));
    Check("size not of 8", !ShouldDrop(true, 0xD900, 0xD900, 0xD900, 0x1C));
    Check("the largest small block", ShouldDrop(true, 0xD900, 0xD900, 0xD900, kMostBlock));
    Check("canonical", !NonCanonical(0) && !NonCanonical(0x7FFFFFFFFFFFull) && !NonCanonical(~0ull) &&
                           NonCanonical(0x0000800000000000ull) && NonCanonical(0xFFFF7FFFFFFFFFFFull));
}

}  // namespace

int main() {
    TestSites();
    TestDrop();
    std::printf("heap_net_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
