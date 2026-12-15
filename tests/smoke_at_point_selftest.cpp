// Offline checks for the game's quick-fire ammo made at a point (src/game/SmokeAtPoint.h),
// Kage-Kubi's smoke bomb with no throw (2026-12-06):
// 1. The spawn and the fuse followed on this build's bytes, on a moved copy, and refused on
//    other bytes.
// 2. The matrix, the place, the kinds, the fuse's time as the game makes it.
// 3. kage_kubi.txt's smoke words (`smoke at`, `smoke way`, `smoke fuse`) beside KageKubi.h's.
// 4. The log's verdicts on what the made bomb did.
// 5. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): each
//    pattern matches once on the pinned build, at the offsets above. Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/KageKubi.h"
#include "game/SmokeAtPoint.h"

using namespace tsv::smokeatpoint;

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

bool Near(float a, float b) { return std::fabs(a - b) <= 1.0e-3f; }

// Build v1053.9.1110.1020, copied from GhostOfTsushima.exe.
// +0xBABA70, the ammo spawn (to its class check)
constexpr uint8_t kSpawnBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05,
    0x9C, 0x18, 0xDF, 0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x70, 0x48, 0x8B, 0xFA, 0x83,
    0xF9, 0x1E, 0x0F, 0x87, 0xD6, 0x00, 0x00, 0x00, 0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x5E, 0x91,
    0x6C, 0x00, 0x8B, 0x14, 0x81, 0x48, 0x8D, 0x0D, 0x34, 0xCE, 0x81, 0x02, 0xE8, 0x5F, 0xD5, 0xAA,
    0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0xB1, 0x00, 0x00, 0x00, 0x0F, 0x28, 0x0D,
    0xAC, 0x8A, 0x6C, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x0F, 0x10, 0x5F, 0x30, 0x0F, 0x28, 0xD1,
    0x0F, 0x28, 0x05, 0xF9, 0x15, 0x56, 0x00, 0x48, 0x8B, 0xC8, 0x0F, 0x54, 0x57, 0x20, 0x0F, 0xC6,
    0xC3, 0xA0, 0x0F, 0xC6, 0xD8, 0x24, 0x0F, 0x28, 0xC1, 0x0F, 0x54, 0x47, 0x10, 0x0F, 0x54, 0x0F,
    0x0F, 0x29, 0x44, 0x24, 0x30, 0x0F, 0x29, 0x4C, 0x24, 0x20, 0x0F, 0x29, 0x54, 0x24, 0x40, 0x0F,
    0x29, 0x5C, 0x24, 0x50, 0xE8, 0x87, 0xFE, 0xD8, 0xFF, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xE8, 0x9D,
    0x7F, 0x9F, 0xFF, 0x48, 0x8B, 0xF8, 0x48, 0x85, 0xC0, 0x74, 0x53, 0x48, 0x8B, 0xC8, 0xE8, 0x7D,
    0x91, 0xE2, 0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0, 0x74, 0x3B, 0x48, 0x8B, 0x10, 0x48, 0x8B,
    0xC8, 0xFF, 0x52, 0x20, 0x83, 0xC0, 0xE3, 0x83, 0xF8, 0x04,
};
// +0xCE6880, PRIME's native
constexpr uint8_t kNativeBytes[] = {
    0x48, 0x8B, 0xC2, 0x45, 0x33, 0xC0, 0x48, 0x8D, 0x91, 0xB0, 0x07, 0x00, 0x00, 0xF3, 0x0F, 0x10,
    0x18, 0xE9, 0xCA, 0x9B, 0xEC, 0xFF,
};
// +0xBB0460, the fuse (its first 45 bytes)
constexpr uint8_t kFuseBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x0F, 0x29, 0x74, 0x24, 0x20, 0x49,
    0x8B, 0xF0, 0x0F, 0x28, 0xF3, 0x48, 0x8B, 0xDA, 0xE8, 0x63, 0x68, 0xC9, 0xFF, 0x84, 0xC0, 0x0F,
    0x84, 0xAB, 0x00, 0x00, 0x00, 0x66, 0x0F, 0x6E, 0x0D, 0x67, 0xE9, 0x8E, 0x00,
};
// The direct throw's parts (SmokeAtPoint.h "Thrown from the hand"), each pattern's length.
// +0xBAC540, the ammo's owner setter
constexpr uint8_t kSetOwnerBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20,
    0x48, 0x8D, 0x99, 0xA0, 0x05, 0x00, 0x00, 0x48, 0x8B, 0xF1, 0x48, 0x8B, 0x0B, 0x48, 0x8B,
    0xFA, 0x48, 0x3B, 0xD1, 0x0F, 0x84, 0x9B, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0C,
    0x48, 0x83, 0xC1, 0x10, 0x48, 0x8B, 0xD3, 0xE8, 0x17, 0x63, 0xC9, 0xFF, 0x48, 0x89, 0x3B};
