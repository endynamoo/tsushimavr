#pragma once

// Jin's head, hair, mask and helmet in the player's view only (docs/HEADWEAR.md, 2026-12-06).
// The beta list's "hair/mask/helmet toggles": each part can be left out of the main view while
// every other pass (his shadow above all) keeps it, as the owner wants: "Jin's shadow keeps his
// head and hat". The parts are skipped draw by draw where the game itself skips an empty mesh,
// so nothing is drawn, nothing is posed differently, and the shadow passes never see a change.
// No game or Windows code here, so it is tested on its own (tests/headwear_selftest.cpp);
// HeadwearGame.cpp hooks the game.
//
// Clean-room source: build/housekeeping/captures/GOTVR-RESEARCH-2026-12-06.md section 7.6
// (facts only), every address below checked again in our own exe:
//
// [static, build v1053.9.1110.1020, disassembled 2026-12-06]
//   The skinned part's palette binder +0xAAD940(context, renderer, binding, extra, part, mesh,
//     moving, origin) runs once per skinned draw; it writes the draw's 0x94-byte constant
//     block (the palette's offset from +0x9D8770(binding, part): [binding+0x78] + part's
//     int16 +0x16 * 0xD0, its +0x9C) and stores the block at context +0x22B0 (or +0x2390). It
//     has exactly two callers, each in a loop over 0x80-byte draw records (+0x10 binding,
//     +0x18 part, +0x20 extra, +0x40 the world matrix):
//   A: +0x6472D7.. (a draw list; it also calls the non-instanced draw +0xAAE0C0): r15 = part,
//      rcx = binding, r13 = [part] = the mesh, then `test [mesh+0x18], 0xFFFFFF` and the je at
//      +0x647341 past an empty mesh (the index count, 24 bits) to the loop's next record
//      (+0x6478D6). Its binder call (+0x6473E3) passes rbx as the context.
//   B: +0xAAE0C0, the non-instanced skinned draw: rdi = part, r13 = binding, rax = mesh, the
//      same test and the je at +0xAAFC74 to its next record (+0xAB1312); its binder call
//      (+0xAAFD32) passes rsi as the context.
//   Both skip targets reload every register the loop needs, as for a mesh with no indices: the
//   game's own path. The mid hooks set ZF on the je (the hook's popfq restores it).
//   Jin's draws (the note): binding +0x68 is the owner, binding +0x20 is hero +0x500 or
//     +0x518. Jin is [+0x34DBC30] (LocalHero). The part's 64-bit key is at mesh +0x50.
//
// [static, 2026-12-09, head_view.txt] Which pass a draw is in. Every draw-list function above
//   (A's +0x647050, B's +0xAAFA30, and two more with the same empty-mesh je, D +0xAFC160 and E
//   +0xAFC9A0) is called as (pass, job) with job = {context, list, first, end}; the list's first
//   word is the camera (a View: its +0x550 origin, +0x430/+0x240 view-projection and +0x850
//   culling matrix are read straight after, at +0x6470AB.. and +0xAAFA90..). Each function
//   keeps the list in a stack slot that its next-record path reloads (A [rsp+0x78] at
//   +0x6478DB, B [rbp-0x80] at +0xAB1312, D [rsp+0x60] at +0xAFC906, E [rsp+0x70] at +0xAFD722),
//   so at the je the draw's camera is [[slot]]. The main view's camera is [+0x1EF09D0]
//   (MainView, the camera the mod poses; both functions read it at +0x647251 and +0xAAFAE0).
//   A shadow pass drawn by A or B has its own camera (its own View: an orthographic light
//   camera), so it is never taken for the main view [guess on which passes go through A and B;
//   the probe's "his cameras" line shows it]. The record is rdi at A and D, r15 at B, r13 at E;
//   its +0x10 is the binding and +0x18 the part, [part] the mesh.
//   (Until 2026-12-09 the main view was taken from the context's +0x2A60 compared with
//   [+0x1EF0D40]: the 2026-12-08 probe found +0x2A60 holds the address +0x1EF0D40 itself for
//   ~99% of his draws, so no draw was ever "main" and nothing was hidden.)
//   A camera's +0x660 is 1 for the orthographic shadow camera (written at +0x63FB55 and
//   +0x64855A) and 2 for main-like ones (+0x62C8FF) [the probe logs it].
//
// [asset] The keys: every submesh of hero_*.xmesh has a 64-bit key in the file's header
//   (tools/headwear_keys.py, HeadwearKeys.h): hero_head 30 (face), hair 153, masks 526,
//   helmets, hats, headbands and crests 770.
//
// [live, headwear probe 2026-12-08, tsushimavr.9/.10.log] mesh +0x50 is that key (his face
//   0xB08ACD5E2807DA27, hair and helmet keys all "built-in"); binding +0x68 and +0x20 match
//   Jin (owner link500 link518 on every key of his).

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/SigScan.h"
#include "game/HeadwearKeys.h"

