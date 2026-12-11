#include "game/RagdollGame.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/BlockHit.h"  // GameTimeScale
#include "game/DeathProbe.h"
#include "game/GroundRay.h"
#include "game/LiveRagdoll.h"
#include "game/RealHit.h"   // Finishing, FinishTarget

namespace tsv::ragdoll {
namespace {

using deathprobe::kJobCount;
using deathprobe::kLifeState;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;
using deathprobe::kPlace;

constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;    // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr uintptr_t kJobParents = 0xB0;   // int32 (or int16) parent table (bonehier, rein rope)
constexpr uintptr_t kJobParentCount = 0xF4;
// The rig's header (`[[def+0x190]+0x18]`), looked through for its parent table when the job's is
// not the rig's (docs/LIVE-RAGDOLL.md: every 653-joint enemy's job table had 4 entries).
constexpr uintptr_t kRigHeaderBytes = 0x100;
constexpr float kGroundSpacing = 120.0f;  // cm: the 3x3 grid (RAGDOLL.md "What B3 needs" 5)
constexpr float kGroundAbove = 150.0f, kGroundBelow = 400.0f;
constexpr float kMostModelCm = 600.0f;    // a written joint this far from his root: a bad pose
constexpr uint64_t kBlowWindowMs = 1000;  // a hit this long before the death is the killing one

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
std::mutex g_lock;
Switch g_switch;  // g_lock
bool g_said = false;

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Write(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

double Seconds() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// --- Rigs -----------------------------------------------------------------------------------------

bool RigOf(uintptr_t person, int32_t* count, uintptr_t* hashes, uintptr_t* base = nullptr) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    const bool ok = ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
                    ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, count) && *count > 0 &&
                    *count <= static_cast<int32_t>(kMostRigJoints) && ReadValue(rig + 0x20, hashes) &&
                    *hashes >= 0x10000;
    if (ok && base) *base = rig;
    return ok;
}

// Jin's role hashes (his rig's joints at kJinRig's roles), once per Jin.
uintptr_t g_hashJin = 0;
uint64_t g_roleHash[kRoles] = {};
bool g_roleHashKnown = false;

void LearnJin(uintptr_t jin) {
    if (!jin || jin == g_hashJin) return;
    g_hashJin = jin;
    g_roleHashKnown = false;
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(jin, &count, &hashes) || static_cast<uint32_t>(count) != kJinRig.joints) {
        Log("%s: Jin's rig NOT read (%d joints): no enemy rig can be mapped", kSwitchName, count);
        return;
    }
    bool all = true;
    for (int r = 0; r < kRoles; ++r) {
        g_roleHash[r] = 0;
        all = ReadValue(hashes + static_cast<uintptr_t>(kJinRig.role[r]) * 8, &g_roleHash[r]) &&
              g_roleHash[r] != 0 && all;
    }
    g_roleHashKnown = all;
    char line[17 * 20] = "";
    size_t used = 0;
    for (int r = 0; r < kRoles && used + 20 < sizeof(line); ++r) {
        const int n = std::snprintf(line + used, sizeof(line) - used, "%s%016llX", r ? " " : "",
                                    static_cast<unsigned long long>(g_roleHash[r]));
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    Log("%s: Jin's role joint hashes (kJinRig's order, for RagdollRig.h kRoleHash): %s%s", kSwitchName,
        line, all ? "" : " (NOT all read)");
}

// Enemy rigs mapped by hash, kept by their hash table.
struct RigEntry {
    uintptr_t hashes = 0;
    int32_t count = 0;
    bool ok = false;
    RigMap map{};
};
RigEntry g_rigs[16];
int g_rigNext = 0;

const RigEntry* MapRig(uintptr_t person) {
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(person, &count, &hashes)) return nullptr;
    for (const RigEntry& e : g_rigs) {
        if (e.hashes == hashes && e.count == count) return &e;
    }
    if (!g_roleHashKnown) return nullptr;
    static uint64_t all[kMostRigJoints];
    if (!Read(hashes, all, static_cast<size_t>(count) * 8)) return nullptr;
    RigEntry& e = g_rigs[g_rigNext];
    g_rigNext = (g_rigNext + 1) % 16;
    e = RigEntry{};
    e.hashes = hashes;
    e.count = count;
    e.ok = MapByHash(all, static_cast<uint32_t>(count), g_roleHash, "by hash", &e.map);
    char roles[17 * 28] = "";
    size_t used = 0;
    for (int r = 0; r < kRoles && used + 28 < sizeof(roles); ++r) {
        const int n = std::snprintf(roles + used, sizeof(roles) - used, "%s%s %d", r ? ", " : "",
                                    kRoleNames[r], e.map.role[r]);
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    Log("%s: the %d-joint rig (hashes %llX) %s by Jin's hashes: %s", kSwitchName, count,
        static_cast<unsigned long long>(hashes), e.ok ? "MAPPED" : "NOT mapped (a role missing or twice)",
        roles);
    return &e;
}

// --- The slots ------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Armed, Running, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // the corpse's job output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};  // the camera says: stop writing
    std::mutex lock;  // all below
    // Set when armed (the camera).
    State state = State::Free;
    uintptr_t person = 0;
    uintptr_t rigBase = 0;  // the rig's header (a parent table may be found there)
    RigMap rig{};
    // A living man's moment of ragdoll (LiveRagdoll.h), not a corpse's.
    bool live = false;
    liveragdoll::Settings liveSet{};
    Vec3 liveAt, liveImpulse;  // world m, N s
    // The solver's local frame (RagdollDrive.h AnchorOf): world = local + anchor.
    Vec3 anchor;
    Switch sw{};
    Blow blow{};
    Ground ground{};
    bool groundNew = false;
    // The hook's own.
    Ragdoll rd;
    Clock clock;
    Pose prev;
    bool havePrev = false;
    double prevWall = 0.0;
    bool treeTried = false, treeOk = false;
    int8_t owner[kMostRigJoints] = {};
    float buf[kMostRigJoints * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, steps = 0, writes = 0, owned = 0;
    double simSeconds = 0.0, simMost = 0.0;
    float clipPelvis[3] = {}, ragPelvis[3] = {}, writtenPelvis[3] = {};
    bool wrote = false;
    uint32_t pelvisJoint = 0;
    float time = 0.0f, weight = 0.0f;
    bool asleep = false;
    char why[160] = "";  // set when the hook gave the body back
    bool whySaid = false;
    char tree[160] = "";
    bool treeSaid = false;
};
Slot g_slots[kMostLive];
std::atomic<int> g_live{0};

// The camera's view of each slot.
struct Track {
    bool on = false;
    double start = 0.0;
    double lastLog = 0.0, lastGround = 0.0;
    float groundAt[3] = {};
    StickCheck stick;
    bool stickSaid = false;
    uint32_t stepsAtLog = 0;
};
Track g_tracks[kMostLive];

struct HitSeen {
    dismember::Blow blow;
    uint64_t tick = 0;
};
HitSeen g_hits[16];
int g_hitNext = 0;
std::mutex g_hitLock;

// Head punches waiting for the camera update (its ground filter for the rays): StartLive.
struct Pending {
    uintptr_t person = 0;
    Vec3 at, impulse;  // m, N s
    uint64_t tick = 0;
};
Pending g_pending[4];
std::mutex g_pendingLock;
constexpr uint64_t kPendingMs = 300;

bool Take(int si, uintptr_t person, const RigEntry& rig, const Switch& sw, const Blow& blow, const float place[3],
          bool placed, uintptr_t ignore, uintptr_t palette, bool live, Vec3 liveAt, Vec3 liveImpulse);

// A waiting head punch's live ragdoll, from the camera update.
void TakeLive(const Pending& p, const Switch& sw, uintptr_t jin, uintptr_t ignore) {
    const uintptr_t person = p.person;
    const char* why = nullptr;
    for (const Slot& s : g_slots) {
        if (s.output.load(std::memory_order_acquire) && s.person == person) why = "he has a ragdoll already";
    }
    int32_t life = -1;
    if (!why && (!ReadValue(person + kLifeState, &life) || life != 0)) why = "he is not alive";
    LearnJin(jin);
    const RigEntry* rig = why ? nullptr : MapRig(person);
    if (!why && !g_roleHashKnown) why = SkipName(Skip::NoJin);
    if (!why && (!rig || !rig->ok)) why = SkipName(Skip::NoRig);
    uintptr_t palette = 0;
    if (!why && (!ReadValue(person + kPalette, &palette) || palette < 0x10000)) why = SkipName(Skip::NoRig);
    int si = -1;
    for (int i = 0; i < kMostLive && si < 0 && !why; ++i) {
        if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
    }
    if (!why && (si < 0 || g_live.load(std::memory_order_relaxed) >= sw.most)) why = SkipName(Skip::Full);
    if (why) {
        Log("%s: %llX LIVE (a head punch): NOT taken, %s; his reaction plays alone", kSwitchName,
            static_cast<unsigned long long>(person), why);
        return;
    }
    float place[3] = {};
    const bool placed = Read(person + kPlace, place, sizeof(place));
    const bool cast = Take(si, person, *rig, sw, Blow{}, place, placed, ignore, palette, true, p.at, p.impulse);
    Log("%s: %llX LIVE (a head punch): TAKEN (%s) on the %u-joint rig for %.2f s; ground %s; the punch %.1f N s "
        "(%.1f %.1f %.1f)",
        kSwitchName, static_cast<unsigned long long>(person), ModeName(sw.mode), rig->map.joints,
        liveragdoll::Length(g_slots[si].liveSet), cast ? "from a 3x3 grid of rays" : "flat at his feet (no rays)",
        Length(p.impulse), p.impulse.x, p.impulse.y, p.impulse.z);
}

struct Watched {
    uintptr_t person = 0;
    int life = -1;
    uint64_t seen = 0;
};
Watched g_watched[64];
uint64_t g_lastScan = 0;
Mode g_lastMode = Mode::Off;

void Release(int i, const char* why) {
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_live.fetch_sub(1, std::memory_order_relaxed);
    if (g_tracks[i].on) {
        const double avg = s.steps ? s.simSeconds / s.steps : 0.0;
        Log("%s: %llX released (%s) at %.1f s: %u jobs, %u steps, %u writes; %.0f us a step (most "
            "%.0f); %s",
            kSwitchName, static_cast<unsigned long long>(s.person), why, s.time, s.jobs, s.steps,
            s.writes, avg * 1e6, s.simMost * 1e6,
            s.writes ? "the game's own pose comes back now" : "nothing was written");
    }
    g_tracks[i] = Track{};
    s.state = State::Free;
    s.person = 0;
}

// Ground rays (the camera update, where the game casts).
bool CastGround(float cx, float cy, float z, uintptr_t ignore, Ground* out) {
    if (!groundray::CanCast()) return false;
    float heights[9];
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            const float x = cx + (i - 1) * kGroundSpacing, y = cy + (j - 1) * kGroundSpacing;
            const float from[3] = {x, y, z + kGroundAbove}, to[3] = {x, y, z - kGroundBelow};
            float at[3], normal[3];
            int surface = -1;
            heights[j * 3 + i] = groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, at, normal, &surface)
                                     ? at[2]
                                     : NAN;
        }
    }
    return FieldFromRays(heights, cx, cy, kGroundSpacing, 0.01f, out);
}

