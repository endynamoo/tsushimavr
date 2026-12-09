#include "game/WaveTrace.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "common/Log.h"

namespace tsv::wavetrace {
namespace {

constexpr uintptr_t kPersonVtable = 0x113FB70, kHeroVtable = 0x1214EF0;
// Director (RE-NOTES "Archers with melee"): +0x38 target, +0x430/+0x438 members (stride
// 0x90, [m+0x10] role), +0x450 newest wave index, +0x454 waves, +0x458 ring of 16.
constexpr uintptr_t kTarget = 0x38, kMembers = 0x430, kMemberCount = 0x438;
constexpr uintptr_t kRingIndex = 0x450, kRingCount = 0x454, kRing = 0x458;
constexpr uintptr_t kStride = 0x90, kRole = 0x10;
// A melee wave: +0x6D8/+0x6DC/+0x6E0 its times (no attack, after the first, after the
// last), +0x6F8 the most attacks, +0x730 attacks so far, +0x738/+0x73C first and last.
constexpr uintptr_t kHolder = 0x9C8, kState = 0x500, kPlace = 0x180, kHealth = 0x1974;
constexpr int kMostDirectors = 16, kMostMembersShown = 12, kMostLines = 900;
// The melee wave's vtable (+0x12A75C0; old build +0x1294FA0), and its +0x708 attackers at
// once and +0x70C attackers or closers (MoreAttackers.h "At once"). A member's instruction
// holder is [m+8], its instruction +0x50: 3 attack, 4 attacking, 2 close in, 1 hold back, 0 not
// an attacker.
constexpr uint32_t kMeleeWaveVtable = 0x12A75C0;
constexpr uintptr_t kAtOnce = 0x708, kEngaged = 0x70C, kInstructionHolder = 8, kInstruction = 0x50;

uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
std::atomic<bool> g_run{false};
std::thread g_thread;
std::mutex g_lock;
uintptr_t g_dirs[kMostDirectors] = {};
std::string g_last[kMostDirectors];
uint64_t g_lastTick[kMostDirectors] = {};
std::atomic<int> g_lines{0};
int g_actorAt = -1;  // where in a member the actor is, found by its vtable

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}
uint32_t VtableOf(uintptr_t object) {
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > g_base && vt - g_base < 0x4000000 ? static_cast<uint32_t>(vt - g_base) : 0;
}

void Remember(uintptr_t director) {
    std::lock_guard lock(g_lock);
    for (auto d : g_dirs) {
        if (d == director) {
            return;
        }
    }
    for (auto& d : g_dirs) {
        if (!d) {
            d = director;
            return;
        }
    }
    g_dirs[0] = director;  // full: the oldest goes
}

uintptr_t ActorOf(uintptr_t member) {
    if (g_actorAt >= 0) {
        const uintptr_t a = Get<uintptr_t>(member + g_actorAt, 0);
        const uint32_t vt = VtableOf(a);
        return vt == kPersonVtable || vt == kHeroVtable ? a : 0;
    }
    for (int at = 0; at < static_cast<int>(kStride); at += 8) {
        const uintptr_t a = Get<uintptr_t>(member + at, 0);
        if (VtableOf(a) == kPersonVtable) {
            g_actorAt = at;
            Log("wavetrace: a member's actor is at +0x%X", at);
            return a;
        }
    }
    return 0;
}

std::string Describe(uintptr_t dir) {
    char buf[160];
    std::string s;
    const uintptr_t target = Get<uintptr_t>(dir + kTarget, 0);
    const bool jin = VtableOf(target) == kHeroVtable;
    float at[3] = {};
    Read(target + kPlace, at, sizeof(at));
    const int index = Get<int>(dir + kRingIndex, -1), count = Get<int>(dir + kRingCount, -1);
    const uintptr_t wave = count > 0 ? Get<uintptr_t>(dir + kRing + (index & 15) * 8, 0) : 0;
    std::snprintf(buf, sizeof(buf), "target %s, wave %llX (vt +%X, ring %d/%d)", jin ? "JIN" : "other",
                  static_cast<unsigned long long>(wave), wave ? VtableOf(wave) : 0, index, count);
    s += buf;
    if (wave) {
        std::snprintf(buf, sizeof(buf), " attacks %d of %d, first %d last %d, times %.1f %.1f %.1f",
                      Get<int>(wave + 0x730, -1), Get<int>(wave + 0x6F8, -1), Get<int>(wave + 0x738, -1),
                      Get<int>(wave + 0x73C, -1), Get<float>(wave + 0x6D8, -1.0f),
                      Get<float>(wave + 0x6DC, -1.0f), Get<float>(wave + 0x6E0, -1.0f));
        s += buf;
        if (VtableOf(wave) == kMeleeWaveVtable) {
            std::snprintf(buf, sizeof(buf), ", at once %d, closing %d", Get<int>(wave + kAtOnce, -1),
                          Get<int>(wave + kEngaged, -1));
            s += buf;
        }
    }
    // Jin's incoming attacks (comp +0x18B0 first, +0x18B4 how many, 12 entries of 0x30 from
    // +0x18B8: a person; +0x18E4 0x7FFFFFFF while it waits), as +0xB14E70 walks them.
    if (jin) {
        const uintptr_t comp = Get<uintptr_t>(target + kHolder, 0);
        const int first = Get<int>(comp + 0x18B0, 0), n = Get<int>(comp + 0x18B4, -1);
        std::snprintf(buf, sizeof(buf), " | Jin's incoming %d:", n);
        s += buf;
        for (int i = 0; comp && i < n && i < 12; ++i) {
            const int slot = (first + i) % 12;
            const uintptr_t e = comp + 0x18B8 + static_cast<uintptr_t>(slot) * 0x30;
            const uintptr_t person = Get<uintptr_t>(e, 0);  // a person (+0xB14EAB: his +0x9C8)
            std::snprintf(buf, sizeof(buf), " %llX%s", static_cast<unsigned long long>(person & 0xFFFFFF),
                          Get<int>(e + 0x2C, 0) == 0x7FFFFFFF ? "(waits)" : "");
            s += buf;
        }
    }
    const uintptr_t members = Get<uintptr_t>(dir + kMembers, 0);
    const int n = Get<int>(dir + kMemberCount, 0);
    std::snprintf(buf, sizeof(buf), " | %d members:", n);
    s += buf;
    for (int i = 0; i < n && i < kMostMembersShown; ++i) {
        const uintptr_t m = members + i * kStride;
        const int role = Get<int>(m + kRole, -9);
        const uintptr_t actor = ActorOf(m);
        const uintptr_t holder = actor ? Get<uintptr_t>(actor + kHolder, 0) : 0;
        float there[3] = {};
        const bool placed = actor && Read(actor + kPlace, there, sizeof(there));
        const float d = placed ? std::sqrt((there[0] - at[0]) * (there[0] - at[0]) +
                                           (there[1] - at[1]) * (there[1] - at[1])) / 100.0f
                               : -1.0f;
        const uintptr_t told = Get<uintptr_t>(m + kInstructionHolder, 0);
        // The distance in whole metres, so a line is not written for every step.
        std::snprintf(buf, sizeof(buf), " [%llX r%d i%d s%d hp%.0f %.0fm]",
                      static_cast<unsigned long long>(actor & 0xFFFFFF), role,
                      told ? Get<int>(told + kInstruction, -9) : -9,
                      holder ? Get<int>(holder + kState, -9) : -9,
                      actor ? Get<float>(actor + kHealth, -1.0f) : -1.0f, d);
        s += buf;
    }
    return s;
}

void Loop() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (char* slash = std::strrchr(path, 0x5C)) {  // the last backslash
        slash[1] = 0;
    }
    std::strncat(path, "wave_trace.txt", MAX_PATH - std::strlen(path) - 1);
    while (g_run.load()) {
        const bool on = switches::SwitchOnAt(std::filesystem::path(path).wstring());
        if (g_on.exchange(on) != on) {
            g_lines.store(0);
            Log("wavetrace: wave_trace.txt: trace the enemy directors' waves and roles: %s",
                on ? "ON" : "off");
        }
        if (on) {
            uintptr_t dirs[kMostDirectors];
            {
                std::lock_guard lock(g_lock);
                std::memcpy(dirs, g_dirs, sizeof(dirs));
            }
            const uint64_t now = GetTickCount64();
            for (int i = 0; i < kMostDirectors; ++i) {
                if (!dirs[i] || g_lines.load() >= kMostLines) {
                    continue;
                }
                const std::string s = Describe(dirs[i]);
                if (s != g_last[i] || now - g_lastTick[i] >= 5000) {
                    g_last[i] = s;
                    g_lastTick[i] = now;
                    g_lines.fetch_add(1);
                    Log("wavetrace: dir %llX %s", static_cast<unsigned long long>(dirs[i]), s.c_str());
                }
            }
        }
        Sleep(500);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_run.store(true);
    g_thread = std::thread(Loop);
}

void Remove() {
    g_run.store(false);
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

void OnWave(bool arrow, uintptr_t director, uintptr_t from, int melee, int archers) {
    Remember(director);
    if (!g_on.load(std::memory_order_relaxed) || g_lines.fetch_add(1) >= kMostLines) {
        return;
    }
    Log("wavetrace: %s wave on dir %llX from +%llX: %d melee, %d archers", arrow ? "ARROW" : "MELEE",
        static_cast<unsigned long long>(director), static_cast<unsigned long long>(from), melee,
        archers);
}

}  // namespace tsv::wavetrace