// +0x8E26C0, the craft count adjust
constexpr uint8_t kCraftAdjustBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
    0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B,
    0xF1, 0x4C, 0x63, 0xFA, 0x48, 0x8D, 0x0D, 0xEF, 0x2B, 0x41, 0x01, 0x4D, 0x8B, 0xE9, 0x45,
    0x8B, 0xF0, 0xE8, 0x7C, 0x14, 0xC4, 0xFF, 0x48, 0x8B, 0xCE, 0x46, 0x8B, 0x64, 0xB8, 0x08};
// +0xBAA290, CBullet's launch (vtable +0x228)
constexpr uint8_t kBulletLaunchBytes[] = {
    0x40, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x80, 0x30, 0xDF,
    0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x84, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9,
    0xBA, 0x02, 0x00, 0x00, 0x00, 0x48, 0x81, 0xC1, 0x00, 0x03, 0x00, 0x00, 0xE8, 0xB1, 0xA4,
    0xE3, 0xFF, 0x48, 0x8B, 0xCB, 0xE8, 0x09, 0xC3, 0xC9, 0xFF, 0x48, 0x8D, 0x54, 0x24, 0x70,
    0x48, 0x8B, 0xCB, 0xE8, 0x9C, 0x1D, 0xD9, 0xFF, 0x0F, 0x10, 0x00, 0x0F, 0x11, 0x83, 0xD0,
    0x07, 0x00, 0x00};
// +0xBB0730, CBomb's launch (CGrenade's vtable +0x228 too)
constexpr uint8_t kBombLaunchBytes[] = {
    0x40, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0xE0, 0xCB, 0xDE,
    0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x84, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9,
    0xE8, 0x7D, 0x5E, 0xC9, 0xFF, 0x48, 0x8D, 0x54, 0x24, 0x70, 0x48, 0x8B, 0xCB, 0xE8, 0x10,
    0xB9, 0xD8, 0xFF, 0x48, 0x8D, 0x8B, 0x00, 0x03, 0x00, 0x00, 0xBA, 0x02, 0x00, 0x00, 0x00,
    0x0F, 0x10, 0x00, 0x0F, 0x11, 0x83, 0x90, 0x09, 0x00, 0x00};
// +0x591F50, the velocity setter (vtable +0x178)
constexpr uint8_t kSetVelocityBytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0xE2, 0xD8, 0x3A, 0x00, 0x48,
    0x8B, 0x8B, 0x28, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x10, 0x48, 0x39, 0x59, 0x40,
    0x75, 0x0A, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9};
// +0x8EB220, the stat getter
constexpr uint8_t kStatGetterBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63, 0xDA, 0x48, 0x8B,
    0xF9, 0xE8, 0xAB, 0xBA, 0xF5, 0xFF, 0xF3, 0x0F, 0x10, 0x84, 0x9F, 0xA8, 0x43, 0x00, 0x00};
// +0x791920, CGrenade's class id (its vtable +0x1275250, +0x20)
constexpr uint8_t kGrenadeId[] = {0xB8, 0x20, 0x00, 0x00, 0x00, 0xC3};

// A sparse image: pieces of code at their offsets.
struct Image {
    std::map<uint32_t, std::vector<uint8_t>> pieces;