namespace tsv::headwear {

inline constexpr char kName[] = "headwear";

// --- The game's code, at its place on build v1053.9.1110.1020 ------------------------------

struct Piece {
    const char* name;
    uint32_t rva;
    const char* pattern;  // checked at rva + checkAt; if not there, the signature `sig` finds it
    uint32_t checkAt;     // the pattern starts this far before rva (0: at it)
    const char* sig;      // core/Signatures.h
};

// The binder's prologue and how it keeps its arguments (rcx context, rdx renderer, r8 binding;
// the stack's part +0xC0, mesh +0xC8, origin +0xD8 from rbp).
inline constexpr Piece kBinder = {
    "the skinned palette binder", 0xAAD940,
    "48 8B C4 55 41 55 48 8D A8 68 FF FF FF 48 81 EC 88 01 00 00 48 89 58 E8 4C 8B E9 48 89 70 "
    "E0 48 8B F2 48 89 78 D8 49 8B F8 4C 8B 85 D8 00 00 00 4C 89 70 D0 4C 8B B5 C8 00 00 00 4C "
    "89 78 C8 4C 8B BD C0 00 00 00",
    0, "SkinPaletteBinder"};

// A: the record's part and binding, the mesh, the index-count test, the je.
inline constexpr Piece kSiteA = {
    "the draw list's empty-mesh skip (A)", 0x647341,
    "4C 8B 7F 18 48 8B 4F 10 48 89 4C 24 70 4D 8B 2F 4D 8B 67 08 41 F7 45 18 FF FF FF 00 0F 84",
    0x1C, "SkinnedDrawEmptyA"};
// A's binder call: r8 = rcx (binding), the moving byte, rdx = rsi, mesh r13, rcx = rbx (the
// context), part r15, then the call.
inline constexpr uint32_t kSiteACallAt = 0x8A;  // from the je
inline constexpr char kSiteACall[] =
    "4C 8B C1 44 88 74 24 30 48 8B D6 4C 89 6C 24 28 48 8B CB 4C 89 7C 24 20 E8";
inline constexpr uint32_t kSiteACallE8 = 0x18;

inline constexpr Piece kSiteB = {
    "the non-instanced draw's empty-mesh skip (B)", 0xAAFC74,
    "49 8B 7F 18 4D 8B 6F 10 48 89 7D 90 48 8B 07 48 8B 5F 08 48 89 5D 88 48 89 44 24 78 F7 40 "
    "18 FF FF FF 00 0F 84",
    0x23, "SkinnedDrawEmptyB"};
// B's binder call: r8 = r13 (binding), the moving byte, rdx = r14, mesh rbx (= rax above),
// rcx = rsi (the context), part rdi, then the call.
inline constexpr uint32_t kSiteBCallAt = 0xA3;
inline constexpr char kSiteBCall[] =
    "4D 8B C5 88 44 24 30 49 8B D6 48 89 5C 24 28 48 8B CE 48 89 7C 24 20 88 44 24 60 E8";
inline constexpr uint32_t kSiteBCallE8 = 0x1B;

// D: a third draw list (+0xAFC160): the record rdi, the part r12, the mesh rax, then the test
// and the je at +0xAFC2F2 to its next record (+0xAFC906). No binder call. D and E read
// matrices from the list itself (+0x600, +0x580), not from its camera as A and B do: they may
// be shadow lists whose camera word is the main camera, so they are never skipped, only watched
// by the probe (head_view.txt `probe`).
inline constexpr Piece kSiteD = {
    "the third draw list's empty-mesh skip (D)", 0xAFC2F2,
    "49 8B 84 24 B8 13 00 00 42 0F B7 3C E8 48 C1 E7 07 49 03 BC 24 B0 13 00 00 4C 8B 67 18 49 "
    "8B 04 24 48 89 44 24 70 F7 40 18 FF FF FF 00 0F 84",
    0x2D, "SkinnedDrawEmptyD"};
// E: a fourth draw list (+0xAFC9A0): the record r13, the mesh rdi, the test and the je at
// +0xAFCDE3 to its next record (+0xAFD722).
inline constexpr Piece kSiteE = {
    "the fourth draw list's empty-mesh skip (E)", 0xAFCDE3,
    "F7 47 18 FF FF FF 00 0F 84", 0x7, "SkinnedDrawEmptyE"};

// The instanced twins (2026-12-17, the bow on the back, BowView.h). A and B are each one of a pair:
// the renderer's byte +0x1F (its shader takes instances) sends the list to a twin instead, A to
// +0x646570 (at +0x646560) and B to +0xAAE7C0 (at +0xAAE7B0). A twin draws every record of one mesh
// at once, but walks them one by one with the same empty-mesh je inside: skipped there, a record
// only adds no instance (the count grows after the je, and a group of none is not drawn). Neither
// calls the palette binder, so no skinned part passes there: the head's never do, a weapon's rigid
// parts may. Optional: without them A and B work as before.
// AI: the record rcx ([list +0x13B0] + index * 0x80, so r8 is the list), the part r12, the mesh rax.
inline constexpr Piece kSiteAI = {
    "the instanced twin of A, its empty-mesh skip (AI)", 0x646945,
    "49 8B 80 B8 13 00 00 42 0F B7 0C F0 48 8B 45 E8 48 C1 E1 07 49 03 88 B0 13 00 00 F7 40 18 FF "
    "FF FF 00 4C 8B 61 18 0F 84",
    0x26, "InstancedDrawEmptyA"};
inline constexpr char kSiteAINext[] = "8B 55 C8 49 FF C6 4C 89 75 00";
// BI: the record rbx, the binding r13, the part r14, the mesh rax; the list in [rbp-0x20], which
// the function reloads from there (+0xAAEC26).
inline constexpr Piece kSiteBI = {
    "the instanced twin of B, its empty-mesh skip (BI)", 0xAAEDF8,
    "41 0F B7 1C D6 48 8B 45 78 48 C1 E3 07 49 03 DD F7 40 18 FF FF FF 00 4C 8B 6B 10 4C 8B 73 18 "
    "0F 84",
    0x1F, "InstancedDrawEmptyB"};
inline constexpr char kSiteBINext[] = "8B 5D 68 48 FF C2 4C 8B 75 58 4C 8B 6D E8";
inline constexpr uint32_t kSiteBIListBack = 0x1D2;  // from the je back to that reload
inline constexpr char kSiteBIList[] = "4C 8B 45 E0";
inline constexpr int32_t kSiteBIListAt = -0x20;  // from rbp

// Where each site's draw list is kept: the next-record path at the je's target reloads it from
// that slot (its bytes are checked, so the slot is the one the game itself trusts).
struct ListSlot {
    const char* next;   // the bytes at the je's target
    bool fromRbp;       // the slot is [rbp + offset], else [rsp + offset]
    int32_t offset;
};
inline constexpr ListSlot kListA = {"44 8B 6C 24 68 4C 8B 64 24 78", false, 0x78};
inline constexpr ListSlot kListB = {"48 8B 7D 80", true, -0x80};
inline constexpr ListSlot kListD = {"4C 8B 64 24 60 48 8B 4C 24 68", false, 0x60};
inline constexpr ListSlot kListE = {"4C 8B 6C 24 70 44 8B 64 24 68", false, 0x70};

// The je rel32's target.
inline uint32_t JeTarget(uint32_t rva, const uint8_t* je) {
    int32_t rel = 0;
    std::memcpy(&rel, je + 2, 4);
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + 6 + rel);
}

