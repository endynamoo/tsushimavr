// Offline checks for Jin's hair, mask and helmet in the view only (src/game/Headwear.h,
// docs/HEADWEAR.md, 2026-12-06):
// 1. headwear.txt's words, the player's own keys, and the launcher's files as words.
// 2. The built-in key table: sorted, one part a key, the head's own keys its face.
// 3. One draw: only his, only in the main view (never a shadow), only in first person, only
//    a part the player hides; "all" and "off"; the main view by its camera or by its kind.
// 4. The probe's table and its lines.
// 5. Finding the code in a made-up image: at its place, by its signatures, and not taken when
//    a site's binder call is not as expected.
// 6. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    piece at its place on the pinned build, both sites calling the binder, the globals by
//    their signatures, each site's draw list slot. Skipped without the exe.
// 7. head_view.txt (2026-12-09): its words, the radius, the state (working, waiting, lost, not
//    hooked, off) and when the old head collapse runs.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/ModSwitches.h"
#include "core/SigScan.h"
#include "core/Signatures.h"
#include "game/Headwear.h"

using namespace tsv::headwear;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

constexpr uint64_t kFaceKey = 0xB08ACD5E2807DA27ull;  // hero_head, LOD 1536: face and scalp

// --- 1. headwear.txt ------------------------------------------------------------------------

void TestParse() {
    const Config d;
    Check("defaults: nothing hidden, no probe, the main view by its camera",
          !d.hair && !d.mask && !d.helmet && !d.face && !d.all && !d.kind && !d.off && !d.probe &&
              d.ownKeys == 0 && !d.hidesAny() && !d.active());
    Check("an empty file is the defaults", Parse("") == Config{});
    bool ok = false;
    Config c = Parse("Hair\nmask, HELMET; face", &ok);
    Check("the four parts", ok && c.hair && c.mask && c.helmet && c.face && !c.all && c.hidesAny());
    Check("hat is the helmet", Parse("hat").helmet);
    c = Parse("all kind probe", &ok);
    Check("all, kind, probe", ok && c.all && c.kind && c.probe && c.active());
    Check("probe alone hides nothing but is active", !Parse("probe").hidesAny() && Parse("probe").active());
    c = Parse("hair off");
    Check("off hides nothing", c.off && !c.hidesAny());
    c = Parse("key 0x1234ABCD5678EF00 hair\nkey 00000000000000FF face key 0x10 other", &ok);
    Check("own keys", ok && c.ownKeys == 3 && c.own[0].key == 0x1234ABCD5678EF00ull &&
                          c.own[0].part == Part::Hair && c.own[1].key == 0xFF &&
                          c.own[1].part == Part::Face && c.own[2].part == Part::None);
    Check("own keys alone hide nothing", !c.hidesAny());
    Parse("key 0xZZ hair", &ok);
    Check("a bad key is not understood", !ok);
    Parse("key 0x12345678901234567 hair", &ok);
    Check("a key past 16 digits is not understood", !ok);
    Parse("key 0x12 cape", &ok);
    Check("an unknown part is not understood", !ok);
    Parse("hair beard", &ok);
    Check("an unknown word is not understood", !ok);
    std::string many;
    for (int i = 1; i <= kMostOwnKeys + 5; ++i) many += "key " + std::to_string(i) + " mask\n";
    Check("own keys stop at the most", Parse(many).ownKeys == kMostOwnKeys);
    Check("a change is a change", Parse("hair") != Parse("mask") && Parse("hair") == Parse("hair"));
    char line[400];
    Describe(Parse("hair helmet probe"), line, sizeof(line));
    Check("described", std::strstr(line, "hair") && std::strstr(line, "helmet") &&
                           !std::strstr(line, " mask") && std::strstr(line, "probe"));
    Describe(Config{}, line, sizeof(line));
    Check("described: nothing", std::strstr(line, "nothing hidden") != nullptr);
}

// --- 2. The key table -----------------------------------------------------------------------

