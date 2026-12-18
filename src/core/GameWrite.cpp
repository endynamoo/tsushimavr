#include "core/GameWrite.h"

#include <windows.h>

#include <cstring>

#include "common/Log.h"

// The memory gate (GameWrite.h, docs/MEMORY-SAFETY.md).
namespace tsv::game {

namespace {

std::atomic<uint32_t> g_generation{1};
std::atomic<uint64_t> g_refusals{0};

// The refusal log's table: one slot per site (by the site string's address), fixed.
constexpr int kSites = 64;
constexpr uint64_t kSiteEveryMs = 10000;
struct SiteSlot {
    std::atomic<const char*> site{nullptr};
    std::atomic<uint64_t> lastMs{0};
    std::atomic<uint32_t> since{0};  // refusals not logged since the last line
};
SiteSlot g_sites[kSites];
SiteSlot g_overflow;

SiteSlot& SlotOf(const char* site) {
    const uintptr_t h = reinterpret_cast<uintptr_t>(site);
    const int start = static_cast<int>((h >> 3) % kSites);
    for (int i = 0; i < kSites; ++i) {
        SiteSlot& s = g_sites[(start + i) % kSites];
        const char* now = s.site.load(std::memory_order_acquire);
        if (now == site) return s;
        if (!now) {
            const char* empty = nullptr;
            if (s.site.compare_exchange_strong(empty, site, std::memory_order_acq_rel)) return s;
            if (empty == site) return s;
        }
    }
    return g_overflow;
}

}  // namespace

uint32_t Generation() {
    return g_generation.load(std::memory_order_acquire);
}

uint32_t BumpGeneration(const char* why) {
    uint32_t next = g_generation.fetch_add(1, std::memory_order_acq_rel) + 1;
    if (next == 0) next = g_generation.fetch_add(1, std::memory_order_acq_rel) + 1;  // never 0
    Log("memory gate: world generation %u (%s): every remembered object taken before is checked again "
        "before a write",
        next, why ? why : "?");
    return next;
}

const char* WorldChangeName(WorldChange c) {
    switch (c) {
        case WorldChange::None: return "none";
        case WorldChange::ImageGap: return "no image of the main view for 1.5 s (a load)";
        case WorldChange::HeroChanged: return "the hero is another object (a load, a respawn, a model swap)";
        case WorldChange::TitleMenu: return "the title menu";
        case WorldChange::Died: return "the samurai died";
        case WorldChange::Back: return "the samurai is alive again (the respawn)";
    }
    return "?";
}

WorldChange WorldWatch::Update(uintptr_t jin, bool menu, HeroLife life, uint64_t nowMs) {
    if (!seen_) {
        seen_ = true;
        jin_ = jin;
        menu_ = menu;
        if (life != HeroLife::Unknown) life_ = life;
        lastMs_ = nowMs;
        return WorldChange::None;
    }
    const bool gap = nowMs >= lastMs_ + kGapMs;
    lastMs_ = nowMs;
    const bool heroChanged = jin && jin_ && jin != jin_;
    if (jin) jin_ = jin;
    const bool title = menu && !menu_;
    menu_ = menu;
    WorldChange lifeChange = WorldChange::None;
    if (life != HeroLife::Unknown) {
        if (life == HeroLife::Dead && life_ != HeroLife::Dead && life_ != HeroLife::Unknown) {
            lifeChange = WorldChange::Died;
        } else if (life == HeroLife::Alive && life_ == HeroLife::Dead) {
            lifeChange = WorldChange::Back;
        }
        life_ = life;
    }
    // One change per image (any of them bumps the generation once), the most telling first.
    if (lifeChange != WorldChange::None) return lifeChange;
    if (heroChanged) return WorldChange::HeroChanged;
    if (title) return WorldChange::TitleMenu;
    if (gap) return WorldChange::ImageGap;
    return WorldChange::None;
}

bool RawRead(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000 || !out) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RawWrite(uintptr_t at, const void* bytes, size_t size) {
    if (at < 0x10000 || !bytes) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(at), bytes, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void NoteRefusal(const char* site, const char* kind, uintptr_t address, uintptr_t vtable, uint32_t takenIn,
                 const char* why) {
    g_refusals.fetch_add(1, std::memory_order_relaxed);
    if (!site) site = "?";
    SiteSlot& s = SlotOf(site);
    const uint64_t now = GetTickCount64();
    const uint64_t last = s.lastMs.load(std::memory_order_relaxed);
    if (last && now < last + kSiteEveryMs) {
        s.since.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uint64_t expected = last;
    if (!s.lastMs.compare_exchange_strong(expected, now ? now : 1, std::memory_order_relaxed)) {
        s.since.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint32_t since = s.since.exchange(0, std::memory_order_relaxed);
    Log("memory gate: REFUSED a write at \"%s\": the %s %llX (vtable %llX, taken in generation %u, now %u): %s; "
        "nothing written (%u more refusal(s) here since the last line)",
        site, kind ? kind : "object", static_cast<unsigned long long>(address),
        static_cast<unsigned long long>(vtable), takenIn, Generation(), why ? why : "?", since);
}

uint64_t RefusalCount() {
    return g_refusals.load(std::memory_order_relaxed);
}

bool GameObjectRef::Take(uintptr_t object, uintptr_t expectedVtable) {
    Reset();
    uintptr_t vtable = 0;
    if (object < 0x10000 || !RawRead(object, &vtable, sizeof(vtable)) || !vtable) return false;
    if (expectedVtable && vtable != expectedVtable) return false;
    address_ = object;
    vtable_ = vtable;
    generation_ = Generation();
    plain_ = false;
    return true;
}

bool GameObjectRef::TakePlain(uintptr_t object) {
    Reset();
    if (object < 0x10000) return false;
    address_ = object;
    vtable_ = 0;
    generation_ = Generation();
    plain_ = true;
    return true;
}

void GameObjectRef::Reset() {
    address_ = 0;
    vtable_ = 0;
    generation_ = 0;
    plain_ = false;
}

bool GameObjectRef::Live(const char** why) const {
    if (!address_) {
        if (why) *why = "nothing taken";
        return false;
    }
    if (plain_) return true;
    uintptr_t now = 0;
    if (!RawRead(address_, &now, sizeof(now))) {
        if (why) *why = "its memory is unreadable (freed)";
        return false;
    }
    if (now != vtable_) {
        if (why) *why = "its vtable changed (freed, the memory another object's now)";
        return false;
    }
    return true;
}

bool GameObjectRef::SameGeneration(const char** why) const {
    if (generation_ != Generation()) {
        if (why) *why = "taken before the world changed (a death, a load, the title, a model swap)";
        return false;
    }
    return true;
}

bool GameObjectRef::Valid(const char** why) const {
    return Live(why) && SameGeneration(why);
}

bool GameObjectRef::Allow(const char* site) const {
    const char* why = nullptr;
    if (Valid(&why)) return true;
    NoteRefusal(site, Kind(), address_, vtable_, generation_, why);
    return false;
}

bool GameObjectRef::Write(size_t offset, const void* bytes, size_t size, const char* site) const {
    const char* why = nullptr;
    if (!Valid(&why)) {
        NoteRefusal(site, Kind(), address_, vtable_, generation_, why);
        return false;
    }
    return RawWrite(address_ + offset, bytes, size);
}

bool GameObjectRef::Read(size_t offset, void* out, size_t size) const {
    return Valid(nullptr) && RawRead(address_ + offset, out, size);
}

}  // namespace tsv::game