inline constexpr uint32_t kMainViewRva = 0x1EF09D0;  // by the signature MainView: the main camera
inline constexpr uint32_t kHeroRva = 0x34DBC30;      // by the signature LocalHero

// Fields (the note; the probe logs what it finds).
inline constexpr uint32_t kCameraKind = 0x660;  // 1 shadow, 2 main-like
inline constexpr uint32_t kRecordBinding = 0x10;
inline constexpr uint32_t kRecordPart = 0x18;
inline constexpr uint32_t kBindingOwner = 0x68;
inline constexpr uint32_t kBindingLink = 0x20;
inline constexpr uint32_t kHeroLinkA = 0x500;
inline constexpr uint32_t kHeroLinkB = 0x518;
inline constexpr uint32_t kHeroModel = 0x2E8;
inline constexpr uint32_t kMeshIndices = 0x18;  // & 0xFFFFFF
inline constexpr uint32_t kMeshKey = 0x50;
inline constexpr uint32_t kPartSkin = 0x16;     // int16: the palette group
inline constexpr uint64_t kZeroFlag = 0x40;     // ZF in RFLAGS

// --- Finding the code ----------------------------------------------------------------------

inline bool Matches(const uint8_t* bytes, const char* pattern) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p)) return false;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) return false;
    }
    return true;
}

inline size_t PatternSize(const char* pattern) {
    sigs::Pattern p;
    return sigs::Parse(pattern, p) ? p.bytes.size() : 0;
}

inline uint32_t CallTarget(uint32_t rva, const uint8_t* e8) {
    int32_t rel = 0;
    std::memcpy(&rel, e8 + 1, 4);
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + 5 + rel);
}