void TestKeys() {
    const size_t n = sizeof(kKeys) / sizeof(kKeys[0]);
    bool sorted = true;
    int count[5] = {};
    for (size_t i = 0; i < n; ++i) {
        if (i && kKeys[i - 1].key >= kKeys[i].key) sorted = false;
        ++count[static_cast<int>(kKeys[i].part)];
    }
    Check("the table is sorted with one part a key", sorted);
    Check("about 1480 keys", n > 1400 && n < 1600);
    Check("the head's 30 keys are its face", count[static_cast<int>(Part::Face)] == 30);
    Check("hair, masks and helmets have keys", count[static_cast<int>(Part::Hair)] > 100 &&
                                                   count[static_cast<int>(Part::Mask)] > 400 &&
                                                   count[static_cast<int>(Part::Helmet)] > 600);
    Check("no key is none", count[static_cast<int>(Part::None)] == 0);
    Check("the head's face key", BuiltInPart(kFaceKey) == Part::Face);
    Check("the first and the last key", BuiltInPart(kKeys[0].key) == kKeys[0].part &&
                                            BuiltInPart(kKeys[n - 1].key) == kKeys[n - 1].part);
    Check("an unknown key", BuiltInPart(0x1234) == Part::None && BuiltInPart(0) == Part::None &&
                                BuiltInPart(~0ull) == Part::None);
    Config c = Parse("key 0xB08ACD5E2807DA27 hair key 0x42 mask");
    Check("an own key first", PartOf(c, kFaceKey) == Part::Hair && PartOf(c, 0x42) == Part::Mask);
    Check("then the table", PartOf(Config{}, kFaceKey) == Part::Face);
    Check("part names", std::strcmp(PartName(Part::Hair), "hair") == 0 &&
                            std::strcmp(PartName(Part::None), "other") == 0);
}

// --- 3. One draw ----------------------------------------------------------------------------

void TestDraw() {
    const uint64_t hero = 0x7FF000010000ull, model = 0x7FF000020000ull;
    Check("his by the owner", MatchJin(hero, 0, hero, model) == kOwnerHero);
    Check("his by the model", MatchJin(model, 0, hero, model) == kOwnerModel);
    Check("his by the links", MatchJin(1, hero + 0x500, hero, model) == kLinkA &&
                                  MatchJin(1, hero + 0x518, hero, model) == kLinkB);
    Check("both", MatchJin(hero, hero + 0x500, hero, model) == (kOwnerHero | kLinkA));
    Check("not his", MatchJin(0x1234, 0x5678, hero, model) == 0);
    Check("no hero, nobody's", MatchJin(0, 0, 0, 0) == 0 && MatchJin(hero, 0, 0, model) == 0);
    Check("no model: a null owner is not his", MatchJin(0, 0, hero, 0) == 0);

    const uint64_t main = 0xAA00, other = 0xBB00;
    Check("the main view by its draw list's camera", PassOf(main, main, 2, false) == Pass::Main);
    Check("the main camera whatever its kind", PassOf(main, main, 0, false) == Pass::Main &&
                                                   PassOf(main, main, 1, false) == Pass::Main);
    Check("another kind-2 camera is not", PassOf(other, main, 2, false) == Pass::Other);
    Check("but is with kind", PassOf(other, main, 2, true) == Pass::Main);
    Check("a shadow camera", PassOf(other, main, 1, false) == Pass::Shadow &&
                                 PassOf(other, main, 1, true) == Pass::Shadow);
    Check("no view", PassOf(0, main, 2, true) == Pass::Other);
    Check("no main view known", PassOf(main, 0, 2, false) == Pass::Other);

    const Config hair = Parse("hair");
    Draw d;
    d.jin = kOwnerHero;
    d.pass = Pass::Main;
    d.firstPerson = true;
    d.part = Part::Hair;
    Check("his hair in the main view: skipped", Skip(hair, d));
    Draw s = d;
    s.pass = Pass::Shadow;
    Check("in his shadow: drawn", !Skip(hair, s));
    s.pass = Pass::Other;
    Check("in another view: drawn", !Skip(hair, s));
    s = d;
    s.firstPerson = false;
    Check("not through his eyes: drawn", !Skip(hair, s));
    s = d;
    s.jin = 0;
    Check("not his: drawn", !Skip(hair, s));
    s = d;
    s.part = Part::Mask;
    Check("his mask, hair hidden: drawn", !Skip(hair, s));
    s.part = Part::None;
    Check("his body: drawn", !Skip(hair, s));
    Check("all: his body skipped too", Skip(Parse("all"), s));
    s.pass = Pass::Shadow;
    Check("all: never his shadow", !Skip(Parse("all"), s));
    Check("off: nothing", !Skip(Parse("hair all off"), d));
    Check("the defaults: nothing", !Skip(Config{}, d));
    for (Part p : {Part::Face, Part::Hair, Part::Mask, Part::Helmet}) {
        d.part = p;
        Check("each part by its word", Skip(Parse(PartName(p)), d) && Hides(Parse(PartName(p)), p));
    }

    // head_view.txt: the word "head" (Poll sets it from the file) hides every part of his head.
    Config head;
    head.head = true;
    Check("head: a hiding config", head.hidesAny() && head.active() && Parse("head").head);
    for (Part p : {Part::Face, Part::Hair, Part::Mask, Part::Helmet}) {
        d.part = p;
        Check("head: each part of his head skipped in the main view", Skip(head, d));
        s = d;
        s.pass = Pass::Shadow;
        Check("head: never in his shadow", !Skip(head, s));
        s.pass = Pass::Other;
        Check("head: never in another view", !Skip(head, s));
        s = d;
        s.firstPerson = false;
        Check("head: not through his eyes, drawn", !Skip(head, s));
        s = d;
        s.nearHead = false;
        Check("head: the eye far from his head, drawn", !Skip(head, s));
    }
    d.part = Part::None;
    Check("head: his body drawn", !Skip(head, d));
    head.off = true;
    d.part = Part::Face;
    Check("head: headwear.txt off wins", !Skip(head, d));
    Check("all ignores the distance", [&] {
        Draw away = d;
        away.nearHead = false;
        away.part = Part::None;
        return Skip(Parse("all"), away);
    }());
    char line[400];
    Config described;
    described.head = true;
    Describe(described, line, sizeof(line));
    Check("head: described", std::strstr(line, "his head (head_view.txt)") != nullptr);
}