void Arm(uintptr_t person, int from, int to, const Switch& sw, uintptr_t jin, uintptr_t ignore,
         uint64_t tick) {
    for (int i = 0; i < kMostLive; ++i) {
        Slot& s = g_slots[i];
        if (!s.output.load(std::memory_order_acquire) || s.person != person) continue;
        bool live = false;
        {
            std::lock_guard guard(s.lock);
            live = s.live;
        }
        if (!live) return;
        s.giveBack.store(true, std::memory_order_relaxed);
        Release(i, "he died: the live ragdoll ends, his death is judged as any");
    }
    Death d;
    d.from = from;
    d.to = to;
    float place[3] = {}, jinPlace[3] = {};
    const bool placed = Read(person + kPlace, place, sizeof(place));
    d.distance = placed && jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace)) ? Apart(place, jinPlace) : NAN;
    d.live = g_live.load(std::memory_order_relaxed);
    const uintptr_t finishing = realhit::FinishTarget();
    d.finisher = realhit::Finishing() && (finishing == 0 || finishing == person);
    HitSeen hit{};
    {
        std::lock_guard guard(g_hitLock);
        for (const HitSeen& h : g_hits) {
            if (h.blow.target == person && h.tick && tick - h.tick <= kBlowWindowMs && h.tick >= hit.tick) hit = h;
        }
    }
    d.modKill = hit.tick && hit.blow.killed && tick - hit.tick <= 300;
    // Full: an asleep corpse beyond the range gives its slot up (it is far: no one sees the pop).
    if (d.live >= sw.most) {
        for (int i = 0; i < kMostLive; ++i) {
            Slot& s = g_slots[i];
            bool asleep = false;
            uintptr_t who = 0;
            {
                std::lock_guard guard(s.lock);
                asleep = s.asleep;
                who = s.person;
            }
            float there[3];
            if (s.output.load() && asleep && Read(who + kPlace, there, sizeof(there)) && placed &&
                jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace)) && Apart(there, jinPlace) > sw.range) {
                Release(i, "far and asleep: its slot went to a new death");
                d.live = g_live.load(std::memory_order_relaxed);
                break;
            }
        }
    }
    Skip skip = Judge(sw, d);
    const RigEntry* rig = nullptr;
    if (skip == Skip::None) {
        rig = MapRig(person);
        if (!g_roleHashKnown) skip = Skip::NoJin;
        else if (!rig || !rig->ok) skip = Skip::NoRig;
    }
    uintptr_t palette = 0;
    if (skip == Skip::None && (!ReadValue(person + kPalette, &palette) || palette < 0x10000)) skip = Skip::NoRig;
    int si = -1;
    for (int i = 0; i < kMostLive && si < 0 && skip == Skip::None; ++i) {
        if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
    }
    if (skip == Skip::None && si < 0) skip = Skip::Full;
    if (skip != Skip::None) {
        if (skip != Skip::Off && skip != Skip::NotDead) {
            Log("%s: %llX dead (life %d to %d), %.0f cm from Jin: NOT taken, %s; the game's death plays",
                kSwitchName, static_cast<unsigned long long>(person), from, to, d.distance, SkipName(skip));
        }
        return;
    }
    const Blow blow = hit.tick ? BlowFrom(hit.blow.at, hit.blow.move, hit.blow.power, sw.hit) : Blow{};
    const bool cast = Take(si, person, *rig, sw, blow, place, placed, ignore, palette, false, Vec3{}, Vec3{});
    Slot& s = g_slots[si];
    Log("%s: %llX dead (life %d to %d), %.0f cm from Jin: TAKEN (%s) on the %u-joint rig; ground %s; "
        "the blow %s",
        kSwitchName, static_cast<unsigned long long>(person), from, to, d.distance, ModeName(sw.mode),
        rig->map.joints, cast ? "from a 3x3 grid of rays" : "flat at his feet (no rays)",
        s.blow.known ? (hit.blow.killed ? "the mod's killing hit" : "the mod's last hit") : "none (the game's kill)");
}

