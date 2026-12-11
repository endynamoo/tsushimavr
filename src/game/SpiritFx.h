#pragma once

// The Legends spawn-in's VISUAL for the vengeful spirit (docs/SPIRIT-RESPAWN.md section 8; the
// owner, 2026-12-11: "Research Legends player spawn in effect and replace it with the WIP spirit
// smoke"). The pure part: the hero script's effect members wanted, the search of a script class's
// member rows, what a member's flags say, and the resident-effect table's bookkeeping. No game or
// Windows code (tests/spirit_selftest.cpp); SpiritFxGame.cpp reads the game.
//
// What is known [data, static; section 8]:
// - `fx_legends_player_spawn_in` (and every other `fx_legends_*` name the smoke tried) is an AUDIO
//   cue: init_sound.sprig and common_sound.sprig list it; no package holds a resource of that name.
// - Jin's own package (hero.xpps, loaded in single player) holds the Legends spawn-in's script: the
//   sound by that name, then a call on the hero's member `fxp_spawn`. The hero script's class has
//   12 effect members, `fxp_spawn`, `fxp_spawn_out`, `fxp_wounded`, `fxp_chr_teleport` among them.
// - The game's member search (+0x843B40(class, id, kind)): the class's rows at [class+0x18]
//   (0x18 bytes: the id's 64-bit hash, the offset at +8, flags at +0xC), their count at
//   [class+0x20]; a context's class at [ctx+0x20], its parent context at [ctx+0x18], its data at
//   [ctx+0x78] (the member is [ctx+0x78] + offset; +0x8441B0 walks the parents).

#include <cstdint>
#include <cstring>

#include "game/EffectCatalogue.h"  // NameHash

