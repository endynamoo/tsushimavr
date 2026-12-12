#include "game/BattlefieldDeadGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "debug/DebugTools.h"  // the add-to-world stacks (NpcTrace.h)
#include "feature/Feature.h"
#include "game/BattlefieldDead.h"
#include "game/GamePiecesGame.h"
#include "game/IntroHorde.h"  // kLocalHero, kLife
#include "game/AnimalKind.h"
#include "game/MoreEnemies.h"  // SetDeadCap: the dead pool's slots at its constructor
#include "game/NpcTrace.h"
#include "game/SpawnSystem.h"
#include "game/SystemicDump.h"
#include "game/SystemicDumpGame.h"  // FindPieces, ManagerNow

namespace tsv::battlefield {
namespace {

namespace sd = systemicdump;

constexpr const char* kTag = "battlefield";
constexpr uint32_t kTickMs = 250;
constexpr uint64_t kSettleMs = 5000;        // the first pass, after Jin stands this long
constexpr uint32_t kMostClass = 0x500;      // class ids walked (the registry ends before +0x1E9C8)
constexpr int kMostPerClass = 40000;        // objects of one class walked
constexpr int kMostObjects = 400000;        // objects walked in one pass
constexpr int kMostRows = 8192;             // rows of one prefab table looked through
constexpr float kSlotNearCm = 1200.0f;      // objects this near a dead pool's live slot
constexpr int kMostSlots = 64;
// The people section (NpcTrace.h): CRoster 0x1AD, CEncounter 0xB2, CDefendEncounter 0xB3
// (CRUNCH-OCCUPATION-RESEARCH.md; FortressGame.cpp reads the encounters' rosters).
constexpr uint32_t kRosterClass = 0x1AD, kEncounterClass = 0xB2, kDefendEncounterClass = 0xB3;
constexpr uintptr_t kEncAlarm = 0x2D8, kEncRosters = 0x2A0, kEncRosterCount = 0x2A8;
constexpr uintptr_t kRosterTaskWord = 0xD8;  // the owning task's word (uint16)
constexpr int kMostEncRosters = 64, kMostRosterMembers = 128, kMostLiveSystemics = 256;
constexpr int kLeadWords = 0x40;  // pointer-sized fields read for leads and links
constexpr int kMostLeads = 16;
// A person's health and the two words CloneDonor (MoreEnemies.cpp) reads as faction and relation.
constexpr uintptr_t kPersonFaction = 0x3670, kPersonRelation = 0x367C;
// The class names, by id, filled by the game at its start (RE-NOTES "Arrows in flight").
constexpr uintptr_t kClassNames = 0x17A82E0;
// An object's prefab data, the data's name hash, its resource table (LEGENDS-LOOKS.md 1.1).
constexpr uintptr_t kObjectData = 0x28, kDataHash = 0x18, kDataTable = 0x30;
constexpr uintptr_t kTableRows = 0x30, kTableCount = 0x38;
// People: CStep 0xE, CHero 0xF, CStepSwap 0x11 (RE-NOTES "Animal hits").
bool Person(uint32_t id) { return id == 0xE || id == 0x11; }

enum Need : int { kGameObject, kPosition, kManagerStore, kNeedCount };
constexpr sd::PieceId kFrom[kNeedCount] = {sd::kGameObject, sd::kPosition, sd::kManagerStore};
pieces::Piece g_pieces[kNeedCount];
pieces::Found g_found[kNeedCount];
int g_ready = -1;  // -1 not looked for, 0 missing, 1 every piece found (the probe's thread only)
std::atomic<bool> g_codeReady{false};  // g_ready == 1, for the game's thread (Jin's place)
uintptr_t g_base = 0, g_imageEnd = 0;

// --- Guarded reads (no C++ objects in these: SEH) ----------------------------------------------

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t from, T fallback = T{}) {
    T v{};
    return Copy(from, &v, sizeof(v)) ? v : fallback;
}

bool InImage(uintptr_t v) { return v >= g_base && v < g_imageEnd; }
bool HeapLike(uintptr_t v) {
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !InImage(v) && (v & 7) == 0;
}

// +0x93C070: the object's place; a leaf that only reads the object and its parent.
bool CallPosition(uintptr_t fn, uintptr_t object, float out[4]) {
    using Fn = float*(__fastcall*)(uintptr_t, float*);
    __try {
        reinterpret_cast<Fn>(fn)(object, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Place(uintptr_t object, float out[3]) {
    float p[4] = {};
    if (!HeapLike(object) || !CallPosition(g_base + g_found[kPosition].at, object, p)) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    std::memcpy(out, p, 3 * sizeof(float));
    return true;
}

bool FindCode() {
    if (g_ready >= 0) return g_ready == 1;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    g_imageEnd = g_base + nt->OptionalHeader.SizeOfImage;
    for (int i = 0; i < kNeedCount; ++i) g_pieces[i] = sd::kPieces[kFrom[i]];
    const bool all = pieces::FindAll(kTag, g_pieces, kNeedCount, g_found);
    if (!all) Log("%s: OFF: a piece of the game's code is missing (another game build?)", kTag);
    g_ready = all ? 1 : 0;
    g_codeReady.store(all, std::memory_order_release);
    return all;
}

uintptr_t GameObject() { return g_base + g_found[kGameObject].data; }

std::string ClassNameOf(uint32_t id) {
    const uintptr_t p = Get<uintptr_t>(g_base + kClassNames + id * 8ull);
    if (!InImage(p)) return "";
    char raw[64] = {};
    if (!Copy(p, raw, sizeof(raw) - 1)) return "";
    return ClassName(raw, sizeof(raw));
}

// The first catalogue name in a prefab's resource table, or "".
std::string HeldName(uintptr_t data) {
    const uintptr_t table = Get<uintptr_t>(Get<uintptr_t>(data + kDataTable));
    if (!HeapLike(table)) return "";
    const uintptr_t rows = Get<uintptr_t>(table + kTableRows);
    const int32_t count = Get<int32_t>(table + kTableCount, -1);
    if (!HeapLike(rows) || count <= 0 || count > kMostRows) return "";
    std::vector<uint64_t> words(static_cast<size_t>(count) * 2);
    if (!Copy(rows, words.data(), words.size() * 8)) return "";
    for (int i = 0; i < count; ++i) {
        if (const Entry* e = Find(words[i * 2ull])) return FullName(*e);
    }
    return "";
}

// --- One pass -----------------------------------------------------------------------------------

struct Slot {
    float at[3] = {};
    uintptr_t instance = 0;
};

std::string Pools(const float jin[3], std::vector<Slot>* slots) {
    std::string out;
    const uintptr_t mgr = Get<uintptr_t>(g_base + g_found[kManagerStore].data);
    if (!HeapLike(mgr)) return "dead pools: no systemic manager now\n";
    const int32_t n = Get<int32_t>(mgr + sd::kMgrPoolCount, -1);
    const uintptr_t pools = Get<uintptr_t>(mgr + sd::kMgrPools);
    if (n < 0 || n > 512 || !HeapLike(pools)) return "dead pools: the manager's pools did not read\n";
    char b[400];
    std::snprintf(b, sizeof(b), "dead pools (of %d; manager spacing %.0f m, pawns suppress %d, unspawn %d):\n", n,
                  Get<float>(mgr + sd::kMgrSpacing) / 100.0f, Get<int32_t>(mgr + sd::kMgrSuppress),
                  Get<int32_t>(mgr + sd::kMgrUnspawn));
    out += b;
    int found = 0;
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = pools + static_cast<uintptr_t>(i) * sd::kPoolStride;
        const uint32_t mask = Get<uint32_t>(pool + sd::kPoolEncounterMask);
        if (!DeadPool(mask)) continue;
        ++found;
        const int32_t live = Get<int32_t>(pool + sd::kPoolLiveCount);
        const int32_t slotCount = Get<int32_t>(pool + sd::kPoolSlotCount);
        std::snprintf(b, sizeof(b),
                      "  pool %d: name %s, %s, cap %d, live %d (slots %d), spacing %.0f m, radius %.0f m, sites %s, encounters %s\n",
                      i, Hex(Get<uint64_t>(pool + sd::kPoolName)).c_str(),
                      sd::SpawnKindName(Get<int32_t>(pool + sd::kPoolKind, -1)),
                      Get<int32_t>(pool + sd::kPoolCap), live, slotCount,
                      Get<float>(pool + sd::kPoolSpacing) / 100.0f, Get<float>(pool + sd::kPoolRadius) / 100.0f,
                      sd::MaskNames(Get<uint32_t>(pool + sd::kPoolSiteMask), sd::kSiteKinds, sd::SiteKindName).c_str(),
                      sd::MaskNames(mask, sd::kEncounterKinds, sd::EncounterKindName).c_str());
        out += b;
        const uintptr_t slotBase = Get<uintptr_t>(pool + sd::kPoolSlots);
        const uintptr_t index = Get<uintptr_t>(pool + sd::kPoolLive);
        if (live <= 0 || live > slotCount || slotCount > 4096 || !HeapLike(slotBase) || !HeapLike(index)) continue;
        for (int l = 0; l < live; ++l) {
            const int32_t s = Get<int32_t>(index + l * 4ull, -1);
            if (s < 0 || s >= slotCount) continue;
            const uintptr_t slot = slotBase + static_cast<uintptr_t>(s) * sd::kSlotStride;
            Slot one;
            one.instance = Get<uintptr_t>(slot + sd::kSlotInstance);
            if (!Copy(slot + sd::kSlotPlace, one.at, sizeof(one.at))) continue;
            const Where w = From(jin, one.at);
            const uintptr_t data = HeapLike(one.instance) ? Get<uintptr_t>(one.instance + kObjectData) : 0;
            std::snprintf(b, sizeof(b), "    live slot %d: %.0f m at %.0f deg, %+.0f m up (%.0f %.0f %.0f), instance vtable +0x%llX, its data's hash %s\n",
                          s, w.distM, w.bearingDeg, w.upM, one.at[0], one.at[1], one.at[2],
                          static_cast<unsigned long long>(HeapLike(one.instance) ? Get<uintptr_t>(one.instance) - g_base : 0),
                          HeapLike(data) ? Hex(Get<uint64_t>(data + kDataHash)).c_str() : "-");
            out += b;
            if (static_cast<int>(slots->size()) < kMostSlots) slots->push_back(one);
        }
    }
    if (!found) out += "  none (no pool has a dead encounter now)\n";
    return out;
}

float FlatCm(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy);
}

// What the walk keeps for the people section (NpcTrace.h): every object's class, the rosters,
// the encounters, and the people within the radius.
struct Walk {
    std::unordered_map<uintptr_t, uint32_t> classOf;
    std::vector<uintptr_t> rosters;
    std::vector<std::pair<uintptr_t, uint32_t>> encounters;  // and their class
    std::vector<Seen> people;
};

std::string Objects(const float jin[3], const std::vector<Slot>& slots, const Settings& s, Walk* walk) {
    const uintptr_t game = GameObject();
    std::vector<Seen> seen, bySlot;
    walk->classOf.reserve(1 << 16);
    int walked = 0, classes = 0;
    bool cut = false;
    for (uint32_t id = 1; id < kMostClass && walked < kMostObjects; ++id) {
        uintptr_t o = Get<uintptr_t>(game + sd::kRegistry + id * 0x10ull);
        if (!HeapLike(o) || !InImage(Get<uintptr_t>(o))) continue;
        ++classes;
        std::string name;
        bool named = false;
        for (int k = 0; HeapLike(o) && k < kMostPerClass; ++k, o = Get<uintptr_t>(o + sd::kRegistryNext)) {
            if (++walked >= kMostObjects) {
                cut = true;
                break;
            }
            if (!InImage(Get<uintptr_t>(o))) break;  // not an object: the list is being changed
            walk->classOf.emplace(o, id);
            if (id == kRosterClass) walk->rosters.push_back(o);
            if (id == kEncounterClass || id == kDefendEncounterClass) walk->encounters.push_back({o, id});
            float at[3] = {};
            if (!Place(o, at)) continue;
            const float toJin = FlatCm(jin, at);
            bool nearSlot = false;
            for (const Slot& sl : slots) nearSlot = nearSlot || FlatCm(sl.at, at) <= kSlotNearCm;
            if (toJin > s.radiusM * 100.0f && !nearSlot) continue;
            if (!named) {
                name = ClassNameOf(id);
                named = true;
            }
            Seen one;
            one.classId = id;
            one.className = name;
            std::memcpy(one.at, at, sizeof(at));
            one.where = From(jin, at);
            one.data = Get<uintptr_t>(o + kObjectData);
            one.object = o;
            if (HeapLike(one.data)) {
                one.prefabHash = Get<uint64_t>(one.data + kDataHash);
                if (const Entry* e = Find(one.prefabHash)) {
                    one.match = FullName(*e);
                    one.matchIsPrefab = true;
                } else {
                    one.match = HeldName(one.data);
                }
            }
            if (Person(id)) one.life = Get<int32_t>(o + horde::kLife, -1);
            if (Person(id) && toJin <= s.radiusM * 100.0f) walk->people.push_back(one);
            (toJin <= s.radiusM * 100.0f ? seen : bySlot).push_back(std::move(one));
        }
    }
    std::string out;
    char b[300];
    std::snprintf(b, sizeof(b), "objects: %d walked in %d classes%s; %zu within %.0f m of Jin, %zu near a dead pool's slot\n",
                  walked, classes, cut ? " (CUT short)" : "", seen.size(), s.radiusM, bySlot.size());
    out += b;
    int corpses = 0;
    for (const Seen& x : seen) corpses += x.match.rfind("corpse", 0) == 0 || x.life == 3 ? 1 : 0;
    std::snprintf(b, sizeof(b), "near Jin: %d corpses (catalogue props and dead people)\n", corpses);
    out += b;
    out += "by prefab (catalogue first, then the most numerous):\n";
    for (const Group& g : GroupSeen(seen)) out += GroupLine(g);
    size_t dropped = 0;
    Nearest(seen, static_cast<size_t>(s.lines), &dropped);
    out += "nearest first:\n";
    for (const Seen& x : seen) out += SeenLine(x);
    if (dropped) out += "  ... and " + std::to_string(dropped) + " more (lines <n>)\n";
    if (!bySlot.empty()) {
        out += "near the dead pools' live slots (12 m):\n";
        for (const Group& g : GroupSeen(bySlot)) out += GroupLine(g);
        Nearest(bySlot, static_cast<size_t>(s.lines), &dropped);
        for (const Seen& x : bySlot) out += SeenLine(x);
    }
    return out;
}

// --- The people near Jin and who spawned them (NpcTrace.h) ------------------------------------

namespace nt = npctrace;

struct PoolSlot {
    int pool = -1;
    uint64_t name = 0;
    std::string kinds;
    int slot = -1;
    uintptr_t instance = 0;
    float at[3] = {};
};

// Every systemic pool's live slots (not only the dead pools').
// Every pool (its address too: the "enemies: pool <address> tried" lines of MoreEnemies.cpp name
// a pool by it) into `list`, and its live slots.
std::vector<PoolSlot> AllPoolSlots(std::vector<uintptr_t>* liveObjects, std::string* list) {
    std::vector<PoolSlot> out;
    const uintptr_t mgr = Get<uintptr_t>(g_base + g_found[kManagerStore].data);
    if (!HeapLike(mgr)) return out;
    const int32_t n = Get<int32_t>(mgr + sd::kMgrPoolCount, -1);
    const uintptr_t pools = Get<uintptr_t>(mgr + sd::kMgrPools);
    if (n < 0 || n > 512 || !HeapLike(pools)) return out;
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = pools + static_cast<uintptr_t>(i) * sd::kPoolStride;
        const int32_t live = Get<int32_t>(pool + sd::kPoolLiveCount);
        const int32_t slotCount = Get<int32_t>(pool + sd::kPoolSlotCount);
        const uintptr_t slotBase = Get<uintptr_t>(pool + sd::kPoolSlots);
        const uintptr_t index = Get<uintptr_t>(pool + sd::kPoolLive);
        const std::string kinds =
            sd::MaskNames(Get<uint32_t>(pool + sd::kPoolEncounterMask), sd::kEncounterKinds, sd::EncounterKindName);
        if (list) {
            char b[400];
            std::snprintf(b, sizeof(b), "  pool %d at 0x%016llX: name %s, %s, cap %d, live %d (slots %d), sites %s, encounters %s\n",
                          i, static_cast<unsigned long long>(pool), Hex(Get<uint64_t>(pool + sd::kPoolName)).c_str(),
                          sd::SpawnKindName(Get<int32_t>(pool + sd::kPoolKind, -1)), Get<int32_t>(pool + sd::kPoolCap),
                          live, slotCount,
                          sd::MaskNames(Get<uint32_t>(pool + sd::kPoolSiteMask), sd::kSiteKinds, sd::SiteKindName).c_str(),
                          kinds.c_str());
            *list += b;
        }
        if (live <= 0 || live > slotCount || slotCount > 4096 || !HeapLike(slotBase) || !HeapLike(index)) continue;
        for (int l = 0; l < live; ++l) {
            const int32_t sl = Get<int32_t>(index + l * 4ull, -1);
            if (sl < 0 || sl >= slotCount) continue;
            const uintptr_t slot = slotBase + static_cast<uintptr_t>(sl) * sd::kSlotStride;
            PoolSlot p;
            p.pool = i;
            p.name = Get<uint64_t>(pool + sd::kPoolName);
            p.kinds = kinds;
            p.slot = sl;
            p.instance = Get<uintptr_t>(slot + sd::kSlotInstance);
            if (!Copy(slot + sd::kSlotPlace, p.at, sizeof(p.at))) continue;
            out.push_back(std::move(p));
        }
    }
    // The manager's live systemic objects (+0x248, 0x28 each, the object first; SystemicDumpGame.cpp).
    const int32_t liveCount = Get<int32_t>(mgr + sd::kMgrLiveCount);
    const uintptr_t liveList = Get<uintptr_t>(mgr + sd::kMgrLive);
    if (liveObjects && liveCount > 0 && liveCount <= kMostLiveSystemics && HeapLike(liveList)) {
        for (int i = 0; i < liveCount; ++i) {
            liveObjects->push_back(Get<uintptr_t>(liveList + static_cast<uintptr_t>(i) * sd::kMgrLiveStride));
        }
    }
    return out;
}

// The first kLeadWords pointer-sized fields of an object (zeros if they did not read), kept
// for the pass.
using Words = std::vector<uint64_t>;
const Words& WordsOf(std::unordered_map<uintptr_t, Words>& cache, uintptr_t object) {
    auto it = cache.find(object);
    if (it != cache.end()) return it->second;
    Words w(kLeadWords, 0);
    if (!HeapLike(object) || !Copy(object, w.data(), w.size() * 8)) std::fill(w.begin(), w.end(), 0);
    return cache.emplace(object, std::move(w)).first->second;
}

// A pointer between `a` and `b`, either way, in their first kLeadWords fields ("" none).
std::string Between(std::unordered_map<uintptr_t, Words>& cache, uintptr_t a, const char* aName, uintptr_t b,
                    const char* bName) {
    if (!a || !b) return "";
    char t[160];
    if (a == b) {
        std::snprintf(t, sizeof(t), "the %s IS the %s", bName, aName);
        return t;
    }
    int at = nt::OffsetOf(WordsOf(cache, a).data(), kLeadWords, b);
    if (at >= 0) {
        std::snprintf(t, sizeof(t), "%s+0x%X == %s", aName, at, bName);
        return t;
    }
    at = nt::OffsetOf(WordsOf(cache, b).data(), kLeadWords, a);
    if (at >= 0) {
        std::snprintf(t, sizeof(t), "%s+0x%X == %s", bName, at, aName);
        return t;
    }
    return "";
}

// Its first kLeadWords fields that point at another object of the registry: "+0x28 -> 0x...
// class 0xE CStep".
std::string Leads(std::unordered_map<uintptr_t, Words>& cache, const Walk& w, uintptr_t object, const char* what) {
    const Words& words = WordsOf(cache, object);
    std::string out;
    int n = 0;
    char b[200];
    for (int i = 0; i < kLeadWords && n < kMostLeads; ++i) {
        const uintptr_t v = static_cast<uintptr_t>(words[i]);
        if (!v || v == object) continue;
        const auto it = w.classOf.find(v);
        if (it == w.classOf.end()) continue;
        std::snprintf(b, sizeof(b), "%s+0x%X -> 0x%016llX %s", n ? "; " : "", i * 8, static_cast<unsigned long long>(v),
                      ClassText(it->second, ClassNameOf(it->second)).c_str());
        out += b;
        ++n;
    }
    std::snprintf(b, sizeof(b), "    %s leads: ", what);
    return std::string(b) + (out.empty() ? "none (no field in its first 0x200 bytes points at a registry object)" : out) +
           "\n";
}

struct MemberOf {
    uintptr_t roster = 0, member = 0;
    int index = -1, count = 0;
};

std::string People(Walk& w, const Settings& s, std::string* summary) {
    // The person -> member map, from every roster the walk found.
    std::unordered_map<uintptr_t, MemberOf> memberOf;
    const uintptr_t rosterVt = g_base + horde::kRosterVtable;
    int rostersRead = 0;
    for (uintptr_t r : w.rosters) {
        if (Get<uintptr_t>(r) != rosterVt) continue;
        const uintptr_t list = Get<uintptr_t>(r + horde::kMembers);
        const int32_t count = Get<int32_t>(r + horde::kMemberCount, -1);
        if (count < 0 || count > kMostRosterMembers || (count > 0 && !HeapLike(list))) continue;
        ++rostersRead;
        for (int i = 0; i < count; ++i) {
            const uintptr_t m = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8);
            const uintptr_t who = HeapLike(m) ? Get<uintptr_t>(m + horde::kMemberPerson) : 0;
            if (HeapLike(who)) memberOf[who] = MemberOf{r, m, i, count};
        }
    }
    // The roster -> encounter map.
    struct EncOf {
        uintptr_t encounter = 0;
        uint32_t cls = 0;
        int alarm = -100;
    };
    std::unordered_map<uintptr_t, EncOf> encOf;
    for (const auto& [enc, cls] : w.encounters) {
        const int32_t alarm = Get<int32_t>(enc + kEncAlarm, -100);
        const uintptr_t list = Get<uintptr_t>(enc + kEncRosters);
        const int32_t count = Get<int32_t>(enc + kEncRosterCount, -1);
        if (alarm < 0 || alarm > 3 || count < 0 || count > kMostEncRosters || (count > 0 && !HeapLike(list))) continue;
        for (int i = 0; i < count; ++i) {
            const uintptr_t r = Get<uintptr_t>(list + static_cast<uintptr_t>(i) * 8);
            if (HeapLike(r)) encOf[r] = EncOf{enc, cls, alarm};
        }
    }
    std::vector<uintptr_t> liveObjects;
    std::string poolList;
    const std::vector<PoolSlot> slots = AllPoolSlots(&liveObjects, &poolList);
    std::unordered_map<uintptr_t, Words> cache;