// Hands slot `si` to `person` (a corpse's, or with `live` a living man's moment). True if the
// ground came from rays.
bool Take(int si, uintptr_t person, const RigEntry& rig, const Switch& sw, const Blow& blow, const float place[3],
          bool placed, uintptr_t ignore, uintptr_t palette, bool live, Vec3 liveAt, Vec3 liveImpulse) {
    Slot& s = g_slots[si];
    Ground ground = Ground::Flat(place[2] * 0.01f);
    const bool cast = placed && CastGround(place[0], place[1], place[2], ignore, &ground);
    int32_t count = 0;
    uintptr_t hashes = 0, rigBase = 0;
    RigOf(person, &count, &hashes, &rigBase);
    {
        std::lock_guard guard(s.lock);
        s.state = State::Armed;
        s.person = person;
        s.rigBase = rigBase;
        s.rig = rig.map;
        s.sw = sw;
        s.blow = blow;
        s.live = live;
        s.liveSet = liveragdoll::Settings{};
        s.liveSet.hold = sw.liveHold;
        s.liveAt = liveAt;
        s.liveImpulse = liveImpulse;
        s.anchor = Vec3{};
        s.ground = ground;
        s.groundNew = false;
        s.rd = Ragdoll{};
        s.clock = Clock{};
        s.havePrev = false;
        s.treeTried = s.treeOk = false;
        s.jobs = s.steps = s.writes = s.owned = 0;
        s.simSeconds = s.simMost = 0.0;
        s.wrote = false;
        s.pelvisJoint = static_cast<uint32_t>(rig.map.role[kPelvis]);
        s.time = s.weight = 0.0f;
        s.asleep = false;
        s.why[0] = s.tree[0] = '\0';
        s.whySaid = s.treeSaid = false;
        s.giveBack.store(false, std::memory_order_relaxed);
    }
    Track& t = g_tracks[si];
    t = Track{};
    t.on = true;
    t.start = Seconds();
    t.lastLog = t.start;
    t.lastGround = t.start;
    std::memcpy(t.groundAt, place, sizeof(place));
    s.output.store(palette + kPaletteFirst, std::memory_order_release);
    g_live.fetch_add(1, std::memory_order_relaxed);
    return cast;
}

