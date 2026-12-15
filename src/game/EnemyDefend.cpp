#include "game/EnemyDefendGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"
#include "game/EnemyDodge.h"

namespace tsv::enemydefend {
namespace {

// Game build v1053.9.1110.1020 (Steam 26564530). Static RE of 2026-12-05 and 2026-12-06
// (ENEMY-DEFEND.md). The response picker +0xA7DD30(node, context, {keys, n}*, hit): `mov rax,
// rsp` first, the arguments saved at rax+0x10 (context), +0x18 (keys), +0x20 (hit); push r14;
// sub rsp, 0xD0; it returns at once when the keys are empty (+0xA7DD50). The hook goes at
// +0xA7DD5B (`mov [rax-0x10], rbp; mov rax, [rcx+0x220]`), where rax is still the entry's rsp
// and rcx the node, before its loop over the responses (+0xA7DE50): a count raised there is
// then counted and fired by the game in the same call.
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
// The game's melee hit of a weapon (+0x871150, `this` rbp the weapon, rdi the hit, whose +0x80
// is its ability key): after the row's tag (+0x8713E6) and the weapon script's say (event
// 0x6E, +0x7E0A60), the tag is at [rsp+0x68]; +0x871433 loads it (`mov rdx, [rsp+0x68]; cmp
// rdx, -1; je; lea rcx, [rdi+0x30]; call +0x8594A0`). Hooked there (5 bytes, no jump lands
// inside) to see the tag the game's own hits of Jin's katana carry.
constexpr uintptr_t kSeenAt = 0x871433;
constexpr uint8_t kSeenBytes[16] = {0x48, 0x8B, 0x54, 0x24, 0x68, 0x48, 0x83, 0xFA,
                                    0xFF, 0x74, 0x09, 0x48, 0x8D, 0x4F, 0x30, 0xE8};
constexpr uintptr_t kSeenTag = 0x68;     // from rsp
constexpr uintptr_t kHitAbility = 0x80;  // in the game's melee hit (rdi)
constexpr uintptr_t kWeaponComp = 0x5A8; // a weapon's holder's combat component (+0x87117C)
// A react mode, as a response of state 6 starts one (+0xA7DFCD..+0xA7E075): the set
// +0xA81770(node, attacker) picks from the node's data (its rules +0x128, or a random one of
// its sets +0x90), then +0xA85000(node, attacker, set) puts the set's reactions in his list
// (type 0). +0xA85000(node, 0, 0) takes them out, as +0xA842D0 does when he leaves state 6.
constexpr uintptr_t kPickSet = 0xA81770;
constexpr uint8_t kPickSetBytes[12] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58,
                                       0x18, 0x55, 0x56, 0x57, 0x41, 0x54};
constexpr uintptr_t kStartReact = 0xA85000;
constexpr uint8_t kStartReactBytes[16] = {0x40, 0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48,
                                          0x8B, 0xDA, 0x48, 0x8B, 0xF1, 0x4C, 0x3B, 0x81};
using PickSetFn = uintptr_t (*)(uintptr_t node, uintptr_t attacker);
using StartReactFn = void (*)(uintptr_t node, uintptr_t attacker, uintptr_t set);
constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin
constexpr uintptr_t kPersonComp = 0x9C8;     // a person's combat component
constexpr uintptr_t kHitAttacker = 0x48;     // the hit record (+0x85ABE0)
constexpr uintptr_t kArchetype = 0x3E84;     // a person's class
constexpr uintptr_t kLife = 0x3DFC;          // 0: alive and standing (RealHit.cpp)

uintptr_t g_base = 0;
safetyhook::MidHook g_hook;
safetyhook::MidHook g_seenHook;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_reactReady{false};
std::atomic<bool> g_on{true};
std::atomic<int> g_most{kDefaultMost};
std::atomic<bool> g_failed{false};
std::atomic<bool> g_holdThreat{false};  // enemy_guards.txt `ai`: TakeBackThreat

struct Waiting {
    uintptr_t target = 0;
    uint64_t ms = 0;
};
constexpr int kMostWaiting = 16;
std::mutex g_lock;
Waiting g_waiting[kMostWaiting];
std::atomic<int> g_waitingCount{0};
std::atomic<bool> g_described[256];  // zero (false) as statics
std::atomic<bool> g_tagsShown[256];

// One enemy's count of real hits (g_lock). A response the mod raised to its threshold is
// "armed": when its count is below `after` at his next node update, it fired.
struct Armed {
    uintptr_t slot = 0;
    int after = 0;
    int index = -1;
    Route route = Route::None;
};
constexpr int kMostArmed = 4;
struct Foe {
    uintptr_t person = 0;
    int archetype = -1;
    int hits = 0;
    uint64_t lastMs = 0;
    Armed armed[kMostArmed];
    int armedCount = 0;
    uintptr_t ourSet = 0;  // the mod's react mode on him, or 0
    uint64_t ourSetMs = 0;
    uint64_t threatMs = 0;  // the blade last met him (NoteThreat)
    bool heldSaid = false;  // "held while threatened" said for this react mode
    bool checkNext = false;  // say what the mod's react mode looks like one update later
};
constexpr int kMostFoes = 24;
Foe g_foes[kMostFoes];
std::atomic<int> g_foeCount{0};

// The tags the game's own melee hits of Jin's katana carried (g_lock).
struct Seen {
    uint64_t key = 0;
    uint64_t tag = 0;
};
constexpr int kMostSeen = 8;
Seen g_seen[kMostSeen];
int g_seenNext = 0;
uint64_t g_seenLast = 0;
// What a real hit of an ability last carried (HitTag's log).
struct TagMemo {
    uint64_t key = 0;
    uint64_t tag = 0;
    int from = -1;
};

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

uintptr_t PickSet(uintptr_t node, uintptr_t attacker) {
    __try {
        return reinterpret_cast<PickSetFn>(g_base + kPickSet)(node, attacker);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_reactReady = false;
        return 0;
    }
}

bool StartReact(uintptr_t node, uintptr_t attacker, uintptr_t set) {
    __try {
        reinterpret_cast<StartReactFn>(g_base + kStartReact)(node, attacker, set);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_reactReady = false;
        return false;
    }
}

const char* ClassName(int archetype) { return animal::Name(archetype); }

uintptr_t Jin() {
    uintptr_t jin = 0;
    return g_base && ReadValue(g_base + kLocalHero, &jin) ? jin : 0;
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

// g_lock held.
Foe* FindFoe(uintptr_t person) {
    for (Foe& f : g_foes) {
        if (f.person == person) {
            return &f;
        }
    }
    return nullptr;
}
// g_lock held: frees a foe with nothing left to watch.
void Release(Foe* f) {
    if (f->person && f->hits == 0 && f->ourSet == 0) {
        *f = Foe{};
        g_foeCount.fetch_sub(1);
    }
}
// g_lock held: a new count of real hits.
void ResetCount(Foe* f) {
    f->hits = 0;
    f->armedCount = 0;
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

const char* ContextText(int context) {
    switch (context) {
        case kAttackEnded: return "Jin's attack on him ended (0x99)";
        case kHisHitLanded: return "his hit landed (0x24)";
        case kWasHit: return "he was hit (0x24)";
    }
    return "?";
}

// Once per class: what his melee node's data has (the responses, whether it hears hits at all,
// its react sets), for the next session: is "being hit" there, or is his defence elsewhere?
void Describe(uintptr_t node, int archetype) {
    if (archetype < 0 || archetype >= 256 || g_described[archetype].exchange(true)) {
        return;
    }
    uintptr_t data = 0, table = 0;
    int count = 0, sets = 0, rules = 0, standing = 0;
    uint32_t dataFlags = 0;
    uint8_t nodeByte = 0;
    if (!ReadValue(node + kNodeData, &data) || !ReadValue(data + kDataResponses, &table) ||
        !ReadValue(data + kDataResponseCount, &count) || count < 0 || count > kMostResponses ||
        (count > 0 && !table)) {
        Log("defend: class %d (%s): his melee node's data could not be read", archetype,
            ClassName(archetype));
        return;
    }
    ReadValue(data + kDataFlags, &dataFlags);
    ReadValue(node + kNodeHears, &nodeByte);
    ReadValue(data + kDataReactSetCount, &sets);
    ReadValue(data + kDataReactRuleCount, &rules);
    ReadValue(data + kDataStandingCount, &standing);
    int contexts[kMostResponses] = {};
    int byContext[3] = {};
    for (int i = 0; i < count; ++i) {
        Response r;
        contexts[i] = -1;
        if (ReadResponse(table + static_cast<uintptr_t>(i) * kResponseSize, &r)) {
            contexts[i] = r.context;
            if (r.context >= 0 && r.context < 3) {
                ++byContext[r.context];
            }
        }
    }
    const bool hears = HearsHits(dataFlags, nodeByte != 0, contexts, count);
    Log("defend: class %d (%s): %d response(s): %d to Jin's attack ending (0x99), %d to his hit "
        "landing, %d to being hit; hears hits (0x24): %s (data flags %X, node byte %d); react "
        "sets %d, react rules %d, standing set %d",
        archetype, ClassName(archetype), count, byContext[0], byContext[1], byContext[2],
        hears ? "yes" : "NO (no real hit reaches his responses)", dataFlags, nodeByte, sets, rules,
        standing);
    for (int i = 0; i < count && i < 16; ++i) {
        Response r;
        if (!ReadResponse(table + static_cast<uintptr_t>(i) * kResponseSize, &r)) {
            continue;
        }
        uint64_t keys[4] = {};
        const int shown = r.keyCount < 0 ? 0 : (r.keyCount > 4 ? 4 : r.keyCount);
        if (shown > 0 && r.keys) {
            Read(r.keys, keys, sizeof(uint64_t) * static_cast<size_t>(shown));
        }
        char keyText[100];
        TagsText(keys, shown, keyText, sizeof(keyText));
        Log("defend: class %d response %d: %s; %d key(s) %s%s; needs stance %d, flags %X, after %d "
            "hit(s), chance %.2f; sets state %d, stance %d",
            archetype, i, ContextText(r.context), r.keyCount, keyText, r.keyCount > 4 ? " ..." : "",
            r.needStance, r.flags, r.threshold, static_cast<double>(r.chance), r.state,
            r.setStance);
    }
}

// g_lock not held. Remembers a response the mod raised to its threshold for this real hit.
void Arm(uintptr_t person, uintptr_t slot, int after, int index, Route route) {
    std::lock_guard lock(g_lock);
    Foe* f = FindFoe(person);
    if (!f) {
        return;
    }
    Armed* a = &f->armed[f->armedCount < kMostArmed ? f->armedCount++ : kMostArmed - 1];
    *a = Armed{slot, after, index, route};
}

// The responses of `context` of the node's person that meet `tags`: raised so that they fire
// after at most `most` real hits. The number met.
int Raise(uintptr_t node, uintptr_t person, int archetype, const uint64_t* tags, int tagCount,
          int context, Route route, const char* what) {
    uintptr_t data = 0, table = 0, counts = 0;
    int count = 0, stance = -1;
    if (!ReadValue(node + kNodeData, &data) || !ReadValue(data + kDataResponses, &table) ||
        !ReadValue(data + kDataResponseCount, &count) || !ReadValue(node + kNodeCounts, &counts) ||
        !ReadValue(node + kNodeStance, &stance) || count < 0 || count > kMostResponses ||
        (count > 0 && (!table || !counts))) {
        return 0;
    }
    const int most = g_most.load(std::memory_order_relaxed);
    int met = 0;
    for (int i = 0; i < count; ++i) {
        Response r;
        if (!ReadResponse(table + static_cast<uintptr_t>(i) * kResponseSize, &r) ||
            r.context != context) {
            continue;
        }
        const bool stanceOk = context == kWasHit ? ForBeingHit(r.context, r.needStance, stance)
                                                 : ForAttackEnded(r.context, r.needStance, stance);
        uint64_t keys[kMostKeys] = {};
        const int keyCount = r.keyCount > kMostKeys ? kMostKeys : r.keyCount;
        const bool keysRead = keyCount > 0 && r.keys &&
                              Read(r.keys, keys, sizeof(uint64_t) * static_cast<size_t>(keyCount));
        if (!stanceOk || !keysRead || !KeysMeet(keys, keyCount, tags, tagCount)) {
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
        const int after = (wrote ? raised : now) + 1;  // the game counts this one next
        if (after >= r.threshold) {
            Arm(person, slot, after, i, route);
        }
        static int logged = 0;
        if (logged++ < 200) {
            char was[48] = "";
            if (wrote) {
                std::snprintf(was, sizeof(was), " (raised from %d)", now);
            } else if (raised != now) {
                std::snprintf(was, sizeof(was), " (raising it from %d FAILED)", now);
            }
            Log("defend: %s %llX (class %d, %s): response %d to %s (state %d, stance %d): this is "
                "%d of %d%s: %s (chance %.2f)",
                what, static_cast<unsigned long long>(person), archetype, ClassName(archetype), i,
                ContextText(context), r.state, r.setStance, after, r.threshold, was,
                after >= r.threshold ? "it may fire now" : "not yet",
                static_cast<double>(r.chance));
        }
    }
    return met;
}

bool ReadKeys(uintptr_t keyList, uint64_t* tags, int* tagCount) {
    uintptr_t list = 0;
    int count = 0;
    if (!ReadValue(keyList, &list) || !ReadValue(keyList + 8, &count) || count <= 0) {
        return false;
    }
    count = count > kMostKeys ? kMostKeys : count;
    if (!Read(list, tags, sizeof(uint64_t) * static_cast<size_t>(count))) {
        return false;
    }
    *tagCount = count;
    return true;
}

// Event 0x24 on the node's person: a hit of Jin's. A real hit: his responses to being hit
// raised. Jin's own game hit (X, a finisher, a counter): its tags logged, to compare.
void OnWasHit(uintptr_t node, uintptr_t keyList, uintptr_t hit) {
    uintptr_t person = 0, attacker = 0;
    const uintptr_t jin = Jin();
    if (!ReadValue(node + kNodePerson, &person) || !person || !jin ||
        !ReadValue(hit + kHitAttacker, &attacker) || attacker != jin) {
        return;
    }
    int archetype = -1;
    ReadValue(person + kArchetype, &archetype);
    uint64_t tags[kMostKeys] = {};
    int tagCount = 0;
    if (!ReadKeys(keyList, tags, &tagCount)) {
        return;
    }
    char tagText[400];
    TagsText(tags, tagCount, tagText, sizeof(tagText));
    if (!TakeWaiting(person)) {
        static int logged = 0;
        if (logged++ < 16) {
            Log("defend: Jin's own game hit on %llX (class %d, %s) carries the tags %s",
                static_cast<unsigned long long>(person), archetype, ClassName(archetype), tagText);
        }
        return;
    }
    Describe(node, archetype);  // if the node watcher has not yet
    if (archetype >= 0 && archetype < 256 && !g_tagsShown[archetype].exchange(true)) {
        Log("defend: class %d (%s): a real hit's tags: %s", archetype, ClassName(archetype),
            tagText);
    }
    if (Raise(node, person, archetype, tags, tagCount, kWasHit, Route::BeingHit, "real hit on") ==
        0) {
        static int logged = 0;
        if (logged++ < 40) {
            int stance = -1;
            ReadValue(node + kNodeStance, &stance);
            Log("defend: real hit on %llX (class %d, %s, stance %d): none of his responses to being "
                "hit meets its tags (%s)",
                static_cast<unsigned long long>(person), archetype, ClassName(archetype), stance,
                tagText);
        }
    }
}

// Event 0x99 on the node's person (fake_events.txt at the end of a VR swing, or a real X):
// Jin's attack on him ended, the key its outcome. After a real hit on him, his responses to
// it are raised as those to being hit.
void OnAttackEnded(uintptr_t node, uintptr_t keyList) {
    uintptr_t person = 0;
    if (!ReadValue(node + kNodePerson, &person) || !person) {
        return;
    }
    {
        std::lock_guard lock(g_lock);
        const Foe* f = FindFoe(person);
        const uint64_t now = GetTickCount64();
        if (!f || f->hits <= 0 || now - f->lastMs > kEndedMs) {
            return;
        }
    }
    int archetype = -1;
    ReadValue(person + kArchetype, &archetype);
    uint64_t keys[kMostKeys] = {};
    int keyCount = 0;
    if (!ReadKeys(keyList, keys, &keyCount)) {
        return;
    }
    if (Raise(node, person, archetype, keys, keyCount, kAttackEnded, Route::AttackEnded,
              "Jin's swing ended on") == 0) {
        static int logged = 0;
        if (logged++ < 40) {
            Log("defend: Jin's swing ended on %llX (class %d, %s): none of his responses to an "
                "attack ending meets its outcome %016llX",
                static_cast<unsigned long long>(person), archetype, ClassName(archetype),
                static_cast<unsigned long long>(keys[0]));
        }
    }
}

void OnPicker(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed) || g_failed.load(std::memory_order_relaxed)) {
        return;
    }
    const int context = static_cast<int>(ctx.r8 & 0xFFFFFFFF);
    if (context == kWasHit) {
        uintptr_t hit = 0;
        if (ReadValue(ctx.rax + kSavedHit, &hit) && hit) {
            OnWasHit(ctx.rcx, ctx.r9, hit);
        }
    } else if (context == kAttackEnded && g_foeCount.load(std::memory_order_relaxed) > 0 &&
               g_most.load(std::memory_order_relaxed) > 0) {
        OnAttackEnded(ctx.rcx, ctx.r9);
    }
}

// The game's melee hit of a weapon: the tag it carries, if the weapon is Jin's.
void OnSeen(SafetyHookContext& ctx) {
    uint64_t tag = 0, key = 0;
    uintptr_t comp = 0, weaponComp = 0;
    const uintptr_t jin = Jin();
    if (!jin || !ReadValue(ctx.rsp + kSeenTag, &tag) || !UsableTag(tag) ||
        !ReadValue(jin + kPersonComp, &comp) || !comp ||
        !ReadValue(ctx.rbp + kWeaponComp, &weaponComp) || weaponComp != comp ||
        !ReadValue(ctx.rdi + kHitAbility, &key)) {
        return;
    }
    bool fresh = true;
    {
        std::lock_guard lock(g_lock);
        g_seenLast = tag;
        bool known = false;
        for (Seen& s : g_seen) {
            if (s.key == key) {
                fresh = s.tag != tag;
                s.tag = tag;
                known = true;
                break;
            }
        }
        if (!known) {
            g_seen[g_seenNext] = {key, tag};
            g_seenNext = (g_seenNext + 1) % kMostSeen;
        }
    }
    static int logged = 0;
    if (fresh && logged++ < 24) {
        Log("defend: Jin's game attack on his katana %llX: ability %016llX carries hit tag %016llX "
            "(the game's own melee hit, +0x871433)",
            static_cast<unsigned long long>(ctx.rbp), static_cast<unsigned long long>(key),
            static_cast<unsigned long long>(tag));
    }
}

// Each update of an enemy melee node (EnemyDodge's hook on +0xA87C00, the game's thread).
void OnNode(uintptr_t node) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t person = 0;
    int archetype = -1;
    if (!ReadValue(node + kNodePerson, &person) || !person ||
        !ReadValue(person + kArchetype, &archetype)) {
        return;
    }
    if (archetype >= 0 && archetype < 256 && !g_described[archetype].load(std::memory_order_relaxed)) {
        Describe(node, archetype);
    }
    if (g_foeCount.load(std::memory_order_relaxed) <= 0) {
        return;
    }
    const uint64_t now = GetTickCount64();
    Foe seen;
    {
        std::lock_guard lock(g_lock);
        Foe* f = FindFoe(person);
        if (!f) {
            return;
        }
        f->archetype = archetype;
        seen = *f;
    }
    uintptr_t set = 0;
    int reactions = 0, mode = -1, stance = -1;
    ReadValue(node + kNodeReactSet, &set);
    ReadValue(node + kNodeReactionCount, &reactions);
    ReadValue(node + kNodeMode, &mode);
    ReadValue(node + kNodeStance, &stance);
    const unsigned long long who = person;
    const char* name = ClassName(archetype);
    // The mod's react mode: what it looks like after one update, and taken back after kHoldMs.
    if (seen.ourSet) {
        const bool ours = set == seen.ourSet;
        if (seen.checkNext) {
            Log("defend: %llX (class %d, %s): one update into the mod's react mode: %s, %d "
                "reaction(s) in his list, mode %d",
                who, archetype, name, ours ? "still set" : "GONE (the game took it out)", reactions,
                mode);
        }
        const bool threat = g_holdThreat.load(std::memory_order_relaxed);
        const uint64_t sinceThreat = seen.threatMs ? now - seen.threatMs : ~0ull;
        const bool back = threat ? TakeBackThreat(now - seen.ourSetMs, sinceThreat, ours, mode)
                                 : TakeBack(now - seen.ourSetMs, ours, mode);
        if (threat && !back && ours && !seen.heldSaid && now - seen.ourSetMs >= kHoldMs) {
            Log("defend: %llX (class %d, %s): the mod's react mode held while threatened (%llu ms "
                "set, the blade met him %llu ms ago; enemy_guards.txt ai)",
                who, archetype, name, static_cast<unsigned long long>(now - seen.ourSetMs),
                static_cast<unsigned long long>(sinceThreat));
            std::lock_guard lock(g_lock);
            if (Foe* f = FindFoe(person)) {
                f->heldSaid = true;
            }
        }
        if (back) {
            StartReact(node, 0, 0);
            Log("defend: %llX (class %d, %s): the mod's react mode taken back after %llu ms",
                who, archetype, name, static_cast<unsigned long long>(now - seen.ourSetMs));
        }
        std::lock_guard lock(g_lock);
        if (Foe* f = FindFoe(person)) {
            f->checkNext = false;
            if (!ours || back) {
                f->ourSet = 0;
                Release(f);
            }
        }
        if (!ours || back) {
            return;
        }
    }
    FoeNow state;
    state.hits = seen.hits;
    state.sinceHitMs = now - seen.lastMs;
    state.reactSet = set != 0;
    state.reactions = reactions;
    Route fired = Route::None;
    int firedIndex = -1;
    for (int i = 0; i < seen.armedCount; ++i) {
        int count = 0;
        if (ReadValue(seen.armed[i].slot, &count) && count < seen.armed[i].after) {
            state.fired = true;
            fired = seen.armed[i].route;
            firedIndex = seen.armed[i].index;
            break;
        }
    }
    const int most = g_most.load(std::memory_order_relaxed);
    const bool fallback = g_reactReady.load(std::memory_order_relaxed);
    const Step step = Decide(state, most, fallback);
    if (step == Step::Nothing || step == Step::Wait) {
        return;
    }
    if (step == Step::Defends) {
        const Route route = state.fired ? fired : Route::HisOwn;
        char which[32] = "";
        if (firedIndex >= 0) {
            std::snprintf(which, sizeof(which), " (response %d)", firedIndex);
        }
        Log("defend: %llX (class %d, %s) defends after %d real hit(s): by %s%s; react set %s, %d "
            "reaction(s) in his list, stance %d",
            who, archetype, name, seen.hits, RouteText(route), which, set ? "yes" : "none",
            reactions, stance);
    } else if (step == Step::Fallback) {
        int life = 1;
        const uintptr_t jin = Jin();
        uintptr_t given = 0;
        if (jin && ReadValue(person + kLife, &life) && life == 0) {
            given = PickSet(node, jin);
            if (given && !StartReact(node, jin, given)) {
                given = 0;
            }
        }
        int after = 0;
        ReadValue(node + kNodeReactionCount, &after);
        if (given) {
            Log("defend: %llX (class %d, %s) defends after %d real hit(s): by %s: no response of the "
                "game's fired in %llu ms; set %llX, %d reaction(s) in his list now, for %llu ms",
                who, archetype, name, seen.hits, RouteText(Route::Fallback),
                static_cast<unsigned long long>(state.sinceHitMs),
                static_cast<unsigned long long>(given), after,
                static_cast<unsigned long long>(kHoldMs));
        } else {
            Log("defend: %llX (class %d, %s): %d real hit(s) and NO route made him defend: no "
                "response of the game's fired, nothing in his list, and %s",
                who, archetype, name, seen.hits,
                life != 0 ? "he is down" : "his class's data gave no react set (+0xA81770)");
        }
        std::lock_guard lock(g_lock);
        if (Foe* f = FindFoe(person)) {
            f->ourSet = given;
            f->ourSetMs = now;
            f->heldSaid = false;
            f->checkNext = given != 0;
            ResetCount(f);
            Release(f);
        }
        return;
    } else if (seen.hits >= (most > 0 ? most : 1)) {  // Over after enough hits: no fallback
        static int logged = 0;
        if (logged++ < 40) {
            Log("defend: %llX (class %d, %s): %d real hit(s) and no defence: %s", who, archetype,
                name, seen.hits,
                most > 0 ? "the fallback is not ready" : "enemy_defend.txt game: no fallback");
        }
    }
    std::lock_guard lock(g_lock);
    if (Foe* f = FindFoe(person)) {
        ResetCount(f);
        Release(f);
    }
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
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kHookAt), TSV_PERF_MID(OnPicker, "EnemyDefend: OnPicker"));
    }
    g_ready = static_cast<bool>(g_hook);
    if (same(kSeenAt, kSeenBytes, sizeof(kSeenBytes))) {
        g_seenHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSeenAt), TSV_PERF_MID(OnSeen, "EnemyDefend: OnSeen"));
    }
    g_reactReady = g_ready && enemydodge::NodeWatchReady() &&
                   same(kPickSet, kPickSetBytes, sizeof(kPickSetBytes)) &&
                   same(kStartReact, kStartReactBytes, sizeof(kStartReactBytes));
    if (enemydodge::NodeWatchReady()) {
        enemydodge::SetNodeWatcher(&OnNode);
    }
    Log("defend: the enemies' response to being hit %s",
        g_ready ? "found (enemy_defend.txt: real hits count as the game's own)"
                : "NOT as expected: real hits still carry the attack's tag, but no count is raised");
    Log("defend: the game's melee hit tag of Jin's katana: %s; the enemies' node updates: %s; "
        "the react-mode fallback: %s",
        g_seenHook ? "watched" : "NOT as expected (only the rows' tags)",
        enemydodge::NodeWatchReady() ? "watched" : "NOT watched (no class lines, no fallback)",
        g_reactReady ? "ready" : "NOT ready");
}