namespace tsv::spirit::fx {

// The hero script's effect members (names matched against the hashes in hero.xpps's member table;
// 9 letters or more, matched in a set of 17 targets: a chance match is negligible).
struct HeroFx {
    const char* name;
    const char* what;
};
inline constexpr HeroFx kHeroFx[] = {
    {"fxp_spawn", "the Legends spawn-in (the hero script's call right after the spawn-in sound)"},
    {"fxp_spawn_out", "the Legends spawn-out"},
    {"fxp_chr_teleport", "the hero's teleport"},
    {"fxp_wounded", "the hero wounded"},
};
inline constexpr int kHeroFxCount = static_cast<int>(sizeof(kHeroFx) / sizeof(kHeroFx[0]));
inline constexpr int kSpawnIn = 0;  // kHeroFx's spawn-in

inline uint64_t HeroFxKey(int i) { return i >= 0 && i < kHeroFxCount ? fxcat::NameHash(kHeroFx[i].name) : 0; }

// --- A class's member rows (+0x843B40) -----------------------------------------------------------
inline constexpr uintptr_t kCtxParent = 0x18;  // the parent context
inline constexpr uintptr_t kCtxClass = 0x20;   // the class
inline constexpr uintptr_t kCtxData = 0x78;    // the members' storage
inline constexpr uintptr_t kClassRows = 0x18;  // the rows
inline constexpr uintptr_t kClassCount = 0x20; // their count (int32)
inline constexpr size_t kRowSize = 0x18;
inline constexpr int32_t kMostRows = 8192;     // a class with more is not believed
inline constexpr int kMostParents = 6;         // the context chain walked at most this far

struct Row {
    uint64_t id = 0;
    int32_t offset = 0;
    int32_t flags = 0;
};

inline Row RowAt(const uint8_t* rows, int i) {
    Row r;
    std::memcpy(&r.id, rows + i * kRowSize, 8);
    std::memcpy(&r.offset, rows + i * kRowSize + 8, 4);
    std::memcpy(&r.flags, rows + i * kRowSize + 0xC, 4);
    return r;
}

// The row of `id` among `count` rows (as +0x843B40: the first match), or -1.
inline int FindRow(const uint8_t* rows, int count, uint64_t id) {
    if (!rows || count <= 0) return -1;
    for (int i = 0; i < count; ++i) {
        uint64_t h = 0;
        std::memcpy(&h, rows + i * kRowSize, 8);
        if (h == id) return i;
    }
    return -1;
}

inline bool CountBelievable(int32_t count) { return count > 0 && count <= kMostRows; }

// What +0x843B40 makes of a row's flags (the kind it compares with its third argument): -1 for
// none (flags -1), else the kind byte; 0 when the table is not decoded here (the low kinds).
inline int KindOfFlags(int32_t flags) {
    if (flags == -1) return -1;
    if (flags & 0x8000) return 0x19;
    const int sel = (flags >> 12) & 3;
    const int low = flags & 0xFFF;
    if (sel == 1) return 0x12;
    if (sel == 2) return 0x1A;  // an object (counted)
    if (sel == 3) {
        if (low == 0) return 7;
        if (low == 1) return 8;  // `sub edx, r8d` with r8d 1
        if (low == 2) return 9;
        return -1;
    }
    return 0;  // the jump table (low 0..0x18): not decoded
}

inline const char* KindName(int kind) {
    switch (kind) {
        case 0x1A: return "an object";
        case 0x19: return "kind 0x19";
        case 0x12: return "kind 0x12";
        case -1: return "none";
        case 0: return "a plain value";
        default: return "a small kind";
    }
}

// --- A member's value ------------------------------------------------------------------------------
inline constexpr int32_t kPsysKind = fxcat::kPsysKind;  // 0x3C8
inline constexpr int32_t kNodeKind = 0x2D1;             // the scene node (+0x585B30, 0x590 bytes)

enum class Value : uint8_t { Empty, Psys, Node, OtherKind, Hash, Unread };

inline const char* ValueName(Value v) {
    switch (v) {
        case Value::Empty: return "empty (0)";
        case Value::Psys: return "a particle system (kind 0x3C8)";
        case Value::Node: return "a scene node (kind 0x2D1, a prefab), not a psys";
        case Value::OtherKind: return "an object of another kind";
        case Value::Hash: return "not a pointer (a name hash?)";
        case Value::Unread: return "not readable";
    }
    return "?";
}

inline bool LooksLikePointer(uint64_t v) { return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && (v & 7) == 0; }

// `word`: the member's first 8 bytes; `kindRead`/`kind`: the pointed object's +0x10 when it is one.
inline Value Classify(uint64_t word, bool kindRead, int32_t kind) {
    if (word == 0) return Value::Empty;
    if (!LooksLikePointer(word)) return Value::Hash;
    if (!kindRead) return Value::Unread;
    if (kind == kPsysKind) return Value::Psys;
    if (kind == kNodeKind) return Value::Node;
    return Value::OtherKind;
}

// --- The resident-effect table (the owner, 2026-12-11: "the proper algorithm and data structure")
// One row per wanted effect: where it was found, what it is, and how often it was looked for in this
// world. Jin's object is made again at every load and respawn, so a row found on an older Jin is
// looked for again (the context is never kept across Jins). Nothing of the game's is counted here:
// the member is the hero script's own (the script holds it); only a psys we START is counted, and
// given back (Chi-Homura's PsysLetGo), as TRIGGER_PSYS does.
enum class State : uint8_t { Unknown, Found, Missing };

inline const char* StateName(State s) {
    switch (s) {
        case State::Unknown: return "not looked for";
        case State::Found: return "found";
        case State::Missing: return "missing";
    }
    return "?";
}

struct Resident {
    State state = State::Unknown;
    uint64_t jin = 0;        // the Jin it was looked for on
    uint64_t ctx = 0;        // the script context that holds it (that Jin's)
    uint64_t at = 0;         // the member's address
    Value value = Value::Unread;
    int32_t kind = 0;        // the value's kind (+0x10) when an object
    int tries = 0;           // looks on this Jin
    int worlds = 0;          // Jins seen (loads and respawns)
};

inline constexpr int kMostTriesPerJin = 3;  // then Missing until the next Jin

// A new Jin (a load, a respawn): every row looked for again.
inline void NewJin(Resident* rows, int n, uint64_t jin) {
    for (int i = 0; i < n; ++i) {
        if (rows[i].jin == jin) continue;
        const int worlds = rows[i].worlds + 1;
        rows[i] = Resident{};
        rows[i].jin = jin;
        rows[i].worlds = worlds;
    }
}

// Whether to look again now.
inline bool ShouldLook(const Resident& r, uint64_t jin) {
    if (r.jin != jin) return true;
    if (r.state == State::Found) return false;
    return r.tries < kMostTriesPerJin;
}

// --- Stage 2: the memory scan (2026-12-11, after the first headset log) ---------------------------
// The log of 2026-12-11 11:07-11:09, every respawn: "the hero script's context NOT found on Jin ...
// the hero class never seen; the event post hooked, 0 hero context(s) seen there". So in single
// player no context of the hero script is reachable from Jin, and the game never posts to one. Three
// cases are left, and a read-only scan of the game's memory (a background thread, once a session,
// rescanned when what it found went stale) tells them apart in one respawn:
//   A. a context exists but nothing near Jin points at it: the scan finds the class, then the
//      context, and the member's value is played (as stage 1 would have);
//   B. the class is loaded (its member rows are in memory) but no context of it exists in single
//      player: the value must be made (the next stage: instance the script or load its resource);
//   C. the hash is only in the package's own (file form) table, or nowhere: the script is not even
//      linked in single player; the resource must be found from the package's data.
// Pass 1 finds every word equal to one of the hero's 12 `fxp_` member hashes (hero.xpps's table,
// file +0xBB880..+0xBB9E0, type 0x5C, members 0x144..0x14F) and says what each hit looks like
// (ShapeOf). Pass 2 finds the class whose rows hold a member-row hit ([class+0x18] = the rows'
// start, [class+0x20] = their count, RowIndexOf). Pass 3 finds the contexts of that class
// ([ctx+0x20] = the class). A {name, holder} row (the prefab tables' shape, Chi-Homura's search)
// whose holder holds a psys is playable at once.
inline constexpr uint64_t kHeroFxHashes[] = {
    0x0F8227C061954A06ull,  // fxp_spawn
    0x52376DC6FD3AA59Dull,  // fxp_spawn_out
    0xF96204CB1CFD5537ull,  // fxp_wounded
    0xBB242F27324826BDull, 0x5D83DC434C416A81ull, 0x5B53F8ACCC37048Aull, 0xABCF0E6F4BA7DF9Bull,
    0xE6D7412D9DCB70F4ull,  // fxp_chr_teleport
    0x9E7658FB448D534Eull, 0x55EDC1C73C49A385ull, 0x4548C8E49786EAD9ull, 0x55B7422FEDB0B148ull,
};
inline constexpr int kHeroFxHashCount = static_cast<int>(sizeof(kHeroFxHashes) / sizeof(kHeroFxHashes[0]));

// The index of `v` among the 12 hashes, or -1.
inline int HeroFxHashIndex(uint64_t v) {
    for (int i = 0; i < kHeroFxHashCount; ++i) {
        if (kHeroFxHashes[i] == v) return i;
    }
    return -1;
}

// A hash's name for the log ("fxp member 3" for the eight not named yet).
inline const char* HeroFxHashName(int i) {
    switch (i) {
        case 0: return "fxp_spawn";
        case 1: return "fxp_spawn_out";
        case 2: return "fxp_wounded";
        case 7: return "fxp_chr_teleport";
        default: return "an fxp member (not named yet)";
    }
}

// What a hit looks like by the word after it.
enum class Shape : uint8_t {
    MemberRow,  // a runtime class row: {hash, int32 offset, int32 flags} (+0x843B40's)
    FileRow,    // the package's own table: {hash, u16 type 0x5C, u16 index, u16 index + 1, u16 group}
    NamedRow,   // {hash, pointer}: a prefab table's row (the holder), or a name beside its object
    Other,      // a script's immediate, a hash table's key...
};

inline const char* ShapeName(Shape s) {
    switch (s) {
        case Shape::MemberRow: return "a script class's member row";
        case Shape::FileRow: return "the package's own member table (file form)";
        case Shape::NamedRow: return "a {name, pointer} row";
        case Shape::Other: return "another use (a script's immediate?)";
    }
    return "?";
}

inline constexpr uint32_t kMostMemberOffset = 0x100000;  // a member's offset past this is not believed

inline Shape ShapeOf(uint64_t next) {
    const uint16_t type = static_cast<uint16_t>(next);
    const uint16_t lo = static_cast<uint16_t>(next >> 16);
    const uint16_t hi = static_cast<uint16_t>(next >> 32);
    if (type == 0x5C && hi == static_cast<uint16_t>(lo + 1)) return Shape::FileRow;
    // A member row first: {offset 0x48, flags 0x2000} is also a believable pointer (0x200000000048);
    // a real pointer's low half is below kMostMemberOffset about once in 4096, and the scan tries
    // such a row as a {name, pointer} row too (SpiritFxGame.cpp).
    const uint32_t offset = static_cast<uint32_t>(next);
    const int32_t flags = static_cast<int32_t>(next >> 32);
    if (offset < kMostMemberOffset && (flags == -1 || (flags >= 0 && flags < 0x10000))) return Shape::MemberRow;
    if (LooksLikePointer(next)) return Shape::NamedRow;
    return Shape::Other;
}

// Pass 2: `word` is a class's rows pointer whose rows hold the member row at `hit` when `hit` is
// `word` + i * 0x18 for some i below the class's count. i, or -1.
inline constexpr int kMostRowsBack = 2048;  // a member's row index searched up to this
inline int RowIndexOf(uint64_t word, uint64_t hit) {
    if (word > hit || !LooksLikePointer(word)) return -1;
    const uint64_t d = hit - word;
    if (d % kRowSize != 0) return -1;
    const uint64_t i = d / kRowSize;
    return i < static_cast<uint64_t>(kMostRowsBack) ? static_cast<int>(i) : -1;
}

// Whether `count` read at [class+0x20] makes `index` one of the class's rows.
inline bool ClassCountFits(int32_t count, int index) { return CountBelievable(count) && index >= 0 && index < count; }

// What the scan's three passes found, and which case (A, B, C above) that is.
inline constexpr int kMostScanHits = 48;
inline constexpr int kMostScanClasses = 4;
inline constexpr int kMostScanContexts = 16;
struct ScanHit {
    uint64_t at = 0;
    uint64_t next = 0;
    int hash = -1;  // index in kHeroFxHashes
    Shape shape = Shape::Other;
    bool mapped = false;  // a mapped view (a file), not the heap
};
struct ScanClass {
    uint64_t cls = 0;
    int row = -1;   // fxp_spawn's row
    int32_t count = 0;
};
struct ScanFound {
    ScanHit hits[kMostScanHits];
    int hitCount = 0;      // kept
    int hitsSeen = 0;      // all
    int shapes[4] = {};    // by Shape, every hash
    int spawnShapes[4] = {};  // by Shape, fxp_spawn only
    ScanClass classes[kMostScanClasses];
    int classCount = 0;
    uint64_t contexts[kMostScanContexts];
    int contextCount = 0;
    uint64_t named = 0;      // a {fxp_spawn, ...} row's value address whose first word is a psys
    int32_t namedKind = 0;   // the kind found through the best named row
    void Hit(const ScanHit& h) {
        ++hitsSeen;
        shapes[static_cast<int>(h.shape)]++;
        if (h.hash == 0) spawnShapes[static_cast<int>(h.shape)]++;
        if (hitCount < kMostScanHits) hits[hitCount++] = h;
    }
    bool HasClass(uint64_t c) const {
        for (int i = 0; i < classCount; ++i) {
            if (classes[i].cls == c) return true;
        }
        return false;
    }
    void AddClass(const ScanClass& c) {
        if (classCount < kMostScanClasses && !HasClass(c.cls)) classes[classCount++] = c;
    }
    void AddContext(uint64_t ctx) {
        for (int i = 0; i < contextCount; ++i) {
            if (contexts[i] == ctx) return;
        }
        if (contextCount < kMostScanContexts) contexts[contextCount++] = ctx;
    }
};

enum class ScanCase : uint8_t { Playable, Context, ClassOnly, FileOnly, Nowhere };

inline ScanCase CaseOf(const ScanFound& f) {
    if (f.named) return ScanCase::Playable;
    if (f.contextCount > 0) return ScanCase::Context;
    if (f.classCount > 0) return ScanCase::ClassOnly;
    if (f.spawnShapes[static_cast<int>(Shape::FileRow)] > 0 || f.spawnShapes[static_cast<int>(Shape::Other)] > 0 ||
        f.spawnShapes[static_cast<int>(Shape::NamedRow)] > 0 || f.spawnShapes[static_cast<int>(Shape::MemberRow)] > 0) {
        return ScanCase::FileOnly;
    }
    return ScanCase::Nowhere;
}

inline const char* ScanCaseName(ScanCase c) {
    switch (c) {
        case ScanCase::Playable:
            return "A': a {fxp_spawn, psys} row is in memory: it is played at the next spawn";
        case ScanCase::Context:
            return "A: a context of the hero script exists (not reachable from Jin): its `fxp_spawn` is read "
                   "and played at the next spawn";
        case ScanCase::ClassOnly:
            return "B: the hero script's class is loaded but NO context of it exists in single player: the "
                   "member's value must be made (next stage: instance the script or load the resource it names)";
        case ScanCase::FileOnly:
            return "C: `fxp_spawn` is in memory only as data (the package's table, a script's immediate, or "
                   "rows no class points at): the hero script is not linked in single player (next stage: the "
                   "resource from the package's data)";
        case ScanCase::Nowhere:
            return "C': `fxp_spawn` is nowhere in memory: the hero package's script is not loaded in single player";
    }
    return "?";
}

// --- spirit.txt's `spawn_fx` -----------------------------------------------------------------------
// legends: the hero's spawn-in effect, else the game's smoke bomb (the WIP smoke) as the fallback;
// legends_only: no fallback; smoke: the smoke bomb only; off: nothing; probe: the smoke bomb shown,
// the Legends spawn-in looked for (the walk, the event post, the memory scan) and logged, never started.
enum class SpawnFx : uint8_t { Legends, LegendsOnly, Smoke, Off, Probe };

inline const char* SpawnFxName(SpawnFx w) {
    switch (w) {
        case SpawnFx::Legends: return "legends";
        case SpawnFx::LegendsOnly: return "legends_only";
        case SpawnFx::Smoke: return "smoke";
        case SpawnFx::Off: return "off";
        case SpawnFx::Probe: return "probe";
    }
    return "?";
}

// The word after `spawn_fx`; false when not known.
inline bool ParseSpawnFx(const char* w, SpawnFx* out) {
    if (!w) return false;
    if (!std::strcmp(w, "legends") || !std::strcmp(w, "on") || !std::strcmp(w, "auto")) *out = SpawnFx::Legends;
    else if (!std::strcmp(w, "legends_only") || !std::strcmp(w, "psys")) *out = SpawnFx::LegendsOnly;
    else if (!std::strcmp(w, "smoke") || !std::strcmp(w, "bomb")) *out = SpawnFx::Smoke;
    else if (!std::strcmp(w, "off") || !std::strcmp(w, "none")) *out = SpawnFx::Off;
    else if (!std::strcmp(w, "probe")) *out = SpawnFx::Probe;
    else return false;
    return true;
}

}  // namespace tsv::spirit::fx
