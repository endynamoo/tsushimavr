#pragma once

// infinite_arrows.txt: Jin's arrows are not used up, for bow tests. No game code here, so
// it is tested on its own (tests/infinite_arrows_selftest.cpp); the hooks are in
// CameraProbe.cpp.
//
// The game keeps Jin's arrows, darts, kunai and bombs with his other "craft items" (CIK):
// 48 counts, one per kind, in the save's inventory (RE-NOTES.md "Arrows, darts and bombs
// in the inventory"). The first 19 kinds are ammo, and only they spill over to the horse
// on Iki. Every change of a count goes through one of two setters (+0x52C970 for the count
// Jin carries, +0x52CB00 for what spilled over), whatever asked for it: a pickup, a
// purchase or a script. No other code in the exe lowers the counts, so the shot must go
// through them too (its spend was not found in the exe; most likely the game's scripts).
//
// The mod hooks both setters where the old count is next to the new one: while the switch
// is on, a lower count for an arrow is not written, so the count stays where it was. Higher
// counts (pickups) still are. When the file is removed, arrows are spent again; nothing
// has to be given back, since the count never went down.
//
// The file may hold "all": then darts, kunai and bombs are not used up either.

#include <cstdint>
#include <string>

namespace tsv::infinitearrows {

// The craft item kinds (the game's enum, names at .data +0x17AB380).
inline constexpr int kArrowKinds = 6;   // ArrowNormal, Fire, Heavy, Piercing, Explosive, Spirit
inline constexpr int kAmmoKinds = 19;   // and the darts, then the bombs and kunai
inline constexpr int kKinds = 48;       // then the ingredients

// What +0x8E9590 says when it moves arrows from the horse back to Jin (up to his most):
// the spilled-over count goes down and his goes up by as many. Not a spend.
inline constexpr uint64_t kRefillReason = 0x5A68BD323ED7BB27ull;

// The hooks, on `mov [rsp+0x80], ecx` right after the old count is read, before
// `cmp esi, ecx` (equal: nothing is written). There: rbp = the kind, ecx = the old count,
// esi = the new one, the reason (a hash, the 4th argument) at [rsp+0x98]. The bytes are
// checked from the instruction before (`lea rax, [rbx+rbp*4]`, the read) through the cmp.
inline constexpr uint32_t kCountCheck = 0x52C9C9;  // Jin's count: [bank + 8 + kind*4]
inline constexpr uint32_t kCountHook = 0x52C9D1;
inline constexpr uint8_t kCountBytes[] = {0x48, 0x8D, 0x04, 0xAB, 0x8B, 0x4C, 0x08, 0x08, 0x89,
                                          0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0x3B, 0xF1};
inline constexpr uint32_t kSpilledCheck = 0x52CB59;  // the horse's: [bank + 0x114 + kind*4]
inline constexpr uint32_t kSpilledHook = 0x52CB64;
inline constexpr uint8_t kSpilledBytes[] = {0x48, 0x8D, 0x04, 0xAB, 0x8B, 0x8C, 0x08,
                                            0x14, 0x01, 0x00, 0x00, 0x89, 0x8C, 0x24,
                                            0x80, 0x00, 0x00, 0x00, 0x3B, 0xF1};
inline constexpr uint32_t kReasonAt = 0x98;  // from rsp at the hook

inline const char* KindName(int kind) {
    static const char* const kNames[kAmmoKinds] = {
        "ArrowNormal",       "ArrowFire",          "ArrowHeavy",    "ArrowPiercing",
        "ArrowExplosive",    "ArrowSpirit",        "DartNormal",    "DartHallucination",
        "DartWeakening",     "DartInstantPoison",  "AmmoFlashBomb", "AmmoNoisemaker",
        "AmmoBell",          "AmmoFireBomb",       "AmmoConcussionBomb",
        "AmmoThrowingDagger", "AmmoSmokeBomb",     "AmmoStickyBomb", "AmmoFireBlade"};
    return kind >= 0 && kind < kAmmoKinds ? kNames[kind] : "other";
}

enum class Mode { Off, Arrows, AllAmmo };

inline const char* ModeName(Mode mode) {
    return mode == Mode::Off ? "off" : mode == Mode::Arrows ? "arrows" : "all ammo";
}

// The switch file: absent is off, present is the arrows, "all" (any case, anywhere in it)
// is every kind of ammo.
inline Mode Parse(bool exists, const std::string& text) {
    if (!exists) {
        return Mode::Off;
    }
    std::string lower;
    for (char c : text) {
        lower += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return lower.find("all") != std::string::npos ? Mode::AllAmmo : Mode::Arrows;
}

inline bool Covers(Mode mode, int kind) {
    const int last = mode == Mode::Arrows ? kArrowKinds : mode == Mode::AllAmmo ? kAmmoKinds : 0;
    return kind >= 0 && kind < last;
}

// The count to write, for a setter about to change `kind` from `was` to `wanted`.
// `spilled`: the horse's count (+0x52CB00), whose refill to Jin is not a spend.
inline int Keep(Mode mode, int kind, int was, int wanted, bool spilled, uint64_t reason) {
    if (!Covers(mode, kind) || wanted >= was) {
        return wanted;
    }
    if (spilled && reason == kRefillReason) {
        return wanted;
    }
    return was;
}

}  // namespace tsv::infinitearrows