    std::vector<Seen> people = w.people;
    size_t dropped = 0;
    Nearest(people, static_cast<size_t>(s.lines), &dropped);
    uint64_t addsKept = 0;
    debugtools::AddedBy(0, nullptr, &addsKept);
    char b[600];
    std::snprintf(b, sizeof(b),
                  "people within %.0f m: %zu (%d rosters read of %zu, %zu encounters, %zu live pool slots, %zu live "
                  "systemic objects; add stacks kept %llu, world hooks %s)\n",
                  s.radiusM, w.people.size(), rostersRead, w.rosters.size(), w.encounters.size(), slots.size(),
                  liveObjects.size(), static_cast<unsigned long long>(addsKept),
                  debugtools::WorldHooked() ? "in" : "NOT in");
    std::string out = b;
    out += "every systemic pool (the address names the pool of an \"enemies: pool <address> tried\" line):\n";
    out += poolList.empty() ? std::string("  none (no systemic manager now)\n") : poolList;
    std::vector<std::string> aliveKeys;
    int dead = 0;
    const uint64_t now = GetTickCount64();
    for (const Seen& p : people) {
        const uintptr_t o = p.object;
        const int32_t archetype = Get<int32_t>(o + horde::kArchetype, -1);
        std::snprintf(b, sizeof(b),
                      "person 0x%016llX: %s, %s (archetype %d, faction %s), life %d%s, hp %.0f of %.0f, +0x3670 %d, "
                      "+0x367C %d; %.1f m at %.0f deg, %+.1f m up (%.0f %.0f %.0f)\n",
                      static_cast<unsigned long long>(o), ClassText(p.classId, p.className).c_str(),
                      animal::Name(archetype), archetype, spawnsys::FactionName(spawnsys::FactionOfPerson(o)), p.life,
                      p.life == 3 ? " DEAD" : p.life == 2 ? " downed" : p.life == 0 ? " alive" : "",
                      Get<float>(o + horde::kHealth, -1.0f), Get<float>(o + horde::kMostHealth, -1.0f),
                      Get<int32_t>(o + kPersonFaction, -1), Get<int32_t>(o + kPersonRelation, -1), p.where.distM,
                      p.where.bearingDeg, p.where.upM, p.at[0], p.at[1], p.at[2]);
        out += b;

        nt::Links l;
        l.modMade = spawnsys::IsModMade(o);
        const auto mit = memberOf.find(o);
        if (mit != memberOf.end()) {
            l.roster = mit->second.roster;
            l.member = mit->second.member;
            l.memberIndex = mit->second.index;
            l.memberCount = mit->second.count;
        } else {
            uintptr_t r = 0;
            const uintptr_t m = enemies::RosterMemberOf(o, &r);
            if (m && r) {
                l.roster = r;
                l.member = m;
                l.rosterFromHooks = true;
                l.memberCount = Get<int32_t>(r + horde::kMemberCount, 0);
            }
        }
        if (l.roster) {
            l.taskWord = Get<uint16_t>(l.roster + kRosterTaskWord, 0xFFFF);
            spawnsys::Caller c = spawnsys::Caller::Groups;
            if (spawnsys::IsOurs(l.member, &c)) {
                l.modMade = true;
                l.modCaller = spawnsys::CallerName(c);
            }
            const auto eit = encOf.find(l.roster);
            if (eit != encOf.end()) {
                l.encounter = eit->second.encounter;
                l.encounterClass = eit->second.cls;
                l.alarm = eit->second.alarm;
            }
        }
        // A systemic pool: a pointer between a live slot's instance and the person, its member,
        // roster or encounter (verified); else the nearest live slot within kPoolNearCm (a guess).
        const struct {
            uintptr_t at;
            const char* name;
        } mine[] = {{o, "person"}, {l.member, "member"}, {l.roster, "roster"}, {l.encounter, "encounter"}};
        float nearestCm = nt::kPoolNearCm + 1.0f;
        const PoolSlot* nearest = nullptr;
        for (const PoolSlot& ps : slots) {
            for (const auto& m : mine) {
                const std::string how = Between(cache, ps.instance, "slot instance", m.at, m.name);
                if (how.empty()) continue;
                l.pool = ps.pool;
                l.poolName = ps.name;
                l.poolKinds = ps.kinds;
                l.poolVerified = true;
                l.poolHow = "live slot " + std::to_string(ps.slot) + ": " + how;
                break;
            }
            if (l.poolVerified) break;
            const float cm = FlatCm(ps.at, p.at);
            if (cm < nearestCm) {
                nearestCm = cm;
                nearest = &ps;
            }
        }
        if (!l.poolVerified && nearest) {
            l.pool = nearest->pool;
            l.poolName = nearest->name;
            l.poolKinds = nearest->kinds;
            char t[96];
            std::snprintf(t, sizeof(t), "its live slot %d is %.0f m from the person, no pointer between them",
                          nearest->slot, nearestCm / 100.0f);
            l.poolHow = t;
        }
        for (size_t i = 0; i < liveObjects.size() && l.liveSystemic < 0; ++i) {
            for (const auto& m : mine) {
                const std::string how = Between(cache, liveObjects[i], "live object", m.at, m.name);
                if (how.empty()) continue;
                l.liveSystemic = static_cast<int>(i);
                l.liveHow = how;
                break;
            }
        }
        nt::Added a;
        if (debugtools::AddedBy(o, &a, nullptr)) {
            l.added = true;
            if (const nt::KnownFn* k = nt::FirstKnown(a)) l.addedBy = std::string(k->system) + " (" + k->name + ")";
        }
        out += nt::OwnerText(l);
        if (l.added) {
            std::snprintf(b, sizeof(b), "    added to the world %.0f s ago%s%s; stack: ", (now - a.tickMs) / 1000.0,
                          l.addedBy.empty() ? "" : " by ", l.addedBy.c_str());
            out += b + nt::StackText(a) + "\n";
        } else {
            out += "    added to the world: no stack kept (added before the probe was on, or the hook is not in)\n";
        }
        out += Leads(cache, w, o, "person");
        if (l.roster) out += Leads(cache, w, l.roster, "roster");
        if (p.life == 3) ++dead;
        else aliveKeys.push_back(nt::OwnerKey(l));
    }
    if (dropped) out += "  ... and " + std::to_string(dropped) + " more people (lines <n>)\n";
    *summary = nt::SummaryLine(aliveKeys, dead, s.radiusM);
    return out;
}