    void Put(uint32_t rva, const uint8_t* bytes, size_t size) {
        pieces[rva] = std::vector<uint8_t>(bytes, bytes + size);
    }
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const auto& [start, bytes] : pieces) {
            if (rva >= start && rva + size <= start + bytes.size()) {
                return bytes.data() + (rva - start);
            }
        }
        return nullptr;
    }
    void SetInt(uint32_t rva, int32_t value) {
        for (auto& [start, bytes] : pieces) {
            if (rva >= start && rva + 4 <= start + bytes.size()) {
                std::memcpy(bytes.data() + (rva - start), &value, 4);
                return;
            }
        }
    }
    void SetByte(uint32_t rva, uint8_t value) {
        for (auto& [start, bytes] : pieces) {
            if (rva >= start && rva < start + bytes.size()) {
                bytes[rva - start] = value;
                return;
            }
        }
    }
};

Image ThisBuild() {
    Image image;
    image.Put(kSpawn, kSpawnBytes, sizeof(kSpawnBytes));
    image.Put(kPrimeNative, kNativeBytes, sizeof(kNativeBytes));
    image.Put(0xBB0460, kFuseBytes, sizeof(kFuseBytes));
    return image;
}

Found FollowIn(const Image& image, uint32_t spawn, uint32_t native) {
    return Follow(spawn, native, [&](uint32_t rva, size_t size) { return image.At(rva, size); });
}

void TestThisBuild() {
    Check("sizes: the patterns are as long as the code", sizeof(kSpawnBytes) == kSpawnSize &&
                                                             sizeof(kNativeBytes) == kPrimeNativeSize &&
                                                             sizeof(kFuseBytes) == kPrimeSize);
    const Found f = FollowIn(ThisBuild(), kSpawn, kPrimeNative);
    Check("this build: the spawn", f.spawn && f.spawnAt == 0xBABA70);
    Check("this build: the spawn takes kinds 0 to 30", f.mostKind == 30);
    Check("this build: the smoke bomb is a kind it takes", KindTaken(kAmmoSmoke, f.mostKind) &&
                                                               KindTaken(kAmmoKunai, f.mostKind) &&
                                                               KindTaken(kAmmoSticky, f.mostKind));
    Check("this build: the fuse through PRIME's native", f.prime && f.nativeAt == 0xCE6880 &&
                                                             f.primeAt == 0xBB0460);
    Check("this build: the trigger at the bomb +0x7B0", f.triggerAt == 0x7B0);
    Check("this build: the clock +0x149EDF4 (SlowMotion.h's)", f.clockAt == 0x149EDF4);
    Check("this build: the kind -> slot table +0x1274C00 (the Oni's abilities)", f.kindSlotsAt == 0x1274C00);
    Check("this build: the global object slots +0x33C88E0", f.slotsAt == 0x33C88E0);
}

// A later build: the same code elsewhere, its jump and the clock's address moved.
void TestMoved() {
    Image image;
    const uint32_t spawn = 0xC00000, native = 0xD10000, fuse = 0xC10000, clock = 0x1500000;
    image.Put(spawn, kSpawnBytes, sizeof(kSpawnBytes));
    image.Put(native, kNativeBytes, sizeof(kNativeBytes));
    image.Put(fuse, kFuseBytes, sizeof(kFuseBytes));
    image.SetInt(native + kPrimeNativeJump + 1,
                 static_cast<int32_t>(fuse) - static_cast<int32_t>(native + kPrimeNativeJump + 5));
    image.SetInt(fuse + kPrimeClock + 4,
                 static_cast<int32_t>(clock) - static_cast<int32_t>(fuse + kPrimeClock + 8));
    image.SetInt(native + kPrimeNativeTrigger, 0x7C0);  // the bomb grew by 0x10
    const Found f = FollowIn(image, spawn, native);
    Check("moved: the spawn", f.spawn && f.spawnAt == spawn);
    Check("moved: the fuse followed through the native's jump", f.prime && f.primeAt == fuse);
    Check("moved: the trigger read from the native", f.triggerAt == 0x7C0);
    Check("moved: the clock read from the fuse", f.clockAt == clock);
}

