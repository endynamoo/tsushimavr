#include "game/SmokeAtPointGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/SigScan.h"
#include "feature/Feature.h"
#include "game/SmokeAtPoint.h"
#include "game/TorsoGadgets.h"

namespace tsv::smokeatpoint {
namespace {

using SpawnFn = uintptr_t(__fastcall*)(int ammo, const float* matrix);
using PrimeFn = void(__fastcall*)(uintptr_t bomb, uintptr_t trigger, uintptr_t who, float seconds);

uintptr_t g_base = 0;
Found g_found;
std::atomic<SpawnFn> g_spawn{nullptr};
std::atomic<PrimeFn> g_prime{nullptr};
std::atomic<bool> g_broken{false};  // the game's code faulted once: never called again

// The direct throw (SmokeAtPoint.h "Thrown from the hand").
using SetOwnerFn = void(__fastcall*)(uintptr_t ammo, uintptr_t owner);
using SetVelocityFn = void(__fastcall*)(uintptr_t ammo, const float* velocity);
using LaunchFn = void(__fastcall*)(uintptr_t ammo);
using AdjustFn = void(__fastcall*)(uintptr_t hero, int kind, int delta, uint64_t reason, bool flag,
                                   bool spill);
ThrowFound g_throw;
std::atomic<bool> g_throwBroken{false};  // a faulted owner, velocity or launch: the old throw
std::atomic<bool> g_adjustBroken{false};
std::atomic<uintptr_t> g_launching{0};

// The made ammo whose fate is logged (Watch).
struct Made {
    uintptr_t object = 0;
    uintptr_t vtable = 0;
    uint64_t at = 0;
    int ammo = -1;
    bool early = false;  // the 0.25 s line was written
    bool seenStarted = false;  // started on the update list at the spawn or a later reading
    const char* label = "smoke at a point";  // the log's: Kage-Kubi's smoke, or a gadget throw
};
constexpr int kMostWatched = 12;  // a signal column is up to 5 at once
constexpr uint64_t kEarlyMs = 250;
constexpr uint64_t kWatchMostMs = 2000;
std::mutex g_lock;
Made g_made[kMostWatched];

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteInt(uintptr_t address, int32_t value) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's calls, each behind its own handler (no C++ objects in these frames).
bool CallSpawn(SpawnFn spawn, int ammo, const float* matrix, uintptr_t* out) {
    __try {
        *out = spawn(ammo, matrix);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0;
        return false;
    }
}

bool CallPrime(PrimeFn prime, uintptr_t bomb, uintptr_t trigger, float seconds) {
    __try {
        prime(bomb, trigger, 0, seconds);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallSetOwner(SetOwnerFn fn, uintptr_t ammo, uintptr_t owner) {
    __try {
        fn(ammo, owner);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallSetVelocity(SetVelocityFn fn, uintptr_t ammo, const float* velocity) {
    __try {
        fn(ammo, velocity);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallLaunch(LaunchFn fn, uintptr_t ammo) {
    __try {
        fn(ammo);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallAdjust(AdjustFn fn, uintptr_t hero, int kind, int delta) {
    __try {
        fn(hero, kind, delta, 0, false, false);  // no spill: Jin's own count, the HUD's
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteBytes(uintptr_t address, const void* value, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(reinterpret_cast<void*>(address), value, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The image's .text, from its own headers.
bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) {
            return false;
        }
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The only place of `pattern` in .text, or 0 (none, or more than one); `count` how many.
uint32_t FindOnce(uint32_t textBegin, uint32_t textSize, const char* pattern, size_t* count) {
    sigs::Pattern p;
    size_t where[2] = {};
    *count = sigs::Parse(pattern, p)
                 ? sigs::FindAll(reinterpret_cast<const uint8_t*>(g_base + textBegin), textSize,
                                 p, where, 1)
                 : 0;
    return *count == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
}

int32_t Clock() {
    int32_t clock = 0;
    return g_found.prime && ReadValue(g_base + g_found.clockAt, &clock) ? clock : 0;
}

int ClassOf(uintptr_t object, uintptr_t* vtableOut) {
    uintptr_t vtable = 0, getter = 0;
    uint8_t code[6] = {};
    if (!ReadValue(object, &vtable) || !ReadValue(vtable + 0x20, &getter) ||
        !ReadValue(getter, &code)) {
        return -1;
    }
    if (vtableOut) *vtableOut = vtable;
    return ClassFromGetter(code);
}

Reading ReadMade(const Made& m) {
    Reading r;
    uintptr_t vtable = 0;
    r.read = ReadValue(m.object, &vtable) && ReadValue(m.object + kFlagsAt, &r.flags) &&
             ReadValue(m.object + kListSlotAt, &r.slot);
    r.sameClass = r.read && vtable == m.vtable;
    r.seenStarted = m.seenStarted;
    if (g_found.prime) {
        ReadValue(m.object + g_found.triggerAt, &r.trigger);
    }
    r.clock = Clock();
    return r;
}

void LogMade(const Made& m, const Reading& r, uint64_t since, Verdict v) {
    float at[3] = {};
    const bool placed = r.read && r.sameClass && ReadValue(m.object + kPlaceAt, &at);
    Log("%s: the ammo %d made %llu ms ago (%llX): %s; started %s, list slot %d, "
        "trigger %d, clock %d (%+.2f s)%s",
        m.label, m.ammo, static_cast<unsigned long long>(since),
        static_cast<unsigned long long>(m.object),
        VerdictName(v), !r.read ? "?" : (r.flags & kStartedBit) ? "yes" : "NO", r.slot, r.trigger,
        r.clock,
        r.trigger != kNoTrigger ? (r.clock - r.trigger) / kTicksPerSecond : 0.0,
        placed ? "" : " (its place not read)");
    if (placed) {
        Log("%s: ... it is at (%.0f, %.0f, %.0f)", m.label, at[0], at[1], at[2]);
    }
}

// A made ammo, watched for the log (Watch).
void Keep(uintptr_t object, uintptr_t vtable, int ammo, const char* label, bool started = false) {
    std::lock_guard lock(g_lock);
    int slot = 0;
    for (int i = 0; i < kMostWatched; ++i) {
        if (!g_made[i].object) {
            slot = i;
            break;
        }
        if (g_made[i].at < g_made[slot].at) slot = i;  // full: the oldest goes
    }
    g_made[slot] = Made{object, vtable, GetTickCount64(), ammo, false, started, label};
}

// The direct throw's parts (SmokeAtPoint.h "Thrown from the hand"): each at its place, else by
// its signature (the velocity setter has a twin, so only at its place). Logged found or not.
template <typename Fetch>
void InstallThrow(uint32_t textBegin, uint32_t textSize, bool spawn, Fetch&& fetch) {
    ThrowFound t = FollowThrow(kSetOwner, kCraftAdjust, kBulletLaunch, kBombLaunch, kSetVelocity,
                               kStatGetter, fetch);
    const char* how[5] = {"at its place", "at its place", "at its place", "at its place",
                          "at its place"};
    const auto search = [&](uint32_t* at, const char* pattern, size_t size, int k) {
        if (*at) return;
        size_t count = 0;
        const uint32_t found = FindOnce(textBegin, textSize, pattern, &count);
        if (found && Matches(fetch(found, size), pattern, size)) {
            *at = found;
            how[k] = "by its signature";
        }
    };
    search(&t.ownerAt, kSetOwnerPattern, kSetOwnerSize, 0);
    search(&t.adjustAt, kCraftAdjustPattern, kCraftAdjustSize, 1);
    search(&t.bulletAt, kBulletLaunchPattern, kBulletLaunchSize, 2);
    search(&t.bombAt, kBombLaunchPattern, kBombLaunchSize, 3);
    search(&t.statAt, kStatGetterPattern, kStatGetterSize, 4);
    g_throw = t;
    const auto name = [](uint32_t at) { return at ? "found" : "NOT found"; };
    Log("gadget throw: the ammo's owner setter %s +0x%X (%s), CBullet's launch %s +0x%X, the "
        "bombs' launch %s +0x%X (%s), the velocity setter %s +0x%X (at its place only), the "
        "spawn %s: a gadget let go %s",
        name(t.ownerAt), t.ownerAt ? t.ownerAt : kSetOwner, how[0], name(t.bulletAt),
        t.bulletAt ? t.bulletAt : kBulletLaunch, name(t.bombAt), t.bombAt ? t.bombAt : kBombLaunch,
        how[2], name(t.velocityAt), kSetVelocity, spawn ? "found" : "NOT found",
        t.Ready() && spawn ? "is made at the hand on the game's next frame and launched along it "
                             "(no quick-fire tool, no RB, no throw animation)"
                           : "is thrown the old way (the quick-fire tool, then RB and the game's "
                             "throw animation, about 0.8 s late)");
    Log("gadget throw: the game's count adjust %s +0x%X (%s): %s; Jin's KunaiDamage (stat 0x%X, "
        "+0x%X) %s through the stat getter +0x%X",
        name(t.adjustAt), t.adjustAt ? t.adjustAt : kCraftAdjust, how[1],
        t.adjustAt ? "each throw spends one the game's way, and the HUD's counter follows"
                   : "each throw's count is written straight (the HUD may show the old one until "
                     "its next change)",
        kKunaiDamageStat, kKunaiDamageAt, t.statAt ? "read" : "NOT read (other bytes)",
        t.statAt ? t.statAt : kStatGetter);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("smoke at a point: NOT found (the game's .text not read): Kage-Kubi throws the smoke "
            "bomb the old way");
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < textBegin ||
            static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(textBegin) + textSize) {
            return nullptr;
        }
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    Found f = Follow(kSpawn, kPrimeNative, fetch);
    const char* spawnHow = "at its place";
    const char* primeHow = "at its place";
    size_t spawnCount = 1, primeCount = 1;
    if (!f.spawn || !f.prime) {
        uint32_t spawnAt = kSpawn, nativeAt = kPrimeNative;
        if (!f.spawn) {
            spawnHow = "by its signature";
            spawnAt = FindOnce(textBegin, textSize, kSpawnPattern, &spawnCount);
        }
        if (!f.prime) {
            primeHow = "by its signature";
            nativeAt = FindOnce(textBegin, textSize, kPrimeNativePattern, &primeCount);
        }
        f = Follow(spawnAt, nativeAt, fetch);
    }
    if (f.prime && f.clockAt >= image) {
        f.prime = false;  // the clock must be the image's own
    }
    g_found = f;
    if (f.spawn) {
        g_spawn.store(reinterpret_cast<SpawnFn>(base + f.spawnAt), std::memory_order_relaxed);
    }
    if (f.spawn && f.prime) {
        g_prime.store(reinterpret_cast<PrimeFn>(base + f.primeAt), std::memory_order_relaxed);
    }
    if (f.spawn) {
        Log("smoke at a point: the game's ammo spawn found +0x%X (%s; kinds 0 to %d, the smoke "
            "bomb %d): Kage-Kubi's smoke bomb is made where it goes off, with no throw",
            f.spawnAt, spawnHow, f.mostKind, kAmmoSmoke);
    } else {
        Log("smoke at a point: the game's ammo spawn NOT found (not at +0x%X, its signature "
            "matches %zu places): Kage-Kubi throws the smoke bomb the old way",
            kSpawn, spawnCount);
    }
    if (f.spawn && f.prime) {
        Log("smoke at a point: the bomb's fuse found +0x%X through PRIME's native +0x%X (%s; "
            "the trigger time at the bomb +0x%X, the clock +0x%X): a made bomb goes off at once",
            f.primeAt, f.nativeAt, primeHow, f.triggerAt, f.clockAt);
    } else if (f.spawn) {
        Log("smoke at a point: the bomb's fuse NOT found (PRIME's native not at +0x%X, its "
            "signature matches %zu places, or the fuse has other bytes): a made bomb is NOT fused "
            "and may never go off, so Kage-Kubi throws the smoke bomb the old way",
            kPrimeNative, primeCount);
    }
    InstallThrow(textBegin, textSize, f.spawn, fetch);
}

bool Ready(bool* fused) {
    const bool spawn = g_spawn.load(std::memory_order_relaxed) != nullptr &&
                       !g_broken.load(std::memory_order_relaxed);
    if (fused) *fused = spawn && g_prime.load(std::memory_order_relaxed) != nullptr;
    return spawn;
}

// Silent bombs (SmokeAtPoint.h kMuteMs): written on the game's thread, read by the audio hook.
constexpr int kMostMuted = 16;
std::atomic<uint64_t> g_muteOwner[kMostMuted] = {};
std::atomic<uint64_t> g_muteUntil[kMostMuted] = {};
std::atomic<uint32_t> g_muteDrops{0};

void MuteKeep(uintptr_t object) {
    const uint64_t now = GetTickCount64();
    int pick = 0;
    uint64_t oldest = ~0ull;
    for (int i = 0; i < kMostMuted; ++i) {
        const uint64_t until = g_muteUntil[i].load(std::memory_order_relaxed);
        if (until <= now) {
            pick = i;
            break;
        }
        if (until < oldest) {
            oldest = until;
            pick = i;
        }
    }
    g_muteUntil[pick].store(0, std::memory_order_relaxed);
    g_muteOwner[pick].store(object, std::memory_order_relaxed);
    g_muteUntil[pick].store(now + kMuteMs, std::memory_order_release);
}

uintptr_t Spawn(int ammo, const float place[3], float lift, float fuse, const char* why, bool silent) {
    const SpawnFn spawn = g_spawn.load(std::memory_order_relaxed);
    if (!spawn || g_broken.load(std::memory_order_relaxed)) {
        return 0;
    }
    if (!KindTaken(ammo, g_found.mostKind) || !place || !PlaceSane(place)) {
        Log("smoke at a point: ammo %d at %s for %s: not made (%s)", ammo,
            place ? "a place" : "no place", why,
            !KindTaken(ammo, g_found.mostKind) ? "a kind the spawn does not take"
                                               : "the place is not sane");
        return 0;
    }
    float matrix[16];
    Matrix(place, lift, matrix);
    uintptr_t object = 0;
    if (!CallSpawn(spawn, ammo, matrix, &object)) {
        g_broken.store(true, std::memory_order_relaxed);
        Log("smoke at a point: the game's spawn FAULTED for ammo %d (%s): never called again "
            "this session",
            ammo, why);
        return 0;
    }
    if (!object) {
        Log("smoke at a point: the game made nothing for ammo %d at (%.0f, %.0f, %.0f) (%s): "
            "its template not loaded here, or not an ammo",
            ammo, place[0], place[1], place[2], why);
        return 0;
    }
    uintptr_t vtable = 0;
    const int classId = ClassOf(object, &vtable);
    const PrimeFn prime = g_prime.load(std::memory_order_relaxed);
    const char* fused = "no fuse (not a bomb)";
    int32_t trigger = kNoTrigger;
    const int32_t clock = Clock();
    if (Fuses(classId) && prime) {
        const uintptr_t at = object + g_found.triggerAt;
        if (!CallPrime(prime, object, at, fuse)) {
            g_prime.store(nullptr, std::memory_order_relaxed);
            fused = "the game's fuse FAULTED (never called again)";
        } else {
            fused = "fused by the game's PRIME";
        }
        ReadValue(at, &trigger);
        if (trigger == kNoTrigger && clock != 0) {
            // The game's fuse refused it (its check +0x846CE0): its trigger written as PRIME
            // would have, so the per-frame call still sets it off.
            const int32_t made = FuseAt(clock, fuse, kNoTrigger);
            fused = WriteInt(at, made) ? "the game's PRIME did NOT take: its trigger written"
                                       : "NOT fused (the game's PRIME did not take, the write failed)";
            ReadValue(at, &trigger);
        }
    } else if (Fuses(classId)) {
        fused = "NOT fused (the fuse not found)";
    }
    uint8_t flags = 0;
    uintptr_t prefab = 0;
    ReadValue(object + kFlagsAt, &flags);
    ReadValue(object + kPrefabAt, &prefab);
    Log("smoke at a point: ammo %d MADE at (%.0f, %.0f, %.0f) for %s, no throw: %llX, %s (0x%X); "
        "%s, its trigger %d, the clock %d (%.2f s); started %s; its smoke prefab (+0x%X) %s",
        ammo, place[0], place[1], place[2] + lift, why, static_cast<unsigned long long>(object),
        ClassName(classId), classId, fused, trigger, clock,
        trigger != kNoTrigger ? (trigger - clock) / kTicksPerSecond : 0.0,
        (flags & kStartedBit) ? "yes" : "not yet", kPrefabAt, prefab ? "set" : "EMPTY");
    if (silent) MuteKeep(object);
    Keep(object, vtable, ammo, silent ? "smoke at a point (silent)" : "smoke at a point",
         (flags & kStartedBit) != 0);
    return object;
}

bool Muted(uint64_t owner) {
    if (!owner) return false;
    const uint64_t now = GetTickCount64();
    for (int i = 0; i < kMostMuted; ++i) {
        if (g_muteOwner[i].load(std::memory_order_relaxed) == owner &&
            now < g_muteUntil[i].load(std::memory_order_acquire)) {
            g_muteDrops.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
    }
    return false;
}

uint32_t MutedDrops() { return g_muteDrops.load(std::memory_order_relaxed); }

int SignalColumn(const float place[3], int level, const char* why) {
    if (!Ready()) return 0;
    int made = 0;
    const int bombs = std::min(SignalBombs(level), kSignalMostBombs);
    for (int k = 0; k < bombs; ++k) {
        if (Spawn(kAmmoSmoke, place, SignalLift(k), 0.5f, why, true)) ++made;
    }
    return made;
}

void Watch() {
    std::lock_guard lock(g_lock);
    const uint64_t now = GetTickCount64();
    for (Made& m : g_made) {
        if (!m.object) continue;
        const uint64_t since = now - m.at;
        if (since < kEarlyMs) continue;
        const Reading r = ReadMade(m);
        if (r.read && r.sameClass && (r.flags & kStartedBit) && r.slot >= 0) m.seenStarted = true;
        const Verdict v = Judge(r, since);
        if (v != Verdict::Waiting || since >= kWatchMostMs) {
            LogMade(m, r, since, v);
            m = Made{};
        } else if (!m.early) {
            m.early = true;
            LogMade(m, r, since, v);
        }
    }
}

int TemplateLoaded(int ammo) {
    if (!g_found.spawn || !g_found.kindSlotsAt || !g_found.slotsAt || ammo < 0 ||
        ammo > g_found.mostKind) {
        return -1;
    }
    int32_t slot = -1;
    if (!ReadValue(g_base + g_found.kindSlotsAt + static_cast<uintptr_t>(ammo) * 4, &slot) || slot < 0 ||
        slot > kMostSlot) {
        return -1;
    }
    uintptr_t held = 0;
    if (!ReadValue(g_base + g_found.slotsAt + static_cast<uintptr_t>(slot) * 8, &held)) return -1;
    return held ? 1 : 0;
}

bool ThrowReady() {
    return Ready() && g_throw.Ready() && !g_throwBroken.load(std::memory_order_relaxed);
}

uintptr_t Launching() { return g_launching.load(std::memory_order_acquire); }

bool SetVelocity(uintptr_t object, const float velocity[3]) {
    if (!object || !velocity || !g_throw.velocityAt || g_throwBroken.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t vtable = 0, slot = 0;
    if (!ReadValue(object, &vtable) || !ReadValue(vtable + kVtableSetVelocity, &slot) ||
        slot != g_base + g_throw.velocityAt) {
        return false;
    }
    alignas(16) float v[4] = {velocity[0], velocity[1], velocity[2], 0.0f};
    if (!std::isfinite(v[0] + v[1] + v[2])) return false;
    return CallSetVelocity(reinterpret_cast<SetVelocityFn>(slot), object, v);
}

ThrowMade Throw(const ThrowAsk& ask) {
    namespace tg = torsogadgets;
    ThrowMade made;
    const SpawnFn spawn = g_spawn.load(std::memory_order_relaxed);
    if (!ThrowReady() || !spawn) {
        made.fail = "the direct throw is not ready (a part not found, or the game's code faulted)";
        return made;
    }
    const float lineLength = tg::Length(ask.line);
    if (!KindTaken(ask.ammo, g_found.mostKind) || !PlaceSane(ask.place) || !ask.thrower ||
        !(lineLength > 1.0e-4f) || !std::isfinite(lineLength)) {
        made.fail = !KindTaken(ask.ammo, g_found.mostKind) ? "a kind the spawn does not take"
                    : !PlaceSane(ask.place)                 ? "the hand's place is not sane"
                    : !ask.thrower                          ? "Jin is not known"
                                                            : "no line from the hand";
        return made;
    }
    const float dir[3] = {ask.line[0] / lineLength, ask.line[1] / lineLength,
                          ask.line[2] / lineLength};
    const float pointing[3] = {dir[0] * 1000.0f, dir[1] * 1000.0f, dir[2] * 1000.0f};
    float matrix[16];
    ThrowMatrix(ask.place, pointing, matrix);
    uintptr_t object = 0;
    if (!CallSpawn(spawn, ask.ammo, matrix, &object)) {
        g_broken.store(true, std::memory_order_relaxed);
        made.fail = "the game's spawn FAULTED (never called again this session)";
        return made;
    }
    if (!object) {
        made.fail = "the game made nothing (its template not loaded here)";
        return made;
    }
    uintptr_t vtable = 0, launchSlot = 0, velocitySlot = 0;
    made.classId = ClassOf(object, &vtable);
    const uint32_t launch = LaunchFor(made.classId, g_throw);
    if (!launch || !ReadValue(vtable + kVtableLaunch, &launchSlot) ||
        launchSlot != g_base + launch || !ReadValue(vtable + kVtableSetVelocity, &velocitySlot) ||
        velocitySlot != g_base + g_throw.velocityAt) {
        // Made but not launched: it stays where it is (a kunai in the air, a bomb at the hand).
        made.fail = "its class is not one the direct throw launches (or other launches in its "
                    "vtable): left unlaunched";
        made.object = 0;
        Keep(object, vtable, ask.ammo, ask.label ? ask.label : "gadget throw (NOT launched)");
        return made;
    }
    made.object = object;
    // The owner first, as FIRE_AMMO does: its hits are Jin's, and it ignores him.
    const auto setOwner = reinterpret_cast<SetOwnerFn>(g_base + g_throw.ownerAt);
    if (!CallSetOwner(setOwner, object, ask.thrower)) {
        g_throwBroken.store(true, std::memory_order_relaxed);
    }
    uintptr_t owner = 0;
    made.owner = ReadValue(object + kOwnerAt, &owner) && owner == ask.thrower;
    // The kunai's hit: Jin's KunaiDamage, as its script would set it (+0xCE5CD0).
    if (made.classId == kClassBullet) {
        uint8_t on = 0;
        ReadValue(object + kAttackOnAt, &on);
        float damage = 0.0f;
        if (on) {
            made.attack = 2;
            ReadValue(object + kAttackDamageAt, &made.damage);
        } else if (ask.bulletDamage >= 0.0f ? (damage = ask.bulletDamage, SaneDamage(damage))
                                            : (g_throw.statAt && ReadValue(ask.thrower + kKunaiDamageAt, &damage) &&
                                               SaneDamage(damage))) {
            const float second = 0.0f;
            const uint8_t one = 1;
            if (WriteBytes(object + kAttackDamageAt, &damage, sizeof(damage)) &&
                WriteBytes(object + kAttackSecondAt, &second, sizeof(second)) &&
                WriteBytes(object + kAttackOnAt, &one, sizeof(one))) {
                made.attack = 1;
                made.damage = damage;
            }
        }
    }
    ReadValue(object + kOwnSpeedAt, &made.ownSpeed);
    ReadValue(object + kThrowSpeedAt, &made.throwSpeed);
    made.speed = ask.exactSpeed > 0.0f && std::isfinite(ask.exactSpeed)
                     ? ask.exactSpeed
                     : tg::ThrowSpeed(made.ownSpeed, made.throwSpeed, ask.least);
    alignas(16) float v[4] = {dir[0] * made.speed, dir[1] * made.speed, dir[2] * made.speed, 0.0f};
    const auto setVelocity = reinterpret_cast<SetVelocityFn>(velocitySlot);
    const int32_t arrived = 0;  // no target: never steered back to one (as the bow's arrows)
    if (!CallSetVelocity(setVelocity, object, v) ||
        !WriteBytes(object + kArrivalAt, &arrived, sizeof(arrived))) {
        g_throwBroken.store(true, std::memory_order_relaxed);
    }
    // A bomb's backstop fuse: where it first comes down to his feet's height.
    if (Fuses(made.classId)) {
        float gravity[3] = {};
        ReadValue(object + 0x370, &gravity);
        const float pull = std::isfinite(gravity[2]) && gravity[2] < -1.0f ? gravity[2] : -980.0f;
        float landing[3] = {}, seconds = 0.0f;
        const bool known = tg::LandingPoint(ask.place, v, pull, ask.groundZ, 10.0f, landing,
                                            &seconds);
        const float fuse = BackstopFuse(ask.ammo, known, seconds);
        const PrimeFn prime = g_prime.load(std::memory_order_relaxed);
        if (prime && CallPrime(prime, object, object + g_found.triggerAt, fuse)) {
            made.fuse = fuse;
        }
    }
    g_launching.store(object, std::memory_order_release);
    const bool launched = CallLaunch(reinterpret_cast<LaunchFn>(launchSlot), object);
    g_launching.store(0, std::memory_order_release);
    if (!launched) {
        g_throwBroken.store(true, std::memory_order_relaxed);
        made.fail = "its launch FAULTED (the direct throw is off for this session)";
    }
    // Another machine's launch would solve its own flight: given again if it did.
    float now[3] = {};
    if (ReadValue(object + kVelocityAt, &now) &&
        (std::fabs(now[0] - v[0]) > 1.0f || std::fabs(now[1] - v[1]) > 1.0f ||
         std::fabs(now[2] - v[2]) > 1.0f)) {
        made.velocityKept = false;
        CallSetVelocity(setVelocity, object, v);
    }
    std::memcpy(made.velocity, v, sizeof(made.velocity));
    uint8_t flag = 0, flags = 0;
    made.launched = ReadValue(object + kLaunchedAt, &flag) && flag != 0;
    made.started = ReadValue(object + kFlagsAt, &flags) && (flags & kStartedBit) != 0;
    Keep(object, vtable, ask.ammo, ask.label ? ask.label : "gadget throw", made.started);
    return made;
}

bool Spend(uintptr_t jin, int kind) { return Adjust(jin, kind, -1); }

bool Adjust(uintptr_t jin, int kind, int delta) {
    if (!g_throw.adjustAt || !jin || g_adjustBroken.load(std::memory_order_relaxed) || kind < 0 ||
        kind >= 0x13 || delta == 0) {
        return false;
    }
    if (!CallAdjust(reinterpret_cast<AdjustFn>(g_base + g_throw.adjustAt), jin, kind, delta)) {
        g_adjustBroken.store(true, std::memory_order_relaxed);
        Log("gadget throw: the game's count adjust FAULTED: counts are written straight from now");
        return false;
    }
    return true;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "smokeatpoint"; }
    // Kage-Kubi's smoke bomb made at a point: found now, logged.
    bool Install(const feature::InstallCtx& c) override {
        smokeatpoint::Install(c.base);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::smokeatpoint
