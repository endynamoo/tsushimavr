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

#include <algorithm>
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
// 2026-12-15 (feat/legends-oni-real, static): the spawn's two lea: +0x2B the kind -> slot table
// (31 int32: OniArrowMortar 0xF, OniShieldMolotov 0x2E, -1 none), +0x35 the game's global object
// slots (60 counted pointers at +0x33C88E0, read by +0x659010; a script native fills them,
// +0xCF2DC0 -> +0x659130). An empty slot: the spawn makes nothing (its template not loaded).
inline constexpr size_t kSpawnKindSlotsLea = 43;  // 48 8D 0D disp32: the kind -> slot table
inline constexpr size_t kSpawnSlotsLea = 53;      // 48 8D 0D disp32: the global object slots
inline constexpr int kMostSlot = 0x3B;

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
    uint32_t kindSlotsAt = 0;  // the kind -> slot table (+0x1274C00), 0 not read
    uint32_t slotsAt = 0;      // the global object slots (+0x33C88E0), 0 not read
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
        f.kindSlotsAt = Target(spawnAt + kSpawnKindSlotsLea, spawn + kSpawnKindSlotsLea, 3, 7);
        f.slotsAt = Target(spawnAt + kSpawnSlotsLea, spawn + kSpawnSlotsLea, 3, 7);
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

