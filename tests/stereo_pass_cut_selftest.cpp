// Offline checks for native stereo's narrowed camera cut (src/game/StereoPassCut.h,
// docs/NATIVE-STEREO.md B13-cut):
// 1. cut_pass= (all by default, numbers, ranges, a pass's address, none, a typo leaves it).
// 2. The flags a hidden compare leaves, against the CPU's own (a compare run on this machine),
//    and the register a hidden load writes.
// 3. The table: each site's length and pass, and the readers on the game's exe when it is there
//    (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's folder), refused with a byte changed.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoPassCut.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::passcut;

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

uint64_t Bit(int pass) {
    return 1ull << (pass - 1);
}

// --- 1. The word -------------------------------------------------------------------------------------

void TestWords() {
    Check("no file: all", ParseWords(false, "cut_pass=3\n").passes == kAllPasses);
    Check("not in the file: all", ParseWords(true, "on\nhistory_cut=right\n").passes == kAllPasses);
    Check("one number", ParseWords(true, "cut_pass=3\n").passes == Bit(3));
    Check("a list and a range",
          ParseWords(true, "cut_pass=1-4,7, 20\n").passes ==
              (Bit(1) | Bit(2) | Bit(3) | Bit(4) | Bit(7) | Bit(20)));
    Check("a pass's address (any case, 0x, +0x)",
          ParseWords(true, "CUT_PASS 0x610E20\n").passes == Bit(5) &&
              ParseWords(true, "cut_pass=+0x618e90\n").passes == Bit(7) &&
              ParseWords(true, "cut_pass=63c230\n").passes == Bit(11));
    Check("none", ParseWords(true, "cut_pass=none\n").passes == 0);
    Check("all", ParseWords(true, "cut_pass=3\ncut_pass=all\n").passes == kAllPasses);
    Check("a typo leaves the last value",
          ParseWords(true, "cut_pass=3\ncut_pass=3,99\n").passes == Bit(3) &&
              ParseWords(true, "cut_pass=5-2\n").passes == kAllPasses &&
              ParseWords(true, "cut_pass=0x123456\n").passes == kAllPasses &&
              ParseWords(true, "cut_pass=\n").passes == kAllPasses);
    Check("a comment is not read", ParseWords(true, "# cut_pass=3\n").passes == kAllPasses);
    Check("a longer key is not it", ParseWords(true, "cut_passes=3\n").passes == kAllPasses);
    Check("the last range", ParseWords(true, "cut_pass=29\n").passes == Bit(kPassCount));
    Check("PassesText", PassesText(kAllPasses) == "all" && PassesText(0) == "none" &&
                            PassesText(Bit(1) | Bit(2) | Bit(3) | Bit(7) | Bit(20) | Bit(21)) ==
                                "1-3,7,20-21");
    uint64_t round = 0;
    Check("PassesText reads back", ParsePasses(PassesText(Bit(2) | Bit(9) | Bit(10)), &round) &&
                                       round == (Bit(2) | Bit(9) | Bit(10)));
    Check("ao_fresh: off by default, 1/on, 0/off, a bad value leaves it",
          !ParseWords(true, "on\n").aoFresh && ParseWords(true, "ao_fresh=1\n").aoFresh &&
              ParseWords(true, "AO_FRESH on\n").aoFresh &&
              !ParseWords(true, "ao_fresh=1\nao_fresh=0\n").aoFresh &&
              ParseWords(true, "ao_fresh=1\nao_fresh=maybe\n").aoFresh &&
              !ParseWords(false, "ao_fresh=1\n").aoFresh);
    Check("ao_fresh and cut_pass on one file",
          [] {
              const Words w = ParseWords(true, "cut_pass=27,28\nao_fresh=1\n");
              return w.aoFresh && w.passes == (Bit(27) | Bit(28)) && w.passes == kAoPasses;
          }());
    Check("the SSAO's passes are 27 and 28",
          kPasses[26].fn == 0xAF76E0 && kPasses[27].fn == 0xAF9D40 && kAoPasses == (Bit(27) | Bit(28)));
    Check("Forced: ao_fresh, pairs running, an SSAO pass only",
          Forced(true, 26, true) && Forced(true, 27, true) && !Forced(true, 25, true) &&
              !Forced(false, 26, true) && !Forced(true, 26, false));
    Check("PairsRun: this tick or the one before, the wrap",
          PairsRun(10, 10, true) && PairsRun(11, 10, true) && !PairsRun(12, 10, true) &&
              !PairsRun(10, 10, false) && PairsRun(0, 0xFFFFFFFFu, true));
    Words a, b, c;
    b.passes = Bit(1);
    c.aoFresh = true;
    Check("SameWords", SameWords(a, a) && !SameWords(a, b) && !SameWords(a, c));
    Check("Hidden: only our own cut, only a pass not chosen",
          Hidden(Bit(3), 0, true) && !Hidden(Bit(3), 2, true) && !Hidden(Bit(3), 0, false) &&
              !Hidden(kAllPasses, 5, true) && Hidden(0, 5, true) && !Hidden(0, kPassCount, true));
}

// --- 2. The flags ------------------------------------------------------------------------------------