void TestOtherBytes() {
    {
        Image image = ThisBuild();
        image.SetByte(kSpawn + 0xC4, 0x84);  // the class check, changed
        const Found f = FollowIn(image, kSpawn, kPrimeNative);
        Check("other bytes: no spawn", !f.spawn && f.spawnAt == 0);
        Check("other bytes: the fuse found on its own", f.prime);
    }
    {
        Image image = ThisBuild();
        image.SetInt(kPrimeNative + kPrimeNativeTrigger, 0x100);  // not inside a bomb's own fields
        Check("other bytes: a trigger outside the bomb is no fuse",
              !FollowIn(image, kSpawn, kPrimeNative).prime);
    }
    {
        Image image = ThisBuild();
        image.SetByte(0xBB0460 + 5, 0x55);  // push rbp: another function
        const Found f = FollowIn(image, kSpawn, kPrimeNative);
        Check("other bytes: the jump to other code is no fuse", f.spawn && !f.prime);
    }
    Check("nothing there: nothing found", !FollowIn(Image{}, kSpawn, kPrimeNative).spawn);
    // Found by its signature in a block of code: once, at its place.
    std::vector<uint8_t> text(0x4000, 0xCC);
    std::memcpy(text.data() + 0x1230, kSpawnBytes, sizeof(kSpawnBytes));
    tsv::sigs::Pattern p;
    size_t where[2] = {};
    const size_t n = tsv::sigs::Parse(kSpawnPattern, p)
                         ? tsv::sigs::FindAll(text.data(), text.size(), p, where, 1)
                         : 0;
    Check("signature: the spawn found once, at its place", n == 1 && where[0] == 0x1230);
}

void TestClasses() {
    Check("CGrenade's getter: 0x20", ClassFromGetter(kGrenadeId) == kClassGrenade);
    const uint8_t other[6] = {0xB8, 0x05, 0x00, 0x00, 0x00, 0xC3};
    const uint8_t notGetter[6] = {0x48, 0x8B, 0xC1, 0x00, 0x00, 0xC3};
    Check("not an ammo class: -1", ClassFromGetter(other) == -1 && ClassFromGetter(notGetter) == -1 &&
                                       ClassFromGetter(nullptr) == -1);
    Check("bombs fuse", Fuses(kClassBomb) && Fuses(kClassMissile) && Fuses(kClassGrenade));
    Check("arrows and the kunai do not", !Fuses(kClassAmmo) && !Fuses(kClassBullet) && !Fuses(-1));
    Check("names", std::strcmp(ClassName(kClassGrenade), "CGrenade") == 0 &&
                       std::strcmp(ClassName(7), "not an ammo class") == 0);
}

void TestMaking() {
    const float place[3] = {-123456.0f, 7890.5f, 2500.0f};
    float m[16];
    Matrix(place, 10.0f, m);
    Check("matrix: upright", m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f && m[1] == 0.0f &&
                                 m[2] == 0.0f && m[4] == 0.0f && m[6] == 0.0f && m[8] == 0.0f &&
                                 m[9] == 0.0f);
    Check("matrix: w", m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f && m[15] == 1.0f);
    Check("matrix: at the place, lifted", m[12] == place[0] && m[13] == place[1] &&
                                              m[14] == place[2] + 10.0f);
    const float nan[3] = {0.0f, std::nanf(""), 0.0f};
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    const float far[3] = {9.0e6f, 0.0f, 0.0f};
    Check("place: sane", PlaceSane(place));
    Check("place: not finite, unset or out of the world",
          !PlaceSane(nan) && !PlaceSane(zero) && !PlaceSane(far));
    Check("kinds: 0 to most only", KindTaken(0, 30) && KindTaken(30, 30) && !KindTaken(31, 30) &&
                                       !KindTaken(-1, 30) && !KindTaken(19, -1));
    // The game's fuse: now + the delay in 1/1440 s, never later than the trigger it had.
    Check("fuse: at once", FuseAt(14400, 0.0f, kNoTrigger) == 14400);
    Check("fuse: half a second", FuseAt(14400, 0.5f, kNoTrigger) == 15120);
    Check("fuse: never later", FuseAt(14400, 0.5f, 14500) == 14500);
    Check("fuse: no overflow", FuseAt(2147480000, 10.0f, kNoTrigger) == kNoTrigger);
}

