#include "game/EnemyDefendGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::enemydefend {
namespace {

// Game build v1053.9.1110.1020 (Steam 26564530). Static RE of 2026-12-05 (ENEMY-DEFEND.md).
// The response picker +0xA7DD30(node, context, {keys, n}*, hit): `mov rax, rsp` first, the
// arguments saved at rax+0x10 (context), +0x18 (keys), +0x20 (hit); push r14; sub rsp, 0xD0;
// it returns at once when the keys are empty (+0xA7DD50). The hook goes at +0xA7DD5B
// (`mov [rax-0x10], rbp; mov rax, [rcx+0x220]`), where rax is still the entry's rsp and rcx the
// node, before its loop over the responses (+0xA7DE50): a count raised there is then counted
// and fired by the game in the same call.
constexpr uintptr_t kPicker = 0xA7DD30;
constexpr uint8_t kPickerEntry[14] = {0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20,
                                      0x4C, 0x89, 0x40, 0x18, 0x89, 0x50, 0x10};
constexpr uintptr_t kPickerBody = 0xA7DD3E;
constexpr uint8_t kPickerBodyBytes[40] = {
    0x41, 0x56, 0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00,  // push r14; sub rsp, 0xD0
    0x4D, 0x8B, 0xC8, 0x4C, 0x8B, 0xF1, 0x44, 0x8B, 0xC2,  // mov r9, r8; mov r14, rcx; mov r8d, edx
    0x41, 0x83, 0x79, 0x08, 0x00,                          // cmp dword [r9+8], 0
    0x0F, 0x84, 0x9F, 0x06, 0x00, 0x00,                    // je +0xA7E3FA
    0x48, 0x89, 0x68, 0xF0,                                // mov [rax-0x10], rbp   <- hook
    0x48, 0x8B, 0x81, 0x20, 0x02, 0x00, 0x00};             // mov rax, [rcx+0x220]
constexpr uintptr_t kHookAt = 0xA7DD5B;
constexpr uintptr_t kSavedHit = 0x20;  // from the entry's rsp
// The counting itself (+0xA7DEE9: mov rbx, [r14+0x2F0]; inc dword [r12+rbx]), checked so that
// the node's counts are where this reads them.
constexpr uintptr_t kCount = 0xA7DEE9;
constexpr uint8_t kCountBytes[11] = {0x49, 0x8B, 0x9E, 0xF0, 0x02, 0x00, 0x00, 0x41, 0xFF, 0x04, 0x1C};
constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin
constexpr uintptr_t kHitAttacker = 0x48;     // the hit record (+0x85ABE0)
constexpr uintptr_t kArchetype = 0x3E84;     // a person's class

uintptr_t g_base = 0;
safetyhook::MidHook g_hook;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_on{true};
std::atomic<int> g_most{kDefaultMost};
std::atomic<bool> g_failed{false};

struct Waiting {
    uintptr_t target = 0;
    uint64_t ms = 0;
};
constexpr int kMostWaiting = 16;
std::mutex g_lock;
Waiting g_waiting[kMostWaiting];
std::atomic<int> g_waitingCount{0};
bool g_classSeen[256] = {};

struct TagMemo {
    uintptr_t weapon = 0;
    uint64_t key = 0;
    uint64_t tag = 0;
};
TagMemo g_memo[4];
int g_memoNext = 0;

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
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool WriteInt(uintptr_t address, int value) {
    __try {
        *reinterpret_cast<int*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Takes the waiting real hit on `person`, if there is one.
bool TakeWaiting(uintptr_t person) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    for (Waiting& w : g_waiting) {
        if (w.target == person && Pending(w.ms, now)) {
            w = Waiting{};
            g_waitingCount.fetch_sub(1);
            return true;
        }
        if (w.target && !Pending(w.ms, now)) {
            w = Waiting{};
            g_waitingCount.fetch_sub(1);
        }
    }
    return false;
}

struct Response {
    uintptr_t keys = 0;
    int keyCount = 0;
    int context = -1;
    int state = -1;
    int setStance = -1;
    int needStance = -1;
    uint32_t flags = 0;
    int threshold = 0;
    float chance = 0.0f;
};

bool ReadResponse(uintptr_t entry, Response* r) {
    return ReadValue(entry + kResponseKeys, &r->keys) &&
           ReadValue(entry + kResponseKeyCount, &r->keyCount) &&
           ReadValue(entry + kResponseContext, &r->context) &&
           ReadValue(entry + kResponseState, &r->state) &&
           ReadValue(entry + kResponseSetStance, &r->setStance) &&
           ReadValue(entry + kResponseNeedStance, &r->needStance) &&
           ReadValue(entry + kResponseFlags, &r->flags) &&
           ReadValue(entry + kResponseThreshold, &r->threshold) &&
           ReadValue(entry + kResponseChance, &r->chance);
}

void TagsText(const uint64_t* tags, int count, char* out, size_t size) {
    size_t used = 0;
    out[0] = 0;
    for (int i = 0; i < count && used + 20 < size; ++i) {
        used += static_cast<size_t>(std::snprintf(out + used, size - used, "%s%016llX",
                                                  i ? " " : "",
                                                  static_cast<unsigned long long>(tags[i])));
    }
}

// A real hit of Jin's on the node's person is being delivered: his responses to being hit.
void OnWasHit(uintptr_t node, uintptr_t keyList, uintptr_t hit) {
    uintptr_t person = 0, jin = 0, attacker = 0;
    if (!ReadValue(node + kNodePerson, &person) || !person ||
        !ReadValue(g_base + kLocalHero, &jin) || !jin || !ReadValue(hit + kHitAttacker, &attacker) ||
        attacker != jin || !TakeWaiting(person)) {
        return;
    }
    uint64_t tags[kMostKeys] = {};
    uintptr_t tagList = 0;
    int tagCount = 0;
    if (!ReadValue(keyList, &tagList) || !ReadValue(keyList + 8, &tagCount) || tagCount <= 0) {
        return;
    }
    tagCount = tagCount > kMostKeys ? kMostKeys : tagCount;
    if (!Read(tagList, tags, sizeof(uint64_t) * static_cast<size_t>(tagCount))) {
        return;
    }
    uintptr_t data = 0, table = 0, counts = 0;
    int count = 0, stance = -1, archetype = -1;
    ReadValue(person + kArchetype, &archetype);
    if (!ReadValue(node + kNodeData, &data) || !ReadValue(data + kDataResponses, &table) ||
        !ReadValue(data + kDataResponseCount, &count) || !ReadValue(node + kNodeCounts, &counts) ||
        !ReadValue(node + kNodeStance, &stance) || count < 0 || count > kMostResponses ||
        (count > 0 && (!table || !counts))) {
        return;
    }
    char tagText[400];
    TagsText(tags, tagCount, tagText, sizeof(tagText));
    // Once per class: every response it has to being hit, for the next session.
    const bool describe = archetype >= 0 && archetype < 256 && !g_classSeen[archetype];
    if (describe) {
        g_classSeen[archetype] = true;
        int toHit = 0;
        for (int i = 0; i < count; ++i) {
            Response r;
            if (ReadResponse(table + static_cast<uintptr_t>(i) * kResponseSize, &r) &&
                r.context == kWasHit) {
                ++toHit;
            }
        }
        Log("defend: class %d: %d response(s), %d to being hit; a real hit's tags: %s", archetype,
            count, toHit, tagText);
    }
    const int most = g_most.load(std::memory_order_relaxed);
    int met = 0;
    for (int i = 0; i < count; ++i) {
        Response r;
        if (!ReadResponse(table + static_cast<uintptr_t>(i) * kResponseSize, &r) ||
            r.context != kWasHit) {
            continue;
        }
        uint64_t keys[kMostKeys] = {};
        const int keyCount = r.keyCount > kMostKeys ? kMostKeys : r.keyCount;
        const bool keysRead = keyCount > 0 && r.keys &&
                              Read(r.keys, keys, sizeof(uint64_t) * static_cast<size_t>(keyCount));
        const bool meets = keysRead && KeysMeet(keys, keyCount, tags, tagCount);
        if (describe) {
            Log("defend: class %d response %d to being hit: %d key(s) (first %016llX), needs stance "
                "%d, flags %X, after %d hit(s), chance %.2f; sets state %d, stance %d%s",
                archetype, i, r.keyCount, static_cast<unsigned long long>(keysRead ? keys[0] : 0),
                r.needStance, r.flags, r.threshold, static_cast<double>(r.chance), r.state,
                r.setStance, meets ? "; a real hit MEETS it" : "");
        }
        if (!meets || !ForBeingHit(r.context, r.needStance, stance)) {
            continue;
        }
        ++met;
        const uintptr_t slot = counts + static_cast<uintptr_t>(i) * sizeof(int);
        int now = 0;
        if (!ReadValue(slot, &now)) {
            continue;
        }
        const int raised = Raised(now, r.threshold, most);
        const bool wrote = raised != now && WriteInt(slot, raised);
        const int after = (wrote ? raised : now) + 1;  // the game counts this hit next
        static int logged = 0;
        if (logged++ < 200) {
            char was[48] = "";
            if (wrote) {
                std::snprintf(was, sizeof(was), " (raised from %d)", now);
            } else if (raised != now) {
                std::snprintf(was, sizeof(was), " (raising it from %d FAILED)", now);
            }
            Log("defend: real hit on %llX (class %d): response %d to being hit (state %d, stance "
                "%d): this hit is %d of %d%s: %s (chance %.2f)",
                static_cast<unsigned long long>(person), archetype, i, r.state, r.setStance, after,
                r.threshold, was, after >= r.threshold ? "it may fire now" : "not yet",
                static_cast<double>(r.chance));
        }
    }
    if (met == 0) {
        static int logged = 0;
        if (logged++ < 40) {
            Log("defend: real hit on %llX (class %d, stance %d): none of his %d response(s) meets "
                "its tags (%s)",
                static_cast<unsigned long long>(person), archetype, stance, count, tagText);
        }
    }
}

void OnPicker(SafetyHookContext& ctx) {
    if (static_cast<int>(ctx.r8 & 0xFFFFFFFF) != kWasHit ||
        g_waitingCount.load(std::memory_order_relaxed) <= 0 ||
        !g_on.load(std::memory_order_relaxed) || g_failed.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t hit = 0;
    if (!ReadValue(ctx.rax + kSavedHit, &hit) || !hit) {
        return;
    }
    OnWasHit(ctx.rcx, ctx.r9, hit);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const auto same = [base](uintptr_t offset, const uint8_t* bytes, size_t size) {
        return std::memcmp(reinterpret_cast<const void*>(base + offset), bytes, size) == 0;
    };
    // The entry may already be another hook's (plan_probe.txt's, FakeAttack.cpp): a jump.
    const bool entry = same(kPicker, kPickerEntry, sizeof(kPickerEntry)) ||
                       *reinterpret_cast<const uint8_t*>(base + kPicker) == 0xE9;
    if (entry && same(kPickerBody, kPickerBodyBytes, sizeof(kPickerBodyBytes)) &&
        same(kCount, kCountBytes, sizeof(kCountBytes))) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kHookAt), &OnPicker);
    }
    g_ready = static_cast<bool>(g_hook);
    Log("defend: the enemies' response to being hit %s",
        g_ready ? "found (enemy_defend.txt: real hits count as the game's own)"
                : "NOT as expected: real hits still carry the attack's tag, but no count is raised");
}

