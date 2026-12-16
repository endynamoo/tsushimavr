// Offline checks for the sun's shadow mask probe (src/game/ShadowMaskProbe.h; game_fg.txt
// mask_probe=1; docs/UPSCALE.md "The sun's shadow mask per eye"):
// 1. mask_probe= (off by default, any case, a comment after, the last wins).
// 2. The read-only walk from the texture object's record to the resource, on a made memory, and
//    each step that can fail.
// 3. The 10 s numbers: resources per eye, the pair ticks' same / different.
// 4. The places on a made image, and on the game's exe when it is there (argument 1,
//    TSUSHIMAVR_GAME_EXE, or Steam's folder), refused with a byte changed.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/ShadowMaskProbe.h"
#include "game/SyncStereo.h"

using namespace tsv::maskprobe;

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

void TestWord() {
    Check("word: off without a line", !ParseWord("") && !ParseWord("shadow_hold=1"));
    Check("word: mask_probe=1", ParseWord("mask_probe=1") && ParseWord("MASK_PROBE on # the session"));
    Check("word: the last wins", !ParseWord("mask_probe=1\nmask_probe=0") && ParseWord("mask_probe 0\nmask_probe yes"));
    Check("word: a comment or another word", !ParseWord("# mask_probe=1") && !ParseWord("mask_probes=1"));
    Check("word: unknown leaves it", ParseWord("mask_probe=1\nmask_probe=maybe"));
}

// A made memory: 8-byte words at addresses.
struct Memory {
    std::map<uint64_t, std::vector<uint8_t>> blocks;
    void Put(uint64_t at, const void* v, size_t n) {
        std::vector<uint8_t>& b = blocks[at];
        b.assign(static_cast<const uint8_t*>(v), static_cast<const uint8_t*>(v) + n);
    }
    void Put64(uint64_t at, uint64_t v) { Put(at, &v, 8); }
    void Put32(uint64_t at, uint32_t v) { Put(at, &v, 4); }
    bool Read(uint64_t at, void* out, size_t n) const {
        auto it = blocks.find(at);
        if (it == blocks.end() || it->second.size() < n) return false;
        std::memcpy(out, it->second.data(), n);
        return true;
    }
};

void TestWalk() {
    const uint64_t base = 0x140000000ull;
    const uint64_t record = 0x20000000ull, table = 0x21000000ull, row = 0x22000000ull;
    const uint64_t entry0 = 0x23000000ull, entry1 = 0x23000100ull;
    Memory m;
    m.Put32(record + kIndex, 5);
    m.Put32(record + kSub, 1);
    m.Put32(record + kFormat, 61), m.Put32(record + kWidth, 1792), m.Put32(record + kHeight, 1920);
    m.Put32(record + kDimension, 4);
    m.Put32(base + kSubFlag, 1);
    m.Put64(base + kTable, table);
    m.Put64(table + 5 * 24, row);
    m.Put64(row + 0, entry0);
    m.Put64(row + 8, entry1);
    m.Put64(entry0 + 8, 0x30000000ull);
    m.Put64(entry1 + 8, 0x30001000ull);
    const auto read = [&](uint64_t a, void* o, size_t n) { return m.Read(a, o, n); };
    Found f = Walk(base, kMade, record, read);
    Check("walk: the resource of copy k", f.step == Step::Ok && f.resource == 0x30001000ull && f.k == 1 && f.perFrame &&
                                             f.other == 0x30000000ull);
    Check("walk: the description", f.format == 61 && f.width == 1792 && f.height == 1920 && f.dimension == 4);
    m.Put32(base + kSubFlag, 0);
    f = Walk(base, kMade, record, read);
    Check("walk: no per-frame copies is copy 0", f.step == Step::Ok && f.resource == 0x30000000ull && f.k == 0 &&
                                                     !f.perFrame && f.other == 0);
    Check("walk: not made", Walk(base, 0, record, read).step == Step::NotMade);
    Check("walk: no record", Walk(base, kMade, 0, read).step == Step::NoRecord &&
                                 Walk(base, kMade, record + 3, read).step == Step::NoRecord);
    m.Put32(record + kIndex, static_cast<uint32_t>(-1));
    Check("walk: a negative index without its own entry", Walk(base, kMade, record, read).step == Step::NoEntry);
    m.Put64(record + kDirect, 0x24000000ull);  // +0x50183F: the record's own entry
    m.Put64(0x24000000ull + 8, 0x31000000ull);
    f = Walk(base, kMade, record, read);
    Check("walk: a negative index takes the record's own entry", f.step == Step::Ok && f.resource == 0x31000000ull &&
                                                                    f.format == 61);
    Check("walk: no index read", Walk(base, kMade, record + 0x1000, read).step == Step::NoIndex);
    m.Put32(record + kIndex, 5);
    m.Put32(base + kSubFlag, 1);
    m.Put32(record + kSub, 9);
    Check("walk: k out of range", Walk(base, kMade, record, read).step == Step::BadSub);
    m.Put32(record + kSub, 0);
    m.Put64(base + kTable, 0);
    Check("walk: no table", Walk(base, kMade, record, read).step == Step::NoTable);
    m.Put64(base + kTable, table);
    m.Put32(record + kIndex, 6);  // a row not there
    Check("walk: no row", Walk(base, kMade, record, read).step == Step::NoRow);
    m.Put32(record + kIndex, 5);
    m.Put64(row + 0, 0);
    Check("walk: no entry", Walk(base, kMade, record, read).step == Step::NoEntry);
    m.Put64(row + 0, entry0);
    m.Put64(entry0 + 8, 0x30000001ull);  // not aligned: not a resource
    Check("walk: no resource", Walk(base, kMade, record, read).step == Step::NoResource &&
                                   Walk(base, kMade, record, read).resource == 0);
}

