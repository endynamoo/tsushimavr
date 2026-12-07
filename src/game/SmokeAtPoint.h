#pragma once

// The game's own quick-fire ammo made at a point, with no throw (2026-12-06): Kage-Kubi's smoke
// bomb (docs/KAGE-KUBI.md "The smoke"), and any other quick-fire ammo. No game or Windows code
// here, so it is tested on its own (tests/smoke_at_point_selftest.cpp); SmokeAtPointGame.cpp
// calls the game with it.
//
// Why: bouts after 213 logged "the game did NOT take the smoke bomb in 400 ms (its tool 0)":
// asking the quick-fire tool for the smoke bomb and pressing RB did not take. So the bomb is
// now made where it should go off and set off at once (docs/RE-NOTES.md "The smoke bomb made
// at a point"; all [static], from the pinned exe, not seen in the game yet):
//   The spawn +0xBABA70(ammo 0..30, const float matrix[16]) -> the ammo object, or 0. It looks
//     the ammo's template up (+0x659010, by the kind's id in a table of 31), places the
//     template at the matrix (+0x93B990, rows 0 to 2 with w cleared, row 3 with w = 1), makes
//     an instance of it (+0x5A3AB0), and keeps it only when its class is an ammo (class ids
//     0x1D to 0x21 through vtable +0x20). It sets the launch place (+0x640) but launches
//     nothing: the ammo stays where it is made (the flight only runs once +0x678 is set). The
//     game's scripts make ammo the same way (+0x986D90, a native's, at an entity's matrix).
//   A bomb's fuse: PRIME's native +0xCE6880 is `lea rdx, [rcx+0x7B0]; jmp +0xBB0460` with the
//     delay in xmm3: +0xBB0460(bomb, bomb + 0x7B0, who 0, seconds) makes the trigger time
//     (the int at +0x7B0, in 1/1440 s of the clock +0x149EDF4) now + the delay, when sooner.
//   The bomb's per-frame call (+0xBB0D60, from the update list) sets it off once the clock
//     passes the trigger time, launched or not: vtable +0x210 (+0xBB2550) and the hit
//     +0xBAD500, which makes the smoke (the prefab +0x6C0) where the bomb is. Both need the
//     started bit (+0xE2 & 4), which the world's start (+0x592300) sets before it calls
//     vtable +0x120 (CGrenade's +0xBB09E0, which puts the bomb on the update list).
// Everything is found at its place on build v1053.9.1110.1020, else by its signature, and the
// trigger's offset and the clock are read from the code itself. Not found: no spawn, and
// Kage-Kubi throws the smoke bomb the old way (the quick-fire tool and RB).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "core/SigScan.h"
#include "game/Mushin.h"