// --- The hook's side -----------------------------------------------------------------------------

// The rig's own parent table: each pointer in its header that holds a tree in order of `count`
// joints that fits the roles. Read only. The offset in the header, or -1.
int RigParents(const Slot& s, uint32_t count, int32_t* parents, int* width, uintptr_t* table) {
    if (!s.rigBase) return -1;
    static thread_local uint8_t raw[kMostRigJoints * 4];
    static thread_local int8_t owner[kMostRigJoints];
    for (uintptr_t off = 0; off < kRigHeaderBytes; off += 8) {
        uintptr_t p = 0;
        if (!ReadValue(s.rigBase + off, &p) || p < 0x10000 || (p & 1)) continue;
        size_t bytes = static_cast<size_t>(count) * 4;
        if (!Read(p, raw, bytes)) {
            bytes = static_cast<size_t>(count) * 2;
            if (!Read(p, raw, bytes)) continue;
        }
        const int w = ParentsFrom(raw, bytes, count, parents);
        if (w && Owners(parents, count, s.rig, owner)) {
            *width = w;
            *table = p;
            return static_cast<int>(off);
        }
    }
    return -1;
}

bool ReadTree(Slot& s, uintptr_t job, uint32_t count) {
    uintptr_t table = 0;
    uint32_t n = 0;
    static thread_local int32_t parents[kMostRigJoints];
    const bool jobRead = ReadValue(job + kJobParents, &table) && ReadValue(job + kJobParentCount, &n);
    if (!jobRead || n != count) {
        int width = 0;
        uintptr_t found = 0;
        const int off = RigParents(s, count, parents, &width, &found);
        if (off >= 0 && Owners(parents, count, s.rig, s.owner)) {
            s.owned = 0;
            for (uint32_t j = 0; j < count; ++j) s.owned += s.owner[j] >= 0 ? 1u : 0u;
            std::snprintf(s.tree, sizeof(s.tree),
                          "the tree read from the rig's header +0x%X (int%d at %llX; the job's table has %u "
                          "entries), %u of %u joints owned by a role",
                          off, width, static_cast<unsigned long long>(found), jobRead ? n : 0u, s.owned, count);
            return true;
        }
        if (!jobRead) {
            std::snprintf(s.tree, sizeof(s.tree), "the job's parent table not read, none in the rig's header");
        } else {
            std::snprintf(s.tree, sizeof(s.tree),
                          "the job's parent table has %u entries, not %u; none in the rig's header", n, count);
        }
        return false;
    }
    bool ok = Read(table, parents, static_cast<size_t>(count) * 4) && ParentsValid(parents, count);
    int width = 32;
    if (!ok) {
        static thread_local int16_t narrow[kMostRigJoints];
        if (Read(table, narrow, static_cast<size_t>(count) * 2)) {
            for (uint32_t j = 0; j < count; ++j) parents[j] = narrow[j];
            ok = ParentsValid(parents, count);
            width = 16;
        }
    }
    if (!ok) {
        std::snprintf(s.tree, sizeof(s.tree), "the job's parent table (%llX) is not a tree in order",
                      static_cast<unsigned long long>(table));
        return false;
    }
    if (!Owners(parents, count, s.rig, s.owner)) {
        std::snprintf(s.tree, sizeof(s.tree), "the roles do not fit the tree (int%d at %llX)", width,
                      static_cast<unsigned long long>(table));
        return false;
    }
    s.owned = 0;
    for (uint32_t j = 0; j < count; ++j) s.owned += s.owner[j] >= 0 ? 1u : 0u;
    std::snprintf(s.tree, sizeof(s.tree), "the tree read (int%d, %u of %u joints owned by a role)", width,
                  s.owned, count);
    return true;
}