struct Found {
    uint32_t binder = 0, siteA = 0, siteB = 0, siteD = 0, siteE = 0;
    uint32_t mainView = 0, hero = 0;  // globals
    bool byBinderSig = false, byASig = false, byBSig = false, byDSig = false, byESig = false;
    bool aCallsBinder = false, bCallsBinder = false;
    // Each site's draw list slot, by the bytes of its next-record path.
    bool aList = false, bList = false, dList = false, eList = false;
    // The instanced twins, each with its next-record path (and BI's list) as expected, or 0.
    uint32_t siteAI = 0, siteBI = 0;
    bool byAISig = false, byBISig = false;
    // The skips can be hooked: both sites, each calling the binder with the context in the
    // register the hook reads and keeping its draw list where the hook reads it, and the two
    // globals. D and E are only watched by the probe (each with its list), never skipped.
    bool skips() const {
        return siteA && siteB && aCallsBinder && bCallsBinder && aList && bList && mainView &&
               hero;
    }
    bool observeD() const { return skips() && siteD && dList; }
    bool observeE() const { return skips() && siteE && eList; }
    bool twins() const { return skips() && siteAI && siteBI; }
    bool probe() const { return binder != 0; }
};

// `fetch(rva, size)`: the image's bytes or nullptr. `findSig(name)`: the rva a signature of
// core/Signatures.h resolves to (unique in .text), or 0. Each piece at its place, or by its
// signature and then its own bytes; each site's binder call checked by its bytes and target.
template <typename Fetch, typename FindSig>
Found Locate(Fetch&& fetch, FindSig&& findSig) {
    Found f;
    const auto check = [&](uint32_t at, const char* pattern) {
        const size_t n = PatternSize(pattern);
        return n && at && Matches(fetch(at, n), pattern);
    };
    const auto locate = [&](const Piece& p, bool* bySig) -> uint32_t {
        if (check(p.rva - p.checkAt, p.pattern)) return p.rva;
        const uint32_t at = findSig(p.sig);
        if (at > p.checkAt && check(at - p.checkAt, p.pattern)) {
            *bySig = true;
            return at;
        }
        return 0;
    };
    f.binder = locate(kBinder, &f.byBinderSig);
    f.siteA = locate(kSiteA, &f.byASig);
    f.siteB = locate(kSiteB, &f.byBSig);
    f.siteD = locate(kSiteD, &f.byDSig);
    f.siteE = locate(kSiteE, &f.byESig);
    // The je's target: the next-record path, reloading the list from its slot.
    const auto listAt = [&](uint32_t site, const ListSlot& slot) {
        const uint8_t* je = site ? fetch(site, 6) : nullptr;
        return je && je[0] == 0x0F && je[1] == 0x84 && check(JeTarget(site, je), slot.next);
    };
    f.aList = listAt(f.siteA, kListA);
    f.bList = listAt(f.siteB, kListB);
    f.dList = listAt(f.siteD, kListD);
    f.eList = listAt(f.siteE, kListE);
    f.siteAI = locate(kSiteAI, &f.byAISig);
    f.siteBI = locate(kSiteBI, &f.byBISig);
    const auto nextAt = [&](uint32_t site, const char* next) {
        const uint8_t* je = site ? fetch(site, 6) : nullptr;
        return je && je[0] == 0x0F && je[1] == 0x84 && check(JeTarget(site, je), next);
    };
    if (!nextAt(f.siteAI, kSiteAINext)) f.siteAI = 0;
    if (!nextAt(f.siteBI, kSiteBINext) || !check(f.siteBI - kSiteBIListBack, kSiteBIList)) f.siteBI = 0;
    const auto callsBinder = [&](uint32_t site, uint32_t callAt, const char* call, uint32_t e8) {
        if (!site || !f.binder || !check(site + callAt, call)) return false;
        const uint8_t* b = fetch(site + callAt + e8, 5);
        return b && b[0] == 0xE8 && CallTarget(site + callAt + e8, b) == f.binder;
    };
    f.aCallsBinder = callsBinder(f.siteA, kSiteACallAt, kSiteACall, kSiteACallE8);
    f.bCallsBinder = callsBinder(f.siteB, kSiteBCallAt, kSiteBCall, kSiteBCallE8);
    f.mainView = findSig("MainView");
    f.hero = findSig("LocalHero");
    return f;
}

// --- The parts -------------------------------------------------------------------------------

inline const char* PartName(Part p) {
    switch (p) {
        case Part::Face: return "face";
        case Part::Hair: return "hair";
        case Part::Mask: return "mask";
        case Part::Helmet: return "helmet";
        default: return "other";
    }
}

// The built-in table (HeadwearKeys.h, sorted).
inline Part BuiltInPart(uint64_t key) {
    const KeyPart* end = kKeys + sizeof(kKeys) / sizeof(kKeys[0]);
    const KeyPart* at =
        std::lower_bound(kKeys, end, key, [](const KeyPart& k, uint64_t v) { return k.key < v; });
    return at != end && at->key == key ? at->part : Part::None;
}

inline constexpr int kMostOwnKeys = 32;