namespace tsv::smokeatpoint {

// The quick-fire ammo kinds (RE-NOTES "The ghost tools"): 31, of which these three are thrown.
inline constexpr int kAmmoKinds = 31;
inline constexpr int kAmmoKunai = 18;
inline constexpr int kAmmoSmoke = 19;
inline constexpr int kAmmoSticky = 20;

// The spawn, at its place on build v1053.9.1110.1020, and its signature (202 bytes: the
// prologue, the kind's range check, the template, its placing, the instance, the class check).
inline constexpr uint32_t kSpawn = 0xBABA70;
inline constexpr char kSpawnPattern[] =
    "48 89 5C 24 10 57 48 81 EC 80 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 48 8B "
    "FA 83 F9 1E 0F 87 ?? ?? ?? ?? 48 63 C1 48 8D 0D ?? ?? ?? ?? 8B 14 81 48 8D 0D ?? ?? ?? ?? "
    "E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 48 8D 54 24 20 0F "
    "10 5F 30 0F 28 D1 0F 28 05 ?? ?? ?? ?? 48 8B C8 0F 54 57 20 0F C6 C3 A0 0F C6 D8 24 0F 28 "
    "C1 0F 54 47 10 0F 54 0F 0F 29 44 24 30 0F 29 4C 24 20 0F 29 54 24 40 0F 29 5C 24 50 E8 ?? "
    "?? ?? ?? 33 D2 48 8B CB E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 48 "
    "8B D8 48 85 C0 74 ?? 48 8B 10 48 8B C8 FF 52 20 83 C0 E3 83 F8 04";
inline constexpr size_t kSpawnSize = 202;
inline constexpr size_t kSpawnMostKind = 33;  // cmp ecx, imm8: the last kind it takes (30)

// PRIME's native: lea rdx, [rcx+disp32] (the trigger), movss xmm3, [rax]; jmp the fuse.
inline constexpr uint32_t kPrimeNative = 0xCE6880;
inline constexpr char kPrimeNativePattern[] =
    "48 8B C2 45 33 C0 48 8D 91 ?? ?? ?? ?? F3 0F 10 18 E9 ?? ?? ?? ??";
inline constexpr size_t kPrimeNativeSize = 22;
inline constexpr size_t kPrimeNativeTrigger = 9;  // the lea's disp32
inline constexpr size_t kPrimeNativeJump = 17;    // jmp rel32 (5 bytes)

// The fuse +0xBB0460 (bomb, trigger, who, seconds), its first 45 bytes: the check (+0x846CE0),
// then movd xmm1, [rip+X] reads the clock.
inline constexpr char kPrimePattern[] =
    "48 89 5C 24 10 56 48 83 EC 30 0F 29 74 24 20 49 8B F0 0F 28 F3 48 8B DA E8 ?? ?? ?? ?? 84 "
    "C0 0F 84 ?? ?? ?? ?? 66 0F 6E 0D ?? ?? ?? ??";
inline constexpr size_t kPrimeSize = 45;
inline constexpr size_t kPrimeClock = 37;  // movd xmm1, [rip+disp32] (8 bytes, disp at +4)

// The clock's tick: 1/1440 s (RE-NOTES "Arrows in flight").
inline constexpr double kTicksPerSecond = 1440.0;
inline constexpr int32_t kNoTrigger = 0x7FFFFFFF;

// The ammo classes (vtable +0x20 is `mov eax, id; ret`): only a bomb has a fuse at the trigger.
inline constexpr int kClassAmmo = 0x1D;
inline constexpr int kClassBomb = 0x1E;
inline constexpr int kClassMissile = 0x1F;
inline constexpr int kClassGrenade = 0x20;  // the smoke and the sticky bomb
inline constexpr int kClassBullet = 0x21;   // arrows and the kunai

// The ammo object's fields read for the log (RE-NOTES "Arrows in flight", "Where a bomb sets
// off"). The started bit is the world's (+0x592300).
inline constexpr uint32_t kFlagsAt = 0xE2;
inline constexpr uint8_t kStartedBit = 0x04;
inline constexpr uint32_t kPlaceAt = 0x120;   // where it is, not attached (GetPosition +0x93C070)
inline constexpr uint32_t kListSlotAt = 0x598;  // its slot on the update list, -1 when it left
inline constexpr uint32_t kPrefabAt = 0x6C0;    // TRIGGER_EFFECT_PROXY_SITE: the smoke
inline constexpr uint32_t kLaunchedAt = 0x678;  // byte: launched

inline const char* ClassName(int id) {
    switch (id) {
        case kClassAmmo: return "CAmmo";
        case kClassBomb: return "CBomb";
        case kClassMissile: return "CMissile";
        case kClassGrenade: return "CGrenade";
        case kClassBullet: return "CBullet";
    }
    return "not an ammo class";
}

// Whether a class has the fuse (CBomb and what is made from it).
inline bool Fuses(int classId) {
    return classId == kClassBomb || classId == kClassMissile || classId == kClassGrenade;
}

// The class id from the bytes of the vtable's +0x20 getter (`B8 id 00 00 00 C3`), or -1.
inline int ClassFromGetter(const uint8_t* code) {
    if (!code || code[0] != 0xB8 || code[5] != 0xC3) return -1;
    int32_t id = 0;
    std::memcpy(&id, code + 1, 4);
    return id >= kClassAmmo && id <= kClassBullet ? id : -1;
}

// --- Finding it in the image -------------------------------------------------------------------

struct Found {
    bool spawn = false;     // the spawn is the code above
    bool prime = false;     // the fuse is, with its trigger and the clock
    uint32_t spawnAt = 0;
    int mostKind = -1;      // the spawn takes kinds 0 to this (30)
    uint32_t nativeAt = 0;  // PRIME's native
    uint32_t primeAt = 0;   // the fuse
    uint32_t triggerAt = 0; // the bomb's trigger time (0x7B0)
    uint32_t clockAt = 0;   // the game's clock (+0x149EDF4)
};

inline int32_t Int32At(const uint8_t* p) {
    int32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

// The target of the rel32 at `insn + dispAt` of an instruction `size` long at `rva`.
inline uint32_t Target(uint32_t rva, const uint8_t* insn, size_t dispAt, size_t size) {
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + static_cast<int64_t>(size) +
                                 Int32At(insn + dispAt));
}

inline bool Matches(const uint8_t* bytes, const char* pattern, size_t size) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p) || p.bytes.size() != size) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) {
            return false;
        }
    }
    return true;
}