// The direct throw (the owner, 2026-12-06: "release/trigger when you let go of the grip
// button"): its parts found on this build's bytes, refused on others, and its numbers.
void TestThrow() {
    Check("throw sizes: the patterns are as long as the code",
          sizeof(kSetOwnerBytes) == kSetOwnerSize && sizeof(kCraftAdjustBytes) == kCraftAdjustSize &&
              sizeof(kBulletLaunchBytes) == kBulletLaunchSize &&
              sizeof(kBombLaunchBytes) == kBombLaunchSize &&
              sizeof(kSetVelocityBytes) == kSetVelocitySize &&
              sizeof(kStatGetterBytes) == kStatGetterSize);
    Image image;
    image.Put(kSetOwner, kSetOwnerBytes, sizeof(kSetOwnerBytes));
    image.Put(kCraftAdjust, kCraftAdjustBytes, sizeof(kCraftAdjustBytes));
    image.Put(kBulletLaunch, kBulletLaunchBytes, sizeof(kBulletLaunchBytes));
    image.Put(kBombLaunch, kBombLaunchBytes, sizeof(kBombLaunchBytes));
    image.Put(kSetVelocity, kSetVelocityBytes, sizeof(kSetVelocityBytes));
    image.Put(kStatGetter, kStatGetterBytes, sizeof(kStatGetterBytes));
    const auto fetch = [&](uint32_t rva, size_t size) { return image.At(rva, size); };
    ThrowFound f = FollowThrow(kSetOwner, kCraftAdjust, kBulletLaunch, kBombLaunch, kSetVelocity,
                               kStatGetter, fetch);
    Check("throw: every part at its place", f.ownerAt == 0xBAC540 && f.adjustAt == 0x8E26C0 &&
                                                f.bulletAt == 0xBAA290 && f.bombAt == 0xBB0730 &&
                                                f.velocityAt == 0x591F50 && f.statAt == 0x8EB220);
    Check("throw: ready", f.Ready());
    Check("throw: the kunai by CBullet's launch, the bombs by CBomb's",
          LaunchFor(kClassBullet, f) == 0xBAA290 && LaunchFor(kClassGrenade, f) == 0xBB0730 &&
              LaunchFor(kClassBomb, f) == 0xBB0730 && LaunchFor(kClassAmmo, f) == 0 &&
              LaunchFor(-1, f) == 0);
    // The owner field is part of the pattern: lea rbx, [rcx+0x5A0].
    image.SetByte(kSetOwner + 18, 0xA8);
    f = FollowThrow(kSetOwner, kCraftAdjust, kBulletLaunch, kBombLaunch, kSetVelocity, kStatGetter,
                    fetch);
    Check("throw: another owner field is refused, and the throw is not ready",
          f.ownerAt == 0 && !f.Ready() && f.bulletAt == 0xBAA290);
    image.SetByte(kSetOwner + 18, 0xA0);
    // CBullet's launch keeps its own fields (+0x7D0): another one is not it.
    image.SetByte(kBulletLaunch + 75, 0x08);  // +0x7D0 -> +0x8D0
    f = FollowThrow(kSetOwner, kCraftAdjust, kBulletLaunch, kBombLaunch, kSetVelocity, kStatGetter,
                    fetch);
    Check("throw: other bytes in a launch are refused", f.bulletAt == 0 && !f.Ready());
    image.SetByte(kBulletLaunch + 75, 0x07);
    // The count and the damage are not needed to throw.
    f = FollowThrow(kSetOwner, 0, kBulletLaunch, kBombLaunch, kSetVelocity, 0, fetch);
    Check("throw: ready without the adjust and the stat", f.Ready() && !f.adjustAt && !f.statAt);
    Check("throw: nothing at a place with no code",
          !FollowThrow(0x100, 0x200, 0x300, 0x400, 0x500, 0x600, fetch).Ready());
    Check("throw: Jin's KunaiDamage is stat 0x6C at +0x4558", kKunaiDamageAt == 0x4558);
    Check("throw: damage sane", SaneDamage(50.0f) && !SaneDamage(0.0f) && !SaneDamage(-3.0f) &&
                                    !SaneDamage(1.0e9f) && !SaneDamage(NAN));

    // The matrix: its X along the line, its Z up as near as it goes, at the hand.
    const float at[3] = {-12000.0f, -670000.0f, 900.0f};
    const float level[3] = {0.0f, 2500.0f, 0.0f};
    float m[16];
    ThrowMatrix(at, level, m);
    Check("matrix: X along a level throw", Near(m[0], 0.0f) && Near(m[1], 1.0f) && Near(m[2], 0.0f));
    Check("matrix: Z up for a level throw", Near(m[8], 0.0f) && Near(m[9], 0.0f) && Near(m[10], 1.0f));
    Check("matrix: Y = Z x X (left)", Near(m[4], -1.0f) && Near(m[5], 0.0f) && Near(m[6], 0.0f));
    Check("matrix: at the hand, w 1", m[12] == at[0] && m[13] == at[1] && m[14] == at[2] &&
                                          m[15] == 1.0f && m[3] == 0.0f && m[7] == 0.0f);
    const float lobbed[3] = {1000.0f, 0.0f, 1000.0f};
    ThrowMatrix(at, lobbed, m);
    const float d = 0.70710678f;
    Check("matrix: X up the lob", Near(m[0], d) && Near(m[2], d));
    Check("matrix: Z leans back, still up", Near(m[8], -d) && Near(m[10], d));
    float dot = m[0] * m[4] + m[1] * m[5] + m[2] * m[6];
    dot += m[0] * m[8] + m[1] * m[9] + m[2] * m[10];
    Check("matrix: square", Near(dot, 0.0f));
    const float down[3] = {0.0f, 0.0f, -2000.0f};
    ThrowMatrix(at, down, m);
    Check("matrix: straight down is upright", m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f &&
                                                  m[14] == at[2]);
    const float none[3] = {0.0f, 0.0f, 0.0f};
    ThrowMatrix(at, none, m);
    Check("matrix: no line is upright", m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f);

    // A bomb's backstop fuse.
    Check("fuse: the smoke where it lands", Near(BackstopFuse(kAmmoSmoke, true, 0.8f), 0.8f));
    Check("fuse: the sticky a second after", Near(BackstopFuse(kAmmoSticky, true, 0.8f), 1.8f));
    Check("fuse: not known", Near(BackstopFuse(kAmmoSmoke, false, 0.0f), kFuseUnknown));
    Check("fuse: at least", Near(BackstopFuse(kAmmoSmoke, true, 0.01f), kFuseLeast));
    Check("fuse: at most", Near(BackstopFuse(kAmmoSticky, true, 9.0f), kFuseLongest));
    Check("fuse: not a number", Near(BackstopFuse(kAmmoSmoke, true, NAN), kFuseUnknown));

    // The log's "+N ms" from the let-go.
    Check("ms: 10 MHz", Near(static_cast<float>(MsBetween(1000000, 1120000, 10000000)), 12.0f));
    Check("ms: not known", MsBetween(0, 5, 10) == 0.0 && MsBetween(9, 5, 10) == 0.0 &&
                               MsBetween(1, 5, 0) == 0.0);
}

