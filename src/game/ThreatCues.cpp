#include "game/ThreatCues.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include "debug/DebugTools.h"

namespace tsv::threatcues {
namespace {

// The game's, build v1053.9.1110.1020 (as DebugTools.cpp reads them; RE-NOTES.md). Only read,
// and every read is guarded.
constexpr uintptr_t kLocalHero = 0x34DBC30;  // the samurai
constexpr uintptr_t kFeet = 0x180;           // a person's feet in the world, cm
constexpr uintptr_t kMaxHealth = 0x1970, kHealth = 0x1974;
constexpr uintptr_t kComp = 0x9C8;  // a person's melee component
// The samurai's ring of incoming attacks: +0x18B0 the first, +0x18B4 how many, 12 of 0x30 from
// +0x18B8 (a person first; +0x2C 0x7FFFFFFF while he waits his turn). DebugTools.cpp kRing.
constexpr uintptr_t kRingFirst = 0x18B0, kRingCount = 0x18B4, kRing = 0x18B8, kRingStride = 0x30;
constexpr uintptr_t kRingWaits = 0x2C;
constexpr int kRingSize = 12;

constexpr uint64_t kSeenFreshMs = 250;
constexpr uint64_t kWindowFreshMs = 300;
constexpr uint64_t kArrowFreshMs = 100;
constexpr float kWindowNearCm = 800.0f;

struct SeenSlot {
    std::atomic<uintptr_t> who{0};
    std::atomic<float> meter{0.0f};
    std::atomic<uint64_t> tick{0};
};
struct WindowSlot {
    std::atomic<uintptr_t> owner{0};
    std::atomic<uint64_t> tick{0};
};
struct ArrowSlot {
    std::atomic<uintptr_t> object{0};
    std::atomic<float> at[3] = {};
    std::atomic<float> eta{0.0f};
    std::atomic<uint64_t> tick{0};
};

SeenSlot g_seen[kSeenSlots];
WindowSlot g_windows[kWindowSlots];
std::atomic<uint32_t> g_windowNext{0};
ArrowSlot g_arrows[kArrowSlots];
std::atomic<uintptr_t> g_hitBy{0};
std::atomic<uint64_t> g_hitTick{0};

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t Base() {
    static const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return base;
}

// A living person now, at his feet: false if he is no longer a person, or down.
bool Alive(uintptr_t who, float at[3]) {
    bool down = true;
    return who && debugtools::PersonNow(who, at, &down) && !down;
}

}  // namespace

void NoteSeen(uintptr_t who, float meter) {
    if (!who || !std::isfinite(meter)) return;
    const uint64_t now = GetTickCount64();
    int pick = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < kSeenSlots; ++i) {
        if (g_seen[i].who.load(std::memory_order_relaxed) == who) {
            pick = i;
            break;
        }
        const uint64_t tick = g_seen[i].tick.load(std::memory_order_relaxed);
        if (tick < oldest) {
            oldest = tick;
            pick = i;
        }
    }
    SeenSlot& slot = g_seen[pick];
    slot.who.store(who, std::memory_order_relaxed);
    slot.meter.store(meter, std::memory_order_relaxed);
    slot.tick.store(now, std::memory_order_release);
}

void NoteWindow(uintptr_t owner) {
    if (!owner) return;
    WindowSlot& slot = g_windows[g_windowNext.fetch_add(1, std::memory_order_relaxed) % kWindowSlots];
    slot.owner.store(owner, std::memory_order_relaxed);
    slot.tick.store(GetTickCount64(), std::memory_order_release);
}

void NoteHitOnJin(uintptr_t by) {
    g_hitBy.store(by, std::memory_order_relaxed);
    g_hitTick.store(GetTickCount64(), std::memory_order_release);
}

void NoteArrow(int slot, uintptr_t object, const float place[3], float eta) {
    if (slot < 0 || slot >= kArrowSlots || !place || !std::isfinite(eta)) return;
    ArrowSlot& a = g_arrows[slot];
    a.object.store(object, std::memory_order_relaxed);
    for (int k = 0; k < 3; ++k) a.at[k].store(place[k], std::memory_order_relaxed);
    a.eta.store(eta, std::memory_order_relaxed);
    a.tick.store(GetTickCount64(), std::memory_order_release);
}