// The matrix the spawn takes: upright (the game's z is up), at `place` (cm) raised by `lift`.
inline void Matrix(const float place[3], float lift, float out[16]) {
    for (int i = 0; i < 16; ++i) out[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    out[12] = place[0];
    out[13] = place[1];
    out[14] = place[2] + lift;
}

// --- Thrown from the hand (the torso gadgets, 2026-12-06 night) ---------------------------------
//
// The owner, 2026-12-06: "All gadgets need to be dejanked and release/trigger when you let go of
// the grip button. Right now it happens very delayed for all gadgets, we gotta speed it up."
// The old throw made the gadget the game's quick-fire tool, waited up to 150 ms for the game to
// take it (it never did: +0x6D4 is not that tool, so every throw waited the whole 150 ms), held
// RB for 90 ms, and then the game played its own quick-fire throw, whose animation launched the
// ammo 620 to 890 ms after RB (bout 103). Now the gadget is made at the hand on the game's next
// frame after the grip opens and launched there along the hand, as the game's own launch does
// it (FIRE_AMMO +0x8734E0, all [static] on build v1053.9.1110.1020, capstone):
//   - the owner: +0xBAC540(ammo, hero) keeps a counted handle to the thrower at +0x5A0 (FIRE_AMMO
//     calls it first with the launcher's character). The ammo's hit +0xBAD500 hands +0x5A0 to the
//     hit record as its instigator (+0x859E00 at +0xBAD97C), so a hit is Jin's. (RE-NOTES "Arrows
//     in flight" read +0x5A0 as what it stuck in: it is who threw it.)
//   - the damage: the hit makes a hit record only when the byte +0x5A8 is set, with the amount at
//     +0x5C8 (and +0x5CC). The kunai's script sets it (+0xCE5CD0 -> +0xBAC400) with Jin's
//     KunaiDamage, stat 0x6C, the float at the hero's +0x43A8 + 4 * 0x6C (the stat names at .data
//     +0x17C57A0 say so). Bombs hurt through their trigger effect, not this.
//   - the velocity through vtable +0x178 (+0x591F50, it stores +0x1E0), then the class's launch,
//     vtable +0x228: CBullet's +0xBAA290 (the kunai), CBomb's and CGrenade's +0xBB0730 (the
//     bombs). For an ammo of this machine (+0x846CE0) both keep the velocity given and call the
//     base launch +0xBA9C70 (which sets +0x678 and starts the flight); only another machine's
//     solves a flight to a target.
//   - the count: the game's own adjust +0x8E26C0(hero, craft kind, delta, reason, flag, spill),
//     ADJUST_CRAFT_ITEM_COUNT's (+0xCF84F0), which ends in the setter +0x52C970 and posts the
//     count-changed event (0x7B) the HUD's gadget counter listens to.
// Each is checked at its place, else found by its signature (unique in .text on this build); a
// missing one turns the direct throw off (the old RB throw) or, for the count, writes it straight.

inline constexpr uint32_t kSetOwner = 0xBAC540;
inline constexpr char kSetOwnerPattern[] =
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8D 99 A0 05 00 00 48 8B F1 48 8B 0B 48 8B FA "
    "48 3B D1 0F 84 ?? ?? ?? ?? 48 85 C9 74 0C 48 83 C1 10 48 8B D3 E8 ?? ?? ?? ?? 48 89 3B";
inline constexpr size_t kSetOwnerSize = 60;
inline constexpr uint32_t kCraftAdjust = 0x8E26C0;
inline constexpr char kCraftAdjustPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 30 48 8B F1 "
    "4C 63 FA 48 8D 0D ?? ?? ?? ?? 4D 8B E9 45 8B F0 E8 ?? ?? ?? ?? 48 8B CE 46 8B 64 B8 08";
inline constexpr size_t kCraftAdjustSize = 60;
inline constexpr uint32_t kBulletLaunch = 0xBAA290;
inline constexpr char kBulletLaunchPattern[] =
    "40 53 48 81 EC 90 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00 48 8B D9 BA "
    "02 00 00 00 48 81 C1 00 03 00 00 E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8D 54 24 70 48 8B "
    "CB E8 ?? ?? ?? ?? 0F 10 00 0F 11 83 D0 07 00 00";
inline constexpr size_t kBulletLaunchSize = 78;
inline constexpr uint32_t kBombLaunch = 0xBB0730;
inline constexpr char kBombLaunchPattern[] =
    "40 53 48 81 EC 90 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00 48 8B D9 E8 "
    "?? ?? ?? ?? 48 8D 54 24 70 48 8B CB E8 ?? ?? ?? ?? 48 8D 8B 00 03 00 00 BA 02 00 00 00 0F 10 "
    "00 0F 11 83 90 09 00 00";
inline constexpr size_t kBombLaunchSize = 70;
// Not unique (a twin at +0x591F80): checked at its place only, and the ammo's vtable +0x178
// must hold it.
inline constexpr uint32_t kSetVelocity = 0x591F50;
inline constexpr char kSetVelocityPattern[] =
    "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 8B 28 03 00 00 48 85 C9 74 10 48 39 59 40 75 "
    "0A 48 83 C4 20 5B E9";
inline constexpr size_t kSetVelocitySize = 38;
// The stat getter (DamagePower.h kGetter): its read is `movss xmm0, [rdi + rbx*4 + 0x43A8]`.
inline constexpr uint32_t kStatGetter = 0x8EB220;
inline constexpr char kStatGetterPattern[] =
    "48 89 5C 24 08 57 48 83 EC 20 48 63 DA 48 8B F9 E8 ?? ?? ?? ?? F3 0F 10 84 9F A8 43 00 00";
inline constexpr size_t kStatGetterSize = 30;

// The thrown ammo's fields.
inline constexpr uint32_t kOwnerAt = 0x5A0;         // the thrower (a counted handle, +0xBAC540)
inline constexpr uint32_t kAttackOnAt = 0x5A8;      // byte: its hit makes a hit record
inline constexpr uint32_t kAttackDamageAt = 0x5C8;  // the hit's amount
inline constexpr uint32_t kAttackSecondAt = 0x5CC;  // the script's second number (0 unless given)
inline constexpr uint32_t kVelocityAt = 0x1E0;      // cm/s (vtable +0x178 stores it)
inline constexpr uint32_t kArrivalAt = 0x730;       // the clock it arrives at its target
inline constexpr uint32_t kOwnSpeedAt = 0x650;      // FIRE_AMMO's solve speed for it (cm/s)
inline constexpr uint32_t kThrowSpeedAt = 0x780;    // a bomb's throw speed (cm/s)
inline constexpr uint32_t kVtableSetVelocity = 0x178;
inline constexpr uint32_t kVtableLaunch = 0x228;
// Jin's KunaiDamage: the hero's stat 0x6C.
inline constexpr uint32_t kKunaiDamageStat = 0x6C;
inline constexpr uint32_t kKunaiDamageAt = 0x43A8 + 4 * kKunaiDamageStat;  // 0x4558

struct ThrowFound {
    uint32_t ownerAt = 0;     // +0xBAC540, 0 not found
    uint32_t adjustAt = 0;    // +0x8E26C0
    uint32_t bulletAt = 0;    // +0xBAA290
    uint32_t bombAt = 0;      // +0xBB0730
    uint32_t velocityAt = 0;  // +0x591F50
    uint32_t statAt = 0;      // +0x8EB220
    // What the direct throw needs: the owner, both launches and the velocity setter (with the
    // spawn, Found::spawn). The count and the kunai's damage have a way without theirs.
    bool Ready() const { return ownerAt && bulletAt && bombAt && velocityAt; }
};

// Checks each at the place given (0: skip it). `fetch(rva, size)` as for Follow.
template <typename Fetch>
ThrowFound FollowThrow(uint32_t owner, uint32_t adjust, uint32_t bullet, uint32_t bomb,
                       uint32_t velocity, uint32_t stat, Fetch&& fetch) {
    ThrowFound f;
    const auto at = [&](uint32_t rva, const char* pattern, size_t size) -> uint32_t {
        return rva && Matches(fetch(rva, size), pattern, size) ? rva : 0;
    };
    f.ownerAt = at(owner, kSetOwnerPattern, kSetOwnerSize);
    f.adjustAt = at(adjust, kCraftAdjustPattern, kCraftAdjustSize);
    f.bulletAt = at(bullet, kBulletLaunchPattern, kBulletLaunchSize);
    f.bombAt = at(bomb, kBombLaunchPattern, kBombLaunchSize);
    f.velocityAt = at(velocity, kSetVelocityPattern, kSetVelocitySize);
    f.statAt = at(stat, kStatGetterPattern, kStatGetterSize);
    return f;
}

// The launch a class's vtable +0x228 must hold: CBullet's for the kunai, CBomb's for the bombs
// (CGrenade inherits it); 0 for a class the direct throw does not launch.
inline uint32_t LaunchFor(int classId, const ThrowFound& f) {
    switch (classId) {
        case kClassBullet: return f.bulletAt;
        case kClassBomb:
        case kClassGrenade: return f.bombAt;
    }
    return 0;
}

// A KunaiDamage that can be one (the game's own; the kunai does 30 to 100 or so).
inline bool SaneDamage(float v) { return std::isfinite(v) && v > 0.0f && v <= 5000.0f; }

// The matrix a thrown thing is made with: at `place` (cm), its X along `velocity` and its Z as
// near the world's up as that allows (rows X, Y, Z, place, as Matrix). A velocity that is nothing
// or straight up or down: upright, as Matrix.
inline void ThrowMatrix(const float place[3], const float velocity[3], float out[16]) {
    Matrix(place, 0.0f, out);
    const float len = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] +
                                velocity[2] * velocity[2]);
    if (!(len > 1.0f) || !std::isfinite(len)) return;
    const float x[3] = {velocity[0] / len, velocity[1] / len, velocity[2] / len};
    // Y = up x X (his left when X is forward), Z = X x Y.
    float y[3] = {-x[1], x[0], 0.0f};
    const float ly = std::sqrt(y[0] * y[0] + y[1] * y[1]);
    if (!(ly > 0.05f)) return;  // within 3 degrees of straight up or down
    y[0] /= ly;
    y[1] /= ly;
    const float z[3] = {x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2],
                        x[0] * y[1] - x[1] * y[0]};
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
    }
}