void GiveBack(Slot& s, const char* why) {
    s.state = State::Released;
    std::snprintf(s.why, sizeof(s.why), "%s", why);
}

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Armed && s.state != State::Running) return;
    ++s.jobs;
    uint64_t countField = 0;
    float world[16];
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, world, sizeof(world))) {
        GiveBack(s, "the job could not be read");
        return;
    }
    const uint32_t count = static_cast<uint32_t>(countField);
    if (count != s.rig.joints || count > kMostRigJoints) {
        GiveBack(s, "the job's joint count is not the rig's");
        return;
    }
    if (!Read(joints, s.buf, static_cast<size_t>(count) * 64)) {
        GiveBack(s, "the model pose could not be read");
        return;
    }
    Pose anim;
    if (!ReadPose(s.buf, count, world, s.rig, 0.01f, &anim)) {
        GiveBack(s, "the clip's pose is not readable (a bad matrix or a role)");
        return;
    }
    if (!s.treeTried) {
        s.treeTried = true;
        s.treeOk = ReadTree(s, job, count);
    }
    const double wall = Seconds();
    const float scale = blockhit::GameTimeScale();
    // The solver's input in its local frame (RagdollDrive.h AnchorOf: floats far from the world's
    // origin made the probe's bodies drift and never sleep).
    if (!s.havePrev) s.anchor = AnchorOf(anim);
    Pose local = anim;
    ShiftPose(&local, s.anchor * -1.0f);
    const auto localGround = [&s] {
        Ground g = s.ground;
        ShiftGround(&g, s.anchor * -1.0f);
        return g;
    };
    if (s.state == State::Armed) {
        if (!s.havePrev) {
            s.prev = local;
            s.havePrev = true;
            s.prevWall = wall;
            s.clock.Next(wall, scale, s.sw.stall);
            return;
        }
        const float dt = s.clock.Next(wall, scale, s.sw.stall);
        const Config cfg = s.live ? liveragdoll::ConfigFor(ConfigOf(s.sw), s.liveSet) : ConfigOf(s.sw);
        const bool ok = s.rd.Init(local, dt > 0.0f ? &s.prev : nullptr, dt, cfg, localGround());
        if (!ok) {
            GiveBack(s, "Init refused the pose");
            return;
        }
        if (s.live) {
            s.rd.ApplyImpulse(s.liveAt - s.anchor, s.liveImpulse, -1, 0.2f);
        } else if (s.blow.known) {
            s.rd.ApplyHit(s.blow.at - s.anchor, s.blow.velocity, s.blow.power);
        }
        s.state = State::Running;
    } else {
        if (s.groundNew) {
            s.rd.SetGround(localGround());
            s.groundNew = false;
        }
        const float dt = s.clock.Next(wall, scale, s.sw.stall);
        if (s.live || s.rd.Time() < s.rd.config().limp) s.rd.SetTargets(local);
        const double t0 = Seconds();
        const bool ok = s.rd.Step(dt);
        const double took = Seconds() - t0;
        if (!ok) {
            GiveBack(s, "the solver failed (a NaN): undone");
            return;
        }
        if (dt > 0.0f) {
            ++s.steps;
            s.simSeconds += took;
            if (took > s.simMost) s.simMost = took;
        }
    }
    Pose rag, out;
    s.rd.GetPose(&rag);
    ShiftPose(&rag, s.anchor);
    s.time = s.rd.Time();
    s.weight = s.live ? liveragdoll::Weight(s.liveSet, s.time) : BlendWeight(s.time, s.sw.blendMs);
    if (s.live && liveragdoll::Over(s.liveSet, s.time)) {
        GiveBack(s, "the live ragdoll is over: his own clip again (it was back at weight 0)");
        return;
    }
    s.asleep = s.rd.asleep();
    BlendPose(anim, rag, s.weight, &out);
    const Vec3 c = anim.bone[kPelvis].p * 100.0f, r = out.bone[kPelvis].p * 100.0f;
    s.clipPelvis[0] = c.x;
    s.clipPelvis[1] = c.y;
    s.clipPelvis[2] = c.z;
    s.ragPelvis[0] = r.x;
    s.ragPelvis[1] = r.y;
    s.ragPelvis[2] = r.z;
    if (s.sw.mode != Mode::On || !s.treeOk || s.giveBack.load(std::memory_order_relaxed)) return;
    float deltas[kRoles][16];
    uint32_t have = 0;
    if (!RoleDeltas(anim, out, world, 0.01f, deltas, &have)) {
        GiveBack(s, "the role moves are not finite");
        return;
    }
    ApplyDeltas(s.buf, count, s.owner, deltas, have);
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    if (!SaneJoints(s.buf, count, origin, kMostModelCm)) {
        GiveBack(s, "the written pose would not be sane (a NaN, or a joint over 6 m from his root)");
        return;
    }
    if (!Write(joints, s.buf, static_cast<size_t>(count) * 64)) {
        GiveBack(s, "the model pose could not be written");
        return;
    }
    ++s.writes;
    s.wrote = true;
    std::memcpy(s.writtenPelvis, s.ragPelvis, sizeof(s.ragPelvis));
}