// The CPU's own flags of `cmp a, b` (32 or 8 bits), from code made here:
//   mov eax, ecx / cmp eax, edx / pushfq / pop rax / ret, or cmp cl, dl.
using CmpFn = uint64_t (*)(uint32_t, uint32_t);
CmpFn g_cmp32 = nullptr, g_cmp8 = nullptr;

void MakeCompares() {
    static const uint8_t k32[] = {0x89, 0xC8, 0x39, 0xD0, 0x9C, 0x58, 0xC3};
    static const uint8_t k8[] = {0x38, 0xD1, 0x9C, 0x58, 0xC3};
    auto* mem = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;
    std::memcpy(mem, k32, sizeof(k32));
    std::memcpy(mem + 32, k8, sizeof(k8));
    FlushInstructionCache(GetCurrentProcess(), mem, 64);
    g_cmp32 = reinterpret_cast<CmpFn>(mem);
    g_cmp8 = reinterpret_cast<CmpFn>(mem + 32);
}

void TestFlags() {
    MakeCompares();
    Check("the CPU's compare made", g_cmp32 && g_cmp8);
    const uint32_t values[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x10, 0x0F, 0x7FFFFFFF, 0x80000000u,
                               0xFFFFFFFFu, 0x12345678u, 0xFFFFFFFEu, 0x100};
    bool same32 = true, same8 = true;
    for (const uint32_t a : values) {
        for (const uint32_t b : values) {
            if (g_cmp32) {
                const uint64_t cpu = g_cmp32(a, b) & kCompareFlags;
                const uint64_t ours = CompareFlags(0x202, a, b, 32) & kCompareFlags;
                if (cpu != ours) {
                    same32 = false;
                    std::printf("  cmp32 %08X, %08X: cpu %03llX ours %03llX\n", a, b,
                                static_cast<unsigned long long>(cpu),
                                static_cast<unsigned long long>(ours));
                }
            }
            if (g_cmp8) {
                const uint64_t cpu = g_cmp8(a, b) & kCompareFlags;
                const uint64_t ours = CompareFlags(0x202, a, b, 8) & kCompareFlags;
                if (cpu != ours) {
                    same8 = false;
                    std::printf("  cmp8 %02X, %02X: cpu %03llX ours %03llX\n", a & 0xFF, b & 0xFF,
                                static_cast<unsigned long long>(cpu),
                                static_cast<unsigned long long>(ours));
                }
            }
        }
    }
    Check("32-bit compares: the CPU's flags", same32);
    Check("8-bit compares: the CPU's flags", same8);
    Check("other flag bits kept", (CompareFlags(0x202 | 0x400, 0, 0, 32) & 0x600) == 0x600);

    uint64_t regs[16] = {};
    for (int r = 0; r < 16; ++r) regs[r] = 0x1111111111111111ull * static_cast<uint64_t>(r + 1);
    // cmp dword [rax+0x7D8], 0 hidden: equal (the je of "no cut" taken).
    Effect e = HiddenEffect(kSites[0], 0x202, regs);
    Check("cmp ..., 0 hidden: zero set", (e.flags & kZero) && !(e.flags & kCarry) && !e.writeReg);
    // cmp dword [rax+0x7D8], 2 (+0x67327D) hidden: not equal, below.
    const Site* two = nullptr;
    for (const Site& s : kSites) {
        if (s.rva == 0x67327D) two = &s;
    }
    Check("the cmp with 2 is in the table", two != nullptr);
    if (two) {
        e = HiddenEffect(*two, 0x202, regs);
        Check("cmp ..., 2 hidden: not equal, carry", !(e.flags & kZero) && (e.flags & kCarry));
    }
    // cmp [rsi+0x7D8], r13d (+0x60FE67) with r13d 0: equal; with r13d 5: not.
    const Site* reg = nullptr;
    for (const Site& s : kSites) {
        if (s.rva == 0x60FE67) reg = &s;
    }
    Check("the cmp with r13d is in the table", reg != nullptr && reg->other == 13);
    if (reg) {
        regs[13] = 0xFFFFFFFF00000000ull;  // r13d 0
        Check("cmp ..., r13d (0) hidden: equal", (HiddenEffect(*reg, 0x202, regs).flags & kZero) != 0);
        regs[13] = 5;
        Check("cmp ..., r13d (5) hidden: not equal", (HiddenEffect(*reg, 0x202, regs).flags & kZero) == 0);
    }
    // A forced cut (ao_fresh=1): cmp ..., 0 not equal; a load gets 1.
    e = ReadEffect(kSites[0], 0x202, regs, 1);
    Check("cmp ..., 0 given a cut: not equal", !(e.flags & kZero) && !(e.flags & kCarry));
    for (const Site& s : kSites) {
        if (s.rva != 0x61925A) continue;
        e = ReadEffect(s, 0x202, regs, 1);
        Check("movzx given a cut: its register 1", e.writeReg && e.reg == 13 && e.value == 1);
    }
    // movzx r13d, byte [rax+0x7DC] (+0x61925A) hidden: r13 = 0.
    for (const Site& s : kSites) {
        if (s.rva != 0x61925A) continue;
        e = HiddenEffect(s, 0x202, regs);
        Check("movzx hidden: its register 0, the flags as they were",
              e.writeReg && e.reg == 13 && e.value == 0 && e.flags == 0x202);
    }
}