// --- 4. The probe's table -----------------------------------------------------------------------

void TestProbe() {
    static ProbeTable t;
    KeyStats* a = t.Row(5);
    Check("a new row", a && a->key == 5 && t.count == 1 && a->draws[0] == 0);
    a->draws[1] = 3;
    Check("the same row again", t.Row(5) == a && t.count == 1 && t.Row(5)->draws[1] == 3);
    for (uint64_t k = 6; t.count < kMostProbeKeys; ++k) t.Row(k);
    Check("full: nothing more", t.Row(0xFFFF) == nullptr && t.dropped == 1 &&
                                    t.count == kMostProbeKeys);
    Check("full: an old key still", t.Row(5) == a);
    KeyStats k;
    k.key = kFaceKey;
    k.part = Part::Face;
    k.builtIn = true;
    k.indices = 82452;
    k.jin = kOwnerHero | kLinkB;
    k.draws[0] = 120;
    k.draws[1] = 240;
    k.skipped = 120;
    char line[400];
    DescribeKey(k, line, sizeof(line));
    Check("a key's line", std::strstr(line, "0xB08ACD5E2807DA27 face (built-in)") &&
                              std::strstr(line, "indices 82452") &&
                              std::strstr(line, "owner link518") &&
                              std::strstr(line, "main 120, shadow 240") &&
                              std::strstr(line, "skipped 120"));
}

// --- 5. Finding the code ----------------------------------------------------------------------

struct Made {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x10000, 0xCC);
    std::map<std::string, uint32_t> sigs;
    void Put(uint32_t at, const char* pattern) {
        tsv::sigs::Pattern p;
        if (!tsv::sigs::Parse(pattern, p)) return;
        for (size_t i = 0; i < p.bytes.size(); ++i) bytes[at + i] = p.bytes[i];
    }
    void Call(uint32_t at, uint32_t to) {
        bytes[at] = 0xE8;
        const int32_t rel = static_cast<int32_t>(to) - static_cast<int32_t>(at + 5);
        std::memcpy(&bytes[at + 1], &rel, 4);
    }
    // The je at `at` (its 0F 84 already put) to `to`, where the next-record path `next` is.
    void Je(uint32_t at, uint32_t to, const char* next) {
        const int32_t rel = static_cast<int32_t>(to) - static_cast<int32_t>(at + 6);
        std::memcpy(&bytes[at + 2], &rel, 4);
        Put(to, next);
    }
};