// --- headwear.txt and the launcher's files -----------------------------------------------------
// The launcher's three settings are files of their own (each on when it is there):
// hide_hair.txt, hide_mask.txt, hide_helmet.txt. headwear.txt (optional, by hand) has words on
// any line: "hair", "mask", "helmet" (as the three files), "face" (his head's own mesh: face,
// scalp, eyes, teeth), "all" (every draw of his in the view: the quick check that the skip
// works and his shadow stays), "kind" (the main view is any camera of kind 2, not only the one
// at +0x1EF0D40), "off" (nothing hidden, the launcher's files too), and "key 0x<16 hex> hair"
// (or mask, helmet, face, other) for a key of the probe's that the built-in table does not
// have, or has as another part. headwear_probe.txt is the read-only probe.
struct OwnKey {
    uint64_t key = 0;
    Part part = Part::None;
};

struct Config {
    bool hair = false, mask = false, helmet = false, face = false, all = false;
    bool head = false;   // head_view.txt (or the word "head"): face, hair, mask and helmet
    bool kind = false;   // the main view by the camera's kind
    bool off = false;    // nothing hidden
    bool probe = false;  // headwear_probe.txt
    int ownKeys = 0;
    OwnKey own[kMostOwnKeys] = {};

    bool hidesAny() const { return !off && (hair || mask || helmet || face || all || head); }
    bool active() const { return hidesAny() || probe; }
    bool operator==(const Config& o) const {
        if (hair != o.hair || mask != o.mask || helmet != o.helmet || face != o.face ||
            all != o.all || head != o.head || kind != o.kind || off != o.off || probe != o.probe ||
            ownKeys != o.ownKeys) {
            return false;
        }
        for (int i = 0; i < ownKeys; ++i) {
            if (own[i].key != o.own[i].key || own[i].part != o.own[i].part) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline bool PartWord(const std::string& w, Part* out) {
    if (w == "face") *out = Part::Face;
    else if (w == "hair") *out = Part::Hair;
    else if (w == "mask") *out = Part::Mask;
    else if (w == "helmet" || w == "hat") *out = Part::Helmet;
    else if (w == "other" || w == "none") *out = Part::None;
    else return false;
    return true;
}

// headwear.txt's words. `understood` (optional) is false if a word was not.
inline Config Parse(const std::string& text, bool* understood = nullptr) {
    Config c;
    bool ok = true;
    std::vector<std::string> words;
    std::string word;
    const auto flush = [&] {
        if (!word.empty()) words.push_back(word);
        word.clear();
    };
    for (char ch : text.substr(0, 4096)) {
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_') {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        } else {
            flush();
        }
    }
    flush();
    const int n = static_cast<int>(words.size());
    for (int i = 0; i < n; ++i) {
        const std::string& w = words[i];
        Part p = Part::None;
        if (w == "key" && i + 2 < n) {
            const std::string& hex = words[i + 1];
            const std::string digits = hex.rfind("0x", 0) == 0 ? hex.substr(2) : hex;
            char* end = nullptr;
            const unsigned long long key =
                digits.empty() || digits.size() > 16 ? 0 : std::strtoull(digits.c_str(), &end, 16);
            if (key && end && *end == '\0' && PartWord(words[i + 2], &p)) {
                if (c.ownKeys < kMostOwnKeys) c.own[c.ownKeys++] = {key, p};
            } else {
                ok = false;
            }
            i += 2;
        } else if (w == "hair") {
            c.hair = true;
        } else if (w == "mask") {
            c.mask = true;
        } else if (w == "helmet" || w == "hat") {
            c.helmet = true;
        } else if (w == "face") {
            c.face = true;
        } else if (w == "head") {
            c.head = true;
        } else if (w == "all") {
            c.all = true;
        } else if (w == "kind") {
            c.kind = true;
        } else if (w == "off") {
            c.off = true;
        } else if (w == "probe") {
            c.probe = true;
        } else {
            ok = false;
        }
    }
    if (understood) *understood = ok;
    return c;
}

// The part of a key: the player's own keys first, then the built-in table.
inline Part PartOf(const Config& c, uint64_t key) {
    for (int i = 0; i < c.ownKeys; ++i) {
        if (c.own[i].key == key) return c.own[i].part;
    }
    return BuiltInPart(key);
}

inline bool Hides(const Config& c, Part p) {
    if (c.off) return false;
    if (c.head && p != Part::None) return true;
    switch (p) {
        case Part::Face: return c.face;
        case Part::Hair: return c.hair;
        case Part::Mask: return c.mask;
        case Part::Helmet: return c.helmet;
        default: return false;
    }
}

// --- One draw --------------------------------------------------------------------------------

// How a draw is Jin's (bits): his binding's owner is him, or his model, or its link is one of
// his two palette links.
enum JinMatch : uint8_t {
    kOwnerHero = 1,
    kOwnerModel = 2,
    kLinkA = 4,
    kLinkB = 8,
};

inline uint8_t MatchJin(uint64_t owner, uint64_t link, uint64_t hero, uint64_t heroModel) {
    if (!hero) return 0;
    uint8_t m = 0;
    if (owner == hero) m |= kOwnerHero;
    if (heroModel && owner == heroModel) m |= kOwnerModel;
    if (link && link == hero + kHeroLinkA) m |= kLinkA;
    if (link && link == hero + kHeroLinkB) m |= kLinkB;
    return m;
}

enum class Pass : uint8_t { Main, Shadow, Other };

inline const char* PassName(Pass p) {
    return p == Pass::Main ? "main" : p == Pass::Shadow ? "shadow" : "other";
}

// The pass a draw is in, by its draw list's camera: the main view's camera (or, with `kind`,
// any camera of kind 2), the shadow camera (kind 1), or another.
inline Pass PassOf(uint64_t camera, uint64_t mainCamera, int32_t cameraKind, bool byKind) {
    if (!camera) return Pass::Other;
    if (byKind ? cameraKind == 2 : (mainCamera && camera == mainCamera)) return Pass::Main;
    if (cameraKind == 1) return Pass::Shadow;
    return Pass::Other;
}

struct Draw {
    uint8_t jin = 0;           // MatchJin
    Pass pass = Pass::Other;
    bool firstPerson = false;  // the player sees through his eyes now
    Part part = Part::None;
    bool nearHead = true;         // the eye is near his head (head_view.txt's radius)
};

// Skipped: his, in the main view, in first person, and a part the player hides (or "all"),
// while the eye is near his head.
inline bool Skip(const Config& c, const Draw& d) {
    if (c.off || !d.jin || d.pass != Pass::Main || !d.firstPerson) return false;
    return c.all || (d.nearHead && Hides(c, d.part));
}

// --- head_view.txt: his whole head out of the view only (2026-12-09) ------------------------
// The owner (2026-12-09): with show_head.txt his face, eyes and hair were in his own view again;
// the view-only hide is the system, the old joint collapse (CameraProbe CollapseHead, which
// takes the head out of his shadow too) only the fail-safe. On without the file. Words, any
// order, '#' to the end of a line:
//   on            (the default) his face, eyes, hair, mask and helmet left out of the main view
//   off           not hidden by the view (show_head.txt then decides, as before)
//   probe         the headwear probe's lines (headwear_probe.txt's): which draws are his, by
//                 camera and site, and what was skipped
//   radius <cm>   only while the eye is within this of his skull (10 to 300; 0: always;
//                 default 45): a view that has left his body (room scale) sees his head again
//   follow on|off (2026-12-09, on by default) his head (skull, face, hair, mask, helmet) turns
//                 with the headset, so his shadow's head nods and turns with the player's
//                 (HeadFollow.h, CameraProbe FollowHead); only while `on`
//   neck_limit <deg>  how far the head may turn from the game's own head (5 to 90; default 60)
//   bow on|off    (2026-12-17, on by default) the bow on the back is left out of the view with the
//                 head, until a hand takes it (BowView.h); its shadow keeps it. Only while `on`
//   bodies, body_margin, body_hide, body_push_most, body_pair_push  other people's bodies against the view
//                 (BodyView.h, 2026-12-10), each with its value; read there, skipped here
//   move_follow, move_follow_turn, move_follow_fade, move_follow_head, move_follow_back, move_back_cm, move_up_cm,
//                 move_tilt_deg  the view follows his turn in the game's
//                 kill moves (MoveFollow.h, 2026-12-15), each with its value; read there, skipped here
inline constexpr float kDefaultRadiusCm = 52.0f;  // was 45; owner 2026-12-09: the crest showed at some angles, +15%
inline constexpr float kDefaultNeckLimitDeg = 60.0f;
inline constexpr float kMinNeckLimitDeg = 5.0f;
inline constexpr float kMaxNeckLimitDeg = 90.0f;
inline constexpr float kMinRadiusCm = 10.0f;
inline constexpr float kMaxRadiusCm = 300.0f;
// The view hide counts as working while a main-view draw of his head was seen this recently.
inline constexpr uint64_t kHeadSeenMs = 1000;

struct HeadView {
    bool on = true;
    bool probe = false;
    float radiusCm = kDefaultRadiusCm;  // 0: no distance limit
    bool follow = true;                 // the head turns with the headset
    float neckLimitDeg = kDefaultNeckLimitDeg;
    bool bow = true;                    // the bow on the back goes with the head (BowView.h)
    int unknown = 0;                    // words not understood, for the log
    bool operator==(const HeadView& o) const {
        return on == o.on && probe == o.probe && radiusCm == o.radiusCm && follow == o.follow &&
               bow == o.bow && neckLimitDeg == o.neckLimitDeg && unknown == o.unknown;
    }
    bool operator!=(const HeadView& o) const { return !(*this == o); }
};

inline HeadView ParseHeadView(const std::string& text) {
    HeadView h;
    std::vector<std::string> words;
    std::string word;
    bool comment = false;
    const auto flush = [&] {
        if (!word.empty()) words.push_back(word);
        word.clear();
    };
    for (char ch : text.substr(0, 4096)) {
        if (ch == '\n' || ch == '\r') {
            comment = false;
            flush();
        } else if (comment) {
        } else if (ch == '#') {
            comment = true;
            flush();
        } else if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.' ||
                   ch == '-') {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        } else {
            flush();
        }
    }
    flush();
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (w == "on") {
            h.on = true;
        } else if (w == "off") {
            h.on = false;
        } else if (w == "probe") {
            h.probe = true;
        } else if (w == "bodies" || w == "body_margin" || w == "body_hide" ||
                   w == "body_push_most" || w == "body_pair_push") {
            ++i;  // other people's bodies against the view (BodyView.h Parse): its own words
        } else if (w == "move_follow" || w == "move_follow_turn" || w == "move_follow_fade" ||
                   w == "move_follow_head" || w == "move_follow_back" || w == "move_back_cm" ||
                   w == "move_up_cm" || w == "move_tilt_deg") {
            ++i;  // the view follows his turn in a kill move (MoveFollow.h Parse): its own words
        } else if (w == "radius" && i + 1 < words.size()) {
            char* end = nullptr;
            const float cm = std::strtof(words[i + 1].c_str(), &end);
            if (end && *end == '\0' && (cm == 0.0f || (cm >= kMinRadiusCm && cm <= kMaxRadiusCm))) {
                h.radiusCm = cm;
            } else {
                ++h.unknown;
            }
            ++i;
        } else if (w == "follow" && i + 1 < words.size() &&
                   (words[i + 1] == "on" || words[i + 1] == "off")) {
            h.follow = words[i + 1] == "on";
            ++i;
        } else if (w == "follow") {
            ++h.unknown;  // without on or off: the default kept
        } else if (w == "bow" && i + 1 < words.size() &&
                   (words[i + 1] == "on" || words[i + 1] == "off")) {
            h.bow = words[i + 1] == "on";
            ++i;
        } else if (w == "bow") {
            ++h.unknown;  // without on or off: the default kept
        } else if (w == "neck_limit" && i + 1 < words.size()) {
            char* end = nullptr;
            const float deg = std::strtof(words[i + 1].c_str(), &end);
            if (end && *end == '\0' && deg >= kMinNeckLimitDeg && deg <= kMaxNeckLimitDeg) {
                h.neckLimitDeg = deg;
            } else {
                ++h.unknown;
            }
            ++i;
        } else {
            ++h.unknown;
        }
    }
    return h;
}