// --- Step A: the dead pools opened up (the game's thread) --------------------------------------

constexpr uint64_t kApplyMs = 2000, kStatusMs = 10000;
constexpr uint32_t kPoolSlotRoom = 0x105C;  // the slots the constructor made (MoreEnemies.cpp kPoolCapacity)
std::atomic<bool> g_vr{false};
std::atomic<bool> g_deadOn{false};
std::atomic<float> g_spacingM{kDefaultDeadSpacingM};
std::atomic<int> g_cap{kDefaultDeadCap};

bool Put32(uintptr_t to, const void* from) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, 4);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Opened {
    uintptr_t manager = 0;
    int index = -1;
    uint64_t name = 0;
    float spacingCm = 0.0f;   // the game's
    int32_t cap = 0;          // the game's (or more_enemies.txt's) before ours
    float ourSpacingCm = 0.0f;
    int32_t ourCap = -1;      // -1: not written
};
std::vector<Opened> g_opened;  // the game's thread only
uint64_t g_lastApply = 0, g_lastStatus = 0;

uintptr_t PoolAt(uintptr_t mgr, int i) {
    return Get<uintptr_t>(mgr + sd::kMgrPools) + static_cast<uintptr_t>(i) * sd::kPoolStride;
}

// Put the game's values back: only into a pool of the same manager, with the same name, that
// still holds what we wrote.
void PutBack(const char* why) {
    if (g_opened.empty()) return;
    const uintptr_t mgr = sd::ManagerNow();
    int back = 0, gone = 0;
    for (const Opened& o : g_opened) {
        const uintptr_t pool = mgr && mgr == o.manager ? PoolAt(mgr, o.index) : 0;
        if (!pool || Get<uint64_t>(pool + sd::kPoolName) != o.name) {
            ++gone;
            continue;
        }
        if (Get<float>(pool + sd::kPoolSpacing) == o.ourSpacingCm) Put32(pool + sd::kPoolSpacing, &o.spacingCm);
        if (o.ourCap >= 0 && Get<int32_t>(pool + sd::kPoolCap, -1) == o.ourCap) Put32(pool + sd::kPoolCap, &o.cap);
        ++back;
    }
    Log("%s: dead pools: %d put back to the game's spacing and cap (%s)%s", kTag, back, why,
        gone ? ", the rest are another world's" : "");
    g_opened.clear();
}

