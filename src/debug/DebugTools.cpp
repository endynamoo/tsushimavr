#include "debug/DebugTools.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "debug/AllFoes.h"
#include "debug/DebugFormat.h"
#include "game/AnimalKind.h"
#include "game/CameraProbe.h"
#include "game/CorpseProbe.h"
#include "game/CorpseProbeGame.h"
#include "game/FollowersGame.h"
#include "game/GameMove.h"
#include "game/RagdollGame.h"  // OnTakenFromWorld
#include "game/RealHit.h"
#include "game/SliceDraw.h"  // Leave
#include "platform/Probe.h"

namespace tsv::debugtools {
namespace {

// The game's, build v1053.9.1110.1020 (as WaveTrace.cpp, MoreAttackers.cpp and RealHit.cpp read
// them; RE-NOTES.md). Only read, and every read is guarded.
constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr uintptr_t kComp = 0x9C8;           // a person's melee component
constexpr uintptr_t kPlace = 0x180;          // his feet in the world, cm
constexpr uintptr_t kMaxHealth = 0x1970, kHealth = 0x1974, kBlock = 0x1980;
constexpr uintptr_t kMove = 0x500, kPair = 0x10B0, kPartner = 0x10B8, kAttackTarget = 0x530;
// Jin's ring of incoming attacks: +0x18B0 the first, +0x18B4 how many, 12 of 0x30 from +0x18B8
// (a person first; +0x2C 0x7FFFFFFF while it waits).
constexpr uintptr_t kRingFirst = 0x18B0, kRingCount = 0x18B4, kRing = 0x18B8, kRingStride = 0x30;
constexpr uintptr_t kRingWaits = 0x2C;
constexpr int kRingSize = 12;
// A director: +0x38 its target, +0x430/+0x438 its members (0x90 each: +0x10 role, [+8]+0x50
// what the wave tells him).
constexpr uintptr_t kDirTarget = 0x38, kMembers = 0x430, kMemberCount = 0x438, kStride = 0x90;
constexpr uintptr_t kRole = 0x10, kOrderHolder = 8, kOrder = 0x50;

constexpr int kMostDirectors = 16, kMostMembers = 24, kMostPeople = 48;
constexpr float kFarthestM = 40.0f;
constexpr int kMostCensusLines = 6000, kMostJinLines = 8000, kMostMarkLines = 4000;
constexpr int kMostMisses = 200;

std::wstring g_dir;
uintptr_t g_base = 0;
std::atomic<bool> g_run{false};
std::thread g_thread;

std::atomic<bool> g_missOn{false}, g_censusOn{false}, g_jinOn{false}, g_marksOn{false};
std::atomic<uint64_t> g_missPress{0};

std::mutex g_dirLock;
uintptr_t g_directors[kMostDirectors] = {};

std::mutex g_ringLock;
SwingRing g_ring;

// AllFoesNear's source (AllFoes.h): every character the game adds to its world, and takes out.
allfoes::Registry g_world;
safetyhook::MidHook g_addHook, g_takeHook;
std::atomic<bool> g_worldHooked{false};

// battlefield.txt `probe` (game/NpcTrace.h): the game's stack at each add, while on.
std::atomic<bool> g_traceAdds{false};
npctrace::AddLog g_adds;

// A function's start: a chunk's entry (UNW_FLAG_CHAININFO) leads to its primary's, so the start
// matches the function's own address (npctrace::kKnown). The chained entry sits after the
// unwind codes (their count rounded up to even, 2 bytes each).
uint32_t PrimaryStart(DWORD64 imageBase, PRUNTIME_FUNCTION f) {
    for (int i = 0; i < 8 && f; ++i) {
        const auto* ui = reinterpret_cast<const uint8_t*>(imageBase + f->UnwindData);
        if (!((ui[0] >> 3) & UNW_FLAG_CHAININFO)) break;
        const uint32_t codes = (ui[2] + 1u) & ~1u;
        f = reinterpret_cast<PRUNTIME_FUNCTION>(const_cast<uint8_t*>(ui) + 4 + codes * 2);
    }
    return f ? f->BeginAddress : 0;
}

// The hook sits at the function's first instruction: [rsp] is the return address. Each frame
// after is unwound with the game's own unwind data (RtlVirtualUnwind), from the registers the
// hook saw; it stops at the first frame outside the game's image. Read only, under SEH.
int UnwindFrom(const safetyhook::Context& ctx, uint32_t* ret, uint32_t* fn, int most) {
    const uintptr_t base = g_base;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
    CONTEXT c = {};
    c.ContextFlags = CONTEXT_FULL;
    c.Rsp = ctx.rsp;
    c.Rbp = ctx.rbp;
    c.Rbx = ctx.rbx;
    c.Rsi = ctx.rsi;
    c.Rdi = ctx.rdi;
    c.R12 = ctx.r12;
    c.R13 = ctx.r13;
    c.R14 = ctx.r14;
    c.R15 = ctx.r15;
    int n = 0;
    __try {
        c.Rip = *reinterpret_cast<const uintptr_t*>(c.Rsp);  // the caller of add-to-world
        c.Rsp += 8;
        while (n < most && c.Rip >= base && c.Rip < end) {
            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
            ret[n] = static_cast<uint32_t>(c.Rip - base);
            fn[n] = f && imageBase == base ? PrimaryStart(imageBase, f) : 0;
            ++n;
            if (!f) {  // a leaf: its return address is on top
                c.Rip = *reinterpret_cast<const uintptr_t*>(c.Rsp);
                c.Rsp += 8;
                continue;
            }
            void* handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, f, &c, &handlerData, &establisher, nullptr);
            if (!c.Rip) break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

void NoteAdd(const safetyhook::Context& ctx) {
    npctrace::Added a;
    a.person = ctx.rcx;
    a.tickMs = GetTickCount64();
    a.frames = UnwindFrom(ctx, a.ret, a.fn, npctrace::kFrames);
    g_adds.Note(a);
}

void OnAddToWorld(safetyhook::Context& ctx) {
    g_world.Add(ctx.rcx);
    if (g_traceAdds.load(std::memory_order_relaxed)) NoteAdd(ctx);
}
void OnTakeFromWorld(safetyhook::Context& ctx) {
    // corpse_probe.txt (game/CorpseProbe.h): a dead one it follows, still whole here, and who takes him.
    if (corpseprobe::Follows(ctx.rcx)) {
        uint32_t ret[corpseprobe::kMostFrames] = {}, fn[corpseprobe::kMostFrames] = {};
        const int frames = UnwindFrom(ctx, ret, fn, corpseprobe::kMostFrames);
        corpseprobe::Taken(ctx.rcx, fn, ret, frames);
    }
    g_world.Remove(ctx.rcx);
    // His model and palette are still whole here and freed soon after (docs/CORPSE-LIFETIME.md): our own pieces of him
    // are drawn no more, and no pose job of ours writes him.
    slicedraw::Leave(ctx.rcx);
    ragdoll::OnTakenFromWorld(ctx.rcx);
}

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

uintptr_t VtableOf(uintptr_t object) {
    const uintptr_t vt = Get<uintptr_t>(object, 0);
    return vt > g_base && vt - g_base < 0x4000000 ? vt - g_base : 0;
}

bool IsPerson(uintptr_t object) {
    const uintptr_t vt = VtableOf(object);
    return vt == animal::kStepVtable || vt == animal::kStepSwapVtable;
}

bool On(const wchar_t* file) {
    return switches::SwitchOn(g_dir, file);
}

std::string Clock(uint64_t tickMs) {
    // The log's own clock for a GetTickCount64 moment.
    SYSTEMTIME st{};
    GetLocalTime(&st);
    FILETIME ft{};
    SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER t{};
    t.LowPart = ft.dwLowDateTime;
    t.HighPart = ft.dwHighDateTime;
    t.QuadPart -= (GetTickCount64() - tickMs) * 10000ull;
    ft.dwLowDateTime = t.LowPart;
    ft.dwHighDateTime = t.HighPart;
    FileTimeToSystemTime(&ft, &st);
    char text[32];
    std::snprintf(text, sizeof(text), "%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond,
                  st.wMilliseconds);
    return text;
}

// --- Who is near ------------------------------------------------------------------------------

struct Roster {
    uint64_t ms = 0;
    uintptr_t jin = 0;
    float jinAt[3] = {};
    bool jinKnown = false;
    Person people[kMostPeople];
    float at[kMostPeople][3] = {};
    int count = 0;
};

int g_actorAt = -1;  // where in a director's member the person is (found by its vtable)

uintptr_t ActorOf(uintptr_t member) {
    if (g_actorAt >= 0) {
        const uintptr_t a = Get<uintptr_t>(member + g_actorAt, 0);
        return IsPerson(a) ? a : 0;
    }
    for (int at = 0; at < static_cast<int>(kStride); at += 8) {
        const uintptr_t a = Get<uintptr_t>(member + at, 0);
        if (IsPerson(a)) {
            g_actorAt = at;
            return a;
        }
    }
    return 0;
}

Person* Add(Roster* r, uintptr_t who) {
    if (!who || who == r->jin || !IsPerson(who)) {
        return nullptr;
    }
    for (int i = 0; i < r->count; ++i) {
        if (r->people[i].who == who) return &r->people[i];
    }
    if (r->count >= kMostPeople) {
        return nullptr;
    }
    float at[3] = {};
    if (!Read(who + kPlace, at, sizeof(at)) || !std::isfinite(at[0])) {
        return nullptr;
    }
    const float dx = at[0] - r->jinAt[0], dy = at[1] - r->jinAt[1];
    const float meters = std::sqrt(dx * dx + dy * dy) / 100.0f;
    if (r->jinKnown && meters > kFarthestM) {
        return nullptr;
    }
    Person& p = r->people[r->count];
    std::memcpy(r->at[r->count], at, sizeof(at));
    ++r->count;
    p = Person{};
    p.who = who;
    p.archetype = Get<int32_t>(who + animal::kArchetype, -1);
    p.className = animal::Name(p.archetype);
    p.maxHealth = Get<float>(who + kMaxHealth, -1.0f);
    p.health = Get<float>(who + kHealth, -1.0f);
    p.block = Get<float>(who + kBlock, -1.0f);
    p.life = Get<int32_t>(who + gamemove::kLifeState, -9);
    const uintptr_t comp = Get<uintptr_t>(who + kComp, 0);
    if (comp >= 0x10000) {
        p.move = Get<int32_t>(comp + kMove, -9);
        p.pair = Get<int32_t>(comp + kPair, -9);
        p.pairWithJin = r->jin && Get<uintptr_t>(comp + kPartner, 0) == r->jin;
    }
    p.meters = r->jinKnown ? meters : -1.0f;
    p.height = r->jinKnown ? (at[2] - r->jinAt[2]) / 100.0f : 0.0f;
    return &p;
}

void Build(Roster* r) {
    *r = Roster{};
    r->ms = GetTickCount64();
    r->jin = Get<uintptr_t>(g_base + kLocalHero, 0);
    if (r->jin && VtableOf(r->jin) != animal::kHeroVtable) {
        r->jin = 0;
    }
    r->jinKnown = r->jin && Read(r->jin + kPlace, r->jinAt, sizeof(r->jinAt));
    if (!r->jinKnown) {
        return;
    }
    uintptr_t dirs[kMostDirectors];
    {
        std::lock_guard lock(g_dirLock);
        std::memcpy(dirs, g_directors, sizeof(dirs));
    }
    for (const uintptr_t dir : dirs) {
        if (!dir) continue;
        const uintptr_t members = Get<uintptr_t>(dir + kMembers, 0);
        const int n = Get<int32_t>(dir + kMemberCount, 0);
        for (int i = 0; members && i < n && i < kMostMembers; ++i) {
            const uintptr_t m = members + static_cast<uintptr_t>(i) * kStride;
            if (Person* p = Add(r, ActorOf(m))) {
                p->role = Get<int32_t>(m + kRole, -9);
                const uintptr_t told = Get<uintptr_t>(m + kOrderHolder, 0);
                p->order = told ? Get<int32_t>(told + kOrder, -9) : -9;
            }
        }
    }
    const uintptr_t comp = Get<uintptr_t>(r->jin + kComp, 0);
    if (comp < 0x10000) {
        return;
    }
    const int first = Get<int32_t>(comp + kRingFirst, 0);
    const int n = Get<int32_t>(comp + kRingCount, 0);
    for (int i = 0; i < n && i < kRingSize; ++i) {
        const int slot = ((first + i) % kRingSize + kRingSize) % kRingSize;
        const uintptr_t e = comp + kRing + static_cast<uintptr_t>(slot) * kRingStride;
        if (Person* p = Add(r, Get<uintptr_t>(e, 0))) {
            p->incoming = true;
            p->waits = Get<int32_t>(e + kRingWaits, 0) == 0x7FFFFFFF;
        }
    }
    if (Person* p = Add(r, Get<uintptr_t>(comp + kAttackTarget, 0))) {
        p->target = true;
    }
    Add(r, Get<uintptr_t>(comp + kPartner, 0));
}

// --- jin_states.txt ---------------------------------------------------------------------------

JinState ReadJin(const Roster& r, const Roster& before, const char** heldClass) {
    JinState j;
    *heldClass = nullptr;
    if (!r.jin) {
        return j;
    }
    j.life = Get<int32_t>(r.jin + gamemove::kLifeState, -9);
    j.maxHealth = Get<float>(r.jin + kMaxHealth, -1.0f);
    j.health = Get<float>(r.jin + kHealth, -1.0f);
    j.action = Get<uint32_t>(r.jin + gamemove::kJinAction, 0);
    j.mount = Get<uintptr_t>(r.jin + animal::kMount, 0);
    const uintptr_t comp = Get<uintptr_t>(r.jin + kComp, 0);
    if (comp >= 0x10000) {
        j.move = Get<int32_t>(comp + kMove, -9);
        j.pair = Get<int32_t>(comp + kPair, -9);
        j.partner = Get<uintptr_t>(comp + kPartner, 0);
        j.target = Get<uintptr_t>(comp + kAttackTarget, 0);
        j.incoming = std::clamp(Get<int32_t>(comp + kRingCount, 0), 0, kRingSize);
    }
    if (before.jinKnown && r.jinKnown && r.jin == before.jin && r.ms > before.ms) {
        const float dx = r.jinAt[0] - before.jinAt[0], dy = r.jinAt[1] - before.jinAt[1];
        j.speed = std::sqrt(dx * dx + dy * dy) * 1000.0f / static_cast<float>(r.ms - before.ms);
    }
    for (int i = 0; i < r.count; ++i) {
        const Person& p = r.people[i];
        if (p.pairWithJin && p.pair != -1 && p.pair != -9) {
            j.heldBy = p.who;
            j.heldPair = p.pair;
            *heldClass = p.className;
            break;
        }
    }
    return j;
}

// --- miss_mark.txt ----------------------------------------------------------------------------

// Where the people near were, the last 2 s, to find the nearest at each image.
struct Places {
    uint64_t ms = 0;
    int count = 0;
    uintptr_t who[kMostPeople] = {};
    const char* names[kMostPeople] = {};
    float at[kMostPeople][3] = {};
};
constexpr int kMostPlaces = 24;
Places g_places[kMostPlaces];
int g_placesNext = 0;

void KeepPlaces(const Roster& r) {
    Places& p = g_places[g_placesNext];
    g_placesNext = (g_placesNext + 1) % kMostPlaces;
    p.ms = r.ms;
    p.count = 0;
    for (int i = 0; i < r.count; ++i) {
        if (r.people[i].life == 3 || !(r.people[i].health > 0.0f)) continue;
        p.who[p.count] = r.people[i].who;
        p.names[p.count] = r.people[i].className;
        std::memcpy(p.at[p.count], r.at[i], sizeof(p.at[0]));
        ++p.count;
    }
    // And the world's list (AllFoesNear): the enemies the census does not have, such as the
    // intro beach's scripted Mongols fighting the samurai (bout 160: "no enemy was known near
    // Jin" at 19:55:20 and 19:55:22).
    if (!r.jinKnown) return;
    static NearFoe world[kMostPeople];
    const int n = AllFoesNear(world, kMostPeople, allfoes::kDefaultRadius, nullptr);
    for (int i = 0; i < n && p.count < kMostPeople; ++i) {
        if (world[i].aware) continue;  // the census's, above
        p.who[p.count] = world[i].who;
        p.names[p.count] = animal::Name(world[i].archetype);
        p.at[p.count][0] = r.jinAt[0] + world[i].dx;
        p.at[p.count][1] = r.jinAt[1] + world[i].dy;
        p.at[p.count][2] = r.jinAt[2] + world[i].dz;
        ++p.count;
    }
}

const Places* PlacesAt(uint64_t ms) {
    const Places* best = nullptr;
    for (const Places& p : g_places) {
        if (!p.ms) continue;
        const uint64_t d = p.ms > ms ? p.ms - ms : ms - p.ms;
        const uint64_t bd = best ? (best->ms > ms ? best->ms - ms : ms - best->ms) : ~0ull;
        if (d < bd) best = &p;
    }
    return best;
}

const char* NameOf(uintptr_t who) {
    for (const Places& p : g_places) {
        for (int i = 0; i < p.count; ++i) {
            if (p.who[i] == who) return p.names[i];
        }
    }
    return "?";
}

void WriteMiss(uint64_t press, uint32_t number, bool riding) {
    if (riding) {
        Log("miss mark %u: L3 at %s while riding (the reins press it too): not a mark; the "
            "foliage probe logs now", number, Clock(press).c_str());
        camera::FoliageMark();  // a pop in the field: the grass layers' state (FOLIAGE-LOD.md)
        return;
    }
    static SwingSample images[SwingRing::kSize];
    int n = 0;
    {
        std::lock_guard lock(g_ringLock);
        n = g_ring.Window(press - kMissWindowMs, press + 50, images, SwingRing::kSize);
    }
    for (int i = 0; i < n; ++i) {
        const Places* p = PlacesAt(images[i].ms);
        for (int k = 0; p && k < p->count; ++k) {
            const float cm = FlatCm(images[i].tip, p->at[k]);
            if (images[i].nearestCm < 0.0f || cm < images[i].nearestCm) {
                images[i].nearestCm = cm;
                images[i].nearest = p->who[k];
            }
        }
    }
    const MissSummary m = Summarize(images, n);
    Log("miss mark %u: L3 at %s; the last %.1f s: %d blade images, %d swing(s) (%u to %u), %d "
        "with rays, %d hit(s); fastest tip %.0f cm/s %.2f s before; nearest enemy %.1f m (%06llX %s) "
        "%.2f s before",
        number, Clock(press).c_str(), kMissWindowMs / 1000.0, m.images, m.swings, m.firstSwing,
        m.lastSwing, m.rayImages, m.hits, m.fastest,
        m.fastestMs ? (static_cast<double>(press) - static_cast<double>(m.fastestMs)) / 1000.0 : 0.0,
        m.nearestCm / 100.0f, static_cast<unsigned long long>(m.nearest & 0xFFFFFF),
        m.nearest ? NameOf(m.nearest) : "none",
        m.nearestMs ? (static_cast<double>(press) - static_cast<double>(m.nearestMs)) / 1000.0 : 0.0);
    int picked[kMostMissLines];
    const int lines = PickLines(images, n, m, picked, kMostMissLines);
    for (int k = 0; k < lines; ++k) {
        const SwingSample& s = images[picked[k]];
        char extra[160] = "";
        if (s.why) {
            std::snprintf(extra, sizeof(extra), ", REFUSED: %s (%06llX)", s.why,
                          static_cast<unsigned long long>(s.refused & 0xFFFFFF));
        } else if (s.hit) {
            std::snprintf(extra, sizeof(extra), ", HIT");
        } else if (s.rays >= 0) {
            std::snprintf(extra, sizeof(extra), ", %d rays, nothing", s.rays);
        }
        Log("miss mark %u:   %+.2f s %s%u tip %.0f cm/s, run %.0f, tip (%.0f %.0f %.0f) hilt (%.0f %.0f "
            "%.0f), nearest %.1f m%s",
            number, -(static_cast<double>(press) - static_cast<double>(s.ms)) / 1000.0,
            s.active ? (s.spent ? "spent swing " : "swing ") : "no swing, last ", s.swing, s.tipSpeed,
            s.run, s.tip[0], s.tip[1], s.tip[2], s.hilt[0], s.hilt[1], s.hilt[2], s.nearestCm / 100.0f,
            extra);
    }
    if (m.whyKinds > 1) {
        std::string whys;
        for (int k = 0; k < m.whyKinds; ++k) {
            char one[96];
            std::snprintf(one, sizeof(one), "%s'%s' x%d", k ? ", " : "", m.whys[k], m.whyCounts[k]);
            whys += one;
        }
        Log("miss mark %u: refusals: %s", number, whys.c_str());
    }
    Log("miss mark %u: verdict: %s", number, Verdict(m, press).c_str());
}

// --- sync_marks.txt ---------------------------------------------------------------------------

std::vector<std::wstring> SwitchFiles() {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW entry{};
    HANDLE find = FindFirstFileW((g_dir + L"*").c_str(), &entry);
    if (find == INVALID_HANDLE_VALUE) {
        return names;
    }
    do {
        if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && WatchedName(entry.cFileName)) {
            names.push_back(entry.cFileName);
        }
    } while (FindNextFileW(find, &entry));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

// --- Every character in the world (AllFoesNear) ------------------------------------------------

bool SameBytes(uintptr_t rva, const uint8_t* bytes, size_t size) {
    uint8_t now[16] = {};
    return size <= sizeof(now) && Read(g_base + rva, now, size) && std::memcmp(now, bytes, size) == 0;
}

// The add and take functions, hooked only if their code and both vtables' slots are as on the
// pinned build (AllFoes.h). Without them AllFoesNear has the census only, as before.
void HookWorld() {
    const bool code = SameBytes(allfoes::kAddToWorld, allfoes::kAddCode, sizeof(allfoes::kAddCode)) &&
                      SameBytes(allfoes::kTakeFromWorld, allfoes::kTakeCode, sizeof(allfoes::kTakeCode));
    bool slots = true;
    for (const uintptr_t vt : {animal::kStepVtable, animal::kStepSwapVtable}) {
        slots = slots &&
                Get<uintptr_t>(g_base + vt + allfoes::kAddSlot, 0) == g_base + allfoes::kAddToWorld &&
                Get<uintptr_t>(g_base + vt + allfoes::kTakeSlot, 0) == g_base + allfoes::kTakeFromWorld;
    }
    if (code && slots) {
        g_addHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + allfoes::kAddToWorld),
                                           &OnAddToWorld);
        g_takeHook = safetyhook::create_mid(
            reinterpret_cast<void*>(g_base + allfoes::kTakeFromWorld), &OnTakeFromWorld);
        if (!g_addHook || !g_takeHook) {
            g_addHook = {};
            g_takeHook = {};
        }
    }
    g_worldHooked.store(static_cast<bool>(g_addHook) && static_cast<bool>(g_takeHook));
    Log("debug: the world's characters (every enemy, aware of Jin or not, for the standoff and "
        "Mushin): hooks at +0x%llX and +0x%llX %s",
        static_cast<unsigned long long>(allfoes::kAddToWorld),
        static_cast<unsigned long long>(allfoes::kTakeFromWorld),
        g_worldHooked.load() ? "ready"
        : !code              ? "NOT ready (the code differs): the census only"
        : !slots             ? "NOT ready (the vtables differ): the census only"
                             : "NOT ready (the hook failed): the census only");
}

// --- The thread -------------------------------------------------------------------------------

struct Switch {
    const wchar_t* file;
    std::atomic<bool>* on;
    const char* what;
};

void Loop() {
    // Named, so that a crash dump says whose thread it is (tools/debug/crash_report.py). Looked
    // up, not imported: a Windows without it must still load the mod.
    using Describe = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    if (const auto describe = reinterpret_cast<Describe>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))) {
        describe(GetCurrentThread(), L"TsushimaVR debug probes");
    }
    const Switch switches[] = {
        {L"sync_marks.txt", &g_marksOn,
         "a mark every second, and every switch file that comes or goes"},
        {L"enemy_census.txt", &g_censusOn, "the enemies near Jin every second"},
        {L"jin_states.txt", &g_jinOn, "Jin's move, pair, partner, horse and who holds him, as they change"},
        {L"miss_mark.txt", &g_missOn, "L3 marks a missed swing: the last 1.5 s of the blade"},
    };
    Roster roster, before;
    uint64_t lastSwitches = 0, lastMark = 0, lastFolder = 0, lastCensus = 0, lastCount = 0;
    uint64_t marks = 0, framesThen = 0;
    std::vector<std::wstring> files;
    std::map<uintptr_t, std::string> rows;
    std::map<uintptr_t, uint64_t> rowTicks;
    std::string countWas;
    int censusLines = 0, jinLines = 0, markLines = 0, peakAttacking = 0;
    uint32_t misses = 0;
    JinState jinWas;
    bool jinLogged = false;
    while (g_run.load()) {
        const uint64_t now = GetTickCount64();
        if (now - lastSwitches >= 500) {
            lastSwitches = now;
            for (const Switch& s : switches) {
                const bool on = On(s.file);
                if (s.on->exchange(on) != on) {
                    Log("debug: %ls %s: %s", s.file, on ? "ON" : "off", s.what);
                    if (s.on == &g_marksOn && on) {
                        marks = 0;
                        lastMark = now;
                        framesThen = probe::FrameIndex();
                        files = SwitchFiles();
                        std::string list;
                        for (const std::wstring& f : files) {
                            if (!list.empty()) list += ", ";
                            for (const wchar_t c : f) list += c < 128 ? static_cast<char>(c) : '?';
                        }
                        Log("mark: 0 (sync marks start; %zu switch files now: %s)", files.size(),
                            list.c_str());
                    }
                    if (s.on == &g_missOn && on) {
                        std::lock_guard lock(g_ringLock);
                        g_ring.Clear();
                    }
                    if (s.on == &g_censusOn) {
                        rows.clear();
                        rowTicks.clear();
                        countWas.clear();
                    }
                    if (s.on == &g_jinOn) jinLogged = false;
                }
            }
        }
        const bool marksOn = g_marksOn.load(), censusOn = g_censusOn.load(), jinOn = g_jinOn.load(),
                   missOn = g_missOn.load();
        // sync_marks.txt
        if (marksOn && now - lastMark >= 1000 && markLines < kMostMarkLines) {
            lastMark += 1000 * ((now - lastMark) / 1000);
            const uint64_t frames = probe::FrameIndex();
            ++marks;
            ++markLines;
            Log("mark: %llu (frame %llu, %llu presented in the last second)",
                static_cast<unsigned long long>(marks), static_cast<unsigned long long>(frames),
                static_cast<unsigned long long>(frames - framesThen));
            framesThen = frames;
        }
        if (marksOn && now - lastFolder >= 250) {
            lastFolder = now;
            const std::vector<std::wstring> folder = SwitchFiles();
            std::vector<std::wstring> came, went;
            Diff(files, folder, &came, &went);
            for (const std::wstring& f : came) {
                if (markLines++ < kMostMarkLines) Log("mark: switch %ls appeared (after mark %llu)", f.c_str(), static_cast<unsigned long long>(marks));
            }
            for (const std::wstring& f : went) {
                if (markLines++ < kMostMarkLines) Log("mark: switch %ls is gone (after mark %llu)", f.c_str(), static_cast<unsigned long long>(marks));
            }
            files = folder;
        }
        // Who is near: for the census, Jin's states and the miss marker.
        if (censusOn || jinOn || missOn) {
            before = roster;
            Build(&roster);
            if (missOn) KeepPlaces(roster);
            const CensusCount c = Count(roster.people, roster.count);
            peakAttacking = std::max(peakAttacking, c.attacking);
        }
        // enemy_census.txt
        if (censusOn && now - lastCensus >= 1000 && censusLines < kMostCensusLines) {
            lastCensus = now;
            const CensusCount c = Count(roster.people, roster.count);
            const std::string count = c.people ? CountText(c) : std::string("no enemies in the census");
            if (count != countWas || now - lastCount >= 5000) {
                countWas = count;
                lastCount = now;
                ++censusLines;
                Log("census: %s; most attacking at once in the last second %d%s", count.c_str(),
                    peakAttacking, roster.jinKnown ? "" : " (Jin not found)");
            }
            peakAttacking = 0;
            std::map<uintptr_t, std::string> seen;
            for (int i = 0; i < roster.count; ++i) {
                const Person& p = roster.people[i];
                const std::string row = Row(p);
                seen[p.who] = row;
                if ((rows[p.who] != row || now - rowTicks[p.who] >= 10000) && censusLines < kMostCensusLines) {
                    rows[p.who] = row;
                    rowTicks[p.who] = now;
                    ++censusLines;
                    Log("census:   %s", row.c_str());
                }
            }
            for (auto it = rows.begin(); it != rows.end();) {
                if (!seen.count(it->first)) {
                    if (censusLines++ < kMostCensusLines) {
                        Log("census:   %06llX gone (dead, too far, or out of the fight)",
                            static_cast<unsigned long long>(it->first & 0xFFFFFF));
                    }
                    rowTicks.erase(it->first);
                    it = rows.erase(it);
                } else {
                    ++it;
                }
            }
            if (censusLines >= kMostCensusLines) {
                Log("census: %d lines, the most for one start: no more", kMostCensusLines);
            }
        }
        // jin_states.txt
        if (jinOn && roster.jin && jinLines < kMostJinLines) {
            const char* heldClass = nullptr;
            const JinState j = ReadJin(roster, before, &heldClass);
            if (!jinLogged || !SameState(j, jinWas)) {
                jinWas = j;
                jinLogged = true;
                if (++jinLines == kMostJinLines) {
                    Log("jin: %d lines, the most for one start: no more", kMostJinLines);
                } else {
                    Log("jin: %s", JinText(j, heldClass).c_str());
                }
            }
        }
        // miss_mark.txt: written once the image of the press has been fed.
        const uint64_t press = g_missPress.load();
        if (press && now >= press + 60) {
            g_missPress.store(0);
            if (missOn && misses < kMostMisses) {
                ++misses;
                const bool riding = roster.jin && Get<uintptr_t>(roster.jin + animal::kMount, 0) != 0;
                WriteMiss(press, misses, riding);
            }
        }
        Sleep(100);
    }
}

}  // namespace