// Near enough for the hide: no limit, or the distance unknown (never shows his head by
// mistake), or within the radius.
inline bool NearHead(const HeadView& h, float eyeToHeadCm) {
    return h.radiusCm <= 0.0f || !(eyeToHeadCm >= 0.0f) || eyeToHeadCm <= h.radiusCm;
}

// The eye to his skull, both in the game's world units, which are cm (until 2026-12-11 taken as
// metres and multiplied by 100). Over 10 m, or not a number: a misread, -1 (unknown, hidden).
inline float EyeToSkullCm(const float skull[3], const float eye[3]) {
    const float dx = skull[0] - eye[0], dy = skull[1] - eye[1], dz = skull[2] - eye[2];
    const float cm = std::sqrt(dx * dx + dy * dy + dz * dz);
    return std::isfinite(cm) && cm <= 1000.0f ? cm : -1.0f;
}

// Where the eye is through his eyes (2026-12-11, the New Game intro): the radius is for a
// player who walks away from him in room scale (on foot), so only there does it apply. In the
// saddle the player cannot walk off the horse, and in a cutscene from his eyes the mod itself
// puts the eye at his head (CutscenePov: his head joint, 8 cm up, a lean of 35 cm at most). The
// intro showed his helmet and face through his eyes because the distance was read 100 times
// too large (CameraProbe NoteEyeToSkull, fixed the same day); this keeps a misread from ever
// showing his head where the eye can only be his.
enum class EyeAt : uint8_t {
    OnFoot,    // play on foot (or not known): the radius applies
    Saddle,    // play, riding: always his head
    Cutscene,  // a cutscene from his eyes: always his head
};

