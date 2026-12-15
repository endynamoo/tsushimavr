// Offline checks for the Legends bridge's probe (src/game/LegendsBridge.h, docs/LEGENDS-BRIDGE.md):
// the name hash, the pack table's search, the patterns, the following of ENSURE_DEFAULT_CHARACTERS'
// bytes, and oni.txt's `bridge_probe` word.
//
//   build\bin\legends_bridge_selftest.exe

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/SigScan.h"
#include "game/LegendsBridge.h"
#include "game/OniGroups.h"

using namespace tsv;
using namespace tsv::legendsbridge;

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

void TestHash() {
    // The hashes the earlier research matched (title_background_selftest, LEGENDS-ENEMIES research).
    Check("hash: m_lm_menu", NameHash("m_lm_menu") == 0x1085E9F04A374F5DULL);
    Check("hash: m_lm_soul_link", NameHash("m_lm_soul_link") == 0x6F5D0EB465DCABA8ULL);
    Check("hash: empty", NameHash("") == 0);
    const PackName soul{"m_lm_soul_link", true, true};
    Check("pack hash: .sprig added", PackHash(soul) == NameHash("m_lm_soul_link.sprig"));
    const PackName hero{"hero", false, false};
    Check("pack hash: plain", PackHash(hero) == NameHash("hero"));
    Check("name of a pack hash", std::strcmp(PackNameOf(NameHash("m_lm_tengu.sprig")), "m_lm_tengu") == 0);
    Check("name of an unknown hash", PackNameOf(12345) == nullptr);
    char hex[24];
    Check("pack text: hex", std::strcmp(PackText(0xABCDEF, hex, sizeof(hex)), "0000000000ABCDEF") == 0);
    int legends = 0;
    for (const PackName& p : kPacks) legends += p.legends ? 1 : 0;
    Check("34 missions + sound + raid + heroine", legends == 37);
}

void TestFind() {
    // A table in the game's signed order, with hashes above 2^63 (negative) first.
    std::vector<uint64_t> t;
    for (const PackName& p : kPacks) t.push_back(PackHash(p));
    t.push_back(0x8000000000000001ULL);
    t.push_back(5);
    std::sort(t.begin(), t.end(),
              [](uint64_t a, uint64_t b) { return static_cast<int64_t>(a) < static_cast<int64_t>(b); });
    auto at = [&](int i, uint64_t* out) {
        *out = t[static_cast<size_t>(i)];
        return true;
    };
    const int n = static_cast<int>(t.size());
    bool all = true;
    for (int i = 0; i < n; ++i) all = all && FindPack(n, t[static_cast<size_t>(i)], at) == i;
    Check("find: every hash at its index", all);
    Check("find: the negative one", FindPack(n, 0x8000000000000001ULL, at) == 0);
    Check("find: not listed", FindPack(n, 6, at) == -1);
    Check("find: no table", FindPack(0, 5, at) == -1);
    Check("find: unreadable", FindPack(n, 5, [](int, uint64_t*) { return false; }) == -1);
}

void TestPatterns() {
    sigs::Pattern p;
    Check("pattern: ensure parses", sigs::Parse(kEnsurePattern, p) && p.bytes.size() == kEnsureSize);
    Check("pattern: factory parses", sigs::Parse(kFactoryPattern, p) && p.bytes.size() == kFactorySize);
    Check("pattern: mode parses", sigs::Parse(kModePattern, p) && p.bytes.size() == kModeSize);
    Check("pattern: set mode parses", sigs::Parse(kSetModePattern, p) && p.bytes.size() == kSetModeSize);
    Check("pattern: is legends parses",
          sigs::Parse(kIsLegendsPattern, p) && p.bytes.size() == kIsLegendsSize);
    // Every rel32 the probe follows is a wildcard in its pattern, and ends where an instruction does.
    sigs::Pattern e;
    sigs::Parse(kEnsurePattern, e);
    bool wild = true;
    for (Rel r : {kEnsureOwnReq, kEnsureRequests, kEnsureNewReq, kEnsureRegister, kEnsurePacks,
                  kEnsureFind, kEnsureAdd}) {
        for (int k = 0; k < 4; ++k) wild = wild && !e.keep[r.field + k];
        wild = wild && (r.end == r.field + 4 || r.end == r.field + 5);
    }
    Check("pattern: ensure's fields are wildcards", wild);
    sigs::Pattern f;
    sigs::Parse(kFactoryPattern, f);
    Check("pattern: the factory's lea is last", kFactorySlots.end == kFactorySize && !f.keep[kFactorySlots.field]);
    Check("pattern: 60 factory slots (cmp r8d, 0x3B)", f.bytes[3] == 0x3B && kFactorySlotCount == 60);
}

