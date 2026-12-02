// Enemy/actor hunt by bounded heap scan (opt-in via enemy_scan.txt).
//
// Ghost of Tsushima keeps combatant health on the actor object itself:
//   actor+0x1970  max health (float)     — written by module+0x69F600
//   actor+0x1974  current health (float) — written by module+0x69F3D0
//   actor+0x1980  current guard/block points (float, debug "dmgstepcurblkp")
//   actor vtable+0x20 returns the actor type; combatants are types 14..17
// (see docs/RE-NOTES.md "Enemy targeting"). Scene nodes are polymorphic, so an
// object starts with a pointer into the main module image, and the bone palette
// at +0x278 (or +0x38 -> rig+0x278) carries the actor's world transform, exactly
// like the camera rig scan. This probe walks a bounded window of committed
// private memory, treats every module-image pointer as an object start, keeps
// the ones with a plausible health pair whose palette root sits within 30 m of
// the last eye pose, and rechecks them 750 ms later so stable health offsets and
// live damage are visible. Nothing is ever written to game memory.

#include "game/EnemyScan.h"

#include <windows.h>
#include <share.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "common/Log.h"
#include "game/CameraProbe.h"

namespace tsv::enemy {
namespace {

// Build-pinned actor layout (v1053.9.0623.1807).
constexpr uintptr_t kHpMaxOffset = 0x1970;
constexpr uintptr_t kHpCurOffset = 0x1974;
constexpr uintptr_t kBlockOffset = 0x1980;
constexpr uintptr_t kPaletteOffset = 0x278;
constexpr uintptr_t kRigOffset = 0x38;
constexpr uintptr_t kPaletteStride = 0x40;

// Pawn vtables whose type getter (vtable+0x20) returns 14..17. The first three
// have confirmed constructor xrefs. The 0x1295xxx cluster was a static guess 0x10 too
// far: its constructors (+0xCC3850, +0xCC3620, +0xCC3520) store these three (2026-12-01,
// tools/make_signatures.py). Not yet seen on a live actor.
constexpr uintptr_t kPawnVtableRvas[] = {
    0x112DBC0, 0x11728D0, 0x1202ED0, 0x1295C88, 0x1295D48, 0x1295E08,
};

constexpr float kRadiusCm = 3000.0f;      // 30 m around the player
constexpr float kSelfRadiusCm = 60.0f;    // nearer than this is Jin's own rig
constexpr uint32_t kMaxBones = 256;       // root + nearest-bone search only
constexpr size_t kChunkBytes = 16 * 1024;
constexpr uint64_t kBytesPerPass = 1536ull * 1024 * 1024;
constexpr uint64_t kMsPerPass = 4000;
constexpr uint64_t kRegionCap = 300000;
constexpr uint64_t kObjectCap = 4000000;
constexpr int kMaxActors = 64;
constexpr int kMaxNoPos = 8;              // known-vtable actors without a palette
constexpr uintptr_t kHighStart = 0x10000000000ull;  // heap arena above 1 TB
constexpr uint64_t kRecheckDelayMs = 750;

std::atomic<bool> g_running{false};
std::thread g_thread;
std::wstring g_dir;
uintptr_t g_imageBase = 0;
uintptr_t g_imageEnd = 0;

struct Actor {
    uintptr_t object = 0;
    uintptr_t vtableRva = 0;
    uintptr_t palette = 0;
    float position[3]{};
    float distance = 0.0f;
    float nearest = 0.0f;
    float hp = 0.0f;
    float maxHp = 0.0f;
    float block = 0.0f;
    uintptr_t hpOffset = 0;   // 0 when no health pair was found
    int route = 0;            // 0 none, 1 direct palette, 2 via rig
    bool posValid = false;
    bool self = false;
    bool knownVtable = false;
};

struct Stats {
    uint64_t regions = 0;
    uint64_t bytes = 0;
    uint64_t objects = 0;
    uint64_t hpHits = 0;
    uint64_t faults = 0;
    bool limited = false;
    bool wrapped = false;
};

// No C++ objects in the SEH helpers: they must not need unwinding.
bool ReadBytesSafe(uintptr_t address, void* out, size_t size) {
    if (!address || !out || !size) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyChunk(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadableProtect(DWORD protect) {
    if ((protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_EXECUTE_WRITECOPY;
    return (protect & readable) != 0;
}

bool IsCommittedReadable(uintptr_t address) {
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) != sizeof(info)) {
        return false;
    }
    return info.State == MEM_COMMIT && ReadableProtect(info.Protect);
}

bool PlausiblePointer(uint64_t value) {
    const uintptr_t pointer = static_cast<uintptr_t>(value);
    return pointer >= 0x10000 && pointer < 0x7FFFFFFEFFFFull && (pointer & 0x7) == 0;
}

// The health pair is two adjacent floats: max at +0x1970, current at +0x1974.
bool HealthPair(float maxHp, float hp) {
    if (!std::isfinite(maxHp) || !std::isfinite(hp)) {
        return false;
    }
    return maxHp > 0.0f && maxHp <= 1.0e6f && hp >= 0.0f && hp <= maxHp + 0.5f;
}

bool ReadHealthPair(uintptr_t object, uintptr_t maxOffset, float* maxHp, float* hp) {
    float pair[2]{};
    if (!ReadBytesSafe(object + maxOffset, pair, sizeof(pair))) {
        return false;
    }
    if (!HealthPair(pair[0], pair[1])) {
        return false;
    }
    *maxHp = pair[0];
    *hp = pair[1];
    return true;
}

// One bone matrix: finite, w ~= 1, non-degenerate basis (scale/shear allowed).
bool BoneMatrixPlausible(const float m[16]) {
    for (int i = 0; i < 15; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1.0e6f) {
            return false;
        }
    }
    if (!std::isfinite(m[15]) || std::fabs(m[15] - 1.0f) > 0.01f) {
        return false;
    }
    return (std::fabs(m[0]) + std::fabs(m[5]) + std::fabs(m[10])) > 0.01f;
}

// Validates a palette and reports the root bone position plus the distance of
// the bone nearest to the head. Row-major translation is m[12..14]; the column
// layout (m[3],m[7],m[11]) is detected from the first entry, like the rig scan.
bool PalettePosition(uintptr_t palette, const float head[3], float root[3],
                     float* nearestDistance) {
    if (!palette || (palette & 0x7) != 0 || !IsCommittedReadable(palette)) {
        return false;
    }
    float first[16]{};
    if (!ReadBytesSafe(palette + kPaletteStride, first, sizeof(first)) ||
        !BoneMatrixPlausible(first)) {
        return false;
    }
    const bool column = (std::fabs(first[3]) + std::fabs(first[7]) + std::fabs(first[11])) >
                        (std::fabs(first[12]) + std::fabs(first[13]) + std::fabs(first[14]));
    float nearest = 1.0e30f;
    uint32_t bones = 0;
    for (uint32_t index = 0; index < kMaxBones; ++index) {
        float m[16]{};
        if (!ReadBytesSafe(palette + static_cast<uintptr_t>(index + 1) * kPaletteStride, m,
                           sizeof(m)) ||
            !BoneMatrixPlausible(m)) {
            break;
        }
        const float x = column ? m[3] : m[12];
        const float y = column ? m[7] : m[13];
        const float z = column ? m[11] : m[14];
        if (index == 0) {
            root[0] = x;
            root[1] = y;
            root[2] = z;
        }
        const float dx = x - head[0];
        const float dy = y - head[1];
        const float dz = z - head[2];
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance < nearest) {
            nearest = distance;
        }
        ++bones;
    }
    if (bones < 4) {
        return false;
    }
    *nearestDistance = nearest;
    return true;
}

bool KnownPawnVtable(uint64_t value) {
    for (uintptr_t rva : kPawnVtableRvas) {
        if (value == g_imageBase + rva) {
            return true;
        }
    }
    return false;
}

// Fallback when the pinned offset holds no health pair: look for any adjacent
// (max, current) float pair in the first 0x2000 bytes of the object.
uintptr_t GuessHealthOffset(uintptr_t object, float* maxHp, float* hp) {
    uint8_t buffer[0x2000];
    if (!CopyChunk(object, buffer, sizeof(buffer))) {
        return 0;
    }
    for (size_t offset = 0; offset + 8 <= sizeof(buffer); offset += 4) {
        float pair[2];
        std::memcpy(pair, buffer + offset, sizeof(pair));
        if (pair[0] < 1.0f || pair[0] > 1.0e5f) {
            continue;
        }
        if (HealthPair(pair[0], pair[1]) && pair[1] > 0.0f) {
            *maxHp = pair[0];
            *hp = pair[1];
            return offset + 4;  // current-health offset, like the pinned one
        }
    }
    return 0;
}

void InsertActor(Actor* actors, int* count, const Actor& actor) {
    for (int i = 0; i < *count; ++i) {
        if (actors[i].object == actor.object) {
            return;
        }
    }
    if (*count < kMaxActors) {
        actors[*count] = actor;
        ++*count;
    } else {
        int farthest = 0;
        for (int i = 1; i < *count; ++i) {
            if (actors[i].distance > actors[farthest].distance) {
                farthest = i;
            }
        }
        if (actor.distance < actors[farthest].distance) {
            actors[farthest] = actor;
        } else {
            return;
        }
    }
    // Keep the closest first: Jin and the nearest enemies lead the log.
    for (int a = 1; a < *count; ++a) {
        const Actor key = actors[a];
        int b = a - 1;
        while (b >= 0 && actors[b].distance > key.distance) {
            actors[b + 1] = actors[b];
            --b;
        }
        actors[b + 1] = key;
    }
}

void TryActor(uintptr_t object, uint64_t vtable, const float head[3], Stats* stats,
              Actor* actors, int* count, int* noPosCount) {
    Actor actor{};
    actor.object = object;
    actor.vtableRva = vtable - g_imageBase;
    actor.knownVtable = KnownPawnVtable(vtable);
    if (ReadHealthPair(object, kHpMaxOffset, &actor.maxHp, &actor.hp)) {
        actor.hpOffset = kHpCurOffset;
        ++stats->hpHits;
    } else {
        actor.hpOffset = GuessHealthOffset(object, &actor.maxHp, &actor.hp);
        if (actor.hpOffset) {
            ++stats->hpHits;
        }
    }
    ReadBytesSafe(object + kBlockOffset, &actor.block, sizeof(actor.block));
    if (!std::isfinite(actor.block)) {
        actor.block = 0.0f;
    }

    uint64_t field = 0;
    if (ReadBytesSafe(object + kPaletteOffset, &field, sizeof(field)) &&
        PlausiblePointer(field) &&
        PalettePosition(static_cast<uintptr_t>(field), head, actor.position, &actor.nearest)) {
        actor.palette = static_cast<uintptr_t>(field);
        actor.route = 1;
        actor.posValid = true;
    } else if (ReadBytesSafe(object + kRigOffset, &field, sizeof(field)) &&
               PlausiblePointer(field)) {
        const uintptr_t rig = static_cast<uintptr_t>(field);
        uint64_t paletteRaw = 0;
        if (ReadBytesSafe(rig + kPaletteOffset, &paletteRaw, sizeof(paletteRaw)) &&
            PlausiblePointer(paletteRaw) &&
            PalettePosition(static_cast<uintptr_t>(paletteRaw), head, actor.position,
                            &actor.nearest)) {
            actor.palette = static_cast<uintptr_t>(paletteRaw);
            actor.route = 2;
            actor.posValid = true;
        }
    }

    if (actor.posValid) {
        const float dx = actor.position[0] - head[0];
        const float dy = actor.position[1] - head[1];
        const float dz = actor.position[2] - head[2];
        actor.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        actor.self = actor.nearest < kSelfRadiusCm;
        if (actor.distance > kRadiusCm && actor.nearest > kRadiusCm) {
            return;
        }
    } else {
        // No palette: only keep confirmed pawn vtables, and cap them.
        if (!actor.knownVtable || !actor.hpOffset || *noPosCount >= kMaxNoPos) {
            return;
        }
        actor.distance = 1.0e9f;
        ++*noPosCount;
    }
    InsertActor(actors, count, actor);
}

void ScanChunk(uintptr_t base, const uint8_t* data, size_t size, const float head[3],
               Stats* stats, Actor* actors, int* count, int* noPosCount) {
    for (size_t offset = 0; offset + 8 <= size; offset += 8) {
        uint64_t raw = 0;
        std::memcpy(&raw, data + offset, 8);
        if (raw < g_imageBase || raw >= g_imageEnd) {
            continue;
        }
        ++stats->objects;
        if (stats->objects > kObjectCap) {
            stats->limited = true;
            return;
        }
        const uintptr_t object = base + offset;
        // Cheapest discriminator first: the pinned health pair, then the known
        // pawn vtables (which may carry health at a shifted offset).
        float pair[2]{};
        const bool hp = ReadBytesSafe(object + kHpMaxOffset, pair, sizeof(pair)) &&
                        HealthPair(pair[0], pair[1]);
        if (hp || KnownPawnVtable(raw)) {
            TryActor(object, raw, head, stats, actors, count, noPosCount);
        }
    }
}

void LogActor(const Actor& actor, FILE* out) {
    char line[512];
    std::snprintf(line, sizeof(line),
                  "obj=%p vt=+0x%llX%s pos=(%.1f,%.1f,%.1f) d=%.0fcm hp=%.1f/%.1f "
                  "blk=%.1f hpoff=+0x%llX route=%d self=%d palette=%p",
                  reinterpret_cast<void*>(actor.object),
                  static_cast<unsigned long long>(actor.vtableRva),
                  actor.knownVtable ? " known" : "", actor.position[0], actor.position[1],
                  actor.position[2], actor.distance, actor.hp, actor.maxHp, actor.block,
                  static_cast<unsigned long long>(actor.hpOffset), actor.route,
                  actor.self ? 1 : 0, reinterpret_cast<void*>(actor.palette));
    Log("enemy: candidate %s", line);
    if (out) {
        std::fprintf(out, "%s\n", line);
    }
}

void Recheck(const Actor* actors, int count, const float head[3], FILE* out) {
    for (int i = 0; i < count; ++i) {
        const Actor& actor = actors[i];
        float maxHp = 0.0f;
        float hp = 0.0f;
        const bool alive = actor.hpOffset &&
                           ReadHealthPair(actor.object, actor.hpOffset - 4, &maxHp, &hp);
        float position[3]{};
        float nearest = 0.0f;
        const bool posed = actor.posValid && actor.palette &&
                           PalettePosition(actor.palette, head, position, &nearest);
        const char* status = "gone";
        if (alive && posed) {
            const float dx = position[0] - actor.position[0];
            const float dy = position[1] - actor.position[1];
            const float dz = position[2] - actor.position[2];
            const bool same = hp == actor.hp && maxHp == actor.maxHp &&
                              dx * dx + dy * dy + dz * dz < 1.0f;
            status = same ? "stable" : "changed";
        } else if (alive) {
            status = "hp-only";
        }
        Log("enemy: recheck obj=%p hp=%.1f->%.1f max=%.1f->%.1f d=%.0fcm %s",
            reinterpret_cast<void*>(actor.object), actor.hp, hp, actor.maxHp, maxHp,
            actor.distance, status);
        if (out) {
            std::fprintf(out, "recheck obj=%p hp=%.1f->%.1f max=%.1f->%.1f %s\n",
                         reinterpret_cast<void*>(actor.object), actor.hp, hp, actor.maxHp,
                         maxHp, status);
        }
    }
}

// Walks committed private regions in [from, to), copying 16 KB chunks and
// testing every module-image qword as an object start. Returns the stop address.
uintptr_t SweepRange(uintptr_t from, uintptr_t to, const float head[3], Stats* stats,
                     Actor* actors, int* count, int* noPosCount, uint8_t* buffer,
                     uint64_t deadline) {
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    uintptr_t address = from;
    while (address < to) {
        if (stats->bytes >= kBytesPerPass || stats->regions >= kRegionCap ||
            stats->objects >= kObjectCap || GetTickCount64() >= deadline) {
            stats->limited = true;
            break;
        }
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) !=
            sizeof(region)) {
            address += system.dwPageSize;
            continue;
        }
        const uintptr_t regionBase = reinterpret_cast<uintptr_t>(region.BaseAddress);
        const uintptr_t regionEnd = regionBase + region.RegionSize;
        if (regionEnd <= address) {
            address += system.dwPageSize;
            continue;
        }
        const bool scan = region.State == MEM_COMMIT && region.Type == MEM_PRIVATE &&
                          region.RegionSize <= 64ull * 1024 * 1024 &&
                          ReadableProtect(region.Protect);
        if (!scan) {
            address = regionEnd;
            continue;
        }
        uintptr_t at = address > regionBase ? address : regionBase;
        ++stats->regions;
        while (at < regionEnd) {
            if (stats->bytes >= kBytesPerPass || GetTickCount64() >= deadline) {
                stats->limited = true;
                break;
            }
            size_t want = regionEnd - at;
            if (want > kChunkBytes) {
                want = kChunkBytes;
            }
            const uint64_t remaining = kBytesPerPass - stats->bytes;
            if (want > remaining) {
                want = static_cast<size_t>(remaining);
            }
            if (!CopyChunk(at, buffer, want)) {
                ++stats->faults;
            } else {
                ScanChunk(at, buffer, want, head, stats, actors, count, noPosCount);
            }
            at += want;
            stats->bytes += want;
            if (stats->objects >= kObjectCap) {
                stats->limited = true;
                break;
            }
        }
        address = at;
        if (stats->limited) {
            break;
        }
    }
    return address;
}