// --- The camera's per-slot work --------------------------------------------------------------------

void Follow(int i, const Switch& sw, uintptr_t ignore, double now) {
    Slot& s = g_slots[i];
    Track& t = g_tracks[i];
    if (!s.output.load(std::memory_order_acquire) || !t.on) return;
    // Snapshot.
    char why[160] = "", tree[160] = "";
    bool released = false, wrote = false, asleep = false, sayTree = false;
    uintptr_t person = 0, output = 0;
    float rag[3], clip[3], written[3];
    uint32_t jobs = 0, steps = 0, writes = 0, pelvisJoint = 0;
    float time = 0.0f, weight = 0.0f;
    double simAvg = 0.0;
    bool live = false;
    {
        std::lock_guard guard(s.lock);
        live = s.live;
        released = s.state == State::Released;
        if (released && !s.whySaid) {
            s.whySaid = true;
            std::memcpy(why, s.why, sizeof(why));
        }
        if (s.treeTried && !s.treeSaid) {
            s.treeSaid = true;
            sayTree = true;
            std::memcpy(tree, s.tree, sizeof(tree));
        }
        person = s.person;
        output = s.output.load(std::memory_order_relaxed);
        std::memcpy(rag, s.ragPelvis, sizeof(rag));
        std::memcpy(clip, s.clipPelvis, sizeof(clip));
        std::memcpy(written, s.writtenPelvis, sizeof(written));
        wrote = s.wrote;
        s.wrote = false;
        asleep = s.asleep;
        jobs = s.jobs;
        steps = s.steps;
        writes = s.writes;
        pelvisJoint = s.pelvisJoint;
        time = s.time;
        weight = s.weight;
        simAvg = s.steps ? s.simSeconds / s.steps : 0.0;
    }
    if (sayTree) {
        Log("%s: %llX: %s%s", kSwitchName, static_cast<unsigned long long>(person), tree,
            sw.mode == Mode::On && std::strncmp(tree, "the tree read", 13) != 0
                ? ": NOTHING will be written (the game's death plays); the ragdoll is simulated for the log"
                : "");
    }
    if (released) {
        Release(i, why[0] ? why : "given back");
        return;
    }
    int32_t life = -1;
    uintptr_t palette = 0;
    if (!ReadValue(person + kLifeState, &life)) {
        Release(i, "he is gone (his life state cannot be read)");
        return;
    }
    if (!ReadValue(person + kPalette, &palette) || palette + kPaletteFirst != output) {
        Release(i, "his palette is gone or moved");
        return;
    }
    if (!live && life < 2) {
        Release(i, "he is alive again (life state below 2)");
        return;
    }
    if (live && life >= 2) {
        // The death watch (Step, before this) takes him as a corpse; this is only the slot left.
        s.giveBack.store(true, std::memory_order_relaxed);
        Release(i, "he died during the live ragdoll");
        return;
    }
    // Does the write stick? The palette's pelvis (world) against what the hook wrote last.
    if (sw.mode == Mode::On && wrote && !t.stick.Known()) {
        float p[3];
        if (Read(output + static_cast<uintptr_t>(pelvisJoint) * 0x40 + 0x30, p, sizeof(p))) {
            const bool ok = t.stick.Add(Apart(p, written));
            if (t.stick.Known() && !t.stickSaid) {
                t.stickSaid = true;
                Log("%s: %llX: the write %s (%d of %d checks within %.0f cm of the palette, the most %.1f cm)",
                    kSwitchName, static_cast<unsigned long long>(person), ok ? "STICKS" : "does NOT stick",
                    t.stick.matched(), t.stick.checks(), StickCheck::kStickCm, t.stick.most());
            }
            if (!ok) {
                s.giveBack.store(true, std::memory_order_relaxed);
                Release(i, "the write did not stick (something after the hook undoes it)");
                return;
            }
        }
    }
    // The ground under him again, once he moved 60 cm from the last grid (not asleep).
    if (!asleep && now - t.lastGround >= 0.25 && Apart(rag, t.groundAt) > 60.0f && std::isfinite(rag[0])) {
        t.lastGround = now;
        Ground g;
        if (CastGround(rag[0], rag[1], rag[2], ignore, &g)) {
            std::lock_guard guard(s.lock);
            s.ground = g;
            s.groundNew = true;
            std::memcpy(t.groundAt, rag, sizeof(rag));
        }
    }
    if (!sw.quiet && now - t.lastLog >= 1.0) {
        t.lastLog = now;
        Log("%s: %llX%s at %.2f s (world clock): %u jobs, %u steps (+%u), %u writes; the clip's weight %.2f; "
            "his pelvis %.0f cm from the clip's (ragdoll %.0f %.0f %.0f), %s; %.0f us a step",
            kSwitchName, static_cast<unsigned long long>(person), live ? " (LIVE)" : "", time, jobs, steps,
            steps - t.stepsAtLog,
            writes, 1.0f - weight, Apart(rag, clip), rag[0], rag[1], rag[2], asleep ? "ASLEEP" : "moving",
            simAvg * 1e6);
        t.stepsAtLog = steps;
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_installed.store(true, std::memory_order_release);
}

void Remove() {
    for (int i = 0; i < kMostLive; ++i) {
        g_slots[i].giveBack.store(true, std::memory_order_relaxed);
        Release(i, "the mod is unloading");
    }
    g_installed.store(false, std::memory_order_release);
}

void SetFile(bool exists, const std::string& text) {
    const Switch next = ParseSwitch(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && next == g_switch) return;
    g_said = true;
    g_switch = next;
    char words[320];
    DescribeSwitch(next, words, sizeof(words));
    Log("%s: %s%s", kSwitchName, words, exists ? " (ragdoll.txt)" : " (no ragdoll.txt)");
}

Switch Current() {
    std::lock_guard guard(g_lock);
    return g_switch;
}

void NoteHit(const dismember::Blow& blow) {
    if (!blow.target || blow.ally || blow.animal || blow.horse) return;
    std::lock_guard guard(g_hitLock);
    HitSeen& h = g_hits[g_hitNext];
    g_hitNext = (g_hitNext + 1) % 16;
    h.blow = blow;
    h.tick = GetTickCount64();
}

void Step(uintptr_t jin, uintptr_t ignore) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    const Switch sw = Current();
    const double now = Seconds();
    const uint64_t tick = GetTickCount64();
    if (sw.mode != g_lastMode) {
        // Any change: the bodies go back to the game (a ragdoll is never switched mid-death).
        {
            for (int i = 0; i < kMostLive; ++i) {
                if (g_slots[i].output.load()) {
                    g_slots[i].giveBack.store(true, std::memory_order_relaxed);
                    Release(i, "ragdoll.txt changed");
                }
            }
            if (sw.mode == Mode::Off) {
                for (Watched& w : g_watched) w = Watched{};
            }
        }
        g_lastMode = sw.mode;
    }
    if (sw.mode == Mode::Off) return;
    LearnJin(jin);
    // The living hostile people near Jin, 5 times a second, and those the mod hit.
    if (tick - g_lastScan >= 200) {
        g_lastScan = tick;
        debugtools::NearFoe foes[48];
        const int n = debugtools::AllFoesNear(foes, 48, sw.range, nullptr);
        uintptr_t people[64];
        int m = 0;
        for (int i = 0; i < n && m < 48; ++i) people[m++] = foes[i].who;
        {
            std::lock_guard guard(g_hitLock);
            for (const HitSeen& h : g_hits) {
                if (h.tick && tick - h.tick <= 1000 && m < 64) people[m++] = h.blow.target;
            }
        }
        for (int i = 0; i < m; ++i) {
            const uintptr_t p = people[i];
            if (!p) continue;
            Watched* free = nullptr;
            bool known = false;
            for (Watched& w : g_watched) {
                if (w.person == p) {
                    w.seen = tick;
                    known = true;
                    break;
                }
                if (!w.person && !free) free = &w;
            }
            if (!known && free) {
                int32_t life = -1;
                free->person = p;
                free->seen = tick;
                free->life = ReadValue(p + kLifeState, &life) ? life : -1;
            }
        }
    }
    for (Watched& w : g_watched) {
        if (!w.person) continue;
        int32_t life = -1;
        if (!ReadValue(w.person + kLifeState, &life)) {
            w = Watched{};
            continue;
        }
        if (life != w.life) {
            if (life >= 2 && w.life >= 0 && w.life < 2) Arm(w.person, w.life, life, sw, jin, ignore, tick);
            w.life = life;
        }
        if (life >= 2 || tick - w.seen > 5000) w = Watched{};
    }
    Pending waiting[4];
    {
        std::lock_guard guard(g_pendingLock);
        for (int i = 0; i < 4; ++i) {
            waiting[i] = g_pending[i];
            g_pending[i] = Pending{};
        }
    }
    for (const Pending& p : waiting) {
        if (p.person && tick - p.tick <= kPendingMs && sw.live) TakeLive(p, sw, jin, ignore);
    }
    for (int i = 0; i < kMostLive; ++i) Follow(i, sw, ignore, now);
}