void OpenPools(uintptr_t mgr) {
    if (!g_opened.empty() && g_opened.front().manager != mgr) g_opened.clear();  // a new world
    const int32_t n = Get<int32_t>(mgr + sd::kMgrPoolCount, -1);
    if (n < 0 || n > 512) return;
    const float wantM = g_spacingM.load(std::memory_order_relaxed);
    const int wantCap = g_cap.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = PoolAt(mgr, i);
        const uint32_t mask = Get<uint32_t>(pool + sd::kPoolEncounterMask);
        if (!AllDead(mask)) continue;
        const float spacing = Get<float>(pool + sd::kPoolSpacing, -1.0f);
        const int32_t cap = Get<int32_t>(pool + sd::kPoolCap, -1);
        const int32_t slots = Get<int32_t>(pool + kPoolSlotRoom, -1);
        const DeadPlan plan = PlanDeadPool(mask, spacing, cap, slots, wantM, wantCap);
        Opened* known = nullptr;
        for (Opened& o : g_opened) known = o.index == i ? &o : known;
        if (!plan.spacing && !plan.cap) continue;
        if (!known) {
            g_opened.push_back({mgr, i, Get<uint64_t>(pool + sd::kPoolName), spacing, cap, spacing, -1});
            known = &g_opened.back();
        }
        if (plan.spacing && Put32(pool + sd::kPoolSpacing, &plan.spacingCm)) known->ourSpacingCm = plan.spacingCm;
        if (plan.cap && Put32(pool + sd::kPoolCap, &plan.capValue)) known->ourCap = plan.capValue;
        Log("%s: dead pool %d (%s): spacing %.0f m (the game's %.0f), cap %d (it was %d, %d slots)", kTag, i,
            sd::MaskNames(mask, sd::kEncounterKinds, sd::EncounterKindName).c_str(),
            Get<float>(pool + sd::kPoolSpacing) / 100.0f, known->spacingCm / 100.0f,
            Get<int32_t>(pool + sd::kPoolCap), cap, slots);
    }
}

