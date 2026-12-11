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

// --- spirit.txt's `spawn_fx` -----------------------------------------------------------------------
// legends: the hero's spawn-in effect, else the game's smoke bomb (the WIP smoke) as the fallback;
// legends_only: no fallback; smoke: the smoke bomb only; off: nothing.
enum class SpawnFx : uint8_t { Legends, LegendsOnly, Smoke, Off };

inline const char* SpawnFxName(SpawnFx w) {
    switch (w) {
        case SpawnFx::Legends: return "legends";
        case SpawnFx::LegendsOnly: return "legends_only";
        case SpawnFx::Smoke: return "smoke";
        case SpawnFx::Off: return "off";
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
    else return false;
    return true;
}

}  // namespace tsv::spirit::fx