constexpr uint32_t kB = 0x1000, kA = 0x3000, kS = 0x6000, kD = 0x8000, kE = 0xA000;
constexpr uint32_t kAI = 0xC000, kBI = 0xD000;

Made MadeImage() {
    Made m;
    m.Put(kB, kBinder.pattern);
    m.Put(kA - kSiteA.checkAt, kSiteA.pattern);
    m.Put(kA + kSiteACallAt, kSiteACall);
    m.Call(kA + kSiteACallAt + kSiteACallE8, kB);
    m.Put(kS - kSiteB.checkAt, kSiteB.pattern);
    m.Put(kS + kSiteBCallAt, kSiteBCall);
    m.Call(kS + kSiteBCallAt + kSiteBCallE8, kB);
    m.Je(kA, kA + 0x400, kListA.next);
    m.Je(kS, kS + 0x400, kListB.next);
    m.Put(kD - kSiteD.checkAt, kSiteD.pattern);
    m.Je(kD, kD + 0x400, kListD.next);
    m.Put(kE - kSiteE.checkAt, kSiteE.pattern);
    m.Je(kE, kE + 0x400, kListE.next);
    m.Put(kAI - kSiteAI.checkAt, kSiteAI.pattern);
    m.Je(kAI, kAI + 0x400, kSiteAINext);
    m.Put(kBI - kSiteBI.checkAt, kSiteBI.pattern);
    m.Je(kBI, kBI + 0x400, kSiteBINext);
    m.Put(kBI - kSiteBIListBack, kSiteBIList);
    m.sigs = {{"SkinPaletteBinder", kB}, {"SkinnedDrawEmptyA", kA}, {"SkinnedDrawEmptyB", kS},
              {"SkinnedDrawEmptyD", kD}, {"SkinnedDrawEmptyE", kE},
              {"InstancedDrawEmptyA", kAI}, {"InstancedDrawEmptyB", kBI},
              {"MainView", 0xF000}, {"LocalHero", 0xF100}};
    return m;
}

Found LocateIn(const Made& m) {
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        return rva + size <= m.bytes.size() ? m.bytes.data() + rva : nullptr;
    };
    const auto findSig = [&](const char* name) -> uint32_t {
        const auto it = m.sigs.find(name);
        return it == m.sigs.end() ? 0u : it->second;
    };
    return Locate(fetch, findSig);
}

void TestLocate() {
    Made m = MadeImage();
    Found f = LocateIn(m);
    Check("made: every piece, by its signatures",
          f.binder == kB && f.siteA == kA && f.siteB == kS && f.byBinderSig && f.byASig &&
              f.byBSig && f.aCallsBinder && f.bCallsBinder && f.mainView == 0xF000 &&
              f.hero == 0xF100 && f.skips() && f.probe());
    Check("made: each site's draw list slot", f.aList && f.bList && f.dList && f.eList);
    Check("made: D and E too", f.siteD == kD && f.siteE == kE && f.byDSig && f.byESig &&
                                   f.observeD() && f.observeE());
    m = MadeImage();
    m.Put(kA + 0x400, "44 8B 6C 24 68 4C 8B 64 24 70");  // the list from [rsp+0x70]: not A's slot
    f = LocateIn(m);
    Check("made: A's list somewhere else, no skips", f.siteA == kA && !f.aList && !f.skips());
    m = MadeImage();
    m.Je(kS, kS + 0x500, "CC CC CC CC");  // B's je goes somewhere else
    Check("made: B's je elsewhere, no skips", !LocateIn(m).bList && !LocateIn(m).skips());
    m = MadeImage();
    m.sigs.erase("SkinnedDrawEmptyD");
    m.bytes[kE + 0x400] = 0x90;  // E's next path not as expected
    f = LocateIn(m);
    Check("made: no D, E's list not as expected: A and B still", f.skips() && !f.observeD() &&
                                                                  !f.observeE() && f.siteE == kE);
    f = LocateIn(MadeImage());
    Check("made: the instanced twins", f.siteAI == kAI && f.siteBI == kBI && f.byAISig &&
                                           f.byBISig && f.twins());
    m = MadeImage();
    m.bytes[kBI - kSiteBIListBack + 3] = 0xD8;  // BI's list from another slot
    f = LocateIn(m);
    Check("made: BI's list elsewhere, no twins, A and B still", !f.twins() && f.siteBI == 0 && f.skips());
    m = MadeImage();
    m.Je(kAI, kAI + 0x500, "CC CC CC CC");
    f = LocateIn(m);
    Check("made: AI's je elsewhere, no twins, A and B still", !f.twins() && f.siteAI == 0 && f.skips());
    m = MadeImage();
    m.sigs.erase("SkinnedDrawEmptyB");
    f = LocateIn(m);
    Check("made: no B, no skips (the probe's binder stays)", !f.skips() && f.siteB == 0 && f.probe());
    m = MadeImage();
    m.bytes[kA + kSiteACallAt + 18] = 0xCE;  // rcx = rsi: the context in another register
    f = LocateIn(m);
    Check("made: A's call not as expected, no skips", f.siteA == kA && !f.aCallsBinder && !f.skips());
    m = MadeImage();
    m.Call(kS + kSiteBCallAt + kSiteBCallE8, kB + 0x10);
    f = LocateIn(m);
    Check("made: B calls something else, no skips", !f.bCallsBinder && !f.skips());
    m = MadeImage();
    m.bytes[kA - kSiteA.checkAt + 3] = 0x20;  // part from +0x20, not +0x18
    f = LocateIn(m);
    Check("made: A's record not as expected, no A", f.siteA == 0 && !f.skips());
    m = MadeImage();
    m.sigs.erase("MainView");
    Check("made: no main camera, no skips", !LocateIn(m).skips());
    m = MadeImage();
    m.sigs.erase("LocalHero");
    Check("made: no Jin, no skips", !LocateIn(m).skips());
}