void TestPlan() {
    const Plan d = ParsePlan("");
    Check("plan: the default is the target, made there, at once",
          d.at == At::Target && d.way == Way::Spawn && d.fuse == 0.0f && d.lift == kLiftDefault);
    Check("plan: at start", ParsePlan("smoke at start").at == At::Start);
    Check("plan: at both, any case", ParsePlan("Smoke At BOTH").at == At::Both);
    Check("plan: thrown the old way", ParsePlan("smoke way throw").way == Way::Throw);
    Check("plan: a fuse", ParsePlan("smoke fuse 0.25").fuse == 0.25f);
    Check("plan: a fuse out of range is the default", ParsePlan("smoke fuse 5").fuse == 0.0f);
    Check("plan: an unknown place is the default", ParsePlan("smoke at moon").at == At::Target);
    Check("plan: where", AtStart(ParsePlan("smoke at both")) && AtTarget(ParsePlan("smoke at both")) &&
                             AtStart(ParsePlan("smoke at start")) &&
                             !AtTarget(ParsePlan("smoke at start")) && !AtStart(d) && AtTarget(d));
    // Beside KageKubi.h's own words, in the same file: each reads only its own.
    const std::string text = "range 10\nsmoke cost 1\nsmoke at both\nsmoke fuse 0.5\nsmoke 1\nchain 2";
    const Plan p = ParsePlan(text);
    const tsv::kagekubi::Settings s = tsv::kagekubi::Parse(true, text);
    Check("both files' words: the plan", p.at == At::Both && p.fuse == 0.5f);
    Check("both files' words: Kage-Kubi's own", s.on && s.range == 1000.0f && s.smokeCost &&
                                                     s.smoke && s.chainMs == 2000);
    Check("smoke 0 is still Kage-Kubi's", !tsv::kagekubi::Parse(true, "smoke at start smoke 0").smoke &&
                                              ParsePlan("smoke at start smoke 0").at == At::Start);
    Check("names", std::strstr(AtName(At::Start), "start") != nullptr);
}