// Checks the spawn at `spawnAt` and PRIME's native at `nativeAt`, and follows the native to the
// fuse, its trigger and the clock. `fetch(rva, size)` returns the image's bytes at rva, or
// nullptr. Each half on its own: the spawn without the fuse still makes kunai and arrows.
template <typename Fetch>
Found Follow(uint32_t spawnAt, uint32_t nativeAt, Fetch&& fetch) {
    Found f;
    const uint8_t* spawn = fetch(spawnAt, kSpawnSize);
    if (Matches(spawn, kSpawnPattern, kSpawnSize)) {
        f.spawn = true;
        f.spawnAt = spawnAt;
        f.mostKind = spawn[kSpawnMostKind];
    }
    const uint8_t* native = fetch(nativeAt, kPrimeNativeSize);
    if (!Matches(native, kPrimeNativePattern, kPrimeNativeSize)) {
        return f;
    }
    const int32_t trigger = Int32At(native + kPrimeNativeTrigger);
    const uint32_t prime = Target(nativeAt + kPrimeNativeJump, native + kPrimeNativeJump, 1, 5);
    const uint8_t* fuse = fetch(prime, kPrimeSize);
    // The trigger must sit inside a bomb (CBomb is 0xBA0 bytes), past the ammo's own fields.
    if (!Matches(fuse, kPrimePattern, kPrimeSize) || trigger < 0x600 || trigger > 0xB00) {
        return f;
    }
    f.nativeAt = nativeAt;
    f.primeAt = prime;
    f.triggerAt = static_cast<uint32_t>(trigger);
    f.clockAt = Target(prime + kPrimeClock, fuse + kPrimeClock, 4, 8);
    f.prime = f.clockAt != 0;
    return f;
}

// --- Making it ----------------------------------------------------------------------------------

// The matrix the spawn takes: upright (the game's z is up), at `place` (cm) raised by `lift`.
inline void Matrix(const float place[3], float lift, float out[16]) {
    for (int i = 0; i < 16; ++i) out[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    out[12] = place[0];
    out[13] = place[1];
    out[14] = place[2] + lift;
}

// Whether a place can be given to the game: finite, and inside the world (about 40 km).
inline bool PlaceSane(const float place[3]) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(place[k]) || std::fabs(place[k]) > 4.0e6f) return false;
    }
    return !(place[0] == 0.0f && place[1] == 0.0f && place[2] == 0.0f);
}

// Whether the spawn takes this kind (the bomb's own range check, 0 to `most`).
inline bool KindTaken(int ammo, int most) { return ammo >= 0 && ammo <= most && most < kAmmoKinds; }

// The trigger time the game's fuse makes `seconds` from `clock` (now + the delay, rounded, in
// 1/1440 s), as +0xBB0460 does; it only ever makes a trigger sooner.
inline int32_t FuseAt(int32_t clock, float seconds, int32_t was) {
    const double at = (static_cast<double>(clock) / kTicksPerSecond + seconds) * kTicksPerSecond + 0.5;
    const int32_t made = at >= 2147483647.0 ? kNoTrigger : at <= -2147483648.0 ? INT32_MIN
                                                                               : static_cast<int32_t>(at);
    return made < was ? made : was;
}

