#include "game/KnockDownGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "game/KnockDown.h"

namespace tsv::knockdown {
namespace {

// The start of each game function, as in build v1053.9.1110.1020 (read from the exe,
// 2026-12-09). Also in tools/signature_targets.txt.
struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
// (person, velocity*): the game's own knock-down (a pooled hit, Throw, submitted).
constexpr Code kKnockDown{0x6A37A0, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B}};
// (hit, person): sets a pooled hit up on him (its vtable, a new id, the target).
constexpr Code kHitOn{0x84B800, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
// (hit, way*): Stumble, the flag 0x1000 and the way at +0xD0 (the damage step's).
constexpr Code kStumble{0x85A6D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x41}};
// (hit, where*, out*): Flinch, the flag 0x800, the place at +0xB0 and the way at +0xC0.
constexpr Code kFlinch{0x850B10, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
// (hit): applies a hit at once (the damage function and the stun).
constexpr Code kApply{0x85A960, {0x40, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x05}};
// (object): drops the last reference (vtable +0x10).
constexpr Code kRelease{0x7E0560, {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00}};
// The knock-down's pool handling (+0x6A37BF..+0x6A3819), byte for byte: the head of the free
// hits (+0x34D8208), the pool's size (+0x34D81E0), its growth (+0x4D3A60 on +0x34D81D0), the
// fallback path, the pop (taken +0x34D8230) and the call to kHitOn. Its rel32s pin the globals.
constexpr uintptr_t kPoolCode = 0x6A37BF;
constexpr uint8_t kPoolCodeBytes[] = {
    0x48, 0x8B, 0x0D, 0x42, 0x4A, 0xE3, 0x02, 0x48, 0x85, 0xC9, 0x75, 0x3B, 0x39, 0x0D, 0x0F,
    0x4A, 0xE3, 0x02, 0x74, 0x18, 0x48, 0x8D, 0x0D, 0xF6, 0x49, 0xE3, 0x02, 0xE8, 0x81, 0x02,
    0xE3, 0xFF, 0x48, 0x8B, 0x0D, 0x22, 0x4A, 0xE3, 0x02, 0x48, 0x85, 0xC9, 0x75, 0x1B, 0x0F,
    0x57, 0xC0, 0x4C, 0x8D, 0x44, 0x24, 0x20, 0x48, 0x8B, 0xD7, 0x0F, 0x29, 0x44, 0x24, 0x20,
    0x33, 0xC9, 0xE8, 0xCE, 0x70, 0x1B, 0x00, 0x33, 0xC9, 0xEB, 0x5B, 0x48, 0x8B, 0x01, 0x48,
    0x8B, 0xD3, 0xFF, 0x05, 0x1E, 0x4A, 0xE3, 0x02, 0x48, 0x89, 0x05, 0xEF, 0x49, 0xE3, 0x02};
constexpr uintptr_t kPoolHead = 0x34D8208;
constexpr uintptr_t kPoolTaken = 0x34D8230;
constexpr uintptr_t kHitRefs = 0x08;  // int, the hit's references

constexpr uintptr_t kPersonVtable = 0x113FB70;  // enemies and other people on foot
constexpr uintptr_t kHeroVtable = 0x1214EF0;
constexpr uintptr_t kLifeState = 0x3DFC;  // 0 alive, 2 downed, 3 dead
constexpr uintptr_t kHitAttacker = 0x48;
constexpr uintptr_t kHitTags = 0x78;  // the hit's reaction tags (u64), count at +0x80
constexpr uintptr_t kHitTagCount = 0x80;

using KnockDownFn = void (*)(uintptr_t person, const float* velocity);
using HitOnFn = uintptr_t (*)(uintptr_t hit, uintptr_t person);
using StumbleFn = void (*)(uintptr_t hit, const float* way);
using FlinchFn = void (*)(uintptr_t hit, const float* where, const float* out);
using ApplyFn = void (*)(uintptr_t hit);
using ReleaseFn = void (*)(uintptr_t object);

uintptr_t g_base = 0;
std::atomic<int> g_state{0};  // 0 not checked, 1 ready, -1 not as expected
std::atomic<bool> g_failed{false};
std::atomic<bool> g_flinch{false};  // the Flinch's setter is as expected
std::atomic<bool> g_heroFailed{false};  // the stumble on Jin faulted (RequestHeroStumble)

bool Read(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool Same(uintptr_t offset, const uint8_t* bytes, size_t size) {
    uint8_t got[128] = {};
    return size <= sizeof(got) && Read(g_base + offset, got, size) && std::memcmp(got, bytes, size) == 0;
}
bool Matches(const Code& code) { return Same(code.offset, code.bytes, sizeof(code.bytes)); }

template <typename F>
F Fn(const Code& code) {
    return reinterpret_cast<F>(g_base + code.offset);
}

uint32_t VtableOf(uintptr_t object) {
    uintptr_t vt = 0;
    return object && ReadValue(object, &vt) && vt >= g_base ? static_cast<uint32_t>(vt - g_base) : 0;
}

bool Ready() {
    int s = g_state.load(std::memory_order_acquire);
    if (s == 0) {
        g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const Code* codes[] = {&kHitOn, &kStumble, &kApply, &kRelease};
        bool all = true;
        // The knock-down's entry may be a hook of the mod's own (HitLog.cpp); its pool code, in the
        // same function, is checked below either way.
        uint8_t entry[sizeof(kKnockDown.bytes)] = {};
        const Entry how = Read(g_base + kKnockDown.offset, entry, sizeof(entry))
                              ? EntryOf(entry, kKnockDown.bytes, sizeof(entry))
                              : Entry::Wrong;
        if (how == Entry::Wrong) {
            Log("knockdown: +0x%llX is not as expected", static_cast<unsigned long long>(kKnockDown.offset));
            all = false;
        }
        g_flinch.store(Matches(kFlinch));
        for (const Code* c : codes) {
            if (!Matches(*c)) {
                Log("knockdown: +0x%llX is not as expected", static_cast<unsigned long long>(c->offset));
                all = false;
            }
        }
        if (!Same(kPoolCode, kPoolCodeBytes, sizeof(kPoolCodeBytes))) {
            Log("knockdown: the knock-down's hit pool code (+0x%llX) is not as expected",
                static_cast<unsigned long long>(kPoolCode));
            all = false;
        }
        s = all ? 1 : -1;
        g_state.store(s, std::memory_order_release);
        Log("knockdown: %s%s%s",
            all ? "ready: the game's own knock-down and stumble can be asked"
                : "NOT ready: the head punch keeps the Stun and knock-back",
            how == Entry::Hooked ? " (its entry carries the mod's own hook)" : "",
            g_flinch.load() ? "" : "; its Flinch is not as expected");
    }
    return s == 1 && !g_failed.load(std::memory_order_relaxed);
}

// Why `person` cannot be knocked down now, or nullptr. `hero`: Jin (the lock break's stagger,
// LockBreak.h) in place of a person on foot.
const char* Refuse(uintptr_t person, bool hero = false) {
    if (!Ready()) {
        return g_failed.load() ? "the game's knock-down faulted before (off until a restart)"
                               : "the game's knock-down is not as expected (the log says where)";
    }
    if (VtableOf(person) != (hero ? kHeroVtable : kPersonVtable)) {
        return hero ? "not Jin" : "not a person on foot";
    }
    int32_t life = 0;
    if (!ReadValue(person + kLifeState, &life) || life >= 2) {
        return "he is down or dead";
    }
    uintptr_t head = 0;
    if (!ReadValue(g_base + kPoolHead, &head) || !head) {
        return "the game's hit pool is empty";
    }
    return nullptr;
}

bool CallKnockDown(uintptr_t person, const float* velocity) {
    __try {
        Fn<KnockDownFn>(kKnockDown)(person, velocity);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// +0x6A37A0's own steps with the Stumble setter in place of the Throw's (or the Flinch's, `where`
// given): pop a free hit, set it on him, Stumble, apply, drop the reference.
bool CallStumble(uintptr_t person, const float* way, const char** why, const float* where = nullptr) {
    __try {
        auto* headAt = reinterpret_cast<uintptr_t*>(g_base + kPoolHead);
        const uintptr_t hit = *headAt;
        if (!hit) {
            *why = "the game's hit pool is empty";
            return true;
        }
        *headAt = *reinterpret_cast<uintptr_t*>(hit);
        ++*reinterpret_cast<int32_t*>(g_base + kPoolTaken);
        const uintptr_t made = Fn<HitOnFn>(kHitOn)(hit, person);
        if (!made) {
            *why = "the game made no hit";
            return true;
        }
        auto* refs = reinterpret_cast<int32_t*>(made + kHitRefs);
        ++*refs;
        if (where) {
            Fn<FlinchFn>(kFlinch)(made, where, way);
        } else {
            Fn<StumbleFn>(kStumble)(made, way);
        }
        Fn<ApplyFn>(kApply)(made);
        if (--*refs == 0) {
            Fn<ReleaseFn>(kRelease)(made);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

const char* RequestThrow(uintptr_t person, const float velocity[4]) {
    if (const char* why = Refuse(person)) {
        return why;
    }
    alignas(16) float v[4] = {velocity[0], velocity[1], velocity[2], 0.0f};
    if (!CallKnockDown(person, v)) {
        g_failed.store(true);
        Log("knockdown: the game's knock-down FAULTED on %llX: off until the game restarts",
            static_cast<unsigned long long>(person));
        return "the game's knock-down faulted";
    }
    return nullptr;
}

const char* RequestStumble(uintptr_t person, const float way[4]) {
    if (const char* why = Refuse(person)) {
        return why;
    }
    alignas(16) float w[4] = {way[0], way[1], way[2], 0.0f};
    const char* why = nullptr;
    if (!CallStumble(person, w, &why)) {
        g_failed.store(true);
        Log("knockdown: the game's stumble FAULTED on %llX: off until the game restarts",
            static_cast<unsigned long long>(person));
        return "the game's stumble faulted";
    }
    return why;
}

const char* RequestFlinch(uintptr_t person, const float where[4], const float way[4]) {
    if (const char* why = Refuse(person)) {
        return why;
    }
    if (!g_flinch.load(std::memory_order_relaxed)) {
        return "the game's flinch is not as expected";
    }
    alignas(16) float at[4] = {where[0], where[1], where[2], 1.0f};
    alignas(16) float w[4] = {way[0], way[1], way[2], 0.0f};
    const char* why = nullptr;
    if (!CallStumble(person, w, &why, at)) {
        g_failed.store(true);
        Log("knockdown: the game's flinch FAULTED on %llX: off until the game restarts",
            static_cast<unsigned long long>(person));
        return "the game's flinch faulted";
    }
    return why;
}

const char* RequestHeroStumble(uintptr_t jin, const float way[4]) {
    if (g_heroFailed.load(std::memory_order_relaxed)) {
        return "the game's stumble on Jin faulted before (off until a restart)";
    }
    if (const char* why = Refuse(jin, true)) {
        return why;
    }
    alignas(16) float w[4] = {way[0], way[1], way[2], 0.0f};
    const char* why = nullptr;
    if (!CallStumble(jin, w, &why)) {
        g_heroFailed.store(true);  // the enemies' stumble and knock-down stay
        Log("knockdown: the game's stumble FAULTED on Jin %llX: Jin's stagger off until the game "
            "restarts",
            static_cast<unsigned long long>(jin));
        return "the game's stumble on Jin faulted";
    }
    return why;
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    static std::atomic<int> lines{0};
    constexpr int kMostLines = 300;
    if (lines.load(std::memory_order_relaxed) >= kMostLines) {
        return;
    }
    if (g_base == 0) {
        g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    }
    if (VtableOf(target) != kPersonVtable) {
        return;
    }
    uint32_t flags = 0;
    if (!ReadValue(hit + kHitFlags, &flags)) {
        return;
    }
    // The statuses it carries.
    uint32_t statusMask = 0;
    char statuses[160] = "";
    size_t used = 0;
    int32_t count = 0;
    uintptr_t list = 0;
    if ((flags & kStatusFlag) && ReadValue(hit + kHitStatusCount, &count) &&
        ReadValue(hit + kHitStatuses, &list) && list && count > 0) {
        for (int i = 0; i < count && i < kMostStatuses; ++i) {
            int32_t entry[2] = {};
            if (!Read(list + i * kStatusSize, entry, sizeof(entry))) {
                break;
            }
            if (entry[0] >= 0 && entry[0] < 32) {
                statusMask |= 1u << entry[0];
            }
            if (used < sizeof(statuses)) {
                const int n = std::snprintf(statuses + used, sizeof(statuses) - used, "%s%s %.1f s",
                                            used ? ", " : "", StatusName(entry[0]), entry[1] / 1000.0f);
                used += n > 0 ? static_cast<size_t>(n) : 0;
            }
        }
    }
    if (!WorthLogging(flags, statusMask)) {
        return;
    }
    // A few lines a second at most (an explosion hits many at once: those are kept).
    static std::atomic<uint64_t> second{0};
    static std::atomic<int> inSecond{0};
    const uint64_t now = GetTickCount64() / 1000;
    if (second.exchange(now) != now) {
        inSecond.store(0);
    }
    if (inSecond.fetch_add(1) >= 8) {
        return;
    }
    lines.fetch_add(1);
    const Kind kind = KindOf(flags);
    float vec[4] = {};
    char detail[96] = "";
    if (kind == Kind::Throw && Read(hit + kHitLaunch, vec, sizeof(vec))) {
        std::snprintf(detail, sizeof(detail), ", launch (%.0f %.0f %.0f) cm/s, %.0f on the ground",
                      vec[0], vec[1], vec[2], std::sqrt(vec[0] * vec[0] + vec[1] * vec[1]));
    } else if (kind == Kind::Stumble && Read(hit + kHitStumble, vec, sizeof(vec))) {
        std::snprintf(detail, sizeof(detail), ", way (%.2f %.2f %.2f)", vec[0], vec[1], vec[2]);
    }
    uintptr_t by = 0;
    ReadValue(hit + kHitAttacker, &by);
    const uint32_t byVt = VtableOf(by);
    char tags[96] = "";
    int32_t tagCount = 0;
    uintptr_t tagList = 0;
    if (ReadValue(hit + kHitTagCount, &tagCount) && ReadValue(hit + kHitTags, &tagList) && tagList &&
        tagCount > 0) {
        size_t t = 0;
        for (int i = 0; i < tagCount && i < 4; ++i) {
            uint64_t tag = 0;
            if (!ReadValue(tagList + i * 8, &tag)) {
                break;
            }
            const int n = std::snprintf(tags + t, sizeof(tags) - t, "%s%016llX", t ? " " : "",
                                        static_cast<unsigned long long>(tag));
            t += n > 0 ? static_cast<size_t>(n) : 0;
            if (t >= sizeof(tags)) {
                break;
            }
        }
    }
    Log("stun: %llX gets %s (flags %08X%s)%s%s, by %s%s%s%s",
        static_cast<unsigned long long>(target), KindName(kind), flags, detail,
        used ? "; statuses: " : "", statuses,
        (flags & kModHitFlag) ? "the mod's hit"
        : byVt == kHeroVtable ? "Jin (the game's)"
        : byVt == kPersonVtable ? "another person"
        : by ? "something else"
             : "no one (a knock-down call, a bomb or a script)",
        *tags ? "; tags " : "", tags, lines.load() >= kMostLines ? " (the last stun: line)" : "");
}

}  // namespace tsv::knockdown