// A thrown bomb's fuse, as a backstop: the game's scripts give its own throw its triggers (on
// impact, when stuck ...), and one made here may have none, so it is primed to go off where it
// first comes down to Jin's feet's height (`landing` seconds, LandingPoint), the sticky bomb
// kStickyAfter later (it sticks first), within kFuseLeast..kFuseLongest. A trigger of its own that
// comes sooner still wins (PRIME only makes the trigger sooner). Not known: kFuseUnknown.
inline constexpr float kFuseLeast = 0.25f;
inline constexpr float kFuseLongest = 4.0f;
inline constexpr float kFuseUnknown = 2.5f;
inline constexpr float kStickyAfter = 1.0f;

inline float BackstopFuse(int ammo, bool landingKnown, float landing) {
    float s = landingKnown && std::isfinite(landing) && landing > 0.0f ? landing : kFuseUnknown;
    if (ammo == kAmmoSticky) s += kStickyAfter;
    return s < kFuseLeast ? kFuseLeast : s > kFuseLongest ? kFuseLongest : s;
}

// Milliseconds from `from` to `to` on a performance counter of `frequency` ticks a second
// (0 when not known or backwards).
inline double MsBetween(int64_t from, int64_t to, int64_t frequency) {
    if (from <= 0 || to < from || frequency <= 0) return 0.0;
    return static_cast<double>(to - from) * 1000.0 / static_cast<double>(frequency);
}

