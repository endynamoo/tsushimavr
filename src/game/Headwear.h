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
//   The render context's +0x2A60 is the view being drawn (a camera: +0x70D read through it at
//     +0x60E606); +0x1EF0D40 holds the main view's camera (its +0x550 read at +0x661BB7);
//     a camera's +0x660 is 1 for the orthographic shadow camera (written at +0x63FB55 and
//     +0x64855A) and 2 for main-like ones (+0x62C8FF).
//   Jin's draws (the note): binding +0x68 is the owner, binding +0x20 is hero +0x500 or
//     +0x518. Jin is [+0x34DBC30] (LocalHero). The part's 64-bit key is at mesh +0x50.
//
// [asset] The keys: every submesh of hero_*.xmesh has a 64-bit key in the file's header
//   (tools/headwear_keys.py, HeadwearKeys.h): hero_head 30 (face), hair 153, masks 526,
//   helmets, hats, headbands and crests 770.
//
// Not known yet (headwear_probe.txt answers it): whether mesh +0x50 is that key; whether
//   binding +0x68 / +0x20 match Jin as the note says; how many of his draws each pass makes.

#include <algorithm>
#include <cctype>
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

inline constexpr uint32_t kMainViewRva = 0x1EF0D40;  // by the signature RenderMainView
inline constexpr uint32_t kHeroRva = 0x34DBC30;      // by the signature LocalHero

// Fields (the note; the probe logs what it finds).
inline constexpr uint32_t kContextView = 0x2A60;
inline constexpr uint32_t kCameraKind = 0x660;  // 1 shadow, 2 main-like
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
    uint32_t binder = 0, siteA = 0, siteB = 0;
    uint32_t mainView = 0, hero = 0;  // globals
    bool byBinderSig = false, byASig = false, byBSig = false;
    bool aCallsBinder = false, bCallsBinder = false;
    // The skips can be hooked: both sites, each calling the binder with the context in the
    // register the hook reads, and the two globals.
    bool skips() const { return siteA && siteB && aCallsBinder && bCallsBinder && mainView && hero; }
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
    const auto callsBinder = [&](uint32_t site, uint32_t callAt, const char* call, uint32_t e8) {
        if (!site || !f.binder || !check(site + callAt, call)) return false;
        const uint8_t* b = fetch(site + callAt + e8, 5);
        return b && b[0] == 0xE8 && CallTarget(site + callAt + e8, b) == f.binder;
    };
    f.aCallsBinder = callsBinder(f.siteA, kSiteACallAt, kSiteACall, kSiteACallE8);
    f.bCallsBinder = callsBinder(f.siteB, kSiteBCallAt, kSiteBCall, kSiteBCallE8);
    f.mainView = findSig("RenderMainView");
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
    bool kind = false;   // the main view by the camera's kind
    bool off = false;    // nothing hidden
    bool probe = false;  // headwear_probe.txt
    int ownKeys = 0;
    OwnKey own[kMostOwnKeys] = {};

    bool hidesAny() const { return !off && (hair || mask || helmet || face || all); }
    bool active() const { return hidesAny() || probe; }
    bool operator==(const Config& o) const {
        if (hair != o.hair || mask != o.mask || helmet != o.helmet || face != o.face ||
            all != o.all || kind != o.kind || off != o.off || probe != o.probe ||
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

// The pass a draw is in: the main view's camera (or, with `kind`, any camera of kind 2), the
// shadow camera (kind 1), or another.
inline Pass PassOf(uint64_t view, uint64_t mainView, int32_t cameraKind, bool byKind) {
    if (!view) return Pass::Other;
    if (byKind ? cameraKind == 2 : (mainView && view == mainView)) return Pass::Main;
    if (cameraKind == 1) return Pass::Shadow;
    return Pass::Other;
}

struct Draw {
    uint8_t jin = 0;           // MatchJin
    Pass pass = Pass::Other;
    bool firstPerson = false;  // the player sees through his eyes now
    Part part = Part::None;
};

// Skipped: his, in the main view, in first person, and a part the player hides (or "all").
inline bool Skip(const Config& c, const Draw& d) {
    if (c.off || !d.jin || d.pass != Pass::Main || !d.firstPerson) return false;
    return c.all || Hides(c, d.part);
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
    std::snprintf(out, size, "hidden from the view only (his shadow keeps them):%s%s%s%s%s; the "
                  "main view %s; %d own keys%s",
                  c.all ? " all of him" : "", c.face ? " face" : "", c.hair ? " hair" : "",
                  c.mask ? " mask" : "", c.helmet ? " helmet" : "",
                  c.kind ? "by the camera's kind" : "by its camera", c.ownKeys,
                  c.probe ? "; the probe on" : "");
}

}  // namespace tsv::headwear