void TestStats() {
    EyeStats s;
    Found a;
    a.step = Step::Ok;
    a.resource = 0x1000;
    a.format = 61;
    Note(&s, a);
    Note(&s, a);
    a.resource = 0x2000;
    a.k = 1;
    Note(&s, a);
    Found bad;
    bad.step = Step::NoIndex;
    Note(&s, bad);
    Check("stats: passes, resources, k", s.calls == 4 && s.resource[0] == 0x1000 && s.seen[0] == 2 &&
                                             s.resource[1] == 0x2000 && s.seen[1] == 1 && s.k[0] == 2 && s.k[1] == 1);
    Check("stats: lists", ResourceList(s) == "0x1000 x2, 0x2000 x1" && FailList(s) == "no index 1" &&
                              FailList(EyeStats()) == "none" && ResourceList(EyeStats()) == "none");
    for (uint64_t r = 0x3000; r < 0x7000; r += 0x1000) {
        a.resource = r;
        Note(&s, a);
    }
    Check("stats: more than fit", s.more == 2);
    PairStats p;
    NotePair(&p, 0, 10, 0x1000);
    NotePair(&p, 0, 10, 0x9999);  // the left's later cascades: its first kept
    NotePair(&p, 1, 10, 0x1000);
    NotePair(&p, 1, 10, 0x2000);  // the right's later cascades: compared once
    NotePair(&p, 0, 11, 0x1000);
    NotePair(&p, 1, 11, 0x2000);
    NotePair(&p, 1, 12, 0x2000);  // no left of tick 12
    Check("pairs: same and different", p.same == 1 && p.different == 1);
}

void TestPlacesMade() {
    Check("places: the hook right after the call", kSite == kUavCall + 5 && kUavCall - kCopy == 0x28);
    Check("places: patterns parse", PatternSize(kCopyPattern) == 53 && PatternSize(kLookupPattern) == 52);
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    tsv::syncstereo::FileText text;
    Check("the exe has a .text section", tsv::syncstereo::TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return tsv::syncstereo::FetchText(text, rva, size); };
    Check("the exe: the mask pass's UAV and the lookup", CheckPlaces(fetch));
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    tsv::syncstereo::FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return tsv::syncstereo::FetchText(moved, rva, size); };
    const uint32_t at[] = {kCopy + 4, kUavCall + 1, kSite + 4, kLookup + 3, kLookup + 0xA, kLookup + 0x1B};
    bool refused = true;
    for (const uint32_t a : at) {
        copy[a - text.rva] ^= 0x01;
        if (CheckPlaces(fetchCopy)) refused = false;
        copy[a - text.rva] ^= 0x01;
    }
    Check("a byte changed at each place: refused; put back: found", refused && CheckPlaces(fetchCopy));
}

}  // namespace

int main(int argc, char** argv) {
    TestWord();
    TestWalk();
    TestStats();
    TestPlacesMade();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("shadow_mask_probe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