// --- Making it ----------------------------------------------------------------------------------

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
    bool seenStarted = false;  // an earlier reading (or the spawn's) had it started on the list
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

// 2026-12-15 (fix/fortress-smoke): a bomb the world started and that has set off is taken off the
// update list AND has its started bit cleared (the log: "started yes, list slot 46" at 0.25 s, then
// "started NO, list slot -1" at 1 s, its place moved and its trigger passed). That is a bomb that
// went off, not one the world never started: it was logged "NOT STARTED" (no leak: the game
// retires it itself). NotStarted is now only for a bomb never seen started.
inline Verdict Judge(const Reading& r, uint64_t sinceMs) {
    if (!r.read || !r.sameClass) return Verdict::Gone;
    const bool started = (r.flags & kStartedBit) != 0;
    if (started && r.slot < 0) return Verdict::Gone;
    if (!started && r.slot < 0 && r.seenStarted) return Verdict::Gone;
    if (!started) return sinceMs >= kStartMostMs ? Verdict::NotStarted : Verdict::Waiting;
    if (r.trigger != kNoTrigger && r.clock - r.trigger >= kStuckTicks) return Verdict::Stuck;
    return Verdict::Waiting;
}

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Waiting: return "waiting";
        case Verdict::Gone: return "GONE (set off and retired by the world: a smoke bomb's smoke should be there)";
        case Verdict::NotStarted: return "NOT STARTED by the world (no update, no smoke)";
        case Verdict::Stuck: return "STUCK: its trigger passed and it did not set off";
    }
    return "?";
}

// --- A far signal: a column of silent bombs (fortress_react.txt, raids.txt) --------------------
// 2026-12-15 (owner: "a smoke bomb going off repeatedly and I am standing near it"): a signal is
// for seeing from afar. The callers make it only while the onryō is between `near` and `far` m
// from the place, at most every `every` s (FortressReact.h, Raids.h), as a column of smoke bombs
// one above the other (each cloud is about 5 m across, so 5.5 m apart reads as one rising
// column), their own sounds dropped.
inline constexpr float kSignalBaseCm = 250.0f;
inline constexpr float kSignalStepCm = 550.0f;
inline constexpr int kSignalMostBombs = 6;

// Bombs in the column for a level (1..3): 3, 4, 5 (the higher the level, the taller).
inline int SignalBombs(int level) { return std::clamp(level, 1, 3) + 2; }
// The k-th bomb's lift above the place (cm).
inline float SignalLift(int k) { return kSignalBaseCm + kSignalStepCm * static_cast<float>(k); }

// A made bomb whose own sounds (the pop, the hiss) are dropped for this long (the game's audio spawn
// +0x5B4600 returns with nothing made for the cue -1; SpiritGame.cpp's hook asks Muted()).
inline constexpr uint64_t kMuteMs = 6000;

}  // namespace tsv::smokeatpoint