// --- 6. The game's exe ------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    struct Section {
        char name[9];
        uint32_t rva, size, raw, rawSize;
    };
    std::vector<Section> sections;
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const Section& s : sections) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return file.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    }
    const Section* Text() const {
        for (const Section& s : sections) {
            if (std::strcmp(s.name, ".text") == 0) return &s;
        }
        return nullptr;
    }
};

bool Load(const std::string& path, Exe& e) {
    std::ifstream f(path, std::ios::binary);
    e.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &e.file[o], 4); return v; };
    if (e.file.size() < 0x400 || e.file[0] != 'M' || e.file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > e.file.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > e.file.size()) return false;
        Exe::Section sec{};
        std::memcpy(sec.name, &e.file[s], 8);
        sec.size = u32(s + 8);
        sec.rva = u32(s + 12);
        sec.rawSize = u32(s + 16);
        sec.raw = u32(s + 20);
        e.sections.push_back(sec);
    }
    return true;
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    const Exe::Section* text = exe.Text();
    Check("the exe has a .text section", text != nullptr);
    if (!text) return;
    const bool pinned = exe.file.size() == tsv::modswitch::kPinnedSize;
    const uint8_t* textData = exe.At(text->rva, 1);
    const size_t textSize = text->size < text->rawSize ? text->size : text->rawSize;
    const auto fetch = [&](uint32_t rva, size_t size) { return exe.At(rva, size); };
    const auto findSig = [&](const char* name) -> uint32_t {
        for (const tsv::sigs::Signature& s : tsv::sigs::kSignatures) {
            if (std::strcmp(s.name, name) != 0) continue;
            tsv::sigs::Pattern p;
            size_t where[2] = {};
            if (!tsv::sigs::Parse(s.pattern, p) ||
                tsv::sigs::FindAll(textData, textSize, p, where, 1) != 1) {
                return 0;
            }
            uint32_t rva = 0;
            return tsv::sigs::Resolve(textData, textSize, text->rva, where[0], s, rva) ? rva : 0;
        }
        return 0;
    };
    const Found f = Locate(fetch, findSig);
    std::printf("game exe (%s build): the binder +0x%X, A +0x%X, B +0x%X, the main view +0x%X, "
                "Jin +0x%X; A %s, B %s the binder\n",
                pinned ? "the pinned" : "another", f.binder, f.siteA, f.siteB, f.mainView, f.hero,
                f.aCallsBinder ? "calls" : "does NOT call",
                f.bCallsBinder ? "calls" : "does NOT call");
    Check("found: the skips can be hooked", f.skips() && f.probe());
    Check("found: D and E with their lists", f.observeD() && f.observeE());
    if (!pinned) return;
    Check("pinned: the binder +0xAAD940 at its place", f.binder == kBinder.rva && !f.byBinderSig);
    Check("pinned: A +0x647341 at its place", f.siteA == kSiteA.rva && !f.byASig);
    Check("pinned: B +0xAAFC74 at its place", f.siteB == kSiteB.rva && !f.byBSig);
    Check("pinned: the main camera +0x1EF09D0", f.mainView == kMainViewRva && kMainViewRva == 0x1EF09D0);
    Check("pinned: D +0xAFC2F2 and E +0xAFCDE3 at their places",
          f.siteD == kSiteD.rva && !f.byDSig && f.siteE == kSiteE.rva && !f.byESig);
    Check("pinned: the instanced twins +0x646945 and +0xAAEDF8 at their places",
          f.twins() && f.siteAI == kSiteAI.rva && !f.byAISig && f.siteBI == kSiteBI.rva && !f.byBISig);
    Check("pinned: the signatures find the twins", findSig("InstancedDrawEmptyA") == kSiteAI.rva &&
                                                       findSig("InstancedDrawEmptyB") == kSiteBI.rva);
    // Each pair's choice: cmp byte [rcx+0x1F], 0, then the jump to A (+0x647050) or B (+0xAAFA30).
    for (const auto& pair : {std::pair<uint32_t, uint32_t>{0x646560, 0x647050}, {0xAAE7B0, 0xAAFA30}}) {
        const uint8_t* b = exe.At(pair.first, 15);
        int32_t to = 0;
        if (b) std::memcpy(&to, b + 11, 4);
        Check("pinned: a list and its twin by the renderer's +0x1F",
              b && b[0] == 0x80 && b[1] == 0x79 && b[2] == 0x1F && b[3] == 0 && b[10] == 0xE9 &&
                  pair.first + 15 + to == pair.second);
    }
    Check("pinned: every site's list slot", f.aList && f.bList && f.dList && f.eList);
    Check("pinned: the signatures find D and E", findSig("SkinnedDrawEmptyD") == kSiteD.rva &&
                                                     findSig("SkinnedDrawEmptyE") == kSiteE.rva);
    const uint8_t* jeD = exe.At(kSiteD.rva, 6);
    const uint8_t* jeE = exe.At(kSiteE.rva, 6);
    Check("pinned: D skips to +0xAFC906, E to +0xAFD722",
          jeD && jeE && JeTarget(kSiteD.rva, jeD) == 0xAFC906 && JeTarget(kSiteE.rva, jeE) == 0xAFD722);
    // A and B read the main camera themselves (their rip-relative loads of +0x1EF09D0).
    for (uint32_t load : {0x647251u, 0xAAFAE0u}) {
        const uint8_t* b = exe.At(load, 7);
        int32_t disp = 0;
        if (b) std::memcpy(&disp, b + 3, 4);
        Check("pinned: A and B load the main camera",
              b && b[0] == 0x48 && b[1] == 0x8B && load + 7 + disp == 0x1EF09D0);
    }
    // Each draw list's first word is its camera: A and B read the View's origin (+0x550) from it.
    const uint8_t* camA = exe.At(0x647096, 4);  // mov r8, [r12]
    const uint8_t* camB = exe.At(0xAAFA7D, 3);  // mov rcx, [rdi]
    Check("pinned: the list's first word is the camera",
          camA && camA[0] == 0x4D && camA[1] == 0x8B && camA[2] == 0x04 && camA[3] == 0x24 &&
              camB && camB[0] == 0x48 && camB[1] == 0x8B && camB[2] == 0x0F);
    Check("pinned: Jin +0x34DBC30", f.hero == kHeroRva);
    // Each site is the 6-byte je (0F 84) the hook takes whole.
    for (uint32_t site : {kSiteA.rva, kSiteB.rva}) {
        const uint8_t* je = exe.At(site, 6);
        Check("pinned: a site is a je rel32", je && je[0] == 0x0F && je[1] == 0x84);
    }
    // The signatures find the same places.
    Check("pinned: the signatures agree", findSig("SkinPaletteBinder") == kBinder.rva &&
                                              findSig("SkinnedDrawEmptyA") == kSiteA.rva &&
                                              findSig("SkinnedDrawEmptyB") == kSiteB.rva &&
                                              findSig("NonInstancedDraw") == 0xAAE0C0);
    // B is inside the non-instanced draw: its je's target is that function's next record.
    const uint8_t* jeB = exe.At(kSiteB.rva, 6);
    int32_t rel = 0;
    if (jeB) std::memcpy(&rel, jeB + 2, 4);
    Check("pinned: B skips to +0xAB1312", jeB && kSiteB.rva + 6 + rel == 0xAB1312);
    const uint8_t* jeA = exe.At(kSiteA.rva, 6);
    if (jeA) std::memcpy(&rel, jeA + 2, 4);
    Check("pinned: A skips to +0x6478D6", jeA && kSiteA.rva + 6 + rel == 0x6478D6);
}