void Remove() {
    g_ready = false;
    g_hook = {};
}

void Set(const Settings& settings) {
    const bool was = g_on.exchange(settings.on);
    const int wasMost = g_most.exchange(settings.most);
    if (was != settings.on || wasMost != settings.most) {
        if (!settings.on) {
            Log("defend: enemy_defend.txt off: real hits carry only the blade's tags, as before");
        } else if (settings.most == 0) {
            Log("defend: enemy_defend.txt: real hits carry the attack's tag; the game's own counts "
                "(\"game\")");
        } else {
            Log("defend: enemy_defend.txt: real hits carry the attack's tag, and a response to "
                "being hit fires after at most %d real hit(s)%s",
                settings.most, g_ready ? "" : " (NOT ready: the tag only)");
        }
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

uint64_t HitTag(uintptr_t weapon, uint64_t key) {
    if (!weapon || !key) {
        return 0;
    }
    for (const TagMemo& m : g_memo) {
        if (m.weapon == weapon && m.key == key) {
            return m.tag;
        }
    }
    uintptr_t data = 0, rows = 0;
    int count = 0;
    uint64_t tag = 0;
    if (ReadValue(weapon + kWeaponData, &data) && ReadValue(data + kAbilityRows, &rows) &&
        ReadValue(data + kAbilityRowCount, &count) && rows && count > 0 && count <= 4096) {
        for (int i = 0; i < count; ++i) {
            const uintptr_t row = rows + static_cast<uintptr_t>(i) * kAbilityRowSize;
            uint64_t k = 0;
            if (ReadValue(row, &k) && k == key) {
                uint64_t t = 0;
                if (ReadValue(row + kAbilityHitTag, &t) && UsableTag(t)) {
                    tag = t;
                }
                break;
            }
        }
    }
    g_memo[g_memoNext] = {weapon, key, tag};
    g_memoNext = (g_memoNext + 1) % 4;
    static int logged = 0;
    if (logged++ < 8) {
        Log("defend: weapon %llX ability %016llX: hit tag %016llX%s",
            static_cast<unsigned long long>(weapon), static_cast<unsigned long long>(key),
            static_cast<unsigned long long>(tag), tag ? "" : " (none: real hits carry the blade's only)");
    }
    return tag;
}

void NoteRealHit(uintptr_t target) {
    if (!target || !g_ready.load(std::memory_order_relaxed) ||
        !g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    // Each hit waits on its own (two quick hits on him are two events), in an empty slot or the
    // oldest.
    Waiting* slot = &g_waiting[0];
    for (Waiting& w : g_waiting) {
        if (!w.target) {
            slot = &w;
            break;
        }
        if (w.ms < slot->ms) {
            slot = &w;
        }
    }
    if (!slot->target) {
        g_waitingCount.fetch_add(1);
    }
    *slot = Waiting{target, now};
}

}  // namespace tsv::enemydefend