void Scan() {
    const uint64_t started = GetTickCount64();
    camera::EyePose pose{};
    if (!camera::GetEyePose(&pose)) {
        Log("enemy: no eye pose yet; create enemy_scan.txt during gameplay");
        return;
    }
    const float head[3] = {pose.position[0], pose.position[1], pose.position[2]};
    std::wstring path = g_dir + L"enemy_scan_" + std::to_wstring(started) + L".txt";
    char narrow[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    FILE* out = _fsopen(narrow, "w", _SH_DENYNO);
    if (!out) {
        Log("enemy: cannot open %ls", path.c_str());
        return;
    }
    std::fprintf(out, "anchor=(%.2f,%.2f,%.2f) hp=+0x%llX/+0x%llX radius=%.0fcm\n",
                 head[0], head[1], head[2], static_cast<unsigned long long>(kHpCurOffset),
                 static_cast<unsigned long long>(kHpMaxOffset), kRadiusCm);
    Log("enemy: scan anchor=(%.1f,%.1f,%.1f) image=%p..%p", head[0], head[1], head[2],
        reinterpret_cast<void*>(g_imageBase), reinterpret_cast<void*>(g_imageEnd));

    const uint64_t deadline = started + kMsPerPass;
    Stats stats{};
    Actor actors[kMaxActors]{};
    int count = 0;
    int noPosCount = 0;
    uint8_t buffer[kChunkBytes];

    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const uintptr_t minimum = reinterpret_cast<uintptr_t>(system.lpMinimumApplicationAddress);
    const uintptr_t maximum = reinterpret_cast<uintptr_t>(system.lpMaximumApplicationAddress);
    uintptr_t address = kHighStart;
    if (address < minimum || address >= maximum) {
        address = minimum;
    }
    address = SweepRange(address, maximum, head, &stats, actors, &count, &noPosCount, buffer,
                         deadline);
    if (address >= maximum && !stats.limited && stats.bytes < kBytesPerPass) {
        // Budget left after the high arena: sweep the low range too.
        stats.wrapped = true;
        SweepRange(minimum, kHighStart, head, &stats, actors, &count, &noPosCount, buffer,
                   deadline);
    }

    for (int i = 0; i < count; ++i) {
        LogActor(actors[i], out);
    }
    std::fflush(out);
    const uint64_t elapsed = GetTickCount64() - started;
    Log("enemy: pass regions=%llu bytes=%lluMB objects=%llu hpHits=%llu actors=%d "
        "faults=%llu limited=%d wrapped=%d %llums",
        static_cast<unsigned long long>(stats.regions),
        static_cast<unsigned long long>(stats.bytes / (1024 * 1024)),
        static_cast<unsigned long long>(stats.objects),
        static_cast<unsigned long long>(stats.hpHits), count,
        static_cast<unsigned long long>(stats.faults), stats.limited ? 1 : 0,
        stats.wrapped ? 1 : 0, static_cast<unsigned long long>(elapsed));

    // Stability recheck: health offsets that survive 750 ms (or tick down when
    // the player lands hits) are the usable ones.
    for (uint64_t waited = 0;
         waited < kRecheckDelayMs && g_running.load(std::memory_order_relaxed);
         waited += 50) {
        Sleep(50);
    }
    if (g_running.load(std::memory_order_relaxed)) {
        Recheck(actors, count, head, out);
    }
    std::fclose(out);
    Log("enemy: wrote %ls", path.c_str());
}

void ThreadMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const std::wstring trigger = g_dir + L"enemy_scan.txt";
    Log("enemy: watching enemy_scan.txt in %ls", g_dir.c_str());
    while (g_running.load(std::memory_order_relaxed)) {
        for (int i = 0; i < 5 && g_running.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
        if (GetFileAttributesW(trigger.c_str()) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileW(trigger.c_str());
            Scan();
        }
    }
    Log("enemy: stopped");
}

}  // namespace

void Start(const std::wstring& moduleDir) {
    if (g_running.exchange(true)) {
        return;
    }
    g_dir = moduleDir;
    HMODULE module = GetModuleHandleW(nullptr);
    auto* base = reinterpret_cast<uint8_t*>(module);
    g_imageBase = reinterpret_cast<uintptr_t>(module);
    g_imageEnd = 0;
    if (base) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                g_imageEnd = g_imageBase + nt->OptionalHeader.SizeOfImage;
            }
        }
    }
    if (g_imageEnd <= g_imageBase) {
        g_imageEnd = g_imageBase + 0x3800000;  // fallback: Got.exe image size
    }
    g_thread = std::thread(ThreadMain);
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

}  // namespace tsv::enemy