// --- 7. head_view.txt -------------------------------------------------------------------------

void TestHeadView() {
    const HeadView d;
    Check("head view: on by default, 52 cm, no probe", d.on && !d.probe && d.radiusCm == 52.0f &&
                                                         d.unknown == 0);
    Check("head view: an empty file is the default", ParseHeadView("") == HeadView{});
    Check("head view: on", ParseHeadView("on\n").on);
    Check("head view: off", !ParseHeadView("OFF").on);
    HeadView h = ParseHeadView("probe\nradius 60  # wider\n");
    Check("head view: probe and radius", h.on && h.probe && h.radiusCm == 60.0f && h.unknown == 0);
    Check("head view: radius 0 is any distance", ParseHeadView("radius 0").radiusCm == 0.0f);
    h = ParseHeadView("radius 5");
    Check("head view: a radius under 10 cm is refused", h.radiusCm == 52.0f && h.unknown == 1);
    h = ParseHeadView("radius 400 radius x");
    Check("head view: over 300 cm, or no number, refused", h.radiusCm == 52.0f && h.unknown == 2);
    h = ParseHeadView("radius");
    Check("head view: radius without its number", h.unknown == 1);
    h = ParseHeadView("# off\non beard");
    Check("head view: a comment is not a word; an unknown word counted", h.on && h.unknown == 1);
    Check("head view: a change is a change", ParseHeadView("off") != ParseHeadView("on") &&
                                                 ParseHeadView("radius 30") != HeadView{});

    Check("near: within the radius", NearHead(d, 20.0f) && NearHead(d, 52.0f));
    Check("near: past it, not", !NearHead(d, 53.0f));
    Check("near: unknown distance counts as near", NearHead(d, -1.0f));
    HeadView any;
    any.radiusCm = 0.0f;
    Check("near: radius 0, any distance", NearHead(any, 1000.0f));
    // 2026-12-11: the eye to his skull in cm as the game has them (not x100).
    {
        const float skull[3] = {-149512.0f, -271541.0f, 3651.0f};
        const float eye8[3] = {-149512.0f, -271541.0f, 3659.0f};  // the cutscene eye, 8 cm up
        const float eye30[3] = {-149512.0f, -271511.0f, 3651.0f};
        const float far[3] = {-149512.0f, -270000.0f, 3651.0f};
        Check("eye to skull: 8 cm is 8 cm (was read as 800)",
              std::fabs(EyeToSkullCm(skull, eye8) - 8.0f) < 0.05f && NearHead(d, EyeToSkullCm(skull, eye8)));
        Check("eye to skull: 30 cm", std::fabs(EyeToSkullCm(skull, eye30) - 30.0f) < 0.05f);
        Check("eye to skull: over 10 m is a misread (hidden)",
              EyeToSkullCm(skull, far) < 0.0f && NearHead(d, EyeToSkullCm(skull, far)));
    }
    // 2026-12-11, the New Game intro: the radius is for on-foot room scale only.
    Check("near: on foot, the radius applies", !NearHead(d, 53.0f, EyeAt::OnFoot) &&
                                                   NearHead(d, 40.0f, EyeAt::OnFoot) &&
                                                   NearHead(d, -1.0f, EyeAt::OnFoot));
    Check("near: a cutscene from his eyes, any distance read (the intro's 11.6 m shot)",
          NearHead(d, 999.0f, EyeAt::Cutscene) && NearHead(d, 80.0f, EyeAt::Cutscene) &&
              NearHead(d, -1.0f, EyeAt::Cutscene));
    Check("near: in the saddle, any distance read", NearHead(d, 70.0f, EyeAt::Saddle) &&
                                                       NearHead(d, 400.0f, EyeAt::Saddle));
    Check("near: radius applies only on foot", RadiusApplies(EyeAt::OnFoot) &&
                                                   !RadiusApplies(EyeAt::Saddle) &&
                                                   !RadiusApplies(EyeAt::Cutscene));
    {
        Config c;
        c.head = true;
        Draw draw;
        draw.jin = kOwnerHero;
        draw.pass = Pass::Main;
        draw.firstPerson = true;
        draw.part = Part::Helmet;
        draw.nearHead = NearHead(d, 480.0f, EyeAt::Cutscene);
        Check("skip: his helmet in a cutscene from his eyes, the view read metres off", Skip(c, draw));
        draw.nearHead = NearHead(d, 480.0f, EyeAt::OnFoot);
        Check("skip: on foot metres away (room scale), his helmet shows", !Skip(c, draw));
        draw.nearHead = true;
        draw.pass = Pass::Shadow;
        Check("skip: never his shadow, in a cutscene either", !Skip(c, draw));
        draw.pass = Pass::Main;
        draw.firstPerson = false;
        Check("skip: never the game's own cutscene camera (not his eyes)", !Skip(c, draw));
    }
    Check("eye names", std::strcmp(EyeAtName(EyeAt::Cutscene), "a cutscene from his eyes") == 0 &&
                           std::strcmp(EyeAtName(EyeAt::Saddle), "in the saddle") == 0);

    const uint64_t t = 100000;
    Check("state: off", HeadViewStateOf(ParseHeadView("off"), true, t, t, t) == HeadViewState::Off);
    Check("state: not hooked", HeadViewStateOf(d, false, t, t, t) == HeadViewState::NotHooked);
    Check("state: working (seen just now)", HeadViewStateOf(d, true, t, t, t - 5000) ==
                                                HeadViewState::Working);
    Check("state: working up to a second", HeadViewStateOf(d, true, t, t - kHeadSeenMs, t - 5000) ==
                                               HeadViewState::Working);
    Check("state: waiting, his eyes just now", HeadViewStateOf(d, true, t, 0, t - 200) ==
                                                   HeadViewState::Waiting);
    Check("state: waiting, not through his eyes", HeadViewStateOf(d, true, t, 0, 0) ==
                                                      HeadViewState::Waiting);
    Check("state: lost, his eyes for over a second and none seen",
          HeadViewStateOf(d, true, t, 0, t - kHeadSeenMs - 1) == HeadViewState::Lost &&
              HeadViewStateOf(d, true, t, t - 3000, t - 5000) == HeadViewState::Lost);
    Check("state: a stale tick from the future is not working",
          HeadViewStateOf(d, true, t, t + 50, 0) == HeadViewState::Waiting);
    Check("state names", std::strcmp(HeadViewStateName(HeadViewState::Working), "working") == 0 &&
                             std::strcmp(HeadViewStateName(HeadViewState::Lost), "LOST") == 0);

    // The old collapse: never with show_head.txt; never while working; the fail-safe otherwise.
    for (HeadViewState s : {HeadViewState::Off, HeadViewState::NotHooked, HeadViewState::Waiting,
                            HeadViewState::Working, HeadViewState::Lost}) {
        Check("collapse: never with show_head.txt", !CollapseHead(true, s, false) &&
                                                        !CollapseHead(true, s, true));
    }
    Check("collapse: not while working", !CollapseHead(false, HeadViewState::Working, true));
    Check("collapse: the fail-safe when not hooked, lost or off",
          CollapseHead(false, HeadViewState::NotHooked, true) &&
              CollapseHead(false, HeadViewState::Lost, true) &&
              CollapseHead(false, HeadViewState::Off, true));
    Check("collapse: waiting before it ever worked (the first moments, safe)",
          CollapseHead(false, HeadViewState::Waiting, false));
    Check("collapse: waiting after it worked once, not", !CollapseHead(false, HeadViewState::Waiting, true));
}

}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestKeys();
    TestDraw();
    TestProbe();
    TestLocate();
    TestHeadView();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("headwear_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