const char* StartLive(uintptr_t person, uintptr_t jin, const float atCm[3], const float fistCmS[3]) {
    if (!g_installed.load(std::memory_order_acquire)) return "the ragdoll is not installed";
    const Switch sw = Current();
    if (sw.mode == Mode::Off || !sw.live) return "ragdoll.txt has no `live`";
    if (!person) return "no person";
    float place[3] = {}, jinPlace[3] = {};
    Vec3 away{};
    if (Read(person + kPlace, place, sizeof(place)) && jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace))) {
        away = V3(place[0] - jinPlace[0], place[1] - jinPlace[1], 0.0f);
    }
    const Vec3 fist = V3(fistCmS[0], fistCmS[1], fistCmS[2]) * 0.01f;
    const Vec3 impulse = liveragdoll::PunchImpulse(fist, away, sw.hit, liveragdoll::Settings{});
    const Vec3 at = V3(atCm[0], atCm[1], atCm[2]) * 0.01f;
    if (!Finite(at) || !(Length(impulse) > 0.0f)) return "the punch's point or way is not known";
    std::lock_guard guard(g_pendingLock);
    for (Pending& p : g_pending) {
        if (!p.person || p.person == person) {
            p.person = person;
            p.at = at;
            p.impulse = impulse;
            p.tick = GetTickCount64();
            return nullptr;
        }
    }
    return "four live ragdolls are waiting already";
}

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_live.load(std::memory_order_relaxed) == 0 || !joints) return;
    for (Slot& s : g_slots) {
        const uintptr_t o = s.output.load(std::memory_order_acquire);
        if (o && o == output) {
            std::lock_guard guard(s.lock);
            if (s.output.load(std::memory_order_relaxed) == output) RunJob(s, job, joints);
            return;
        }
    }
}

bool Owns(uintptr_t output) {
    if (!output || g_live.load(std::memory_order_relaxed) == 0) return false;
    for (const Slot& s : g_slots) {
        if (s.output.load(std::memory_order_acquire) == output) return true;
    }
    return false;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "ragdoll"; }
    // ragdoll.txt.
    bool Install(const feature::InstallCtx& c) override {
        ragdoll::Install(c.base);
        return true;
    }
    void Remove() override {
        ragdoll::Remove();
    }
    // The image's body block (P5): deaths near Jin get the ragdoll.
    void OnBody(const feature::BodyCtx& c) override {
        ragdoll::Step(c.jin, c.ignore);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // ragdoll.txt (off without it; probe or on); the hub read it in one loop with
        // enemy_weapons.txt, this first.
        {
            switches::Stream file(v.Dir(), L"ragdoll.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            ragdoll::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::ragdoll