void Status(uintptr_t mgr) {
    float jin[3] = {};
    const uintptr_t jinObj = Get<uintptr_t>(g_base + horde::kLocalHero);
    const bool placed = g_codeReady.load(std::memory_order_acquire) && HeapLike(jinObj) && Place(jinObj, jin);
    const int32_t n = Get<int32_t>(mgr + sd::kMgrPoolCount, -1);
    if (n < 0 || n > 512) return;
    for (int i = 0; i < n; ++i) {
        const uintptr_t pool = PoolAt(mgr, i);
        if (!DeadPool(Get<uint32_t>(pool + sd::kPoolEncounterMask))) continue;
        const int32_t live = Get<int32_t>(pool + sd::kPoolLiveCount);
        const int32_t slotCount = Get<int32_t>(pool + sd::kPoolSlotCount);
        const uintptr_t slotBase = Get<uintptr_t>(pool + sd::kPoolSlots);
        const uintptr_t index = Get<uintptr_t>(pool + sd::kPoolLive);
        std::vector<float> dist;
        if (placed && live > 0 && live <= slotCount && slotCount <= 4096 && HeapLike(slotBase) && HeapLike(index)) {
            for (int l = 0; l < live; ++l) {
                const int32_t s = Get<int32_t>(index + l * 4ull, -1);
                float at[3] = {};
                if (s < 0 || s >= slotCount ||
                    !Copy(slotBase + static_cast<uintptr_t>(s) * sd::kSlotStride + sd::kSlotPlace, at, sizeof(at))) {
                    continue;
                }
                dist.push_back(From(jin, at).distM);
            }
        }
        Log("%s: %s%s", kTag,
            DeadStatusLine(i, live, Get<int32_t>(pool + sd::kPoolCap), Get<float>(pool + sd::kPoolSpacing), dist).c_str(),
            placed ? "" : " (Jin's place not read: no distances)");
    }
}