void TestFollow() {
    // ENSURE's bytes as the build has them (its rel32 fields set from the build's targets).
    std::vector<uint8_t> code(kEnsureSize, 0x90);
    const uint32_t fn = 0x657EA0;
    auto put = [&](Rel r, uint32_t target) {
        const int32_t d = static_cast<int32_t>(static_cast<int64_t>(target) - (fn + r.end));
        std::memcpy(code.data() + r.field, &d, 4);
    };
    put(kEnsureOwnReq, 0x33C8B28);
    put(kEnsureRequests, 0x180BE70);
    put(kEnsureNewReq, 0x91DF40);
    put(kEnsureRegister, 0x91C5D0);
    put(kEnsurePacks, 0x149BB60);
    put(kEnsureFind, 0x4ECBE0);
    put(kEnsureAdd, 0x91CD10);
    Found f;
    FollowEnsure(code.data(), fn, &f);
    Check("follow: requests", f.requests == 0x180BE70);
    Check("follow: own request", f.ensureReq == 0x33C8B28);
    Check("follow: NewPackReq", f.newReq == 0x91DF40);
    Check("follow: RegisterReq", f.registerReq == 0x91C5D0);
    Check("follow: pack table", f.packs == 0x149BB60);
    Check("follow: FindPack", f.findPack == 0x4ECBE0);
    Check("follow: AddPackToReq", f.addPack == 0x91CD10);
    Check("follow: packs ready", f.Packs() && !f.Mode());
    // The mode reader: the byte +0x1D865F8 and the inventory +0x1CF52B0 (+0x91348 apart).
    std::vector<uint8_t> mode(kModeSize, 0x90);
    const uint32_t at = 0x59C1BB;
    auto putm = [&](Rel r, uint32_t target) {
        const int32_t d = static_cast<int32_t>(static_cast<int64_t>(target) - (at + r.end));
        std::memcpy(mode.data() + r.field, &d, 4);
    };
    putm(kModeByte, 0x1D865F8);
    putm(kModeInventory, 0x1CF52B0);
    Check("follow: mode byte", Target(mode.data(), at, kModeByte) == 0x1D865F8);
    Check("follow: inventory", Target(mode.data(), at, kModeInventory) == 0x1CF52B0);
    Check("the byte is the inventory's +0x91348", 0x1D865F8 - 0x1CF52B0 == 0x91348);
}

void TestWord() {
    int bad = -1;
    onigroups::Settings s = onigroups::Parse(true, "bridge_probe\n", &bad);
    Check("oni.txt: bridge_probe", s.on && s.bridgeProbe && bad == 0);
    s = onigroups::Parse(true, "groups 2\n", &bad);
    Check("oni.txt: no bridge_probe by default", !s.bridgeProbe);
    s = onigroups::Parse(true, "off bridge_probe", &bad);
    Check("oni.txt: off keeps the probe word", !s.on && s.bridgeProbe);
    Check("oni.txt: the word changes Same",
          !onigroups::Same(onigroups::Parse(true, "bridge_probe"), onigroups::Parse(true, "")));
    Check("oni.txt: shipped text has no probe", !onigroups::Parse(true, onigroups::kShippedText).bridgeProbe);
}

void TestAppend() {
    char out[8];
    size_t at = 0;
    Append(out, sizeof(out), &at, "%s", "abcdefghijk");
    Check("append: clipped", at == sizeof(out) - 1 && std::strlen(out) == sizeof(out) - 1);
    Append(out, sizeof(out), &at, "%s", "more");
    Check("append: full stays full", at == sizeof(out) - 1);
    Check("mode names", std::strcmp(ModeName(0), "single player") == 0 &&
                            std::strcmp(ModeName(1), "Legends") == 0);
}

}  // namespace

int main() {
    TestHash();
    TestFind();
    TestPatterns();
    TestFollow();
    TestWord();
    TestAppend();
    std::printf("legends_bridge_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