void TestVerdicts() {
    Reading r;
    r.read = true;
    r.sameClass = true;
    r.flags = 0;
    r.slot = -1;
    r.trigger = 14400;
    r.clock = 14400;
    Check("not started yet: waiting", Judge(r, 300) == Verdict::Waiting);
    Check("never started: said", Judge(r, kStartMostMs) == Verdict::NotStarted);
    r.flags = kStartedBit;
    r.slot = 12;
    Check("started, the trigger not long passed: waiting", Judge(r, 300) == Verdict::Waiting);
    r.clock = 14400 + kStuckTicks;
    Check("started, the trigger long passed, still there: stuck", Judge(r, 600) == Verdict::Stuck);
    r.slot = -1;
    Check("left the update list: gone", Judge(r, 600) == Verdict::Gone);
    r.slot = 12;
    r.sameClass = false;
    Check("another object there now: gone", Judge(r, 600) == Verdict::Gone);
    r.read = false;
    Check("not readable: gone", Judge(r, 600) == Verdict::Gone);
    Reading none;
    none.read = true;
    none.sameClass = true;
    none.flags = kStartedBit;
    none.slot = 3;
    none.clock = 99999;
    Check("no trigger (not a bomb): waiting until the end", Judge(none, 1900) == Verdict::Waiting);
    Check("verdict names", std::strstr(VerdictName(Verdict::Stuck), "STUCK") != nullptr);
    // 2026-12-15: a bomb seen started, now off the list with its started bit cleared: it went off
    // (the log's "NOT STARTED" at 1 s for the fortress signal), not a leak.
    Reading off;
    off.read = true;
    off.sameClass = true;
    off.flags = 0;
    off.slot = -1;
    off.trigger = 165077;
    off.clock = 165783;
    Check("never seen started: still not started", Judge(off, 1000) == Verdict::NotStarted);
    off.seenStarted = true;
    Check("seen started, retired after its trigger: gone (set off)", Judge(off, 1000) == Verdict::Gone);
    Check("gone says retired", std::strstr(VerdictName(Verdict::Gone), "retired") != nullptr);
}

void TestSignalColumn() {
    Check("signal: 3, 4, 5 bombs by level", SignalBombs(0) == 3 && SignalBombs(1) == 3 && SignalBombs(2) == 4 &&
                                                SignalBombs(3) == 5 && SignalBombs(9) == 5);
    Check("signal: never past the most", SignalBombs(3) <= kSignalMostBombs);
    Check("signal: 2.5 m, then 5.5 m apart", SignalLift(0) == 250.0f && SignalLift(1) == 800.0f &&
                                                 SignalLift(4) == 2450.0f);
    Check("signal: muted long enough for the pop and the hiss", kMuteMs >= 3000);
}

// --- The game's exe -----------------------------------------------------------------------------

struct Text {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t rva = 0;
};