inline const char* EyeAtName(EyeAt at) {
    switch (at) {
        case EyeAt::Saddle: return "in the saddle";
        case EyeAt::Cutscene: return "a cutscene from his eyes";
        default: return "on foot";
    }
}

inline bool RadiusApplies(EyeAt at) {
    return at == EyeAt::OnFoot;
}

// NearHead where the eye is: outside on-foot play the eye is his, at any distance read.
inline bool NearHead(const HeadView& h, float eyeToHeadCm, EyeAt at) {
    return !RadiusApplies(at) || NearHead(h, eyeToHeadCm);
}

enum class HeadViewState : uint8_t {
    Off,        // head_view.txt off: show_head.txt decides, as before
    NotHooked,  // the game's places not all found or not hooked: the old collapse (fail-safe)
    Waiting,    // on, hooked, no main-view draw of his head yet: the old collapse until one
    Working,    // his head's main-view draws are found and left out: no collapse
    Lost,       // through his eyes for a while with none found: the old collapse (fail-safe)
};

inline const char* HeadViewStateName(HeadViewState s) {
    switch (s) {
        case HeadViewState::Off: return "off";
        case HeadViewState::NotHooked: return "NOT hooked";
        case HeadViewState::Waiting: return "waiting";
        case HeadViewState::Working: return "working";
        default: return "LOST";
    }
}