void Remove() {
    enemydodge::SetNodeWatcher(nullptr);
    g_ready = false;
    g_reactReady = false;
    g_hook = {};
    g_seenHook = {};
}

void Set(const Settings& settings) {
    const bool was = g_on.exchange(settings.on);
    const int wasMost = g_most.exchange(settings.most);
    if (was != settings.on || wasMost != settings.most) {
        if (!settings.on) {
            Log("defend: enemy_defend.txt off: real hits carry only the blade's tags, as before");
        } else if (settings.most == 0) {
            Log("defend: enemy_defend.txt: real hits carry the attack's tag; the game's own counts "
                "(\"game\"), no fallback");
        } else {
            Log("defend: enemy_defend.txt: real hits carry the attack's tag; a response to being "
                "hit or to Jin's attack ending fires after at most %d real hit(s), else his "
                "class's react mode (the fallback)%s",
                settings.most, g_ready ? "" : " (NOT ready: the tag only)");
        }
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

uint64_t HitTag(uintptr_t weapon, uint64_t key) {
    if (!weapon || !key) {
        return 0;
    }
    uintptr_t data = 0, rows = 0;
    int count = 0;
    bool found = false;
    uint64_t rowTag = kNoTag;
    int tagged = 0;
    uint64_t firstKeys[4] = {}, firstTags[4] = {};
    if (ReadValue(weapon + kWeaponData, &data) && ReadValue(data + kAbilityRows, &rows) &&
        ReadValue(data + kAbilityRowCount, &count) && rows && count > 0 && count <= 4096) {
        for (int i = 0; i < count; ++i) {
            const uintptr_t row = rows + static_cast<uintptr_t>(i) * kAbilityRowSize;
            uint64_t k = 0, t = kNoTag;
            if (!ReadValue(row, &k) || !ReadValue(row + kAbilityHitTag, &t)) {
                continue;
            }
            if (k == key) {
                found = true;
                rowTag = t;
            }
            if (UsableTag(t)) {
                if (tagged < 4) {
                    firstKeys[tagged] = k;
                    firstTags[tagged] = t;
                }
                ++tagged;
            }
        }
    }
    uint64_t seenSame = 0, seenAny = 0;
    {
        std::lock_guard lock(g_lock);
        seenAny = g_seenLast;
        for (const Seen& s : g_seen) {
            if (s.key == key) {
                seenSame = s.tag;
            }
        }
    }
    const TagChoice choice = ChooseTag(rowTag, seenSame, seenAny);
    // Logged once per weapon (which of its rows have a tag at all), and for each ability when
    // what its real hits carry changes. Real hits are made on the game's thread only.
    static uintptr_t lastWeapon = 0;
    static TagMemo memo[2];
    static int logged = 0;
    if (weapon != lastWeapon) {
        lastWeapon = weapon;
        memo[0] = memo[1] = TagMemo{};
        Log("defend: weapon %llX: %d of its %d ability row(s) have a hit tag (+0x68)%s "
            "%016llX>%016llX %016llX>%016llX %016llX>%016llX %016llX>%016llX",
            static_cast<unsigned long long>(weapon), tagged, count,
            tagged ? "; the first (key>tag):" : "", static_cast<unsigned long long>(firstKeys[0]),
            static_cast<unsigned long long>(firstTags[0]),
            static_cast<unsigned long long>(firstKeys[1]),
            static_cast<unsigned long long>(firstTags[1]),
            static_cast<unsigned long long>(firstKeys[2]),
            static_cast<unsigned long long>(firstTags[2]),
            static_cast<unsigned long long>(firstKeys[3]),
            static_cast<unsigned long long>(firstTags[3]));
    }
    TagMemo* m = memo[0].key == key || memo[0].key == 0 ? &memo[0] : &memo[1];
    if (m->key != key || m->tag != choice.tag || m->from != static_cast<int>(choice.from)) {
        *m = TagMemo{key, choice.tag, static_cast<int>(choice.from)};
        if (logged++ < 24) {
            Log("defend: weapon %llX ability %016llX: its row %s (tag %016llX); the game's own hit "
                "of it seen with %016llX; a real hit carries %016llX (%s)",
                static_cast<unsigned long long>(weapon), static_cast<unsigned long long>(key),
                found ? "found" : "NOT found", static_cast<unsigned long long>(rowTag),
                static_cast<unsigned long long>(seenSame),
                static_cast<unsigned long long>(choice.tag), TagFromText(choice.from));
        }
    }
    return choice.tag;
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
    // His count of real hits (the node watcher decides from it).
    Foe* f = FindFoe(target);
    if (!f) {
        Foe* oldest = nullptr;
        for (Foe& o : g_foes) {
            if (!o.person) {
                f = &o;
                break;
            }
            const uint64_t last = o.lastMs > o.ourSetMs ? o.lastMs : o.ourSetMs;
            const uint64_t oldestLast =
                oldest ? (oldest->lastMs > oldest->ourSetMs ? oldest->lastMs : oldest->ourSetMs) : 0;
            if (!oldest || last < oldestLast) {
                oldest = &o;
            }
        }
        if (!f) {
            f = oldest;  // the oldest is dropped (a dead enemy's react mode, long gone)
            *f = Foe{};
        } else {
            g_foeCount.fetch_add(1);
        }
        f->person = target;
    }
    if (f->hits > 0 && now - f->lastMs > kSeriesMs) {
        ResetCount(f);
    }
    ++f->hits;
    f->lastMs = now;
}

void SetHoldWhileThreatened(bool on) {
    if (g_holdThreat.exchange(on) != on) {
        Log("defend: the mod's react mode is held while the blade keeps meeting him: %s "
            "(at least %llu ms, then %llu ms with no blade on him, at most %llu ms)",
            on ? "ON (enemy_guards.txt ai)" : "off", static_cast<unsigned long long>(kHoldMs),
            static_cast<unsigned long long>(kThreatQuietMs),
            static_cast<unsigned long long>(kMostHoldMs));
    }
}

void NoteThreat(uintptr_t target) {
    if (!target || !g_holdThreat.load(std::memory_order_relaxed) ||
        g_foeCount.load(std::memory_order_relaxed) <= 0) {
        return;
    }
    std::lock_guard lock(g_lock);
    if (Foe* f = FindFoe(target)) {
        f->threatMs = GetTickCount64();
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "enemydefend"; }
    // Before fakeattack (the table's `after`): plan_probe.txt's hook takes the start of the
    // same function.
    bool Install(const feature::InstallCtx& c) override {
        enemydefend::Install(c.base);
        return true;
    }
    void Remove() override {
        enemydefend::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        {
            // enemy_defend.txt: real hits count toward the enemies' decision to defend (on with
            // no file; "off", "game" or the most real hits; EnemyDefend.h).
            switches::Stream file(v.Dir(), L"enemy_defend.txt");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            enemydefend::Set(enemydefend::Parse(text, static_cast<bool>(file)));
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::enemydefend