void Start(const std::wstring& dir) {
    if (g_run.exchange(true)) {
        return;
    }
    g_dir = dir;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    HookWorld();
    g_thread = std::thread(Loop);
    Log("debug: ready (sync_marks.txt, enemy_census.txt, jin_states.txt and miss_mark.txt turn "
        "them on; docs/DEBUG-TOOLS.md)");
}

void Stop() {
    if (!g_run.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    g_worldHooked.store(false);
    g_addHook = {};
    g_takeHook = {};
}

void NoteDirector(uintptr_t director) {
    if (!director) {
        return;
    }
    std::lock_guard lock(g_dirLock);
    for (const uintptr_t d : g_directors) {
        if (d == director) return;
    }
    for (uintptr_t& d : g_directors) {
        if (!d) {
            d = director;
            return;
        }
    }
    // Full: the oldest goes.
    std::memmove(g_directors, g_directors + 1, sizeof(g_directors) - sizeof(g_directors[0]));
    g_directors[kMostDirectors - 1] = director;
}

int EnemyPlaces(float (*out)[3], int most) {
    static Roster roster;  // large: not on the stack of the game's thread
    static std::mutex lock;
    std::lock_guard guard(lock);
    Build(&roster);
    int n = 0;
    for (int i = 0; i < roster.count && n < most; ++i) {
        const Person& p = roster.people[i];
        if (p.life == 3 || !(p.health > 0.0f)) {
            continue;
        }
        std::memcpy(out[n++], roster.at[i], sizeof(out[0]));
    }
    return n;
}

int NearFoes(NearFoe* out, int most, int* everyone) {
    static Roster roster;  // large: not on the stack of the pose job's thread
    static std::mutex lock;
    std::lock_guard guard(lock);
    Build(&roster);
    *everyone = roster.count;
    int n = 0;
    for (int i = 0; i < roster.count && n < most; ++i) {
        const Person& p = roster.people[i];
        if (p.life == 3 || !(p.health > 0.0f)) {
            continue;
        }
        NearFoe& f = out[n++];
        f = NearFoe{};
        f.dx = roster.at[i][0] - roster.jinAt[0];
        f.dy = roster.at[i][1] - roster.jinAt[1];
        const uintptr_t ai = Get<uintptr_t>(p.who + 0xB8, 0);
        f.flagsKnown = ai >= 0x10000 && Read(ai + 0x218, &f.flags, sizeof(f.flags));
        f.attacking = p.incoming && !p.waits;
        f.who = p.who;
    }
    return n;
}

bool PersonNow(uintptr_t who, float at[3], bool* down) {
    // A CHorse too (a horse or a bear): EnemyAI's thrown targets include animals (2026-12-18).
    if (!who || !(IsPerson(who) || VtableOf(who) == animal::kHorseVtable)) {
        return false;
    }
    float place[3] = {};
    if (!Read(who + kPlace, place, sizeof(place)) || !std::isfinite(place[0] + place[1] + place[2])) {
        return false;
    }
    std::memcpy(at, place, sizeof(place));
    const float health = Get<float>(who + kHealth, -1.0f);
    const int32_t life = Get<int32_t>(who + gamemove::kLifeState, -9);
    if (down) {
        *down = life == 2 || life == 3 || !(health > 0.0f);
    }
    return true;
}

int AllFoesNear(NearFoe* out, int most, float radius, FoeCount* count) {
    static Roster roster;  // large: not on the stack
    static uintptr_t world[allfoes::Registry::kSize];
    static std::mutex lock;
    std::lock_guard guard(lock);
    FoeCount local;
    FoeCount& k = count ? *count : local;
    k = FoeCount{};
    k.hooked = g_worldHooked.load(std::memory_order_relaxed);
    Build(&roster);
    k.roster = roster.count;
    if (!roster.jinKnown || !out || most <= 0) {
        return 0;
    }
    const int learned = realhit::HostileSide();
    int n = 0;
    auto put = [&](uintptr_t who, const allfoes::Candidate& c, bool attacking) {
        if (n >= most) return;
        NearFoe& f = out[n++];
        f = NearFoe{};
        f.who = who;
        f.dx = c.dx;
        f.dy = c.dy;
        f.dz = c.dz;
        f.aware = c.inRoster;
        f.archetype = c.archetype;
        f.attacking = attacking;
        const uintptr_t ai = Get<uintptr_t>(who + 0xB8, 0);
        f.flagsKnown = ai >= 0x10000 && Read(ai + 0x218, &f.flags, sizeof(f.flags));
        ++(c.inRoster ? k.aware : k.unaware);
    };
    auto read = [&](uintptr_t who, const float at[3], bool inRoster) {
        allfoes::Candidate c;
        c.person = true;
        c.inRoster = inRoster;
        c.dx = at[0] - roster.jinAt[0];
        c.dy = at[1] - roster.jinAt[1];
        c.dz = at[2] - roster.jinAt[2];
        c.archetype = Get<int32_t>(who + animal::kArchetype, -1);
        c.archetypeFlags = animal::Flags(c.archetype);
        c.health = Get<float>(who + kHealth, -1.0f);
        c.life = Get<int32_t>(who + gamemove::kLifeState, -9);
        c.side = realhit::SideOfPerson(who);
        c.hostileSide = learned;
        c.ally = (learned != 0 && (c.side == 1 || c.side == 2) && c.side != learned) || followers::Owns(who);
        return c;
    };
    // The census's first: they fight Jin.
    for (int i = 0; i < roster.count; ++i) {
        const Person& p = roster.people[i];
        const allfoes::Candidate c = read(p.who, roster.at[i], true);
        if (allfoes::Judge(c, radius) == allfoes::Verdict::Foe) {
            put(p.who, c, p.incoming && !p.waits);
        }
    }
    // Then everyone else the game has in its world.
    const int seen = k.hooked ? g_world.Snapshot(world, allfoes::Registry::kSize) : 0;
    k.world = seen;
    for (int i = 0; i < seen && n < most; ++i) {
        const uintptr_t who = world[i];
        if (!who || who == roster.jin) continue;
        bool known = false;
        for (int j = 0; j < roster.count && !known; ++j) {
            known = roster.people[j].who == who;
        }
        if (known || !IsPerson(who)) continue;  // a freed one has another vtable (or none)
        float at[3] = {};
        if (!Read(who + kPlace, at, sizeof(at)) || !std::isfinite(at[0] + at[1] + at[2])) continue;
        if (!(allfoes::Flat(at[0] - roster.jinAt[0], at[1] - roster.jinAt[1]) <= radius)) {
            continue;  // before the rest is read
        }
        const allfoes::Candidate c = read(who, at, false);
        if (allfoes::Judge(c, radius) == allfoes::Verdict::Foe) {
            put(who, c, false);
        }
    }
    k.listed = n;
    return n;
}

int AlliesNear(NearFoe* out, int most, float radius, FoeCount* count) {
    static Roster roster;  // large: not on the stack (for Jin's place)
    static uintptr_t world[allfoes::Registry::kSize];
    static std::mutex lock;
    std::lock_guard guard(lock);
    FoeCount local;
    FoeCount& k = count ? *count : local;
    k = FoeCount{};
    k.hooked = g_worldHooked.load(std::memory_order_relaxed);
    Build(&roster);
    k.roster = roster.count;
    if (!roster.jinKnown || !out || most <= 0 || !k.hooked) {
        return 0;
    }
    const int learned = realhit::HostileSide();
    const int seen = g_world.Snapshot(world, allfoes::Registry::kSize);
    k.world = seen;
    int n = 0;
    for (int i = 0; i < seen && n < most; ++i) {
        const uintptr_t who = world[i];
        if (!who || who == roster.jin || !IsPerson(who)) continue;
        float at[3] = {};
        if (!Read(who + kPlace, at, sizeof(at)) || !std::isfinite(at[0] + at[1] + at[2])) continue;
        allfoes::Candidate c;
        c.person = true;
        c.dx = at[0] - roster.jinAt[0];
        c.dy = at[1] - roster.jinAt[1];
        c.dz = at[2] - roster.jinAt[2];
        if (!(allfoes::Flat(c.dx, c.dy) <= radius)) continue;
        c.archetype = Get<int32_t>(who + animal::kArchetype, -1);
        c.archetypeFlags = animal::Flags(c.archetype);
        c.health = Get<float>(who + kHealth, -1.0f);
        c.life = Get<int32_t>(who + gamemove::kLifeState, -9);
        c.side = realhit::SideOfPerson(who);
        c.hostileSide = learned;
        if (allfoes::JudgeAlly(c, radius) != allfoes::Verdict::Foe) continue;
        NearFoe& f = out[n++];
        f = NearFoe{};
        f.who = who;
        f.dx = c.dx;
        f.dy = c.dy;
        f.dz = c.dz;
        f.aware = false;
        f.archetype = c.archetype;
    }
    k.listed = n;
    k.unaware = n;
    return n;
}

bool InWorld(uintptr_t who) {
    return g_worldHooked.load(std::memory_order_relaxed) && g_world.Has(who);
}

void TraceAdds(bool on) { g_traceAdds.store(on, std::memory_order_relaxed); }

bool AddedBy(uintptr_t person, npctrace::Added* out, uint64_t* total) {
    if (total) *total = g_adds.Total();
    npctrace::Added a;
    if (!g_adds.Find(person, &a)) return false;
    if (out) *out = a;
    return true;
}

bool WorldHooked() { return g_worldHooked.load(std::memory_order_relaxed); }

uintptr_t HeroHorseInWorld(const float around[3], float radius) {
    static uintptr_t world[allfoes::Registry::kSize];
    static std::mutex lock;
    std::lock_guard guard(lock);
    if (!g_worldHooked.load(std::memory_order_relaxed) || !around) return 0;
    const int seen = g_world.Snapshot(world, allfoes::Registry::kSize);
    uintptr_t best = 0;
    float bestFlat = radius;
    for (int i = 0; i < seen; ++i) {
        const uintptr_t who = world[i];
        if (!who || VtableOf(who) != animal::kHorseVtable) continue;
        if (Get<uint8_t>(who + animal::kHeroHorse, 0) == 0) continue;
        float at[3] = {};
        if (!Read(who + kPlace, at, sizeof(at)) || !std::isfinite(at[0] + at[1] + at[2])) continue;
        const float flat = allfoes::Flat(at[0] - around[0], at[1] - around[1]);
        if (flat <= bestFlat) {
            bestFlat = flat;
            best = who;
        }
    }
    return best;
}

int BeastsNear(NearBeast* out, int most, float radius, int* worldCount) {
    static uintptr_t world[allfoes::Registry::kSize];
    static std::mutex lock;
    std::lock_guard guard(lock);
    if (worldCount) *worldCount = 0;
    if (!out || most <= 0 || !g_worldHooked.load(std::memory_order_relaxed)) return 0;
    const uintptr_t jin = Get<uintptr_t>(g_base + kLocalHero, 0);
    float jinAt[3] = {};
    if (!jin || VtableOf(jin) != animal::kHeroVtable || !Read(jin + kPlace, jinAt, sizeof(jinAt)) ||
        !std::isfinite(jinAt[0] + jinAt[1] + jinAt[2])) {
        return 0;
    }
    const uintptr_t mount = Get<uintptr_t>(jin + animal::kMount, 0);
    const int seen = g_world.Snapshot(world, allfoes::Registry::kSize);
    if (worldCount) *worldCount = seen;
    int n = 0;
    for (int i = 0; i < seen && n < most; ++i) {
        const uintptr_t who = world[i];
        if (!who || who == jin) continue;
        const animal::Class cls = animal::ClassOf(VtableOf(who));
        if (cls != animal::Class::Step && cls != animal::Class::StepSwap && cls != animal::Class::Horse) continue;
        const int32_t archetype = Get<int32_t>(who + animal::kArchetype, -1);
        if (cls != animal::Class::Horse && !animal::IsAnimal(archetype)) continue;  // people: AllFoesNear's
        float at[3] = {};
        if (!Read(who + kPlace, at, sizeof(at)) || !std::isfinite(at[0] + at[1] + at[2])) continue;
        const float dx = at[0] - jinAt[0], dy = at[1] - jinAt[1];
        if (!(allfoes::Flat(dx, dy) <= radius)) continue;
        NearBeast& b = out[n++];
        b = NearBeast{};
        b.who = who;
        b.dx = dx;
        b.dy = dy;
        b.dz = at[2] - jinAt[2];
        b.archetype = archetype;
        b.horseClass = cls == animal::Class::Horse;
        b.heroHorse = b.horseClass && Get<uint8_t>(who + animal::kHeroHorse, 0) != 0;
        b.ridden = who == mount;
        b.health = Get<float>(who + kHealth, -1.0f);
        b.life = Get<int32_t>(who + gamemove::kLifeState, -9);
    }
    return n;
}

bool InFight(uintptr_t who) {
    static Roster roster;  // large: not on the stack
    static std::mutex lock;
    std::lock_guard guard(lock);
    Build(&roster);
    for (int i = 0; i < roster.count; ++i) {
        if (roster.people[i].who == who) {
            return true;
        }
    }
    return false;
}

void OnMissButton() {
    if (!g_missOn.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    static uint64_t last = 0;
    if (now - last < kMissEveryMs) {
        return;
    }
    last = now;
    g_missPress.store(now);
}

void SwingImage(const float hilt[3], const float tip[3], float tipSpeed, bool active, bool spent,
                uint32_t swing, float run) {
    if (!g_missOn.load(std::memory_order_relaxed) || !hilt || !tip) {
        return;
    }
    SwingSample s;
    s.ms = GetTickCount64();
    std::memcpy(s.hilt, hilt, sizeof(s.hilt));
    std::memcpy(s.tip, tip, sizeof(s.tip));
    s.tipSpeed = tipSpeed;
    s.active = active;
    s.spent = spent;
    s.swing = swing;
    s.run = run;
    std::lock_guard lock(g_ringLock);
    g_ring.Push(s);
}

void SwingRays(int rays, bool hit) {
    if (!g_missOn.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard lock(g_ringLock);
    if (SwingSample* s = g_ring.Last()) {
        s->rays = rays;
        s->hit = s->hit || hit;
    }
}

void SwingRefused(const char* why, uintptr_t target) {
    if (!g_missOn.load(std::memory_order_relaxed) || !why) {
        return;
    }
    std::lock_guard lock(g_ringLock);
    if (SwingSample* s = g_ring.Last()) {
        s->why = why;
        s->refused = target;
    }
}

}  // namespace tsv::debugtools
