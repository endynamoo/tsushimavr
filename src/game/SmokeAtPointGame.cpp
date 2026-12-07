#include "game/SmokeAtPointGame.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/SigScan.h"
#include "game/SmokeAtPoint.h"

namespace tsv::smokeatpoint {
namespace {

using SpawnFn = uintptr_t(__fastcall*)(int ammo, const float* matrix);
using PrimeFn = void(__fastcall*)(uintptr_t bomb, uintptr_t trigger, uintptr_t who, float seconds);

uintptr_t g_base = 0;
Found g_found;
std::atomic<SpawnFn> g_spawn{nullptr};
std::atomic<PrimeFn> g_prime{nullptr};
std::atomic<bool> g_broken{false};  // the game's code faulted once: never called again

// The made ammo whose fate is logged (Watch).
struct Made {
    uintptr_t object = 0;
    uintptr_t vtable = 0;
    uint64_t at = 0;
    int ammo = -1;
    bool early = false;  // the 0.25 s line was written
};
constexpr int kMostWatched = 4;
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
    if (g_found.prime) {
        ReadValue(m.object + g_found.triggerAt, &r.trigger);
    }
    r.clock = Clock();
    return r;
}

void LogMade(const Made& m, const Reading& r, uint64_t since, Verdict v) {
    float at[3] = {};
    const bool placed = r.read && r.sameClass && ReadValue(m.object + kPlaceAt, &at);
    Log("smoke at a point: the ammo %d made %llu ms ago (%llX): %s; started %s, list slot %d, "
        "trigger %d, clock %d (%+.2f s)%s",
        m.ammo, static_cast<unsigned long long>(since), static_cast<unsigned long long>(m.object),
        VerdictName(v), !r.read ? "?" : (r.flags & kStartedBit) ? "yes" : "NO", r.slot, r.trigger,
        r.clock,
        r.trigger != kNoTrigger ? (r.clock - r.trigger) / kTicksPerSecond : 0.0,
        placed ? "" : " (its place not read)");
    if (placed) {
        Log("smoke at a point: ... it is at (%.0f, %.0f, %.0f)", at[0], at[1], at[2]);
    }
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
}

bool Ready(bool* fused) {
    const bool spawn = g_spawn.load(std::memory_order_relaxed) != nullptr &&
                       !g_broken.load(std::memory_order_relaxed);
    if (fused) *fused = spawn && g_prime.load(std::memory_order_relaxed) != nullptr;
    return spawn;
}

uintptr_t Spawn(int ammo, const float place[3], float lift, float fuse, const char* why) {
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
    {
        std::lock_guard lock(g_lock);
        int slot = 0;
        for (int i = 0; i < kMostWatched; ++i) {
            if (!g_made[i].object) {
                slot = i;
                break;
            }
            if (g_made[i].at < g_made[slot].at) slot = i;  // full: the oldest goes
        }
        g_made[slot] = Made{object, vtable, GetTickCount64(), ammo, false};
    }
    return object;
}

void Watch() {
    std::lock_guard lock(g_lock);
    const uint64_t now = GetTickCount64();
    for (Made& m : g_made) {
        if (!m.object) continue;
        const uint64_t since = now - m.at;
        if (since < kEarlyMs) continue;
        const Reading r = ReadMade(m);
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

}  // namespace tsv::smokeatpoint