// --- 3. The table ------------------------------------------------------------------------------------

void TestTable() {
    bool lengths = true, passes = true, seen[kPassCount] = {};
    uint32_t last = 0;
    bool ordered = true;
    for (const Site& s : kSites) {
        if (PatternSize(s.pattern) != s.len) lengths = false;
        if (s.pass >= kPassCount) {
            passes = false;
            continue;
        }
        seen[s.pass] = true;
        if (s.rva <= last) ordered = false;
        last = s.rva;
        // Each site lies after its pass's start (a site's function, by our reading).
        if (s.rva < kPasses[s.pass].fn || s.rva - kPasses[s.pass].fn > 0x2000) passes = false;
        // A byte site's pattern reads +0x7DC, a word site's +0x7D8.
        const bool byte = s.kind == Kind::CmpImm8 || s.kind == Kind::MovzxByte;
        if (std::string(s.pattern).find(byte ? "DC 07 00 00" : "D8 07 00 00") == std::string::npos) {
            passes = false;
        }
    }
    bool everyPass = true;
    for (const bool b : seen) everyPass = everyPass && b;
    Check("every site's pattern is its length", lengths);
    Check("every site in its pass, reading the right field", passes);
    Check("every pass has a site", everyPass);
    Check("the sites in order, none twice", ordered);
    Check("none of the readers left to other words",
          [] {
              for (const Site& s : kSites) {
                  if (s.rva == 0x6439B1 || s.rva == 0x785793 || s.rva == 0x9E5883) return false;
              }
              return true;
          }());
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check("the exe has a .text section", TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    int found = 0;
    for (const Site& s : kSites) {
        if (SiteFound(s, fetch)) {
            ++found;
        } else {
            std::printf("  not found: +0x%X\n", s.rva);
        }
    }
    Check("the exe: every reader as written", found == kSiteCount);
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return FetchText(moved, rva, size); };
    bool refused = true;
    for (const Site& s : kSites) {
        copy[s.rva + 2 - text.rva] ^= 0xFF;
        if (SiteFound(s, fetchCopy)) refused = false;
        copy[s.rva + 2 - text.rva] ^= 0xFF;
        if (!SiteFound(s, fetchCopy)) refused = false;
    }
    Check("a byte changed at each reader: refused; put back: found", refused);
}

}  // namespace

// --- 4. Histories that are the right eye's own (fix/ns-right-fsr-missing) -----------------------------

void TestOwn() {
    OwnHistories none;
    Check("own: nothing kept by default", OwnMask(none) == 0 && OwnText(0) == "none");
    OwnHistories all;
    all.fsr = all.taa = all.screenEffect = all.fog = true;
    Check("own: the passes by number (4 FSR, 7 TAA, 11 fog, 27-28 SSAO)",
          OwnMask(all) == (Bit(4) | Bit(7) | Bit(11) | Bit(27) | Bit(28)) &&
              OwnText(OwnMask(all)) == "4,7,11,27-28");
    Check("own: the passes are the table's", std::string(kPasses[3].what).find("cut flag") != std::string::npos &&
                                                 kPasses[3].fn == 0x60FB40 && kPasses[6].fn == 0x618E90 &&
                                                 kPasses[10].fn == 0x63C230 && kPasses[26].fn == 0xAF76E0 &&
                                                 kPasses[27].fn == 0xAF9D40);
    OwnHistories fog;
    fog.fog = true;
    // cut_pass=all (the default): an own history's reader is hidden, the others see the cut.
    Check("own: cut_pass=all hides the fog's reader when its history is the eye's own",
          HiddenWithOwn(kAllPasses, OwnMask(fog), 10, true) &&
              !HiddenWithOwn(kAllPasses, OwnMask(fog), 5, true) &&
              !HiddenWithOwn(kAllPasses, 0, 10, true));
    Check("own: a cut of the game's is never hidden",
          !HiddenWithOwn(kAllPasses, OwnMask(all), 10, false) && !HiddenWithOwn(0, OwnMask(all), 3, false));
    Check("own: cut_pass= lists still hide what they leave out",
          HiddenWithOwn(Bit(3), 0, 5, true) && !HiddenWithOwn(Bit(3), 0, 2, true) &&
              HiddenWithOwn(Bit(4), OwnMask(all), 3, true));
    Check("own: out of range", !HiddenWithOwn(0, ~0ull, kPassCount, true) && !HiddenWithOwn(0, ~0ull, -1, true));
    // The same as Hidden when nothing is the eye's own.
    bool same = true;
    for (int p = 0; p < kPassCount; ++p) {
        same = same && HiddenWithOwn(Bit(3) | Bit(11), 0, p, true) == Hidden(Bit(3) | Bit(11), p, true);
    }
    Check("own: nothing own is Hidden as before", same);
}

int main(int argc, char** argv) {
    TestWords();
    TestFlags();
    TestTable();
    TestOwn();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