// `lastSeen`: the tick of the last main-view draw of his head seen in first person (0: none);
// `firstPersonSince`: the tick the player last started seeing through his eyes (0: not now).
inline HeadViewState HeadViewStateOf(const HeadView& h, bool hooked, uint64_t now,
                                     uint64_t lastSeen, uint64_t firstPersonSince) {
    if (!h.on) return HeadViewState::Off;
    if (!hooked) return HeadViewState::NotHooked;
    if (lastSeen && now >= lastSeen && now - lastSeen <= kHeadSeenMs) return HeadViewState::Working;
    if (firstPersonSince && now >= firstPersonSince && now - firstPersonSince > kHeadSeenMs) {
        return HeadViewState::Lost;
    }
    return HeadViewState::Waiting;
}

// The old head-joint collapse (scaled onto the neck in the one pose every pass reads: his shadow
// loses the head) runs only when show_head.txt is not there and the view hide is not working.
// Waiting (the first moments through his eyes) keeps the collapse only until the view hide has
// worked once this run (`seenBefore`): the collapsed head's draws are still drawn and found, so
// the first one turns it off, and after that a new look through his eyes starts without it.
inline bool CollapseHead(bool showHead, HeadViewState s, bool seenBefore) {
    if (showHead || s == HeadViewState::Working) return false;
    return !(s == HeadViewState::Waiting && seenBefore);
}

// --- The probe's table -------------------------------------------------------------------------

inline constexpr int kMostProbeKeys = 256;

struct KeyStats {
    uint64_t key = 0;
    uint32_t indices = 0;
    int16_t skin = 0;
    Part part = Part::None;
    bool builtIn = false;
    uint8_t jin = 0;  // MatchJin bits seen
    uint32_t draws[3] = {};  // by Pass
    uint32_t skipped = 0;
    uint32_t binder = 0, moving = 0, preSkinned = 0;  // the binder's calls (the probe's hook)
    bool logged = false;
};

struct ProbeTable {
    KeyStats keys[kMostProbeKeys];
    int count = 0;
    uint32_t dropped = 0;  // keys past the table

    // The key's row, made if new (nullptr when full).
    KeyStats* Row(uint64_t key) {
        for (int i = 0; i < count; ++i) {
            if (keys[i].key == key) return &keys[i];
        }
        if (count >= kMostProbeKeys) {
            ++dropped;
            return nullptr;
        }
        KeyStats& k = keys[count++];
        k = KeyStats{};
        k.key = key;
        return &k;
    }
};

// One line for a key: "0x... hair (built-in) indices 22800 skin 3 jin owner+link main 120
// shadow 240 other 0 skipped 0 binder 360 (moving 360, pre-skinned 0)".
inline void DescribeKey(const KeyStats& k, char* out, size_t size) {
    std::snprintf(out, size,
                  "key 0x%016llX %s (%s) indices %u skin %d jin%s%s%s%s: main %u, shadow %u, "
                  "other %u; skipped %u; binder %u (moving %u, pre-skinned %u)",
                  static_cast<unsigned long long>(k.key), PartName(k.part),
                  k.builtIn ? "built-in" : k.part == Part::None ? "not in the table" : "headwear.txt",
                  k.indices, k.skin, k.jin & kOwnerHero ? " owner" : "",
                  k.jin & kOwnerModel ? " model" : "", k.jin & kLinkA ? " link500" : "",
                  k.jin & kLinkB ? " link518" : "", k.draws[0], k.draws[1], k.draws[2], k.skipped,
                  k.binder, k.moving, k.preSkinned);
}

inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.hidesAny()) {
        std::snprintf(out, size, "nothing hidden from the view%s%s",
                      c.off ? " (off)" : "", c.probe ? "; the probe on" : "");
        return;
    }
    std::snprintf(out, size, "hidden from the view only (his shadow keeps them):%s%s%s%s%s%s; "
                  "the main view %s; %d own keys%s",
                  c.all ? " all of him" : "", c.head ? " his head (head_view.txt)" : "",
                  c.face ? " face" : "", c.hair ? " hair" : "",
                  c.mask ? " mask" : "", c.helmet ? " helmet" : "",
                  c.kind ? "by the camera's kind" : "by its camera", c.ownKeys,
                  c.probe ? "; the probe on" : "");
}

}  // namespace tsv::headwear