bool FindText(const std::vector<uint8_t>& exe, Text& t) {
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &exe[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &exe[o], 4); return v; };
    if (exe.size() < 0x400 || exe[0] != 'M' || exe[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > exe.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > exe.size()) return false;
        if (std::memcmp(&exe[s], ".text\0\0\0", 8) == 0) {
            const uint32_t virt = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
            const size_t n = virt < raw ? virt : raw;
            if (static_cast<size_t>(at) + n > exe.size()) return false;
            t = {exe.data() + at, n, rva};
            return true;
        }
    }
    return false;
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    Text text;
    Check("the exe has a .text section", FindText(exe, text));
    if (!text.data) return;
    const bool pinned = exe.size() == tsv::modswitch::kPinnedSize;
    const auto once = [&](const char* pattern, uint32_t* rva) {
        tsv::sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(text.data, text.size, p, where, 1)
                             : 0;
        *rva = n == 1 ? text.rva + static_cast<uint32_t>(where[0]) : 0;
        return n;
    };
    uint32_t spawn = 0, native = 0, fuse = 0;
    const size_t a = once(kSpawnPattern, &spawn);
    const size_t b = once(kPrimeNativePattern, &native);
    const size_t c = once(kPrimePattern, &fuse);
    const Found f = Follow(spawn, native, [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
        return text.data + (rva - text.rva);
    });
    if (pinned) {
        Check("pinned exe: the spawn's signature once, at +0xBABA70", a == 1 && spawn == kSpawn);
        Check("pinned exe: PRIME's native once, at +0xCE6880", b == 1 && native == kPrimeNative);
        Check("pinned exe: the fuse once, at +0xBB0460", c == 1 && fuse == 0xBB0460);
        Check("pinned exe: followed", f.spawn && f.prime && f.primeAt == fuse &&
                                          f.triggerAt == 0x7B0 && f.clockAt == 0x149EDF4);
    }
    // The direct throw's parts: each pattern once, at its place (the velocity setter has a twin,
    // so it is only checked at its place).
    uint32_t owner = 0, adjust = 0, bullet = 0, bomb = 0, velocity = 0, stat = 0;
    const size_t o = once(kSetOwnerPattern, &owner);
    const size_t j = once(kCraftAdjustPattern, &adjust);
    const size_t u = once(kBulletLaunchPattern, &bullet);
    const size_t m = once(kBombLaunchPattern, &bomb);
    const size_t v = once(kSetVelocityPattern, &velocity);
    const size_t g = once(kStatGetterPattern, &stat);
    const ThrowFound t = FollowThrow(kSetOwner, kCraftAdjust, kBulletLaunch, kBombLaunch,
                                     kSetVelocity, kStatGetter,
                                     [&](uint32_t rva, size_t size) -> const uint8_t* {
                                         if (rva < text.rva || rva + size > text.rva + text.size)
                                             return nullptr;
                                         return text.data + (rva - text.rva);
                                     });
    if (pinned) {
        Check("pinned exe: the owner setter once, at +0xBAC540", o == 1 && owner == kSetOwner);
        Check("pinned exe: the count adjust once, at +0x8E26C0", j == 1 && adjust == kCraftAdjust);
        Check("pinned exe: CBullet's launch once, at +0xBAA290", u == 1 && bullet == kBulletLaunch);
        Check("pinned exe: CBomb's launch once, at +0xBB0730", m == 1 && bomb == kBombLaunch);
        Check("pinned exe: the velocity setter twice (+0x591F50 and its twin)", v == 2);
        Check("pinned exe: the stat getter once, at +0x8EB220", g == 1 && stat == kStatGetter);
        Check("pinned exe: the throw followed at its places", t.Ready() && t.adjustAt && t.statAt);
    }
    std::printf("game exe: the throw's owner %zu, adjust %zu, CBullet launch %zu, CBomb launch "
                "%zu, velocity %zu, stat %zu match(es); ready at their places: %s\n",
                o, j, u, m, v, g, t.Ready() ? "yes" : "no");
    std::printf("game exe (%s build): spawn %zu match(es) +0x%X, PRIME's native %zu +0x%X, the "
                "fuse %zu +0x%X; followed: spawn %s, fuse %s (trigger +0x%X, clock +0x%X)\n",
                pinned ? "the pinned" : "another", a, spawn, b, native, c, fuse,
                f.spawn ? "yes" : "no", f.prime ? "yes" : "no", f.triggerAt, f.clockAt);
}

}  // namespace

int main(int argc, char** argv) {
    TestThisBuild();
    TestMoved();
    TestOtherBytes();
    TestClasses();
    TestMaking();
    TestThrow();
    TestPlan();
    TestVerdicts();
    TestSignalColumn();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