// --- The thread ---------------------------------------------------------------------------------

std::string ReadText(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool g_keyWas = false;
bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    return edge;
}

void Run(std::wstring dir, bool vr) {
    std::string lastText = "?";
    bool lastPresent = false;
    Settings s;
    int session = 0, passes = 0;
    uint64_t standingSince = 0, lastPass = 0, start = GetTickCount64();
    uintptr_t lastJin = 0;
    for (;; Sleep(kTickMs)) {
        bool present = false;
        const std::string text = ReadText(dir + L"battlefield.txt", &present);
        if (text != lastText || present != lastPresent) {
            int bad = 0;
            s = Parse(text, present, &bad);
            if (s.Probe() || (s.Dead() && vr)) FindCode();
            debugtools::TraceAdds(s.Probe());  // the add-to-world stacks (NpcTrace.h), read only
            if (vr) {
                // Step A: the game's thread writes the pools (NoteImage); the constructor hook
                // sizes the JapaneseDead pool at the next world's load.
                if (s.Dead()) sd::FindPieces();
                g_spacingM.store(s.deadSpacingM, std::memory_order_relaxed);
                g_cap.store(s.deadCap, std::memory_order_relaxed);
                g_deadOn.store(s.Dead(), std::memory_order_relaxed);
                enemies::SetDeadCap(s.Dead() ? s.deadCap : 0);
                if (present || lastPresent) {
                    Log("%s: dead pools %s", kTag,
                        s.Dead() ? ("opened up: spacing " + std::to_string(static_cast<int>(s.deadSpacingM)) +
                                    " m, cap " + std::to_string(s.deadCap) +
                                    (enemies::DeadCapHookReady() ? "" : " (the pool constructor's hook is NOT in: "
                                                                        "the cap stays within the game's slots)"))
                                       .c_str()
                                 : "the game's (nodead, off or no file)");
                }
            }
            if (present || lastPresent) {
                Log("%s: battlefield.txt %s, %d words not understood%s", kTag,
                    s.Probe() ? "probe: the dead pools and the objects near Jin in battlefield_probe_N.log (Ctrl+F9: a pass now)"
                              : s.on ? "on, no probe" : "off",
                    bad, s.Probe() && g_ready != 1 ? " (its code was NOT found: nothing is read)" : "");
            }
            lastText = text;
            lastPresent = present;
        }
        const bool asked = KeyPressed();
        if (!s.Probe() || g_ready != 1) continue;
        const uint64_t now = GetTickCount64();
        const uintptr_t jinObj = Get<uintptr_t>(g_base + horde::kLocalHero);
        float jin[3] = {};
        if (!HeapLike(jinObj) || !Place(jinObj, jin)) {
            standingSince = 0;
            continue;
        }
        if (jinObj != lastJin) {  // a new world (a load): a first pass again once he stands
            tsv::heapwatch::Event("reload: a new world (Jin changed)");
            lastJin = jinObj;
            standingSince = now;
            lastPass = 0;
        }
        const bool first = !lastPass && now - standingSince >= kSettleMs;
        const bool timed = lastPass && s.everyS > 0 && now - lastPass >= s.everyS * 1000ull;
        if (!first && !timed && !asked) continue;
        lastPass = now;
        ++passes;
        std::vector<Slot> slots;
        char head[200];
        std::snprintf(head, sizeof(head), "\n# pass %d (%s), %.1f s, Jin at (%.0f %.0f %.0f) cm\n", passes,
                      asked ? "Ctrl+F9" : first ? "the world stands" : "every", (now - start) / 1000.0,
                      jin[0], jin[1], jin[2]);
        std::string out = head;
        out += Pools(jin, &slots);
        Walk walk;
        out += Objects(jin, slots, s, &walk);
        std::string summary;
        out += People(walk, s, &summary);
        if (!session) {
            session = 1;
            while (session < 100000 && Exists(dir + L"battlefield_probe_" + std::to_wstring(session) + L".log")) {
                ++session;
            }
        }
        std::ofstream log(dir + L"battlefield_probe_" + std::to_wstring(session) + L".log",
                          std::ios::binary | std::ios::app);
        log << out;
        Log("%s: pass %d written to battlefield_probe_%d.log (%s)", kTag, passes, session,
            asked ? "Ctrl+F9" : first ? "the world stands" : "every");
        Log("%s: %s", kTag, summary.c_str());
    }
}

}  // namespace

void StartThread(const std::wstring& dir, bool safeMode, bool vr) {
    if (safeMode) return;
    g_vr.store(vr, std::memory_order_relaxed);
    std::thread([dir, vr] { Run(dir, vr); }).detach();
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_vr.load(std::memory_order_relaxed)) return;
    const bool on = g_deadOn.load(std::memory_order_relaxed);
    if (!on) {
        if (!g_opened.empty()) PutBack("battlefield.txt off, nodead or no file");
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastApply < kApplyMs) return;
    g_lastApply = now;
    const uintptr_t mgr = sd::ManagerNow();
    if (!mgr) return;
    OpenPools(mgr);
    if (gameplay && !menu && now - g_lastStatus >= kStatusMs) {
        g_lastStatus = now;
        Status(mgr);
    }
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "battlefield"; }
    std::wstring_view Switch() const override { return L"battlefield.txt"; }
    void OnImage(const feature::ImageCtx& c) override {
        battlefield::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::battlefield