// --- Kage-Kubi's plan (the words of kage_kubi.txt it reads; KageKubi.h reads the others) -----

// Where Kage-Kubi's smoke goes: at the blink's start (where Jin leaves), at the target (where
// he dies, the default: the chain's smoke), or both.
enum class At : uint8_t { Start, Target, Both };
// How: the game's smoke bomb made there (the default), or thrown the old way (the quick-fire
// tool and RB, at the target only), to compare.
enum class Way : uint8_t { Spawn, Throw };

inline constexpr float kFuseDefault = 0.0f;  // s: at once
inline constexpr float kFuseMost = 3.0f;
inline constexpr float kLiftDefault = 10.0f;  // cm above his feet: never under the ground

struct Plan {
    At at = At::Target;
    Way way = Way::Spawn;
    float fuse = kFuseDefault;
    float lift = kLiftDefault;
};

inline const char* AtName(At at) {
    switch (at) {
        case At::Start: return "at the blink's start (where Jin leaves)";
        case At::Target: return "at the target (where he dies)";
        case At::Both: return "at the blink's start and at the target";
    }
    return "?";
}

inline bool AtStart(const Plan& p) { return p.at == At::Start || p.at == At::Both; }
inline bool AtTarget(const Plan& p) { return p.at == At::Target || p.at == At::Both; }

// "smoke at start|target|both", "smoke way spawn|throw", "smoke fuse <s>" (0 to 3), anywhere in
// the text; anything else is left to KageKubi.h. A word out of range leaves the default.
inline Plan ParsePlan(const std::string& text) {
    Plan p;
    constexpr int kMostWords = 60;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!mushin::Spacing(ch)) {
            word += (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i + 2 < count; ++i) {
        if (words[i] != "smoke") continue;
        const std::string& what = words[i + 1];
        const std::string& value = words[i + 2];
        double v = 0.0;
        if (what == "at") {
            if (value == "start") p.at = At::Start;
            if (value == "target") p.at = At::Target;
            if (value == "both") p.at = At::Both;
        } else if (what == "way") {
            if (value == "spawn") p.way = Way::Spawn;
            if (value == "throw") p.way = Way::Throw;
        } else if (what == "fuse" && mushin::Number(value, &v) && v >= 0.0 && v <= kFuseMost) {
            p.fuse = static_cast<float>(v);
        } else {
            continue;
        }
        i += 2;
    }
    return p;
}

// --- What the made bomb did (the log) ------------------------------------------------------

struct Reading {
    bool read = false;       // the object could be read
    bool sameClass = false;  // its vtable is still the one it was made with
    uint8_t flags = 0;
    int32_t slot = -1;
    int32_t trigger = kNoTrigger;
    int32_t clock = 0;
};

enum class Verdict : uint8_t {
    Waiting,     // not started yet, or its trigger not reached
    Gone,        // it left the update list, or is no more: set off (or removed)
    NotStarted,  // the world never started it (the started bit) in kStartMostMs
    Stuck,       // started, its trigger long passed, still there: it did not set off
};

inline constexpr uint64_t kStartMostMs = 1000;
inline constexpr int32_t kStuckTicks = 720;  // half a second past its trigger

inline Verdict Judge(const Reading& r, uint64_t sinceMs) {
    if (!r.read || !r.sameClass) return Verdict::Gone;
    const bool started = (r.flags & kStartedBit) != 0;
    if (started && r.slot < 0) return Verdict::Gone;
    if (!started) return sinceMs >= kStartMostMs ? Verdict::NotStarted : Verdict::Waiting;
    if (r.trigger != kNoTrigger && r.clock - r.trigger >= kStuckTicks) return Verdict::Stuck;
    return Verdict::Waiting;
}

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Waiting: return "waiting";
        case Verdict::Gone: return "GONE (set off: the smoke should be there)";
        case Verdict::NotStarted: return "NOT STARTED by the world (no update, no smoke)";
        case Verdict::Stuck: return "STUCK: its trigger passed and it did not set off";
    }
    return "?";
}

}  // namespace tsv::smokeatpoint