void Take(Snapshot* out, uint64_t now) {
    *out = Snapshot();
    uintptr_t jin = 0;
    if (!Read(Base() + kLocalHero, &jin, sizeof(jin)) || jin < 0x10000) return;
    float health[2] = {};  // the most, then the health
    float at[3] = {};
    if (!Read(jin + kMaxHealth, health, sizeof(health)) || !Read(jin + kFeet, at, sizeof(at)) ||
        !std::isfinite(health[0] + health[1] + at[0] + at[1] + at[2])) {
        return;
    }
    out->jin = true;
    out->most = health[0];
    out->health = health[1];
    std::memcpy(out->jinAt, at, sizeof(at));

    // Seen: onlookers whose meter for him filled lately.
    for (SeenSlot& slot : g_seen) {
        const uint64_t tick = slot.tick.load(std::memory_order_acquire);
        if (tick == 0 || now - tick > kSeenFreshMs || out->seen >= kSeenSlots) continue;
        Source& s = out->seenBy[out->seen];
        s.who = slot.who.load(std::memory_order_relaxed);
        s.value = slot.meter.load(std::memory_order_relaxed);
        if (Alive(s.who, s.at)) ++out->seen;
    }

    // Targeted: the game's ring of attacks on him, those not waiting their turn.
    const auto addAttacker = [&](uintptr_t who, bool edge) {
        for (int i = 0; i < out->attackers; ++i) {
            if (out->attacker[i].who == who) {
                out->attacker[i].edge = out->attacker[i].edge || edge;
                return;
            }
        }
        if (out->attackers >= kMostAttackers) return;
        Source& s = out->attacker[out->attackers];
        s = Source();
        s.who = who;
        s.edge = edge;
        if (Alive(who, s.at)) ++out->attackers;
    };
    uintptr_t comp = 0;
    if (Read(jin + kComp, &comp, sizeof(comp)) && comp >= 0x10000) {
        int32_t ring[2] = {};  // the first, how many
        if (Read(comp + kRingFirst, ring, sizeof(ring)) && ring[1] > 0) {
            for (int i = 0; i < ring[1] && i < kRingSize; ++i) {
                const int slot = ((ring[0] + i) % kRingSize + kRingSize) % kRingSize;
                const uintptr_t entry = comp + kRing + static_cast<uintptr_t>(slot) * kRingStride;
                uintptr_t who = 0;
                int32_t waits = 0;
                if (Read(entry, &who, sizeof(who)) && Read(entry + kRingWaits, &waits, sizeof(waits)) &&
                    who && who != jin && waits != 0x7FFFFFFF) {
                    addAttacker(who, false);
                }
            }
        }
    }
    // And enemies' hit windows opening near him (the edge: once per opening).
    static uint64_t delivered[kWindowSlots] = {};  // the headset's thread only
    for (int i = 0; i < kWindowSlots; ++i) {
        const uint64_t tick = g_windows[i].tick.load(std::memory_order_acquire);
        if (tick == 0 || now - tick > kWindowFreshMs) continue;
        const uintptr_t owner = g_windows[i].owner.load(std::memory_order_relaxed);
        float place[3] = {};
        if (!owner || owner == jin || !Alive(owner, place)) continue;
        const float dx = place[0] - at[0], dy = place[1] - at[1], dz = place[2] - at[2];
        if (dx * dx + dy * dy + dz * dz > kWindowNearCm * kWindowNearCm) continue;
        const bool edge = delivered[i] != tick;
        delivered[i] = tick;
        addAttacker(owner, edge);
    }

    // Arrows at him.
    for (ArrowSlot& slot : g_arrows) {
        const uint64_t tick = slot.tick.load(std::memory_order_acquire);
        if (tick == 0 || now - tick > kArrowFreshMs || out->arrows >= kArrowSlots) continue;
        Source& s = out->arrow[out->arrows++];
        s.who = slot.object.load(std::memory_order_relaxed);
        for (int k = 0; k < 3; ++k) s.at[k] = slot.at[k].load(std::memory_order_relaxed);
        s.value = slot.eta.load(std::memory_order_relaxed) - static_cast<float>(now - tick) * 0.001f;
    }

    // The last hit's attacker.
    out->hitTick = g_hitTick.load(std::memory_order_acquire);
    out->hitBy = g_hitBy.load(std::memory_order_relaxed);
    if (out->hitBy && out->hitTick != 0 && now - out->hitTick <= 1500) {
        bool down = false;
        out->hitByRead = debugtools::PersonNow(out->hitBy, out->hitByAt, &down);
    }
}

}  // namespace tsv::threatcues
