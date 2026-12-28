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
#include "game/HeapWatchGame.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"  // kArchetype, Name (a corpse's cut)
#include "game/BlockHit.h"  // GameTimeScale
#include "game/ChiHomuraGame.h"  // SoundPlayOnce (a hit on a corpse, CorpseHit.h)
#include "game/CorpseHit.h"
#include "game/DamagePowerGame.h"  // a corpse's cut: the blade's power
#include "game/DeathProbe.h"
#include "game/GashGame.h"  // a slash on a corpse: the game's blood along it
#include "game/GroundRay.h"
#include "game/KillShape.h"  // how a man killed by the player's blade dies
#include "game/LiveRagdoll.h"
#include "game/RagdollAlive.h"
#include "game/RealHit.h"   // Finishing, FinishTarget
#include "game/OverrunGame.h"    // LastView
#include "game/SliceKillGame.h"  // slice.txt `kill`: his body cut by the player's strokes
#include "game/RigMapGame.h"  // HisNamesFor: his names while the heroine's model is worn
#include "game/Suffering.h"
#include "game/SufferingGame.h"
#include "xr/HeadTracking.h"  // PunchPulse (a hit on a corpse)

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
// corpse_hits.txt (CorpseHit.h): the control thread sets it, the camera update reads it.
corpsehit::Settings g_hitsSet;  // g_lock
bool g_hitsSaid = false;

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
// All of Jin's joint hashes (his rig's order): an enemy's blocks are found by them (BlocksByName).
uint64_t g_jinHashes[kMostRigJoints] = {};
bool g_jinHashesKnown = false;

void LearnJin(uintptr_t jin) {
    if (!jin || jin == g_hashJin) return;
    g_hashJin = jin;
    g_roleHashKnown = false;
    g_jinHashesKnown = false;
    int32_t count = 0;
    uintptr_t hashes = 0;
    const bool read = RigOf(jin, &count, &hashes);
    // The heroine's model worn (creator.txt `body heroine`): the hero's own names (RigMapGame.h).
    if (read && rigmap::HisNamesFor(&count, &hashes)) {
        Log("%s: the player wears the heroine's 658-joint rig: the hero's own names (read earlier) used for the "
            "enemies' rigs",
            kSwitchName);
    }
    if (!read || static_cast<uint32_t>(count) != kJinRig.joints) {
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
    g_jinHashesKnown = Read(hashes, g_jinHashes, static_cast<size_t>(count) * 8);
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
    Blocks blocks{};  // the roles' blocks by Jin's names: the tree when the game's is not found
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
    if (e.ok && g_jinHashesKnown) {
        e.blocks = BlocksByName(all, static_cast<uint32_t>(count), e.map, g_jinHashes, kJinRig.joints, kJinRig,
                                kJinRoleLast);
    }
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
    if (e.ok) {
        const Blocks& b = e.blocks;
        if (b.ok()) {
            Log("%s: the %d-joint rig's blocks by Jin's names: %d of its joints his own; the head's %d..%d, the "
                "chest's %d..%d, the arms' %d..%d and %d..%d, the legs' %d..%d and %d..%d",
                kSwitchName, count, b.own, e.map.role[kHead], b.last[kHead], e.map.role[kChest], b.last[kChest],
                e.map.role[kUpperArmL], b.last[kUpperArmL], e.map.role[kUpperArmR], b.last[kUpperArmR],
                e.map.role[kThighL], b.last[kThighL], e.map.role[kThighR], b.last[kThighR]);
        } else {
            Log("%s: the %d-joint rig's blocks by Jin's names NOT found: %s (%s, joint %d)%s", kSwitchName, count,
                BlockWhyName(b.why), b.role >= 0 ? kRoleNames[b.role] : "-", b.joint,
                g_jinHashesKnown ? "" : "; Jin's hashes not read");
        }
    }
    return &e;
}

// --- The slots ------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Armed, Running, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // the corpse's job output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};  // the camera says: stop writing
    std::atomic<bool> gone{false};      // OnTakenFromWorld: `output` is 0 already, the camera lets go of the rest
    std::mutex lock;  // all below
    // Set when armed (the camera).
    State state = State::Free;
    uintptr_t person = 0;
    uintptr_t rigBase = 0;  // the rig's header (a parent table may be found there)
    RigMap rig{};
    Blocks blocks{};        // the roles' blocks by Jin's names (the tree when no table is found)
    Reowned reown{};        // the first pose's implausible owners, re-owned or left on the clip
    // A living man's moment of ragdoll (LiveRagdoll.h), not a corpse's.
    bool live = false;
    // He is downed, not dead: his pose goes back to the game from this time (Seconds()), eased
    // (Suffering.h BackWeight); 0 not.
    double backAt = 0.0;
    // Handed back to the game for a new death (RagdollAlive.h HandBack), eased by backAt.
    bool leaving = false;
    // The dramatic death (RagdollAlive.h DeathKick): the spin goes in at Init with the throw (in
    // blow.throwV) and the blow's push at the point times kick.pointScale.
    alive::Kick kick{};
    // How he dies, killed by the player's own blade (KillShape.h, ragdoll.txt `acts`). Set when armed:
    // `wanted`, and what the choice needs; the first jobs choose it (his pose is the hook's) and play it.
    // The camera update says it (`said`), never the job.
    struct Shaped {
        bool wanted = false;
        bool thrust = false, heavy = false, headless = false, legless = false;
        Vec3 striker;  // where the player stood, world m
        const char* via = "";
        killshape::Met met;
        killshape::Plan plan;
        killshape::Player player;
        const char* no = nullptr;  // wanted, but he dies as before: why
        bool judged = false, said = false;
    } death;
    // Touches waiting for the next job (the camera's, RagdollAlive.h): world m and N s, per body.
    Vec3 touchJ[kBodies], touchAt[kBodies];
    bool touched = false;
    // A hit on the corpse (CorpseHit.h KickOf), for the next job: world N s at a world m point on
    // body `kickBody`, `kickSpread` of it shared by the whole man.
    Vec3 kickJ, kickAt;
    int kickBody = -1;
    float kickSpread = 0.0f;
    bool kicked = false;
    // Published every job for the camera's touches: each body's capsule in the world (m), its ends'
    // velocities (m/s) and its mass.
    alive::Shape shape[kBodies];
    float bodyMass[kBodies] = {};
    bool shaped = false;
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
    uint32_t jobs = 0, steps = 0, writes = 0, owned = 0, leashes = 0;
    double simSeconds = 0.0, simMost = 0.0;
    float clipPelvis[3] = {}, ragPelvis[3] = {}, writtenPelvis[3] = {};
    bool wrote = false;
    uint32_t pelvisJoint = 0;
    float time = 0.0f, weight = 0.0f;
    bool asleep = false;
    char why[160] = "";  // set when the hook gave the body back
    bool whySaid = false;
    char tree[320] = "";
    bool treeSaid = false;
    // slice.txt `kill` (SliceKillGame.h): he may be cut in pieces, or is; null: not.
    slicekill::Man* cut = nullptr;
};
Slot g_slots[kMostLive];
bool IsFree(const Slot& s) {
    return !s.output.load(std::memory_order_acquire) && !s.gone.load(std::memory_order_acquire);
}

// The choice of acts: one for all (never one of the last two, whoever dies), so it is locked: the pose
// jobs run on several threads. Held for the roll only, inside a slot's lock, never the other way round.
std::mutex g_actsLock;
killshape::Picker g_acts{static_cast<uint32_t>(
    std::chrono::steady_clock::now().time_since_epoch().count())};
std::atomic<int> g_live{0};

// The census (every 10 s, RagdollAlive.h): the solver's time on the pose jobs, the camera's touch
// time, and what happened since the last line.
std::atomic<uint64_t> g_simNs{0}, g_simMostNs{0};
struct Census {
    double last = 0.0;
    uint32_t frames = 0;
    double touchSeconds = 0.0, touchMost = 0.0;
    uint32_t back = 0, backNear = 0, touches = 0, woken = 0, bodyTouches = 0, cuts = 0, late = 0, waited = 0;
    // corpse_hits.txt (CorpseHit.h): slashes (firm ones), strikes, sounds played and not, blood given.
    uint32_t slashes = 0, firm = 0, strikes = 0, sounds = 0, silent = 0, bled = 0;
    char lastBack[96] = "";
};
Census g_census;

// The camera's view of each slot.
struct Track {
    bool on = false;
    double start = 0.0;
    double lastLog = 0.0, lastGround = 0.0;
    float groundAt[3] = {};
    StickCheck stick;
    bool stickSaid = false;
    uint32_t stepsAtLog = 0;
    suffering::Net net;  // a downed man drawn away from where the game has him
    // Touch (RagdollAlive.h): which of his bodies each source was in the image before (bit per body),
    // when a cut on him was last tried, and whether his last waking was said.
    uint16_t inside[8] = {};
    double lastCut = -1e9;
    double lastWakeSaid = -1e9;
    double lastHit = -1e9;  // corpse_hits.txt: his last hit (CorpseHit.h Judge's gap)
    double cutWait = 0.0;   // slice.txt `kill`: since when he waits for a place among those who take cuts; 0: not
};
Track g_tracks[kMostLive];
static_assert(kMostLive == kMostOrdinary + slicekill::kMostInPieces);
// The ragdolls that count for ragdoll.txt `max`: all but the bodies in pieces.
int Ordinary() {
    int n = 0;
    for (Slot& s : g_slots) {
        if (!s.output.load(std::memory_order_acquire)) continue;
        std::lock_guard guard(s.lock);
        n += s.cut && s.cut->body.sliced() ? 0 : 1;
    }
    return n;
}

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
        if (IsFree(g_slots[i])) si = i;
    }
    if (!why && (si < 0 || Ordinary() >= sw.most)) why = SkipName(Skip::Full);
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
    uint64_t downedAt = 0;  // since when he is downed (GetTickCount64), 0 not
};
Watched g_watched[64];
uint64_t g_lastScan = 0;
Mode g_lastMode = Mode::Off;

void ReleaseSlot(int i, const char* why) {
    tsv::heapwatch::Event("ragdoll: released");
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) {
        g_live.fetch_sub(1, std::memory_order_relaxed);
        ++g_census.back;
        std::snprintf(g_census.lastBack, sizeof(g_census.lastBack), "%s", why);
    }
    if (g_tracks[i].on) {
        const double avg = s.steps ? s.simSeconds / s.steps : 0.0;
        Log("%s: %llX released (%s) at %.1f s: %u jobs, %u steps, %u writes, %u leash pulls; %.0f us a step "
            "(most %.0f); %s",
            kSwitchName, static_cast<unsigned long long>(s.person), why, s.time, s.jobs, s.steps,
            s.writes, s.leashes, avg * 1e6, s.simMost * 1e6,
            s.writes ? "the game's own pose comes back now" : "nothing was written");
    }
    g_tracks[i] = Track{};
    s.state = State::Free;
    s.person = 0;
    s.leaving = false;
    s.shaped = false;
    s.touched = false;
    s.kicked = false;
}

// He is cut no more (the camera): his pieces are let go; a corpse not yet in pieces is as any other from here.
void EndCut(int i, const char* why) {
    Slot& s = g_slots[i];
    slicekill::Man* m = nullptr;
    {
        std::lock_guard guard(s.lock);
        m = s.cut;
        s.cut = nullptr;
    }
    slicekill::End(m, why);
}
// He is in pieces: no longer the ragdoll's to hand back to the game.
bool InPieces(Slot& s) {
    std::lock_guard guard(s.lock);
    return s.cut && s.cut->body.sliced();
}
void Release(int i, const char* why) {
    ReleaseSlot(i, why);  // the pose jobs let go of him first
    EndCut(i, why);
}
// Those the game took since the last image (OnTakenFromWorld), before a slot is looked for.
void ReleaseGone() {
    for (int i = 0; i < kMostLive; ++i) {
        if (!g_slots[i].gone.load(std::memory_order_acquire)) continue;
        ++g_census.back;
        std::snprintf(g_census.lastBack, sizeof(g_census.lastBack), "the game took him out of the world");
        Release(i, "the game took him out of the world (its own notice)");
        g_slots[i].gone.store(false, std::memory_order_release);
    }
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

// A slot as SlotToFree / ReleaseFar see it.
SlotView ViewOf(int i, uintptr_t jin) {
    Slot& s = g_slots[i];
    SlotView v;
    v.used = s.output.load(std::memory_order_acquire) != 0;
    if (!v.used) return v;
    uintptr_t who = 0;
    {
        std::lock_guard guard(s.lock);
        v.live = s.live;
        v.asleep = s.asleep;
        v.judged = s.treeTried;
        v.writes = s.sw.mode == Mode::On && s.treeOk;
        v.leaving = s.leaving || (s.cut && s.cut->body.sliced());  // a man in pieces is never handed back
        who = s.person;
    }
    v.start = g_tracks[i].start;
    float there[3], jinPlace[3];
    if (jin && Read(who + kPlace, there, sizeof(there)) && Read(jin + kPlace, jinPlace, sizeof(jinPlace))) {
        v.distanceCm = Apart(there, jinPlace);
    }
    return v;
}

// A corpse goes back to the game for a new death (RagdollAlive.h HandBack): eased over 0.3 s when
// he is near (no pop), else at once.
void BeginLeaving(int i, const char* why, float distanceCm) {
    Slot& s = g_slots[i];
    uintptr_t who = 0;
    EndCut(i, "he goes back to the game");
    {
        std::lock_guard guard(s.lock);
        if (s.leaving) return;
        s.leaving = true;
        s.backAt = Seconds();
        who = s.person;
    }
    g_tracks[i].cutWait = 0.0;
    ++g_census.backNear;
    Log("%s: %llX goes back to the game over %.1f s (%s, %.0f cm from Jin): its slot goes to a new death",
        kSwitchName, static_cast<unsigned long long>(who), static_cast<double>(suffering::kBackSeconds), why,
        distanceCm);
}

bool AnyLeaving() {
    for (const Slot& s : g_slots) {
        if (s.output.load(std::memory_order_acquire) && s.leaving) return true;
    }
    return false;
}

// slice.txt `kill`: every body that may be cut or is, as SliceKill.h MakeRoom sees it (by slot).
void Seats(slicekill::Seat out[kMostLive]) {
    float eye[3], yaw = 0.0f;
    const bool view = overrun::LastView(eye, &yaw);
    for (int i = 0; i < kMostLive; ++i) {
        slicekill::Seat& e = out[i] = slicekill::Seat{};
        Slot& s = g_slots[i];
        slicekill::Man* m = nullptr;
        float at[3];
        {
            std::lock_guard guard(s.lock);
            m = s.cut;
            if (!m) continue;
            e.cut = m->body.sliced();
            e.asleep = m->apart && s.asleep;
            std::memcpy(at, s.ragPelvis, sizeof(at));
        }
        e.start = g_tracks[i].start;
        if (view && std::isfinite(at[0] + at[1] + at[2])) {
            e.distance = Apart(at, eye);
            e.behind = (at[0] - eye[0]) * std::cos(yaw) + (at[1] - eye[1]) * std::sin(yaw) < 0.0f;
        }
        slicekill::SeatOf(*m, &e);
    }
}
unsigned long long WhoIs(int slot) { return slot < 0 ? 0ull : static_cast<unsigned long long>(g_slots[slot].person); }

// The corpse in slot `si` gets a place among those who take cuts, and room is made for it. Do::Open: he has it;
// Do::Wait: not yet (`who`: the body in the way, or -1: our worker still has the last ones).
slicekill::Move OpenNow(int si, bool late, const slicekill::KillBlow& kill = {}) {
    using slicekill::Do;
    Slot& s = g_slots[si];
    slicekill::Seat seats[kMostLive];
    slicekill::Move move;
    for (int step = 0; step <= 2 * kMostLive; ++step) {
        Seats(seats);
        move = slicekill::MakeRoom(seats, kMostLive, slicekill::MostOpen(), slicekill::kMostInPieces);
        if (move.what == Do::Settle) {
            if (!slicekill::Settle(*g_slots[move.who].cut, "a new kill needs his place, and of those who can give theirs he was cut the longest ago")) {
                return {Do::Wait, move.who};
            }
        } else if (move.what == Do::GiveUp) {
            EndCut(move.who, "a new kill took his place, and nobody had cut him");
        } else if (move.what == Do::LetGo) {
            char why[200];
            std::snprintf(why, sizeof(why), "a new kill needs a place, and of those who settled he is seen least: %.0f cm from the camera%s",
                          seats[move.who].distance, seats[move.who].behind ? ", behind the player" : "");
            Log("slice kill: %llX is LET GO, he is drawn whole again: %s", WhoIs(move.who), why);
            g_slots[move.who].giveBack.store(true, std::memory_order_relaxed);
            Release(move.who, why);
        } else {
            break;
        }
    }
    if (move.what != Do::Open) return {Do::Wait, move.who};
    char why[160] = "";
    slicekill::Man* m = slicekill::Claim(s.person, late, kill, why, sizeof(why));
    if (!m) return {Do::Wait, -1};  // our worker still has the last ones
    std::lock_guard guard(s.lock);
    s.cut = m;
    return move;
}

// A man the player killed (`by`; null: not) may be cut from now on.
void OpenForCuts(int si, const Switch& sw, const char* by, const slicekill::KillBlow& kill) {
    if (!slicekill::On() || !by || sw.mode != Mode::On) return;
    const auto who = static_cast<unsigned long long>(g_slots[si].person);
    const slicekill::Move r = OpenNow(si, false, kill);
    if (r.what == slicekill::Do::Open) {
        Log("slice kill: %llX killed by %s: his body is opened for cuts", who, by);
        return;
    }
    g_tracks[si].cutWait = Seconds();
    Log("slice kill: %llX killed by %s: NOT opened yet, he waits up to %.0f s for a place (%d men take cuts and none of them lies "
        "still; %llX is the longest without a cut)",
        who, by, slicekill::kWaitForRoomS, slicekill::Open(), WhoIs(r.who));
}

// The one who waits the longest, each image.
void OpenWaiting(double now) {
    int si = -1;
    for (int i = 0; i < kMostLive; ++i) {
        const double since = g_tracks[i].cutWait;
        if (since > 0.0 && (si < 0 || since < g_tracks[si].cutWait)) si = i;
    }
    if (si < 0) return;
    Track& t = g_tracks[si];
    const double waited = now - t.cutWait;
    const char* no = !slicekill::On() ? "slice.txt says off" : waited > slicekill::kWaitForRoomS ? "no body came to rest in time" : nullptr;
    if (no || OpenNow(si, true).what == slicekill::Do::Open) {
        t.cutWait = 0.0;
        Log("slice kill: %llX waited %.1f s for a place: %s%s", WhoIs(si), waited, no ? no : "his body is opened for cuts now",
            no ? "; NOT opened, his death is as before" : " (the stroke that killed him is not read any more)");
    }
}

enum class Armed : uint8_t { Taken, Refused, WaitSlot, WaitFinisher };

// `step`: he died standing, or on the ground when his suffering ended (Suffering.h): then the throw
// is a small one. `late`: taken after a finisher's pair move let him go (he lies: no blow, no throw).
Armed Arm(uintptr_t person, int from, int to, suffering::Step step, const Switch& sw, uintptr_t jin,
          uintptr_t ignore, uint64_t tick, bool late) {
    for (int i = 0; i < kMostLive; ++i) {
        Slot& s = g_slots[i];
        if (!s.output.load(std::memory_order_acquire) || s.person != person) continue;
        bool live = false;
        {
            std::lock_guard guard(s.lock);
            live = s.live;
        }
        if (!live) return Armed::Refused;
        s.giveBack.store(true, std::memory_order_relaxed);
        Release(i, "he died: the live ragdoll ends, his death is judged as any");
    }
    Death d;
    d.from = from;
    d.to = to;
    float place[3] = {}, jinPlace[3] = {};
    const bool placed = Read(person + kPlace, place, sizeof(place));
    d.distance = placed && jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace)) ? Apart(place, jinPlace) : NAN;
    d.live = Ordinary();
    const uintptr_t finishing = realhit::FinishTarget();
    d.finisher = realhit::Finishing() && (finishing == 0 || finishing == person);
    HitSeen hit{};
    if (!late) {
        std::lock_guard guard(g_hitLock);
        for (const HitSeen& h : g_hits) {
            if (h.blow.target == person && h.tick && tick - h.tick <= kBlowWindowMs && h.tick >= hit.tick) hit = h;
        }
    }
    // Full (RagdollAlive.h HandBack): a new death always gets a slot. One far, or that writes nothing,
    // goes back at once; one near eases back and the death waits for its slot.
    if (d.live >= sw.most && !d.finisher && sw.mode != Mode::Off && !AnyLeaving()) {
        SlotView views[kMostLive];
        for (int i = 0; i < kMostLive; ++i) views[i] = ViewOf(i, jin);
        const alive::HandBackPick pick = alive::HandBack(views, kMostLive, sw.keep, Seconds());
        if (pick.slot >= 0 && pick.ease) {
            BeginLeaving(pick.slot, pick.why, views[pick.slot].distanceCm);
            return Armed::WaitSlot;
        }
        if (pick.slot >= 0) {
            g_slots[pick.slot].giveBack.store(true, std::memory_order_relaxed);
            char why[160];
            std::snprintf(why, sizeof(why), "%s: its slot went to a new death", pick.why);
            Release(pick.slot, why);
            d.live = Ordinary();
        }
    }
    Skip skip = Judge(sw, d);
    if (skip == Skip::Finisher) {
        Log("%s: %llX dead (life %d to %d), %.0f cm from Jin: NOT taken yet, a finisher's pair move has him; "
            "taken lying when it lets him go",
            kSwitchName, static_cast<unsigned long long>(person), from, to, d.distance);
        return Armed::WaitFinisher;
    }
    if (skip == Skip::Full && AnyLeaving()) return Armed::WaitSlot;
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
        if (IsFree(g_slots[i])) si = i;
    }
    if (skip == Skip::None && si < 0) skip = Skip::Full;
    if (skip != Skip::None) {
        if (skip != Skip::Off && skip != Skip::NotDead) {
            Log("%s: %llX dead (life %d to %d), %.0f cm from Jin: NOT taken, %s; the game's death plays",
                kSwitchName, static_cast<unsigned long long>(person), from, to, d.distance, SkipName(skip));
        }
        return Armed::Refused;
    }
    Blow blow = hit.tick ? BlowFrom(hit.blow.at, hit.blow.move, hit.blow.power, sw.hit) : Blow{};
    Vec3 fromJin{};
    if (placed && jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace))) {
        fromJin = V3(place[0] - jinPlace[0], place[1] - jinPlace[1], 0.0f);
    }
    const float share = late ? 0.0f : suffering::ThrowShare(step, blow.known);
    // The dramatic death (RagdollAlive.h DeathKick): his middle about a metre above his feet.
    const Vec3 centre = V3(place[0], place[1], place[2] + 100.0f) * 0.01f;
    const alive::Kick kick =
        alive::DeathKick(blow, ThrowOf(blow, fromJin, sw.hit) * share, centre, sw.impulse, sw.lift, sw.spin, share);
    blow.throwV = kick.throwV;
    // Read before the slot opens to the pose jobs (KillShape.h).
    const bool heavy = realhit::IsBrute(person);
    const bool headless = dismember::PartOff(person, dismember::Part::Head);
    const bool legless = dismember::PartOff(person, dismember::Part::Leg);
    const bool cast = Take(si, person, *rig, sw, blow, place, placed, ignore, palette, false, Vec3{}, Vec3{});
    Slot& s = g_slots[si];
    {
        std::lock_guard guard(s.lock);
        s.kick = kick;
        // Only a death by the player's own blade, in time: not a paired kill's victim (taken late, or with
        // no killing hit of the mod's), not a man who already lay (Suffering.h).
        Slot::Shaped& a = s.death;
        a.wanted = sw.acts && !late && step == suffering::Step::Died && hit.tick && hit.blow.killed;
        a.thrust = hit.blow.thrust;
        a.heavy = heavy;
        a.headless = headless;
        a.legless = legless;
        a.striker = V3(jinPlace[0], jinPlace[1], jinPlace[2]) * 0.01f;
        if (!std::isfinite(d.distance)) a.striker.x = NAN;  // not read: he dies as before
        a.via = hit.blow.via ? hit.blow.via : "";
    }
    if (late) ++g_census.late;
    slicekill::KillBlow kill;
    if (!late && hit.tick && hit.blow.killed && hit.blow.bladeId <= 1) {
        const dismember::Blow& k = hit.blow;
        kill.known = true;
        kill.thrust = k.thrust;
        kill.boss = k.boss;
        kill.parted = headless || legless || dismember::PartOff(person, dismember::Part::Arm);
        kill.blade = k.bladeId;
        kill.at = V3(k.at[0], k.at[1], k.at[2]) * 0.01f;
        kill.line = V3(k.blade[0], k.blade[1], k.blade[2]) * 0.01f;
        kill.move = V3(k.move[0], k.move[1], k.move[2]) * 0.01f;
    }
    OpenForCuts(si, sw, late ? "a finisher" : hit.tick && hit.blow.killed ? "the player's blade" : nullptr, kill);
    Log("%s: %llX dead (life %d to %d), %.0f cm from Jin: TAKEN%s (%s) on the %u-joint rig; ground %s; "
        "the blow %s; thrown at %.1f m/s (%.1f up), spun at %.1f rad/s, the blow's push x%.2f",
        kSwitchName, static_cast<unsigned long long>(person), from, to, d.distance,
        late ? " LATE, lying (the finisher's pair move let him go)" : "", ModeName(sw.mode), rig->map.joints,
        cast ? "from a 3x3 grid of rays" : "flat at his feet (no rays)",
        s.blow.known ? (hit.blow.killed ? "the mod's killing hit" : "the mod's last hit") : "none (the game's kill)",
        Length(V3(kick.throwV.x, kick.throwV.y, 0.0f)), kick.throwV.z, Length(kick.spin), kick.pointScale);
    return Armed::Taken;
}

// Deaths waiting for a slot or for a finisher's pair move to let them go (RagdollAlive.h RetryOf).
struct Waiting {
    uintptr_t person = 0;
    int from = -1, to = -1;
    suffering::Step step = suffering::Step::None;
    alive::WaitFor why = alive::WaitFor::Slot;
    bool late = false;  // it waited for a finisher: taken lying
    uint64_t since = 0, clearSince = 0;
};
Waiting g_waiting[8];

void Wait(uintptr_t person, int from, int to, suffering::Step step, alive::WaitFor why, bool late, uint64_t since) {
    Waiting* free = nullptr;
    for (Waiting& w : g_waiting) {
        if (w.person == person) {
            free = &w;
            break;
        }
        if (!w.person && !free) free = &w;
    }
    if (!free) {
        Log("%s: %llX: NOT taken, eight deaths wait already", kSwitchName, static_cast<unsigned long long>(person));
        return;
    }
    free->person = person;
    free->from = from;
    free->to = to;
    free->step = step;
    free->why = why;
    free->late = late;
    free->since = since;
    free->clearSince = 0;
}

void StepWaiting(const Switch& sw, uintptr_t jin, uintptr_t ignore, uint64_t tick) {
    for (Waiting& w : g_waiting) {
        if (!w.person) continue;
        int32_t life = -1;
        if (!ReadValue(w.person + kLifeState, &life) || life != gamemove::kDead) {
            Log("%s: %llX no longer waits for %s: %s", kSwitchName, static_cast<unsigned long long>(w.person),
                alive::WaitName(w.why), life < 0 ? "he is gone" : "he is not dead now");
            w = Waiting{};
            continue;
        }
        bool clear = false;
        if (w.why == alive::WaitFor::Finisher) {
            const uintptr_t finishing = realhit::FinishTarget();
            clear = !(realhit::Finishing() && (finishing == 0 || finishing == w.person));
        } else {
            clear = !AnyLeaving() && Ordinary() < sw.most;
        }
        if (!clear) w.clearSince = 0;
        else if (!w.clearSince) w.clearSince = tick;
        switch (alive::RetryOf(w.why, tick, w.since, w.clearSince)) {
            case alive::Retry::Wait: break;
            case alive::Retry::Drop:
                Log("%s: %llX: NOT taken, waited %.1f s for %s; the game's death plays", kSwitchName,
                    static_cast<unsigned long long>(w.person), static_cast<double>(tick - w.since) / 1000.0,
                    alive::WaitName(w.why));
                w = Waiting{};
                break;
            case alive::Retry::Now: {
                const Waiting was = w;
                w = Waiting{};
                ++g_census.waited;
                const bool late = was.late || was.why == alive::WaitFor::Finisher;
                const Armed r = Arm(was.person, was.from, was.to, was.step, sw, jin, ignore, tick, late);
                if (r == Armed::WaitSlot || r == Armed::WaitFinisher) {
                    Wait(was.person, was.from, was.to, was.step,
                         r == Armed::WaitSlot ? alive::WaitFor::Slot : alive::WaitFor::Finisher, late,
                         r == Armed::WaitSlot && was.why == alive::WaitFor::Slot ? was.since : tick);
                }
                break;
            }
        }
    }
}

// Hands slot `si` to `person` (a corpse's, or with `live` a living man's moment). True if the
// ground came from rays.
bool Take(int si, uintptr_t person, const RigEntry& rig, const Switch& sw, const Blow& blow, const float place[3],
          bool placed, uintptr_t ignore, uintptr_t palette, bool live, Vec3 liveAt, Vec3 liveImpulse) {
    tsv::heapwatch::Event(live ? "ragdoll: taken (live)" : "ragdoll: taken (corpse)");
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
        s.blocks = rig.blocks;
        s.sw = sw;
        s.blow = blow;
        s.live = live;
        s.backAt = 0.0;
        s.leaving = false;
        s.kick = alive::Kick{};
        s.death = Slot::Shaped{};
        s.touched = false;
        s.kicked = false;
        s.kickJ = s.kickAt = Vec3{};
        s.kickBody = -1;
        s.shaped = false;
        for (int b = 0; b < kBodies; ++b) s.touchJ[b] = s.touchAt[b] = Vec3{};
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
        s.jobs = s.steps = s.writes = s.owned = s.leashes = 0;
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

// The owners' pose check (FarOwned) on the game's first pose; false with `s.tree` saying why.
bool OwnersNear(Slot& s, uint32_t count, const char* source) {
    int worst = -1;
    float worstCm = 0.0f;
    const int beyond = FarOwned(s.buf, count, s.owner, s.rig, kOwnReachCm, &worst, &worstCm);
    if (OwnersReach(beyond, count)) return true;
    std::snprintf(s.tree, sizeof(s.tree),
                  "%s: %d joints over %.0f cm from their role's joint (joint %d at %.0f cm): not a body's tree",
                  source, beyond, kOwnReachCm, worst, worstCm);
    return false;
}

// The plausible owners (ReownImplausible), then the count.
void CountOwned(Slot& s, uint32_t count, const uint8_t* rootLevel = nullptr) {
    s.reown = ReownImplausible(s.buf, count, s.rig, rootLevel, s.owner);
    s.owned = 0;
    for (uint32_t j = 0; j < count; ++j) s.owned += s.owner[j] >= 0 ? 1u : 0u;
}

// The rig's tree, in this order: the job's parent table when it has the rig's count (Jin's); the
// rig header's (never found yet); the roles' blocks by Jin's names (BlocksByName: the enemies' on
// 2026-12-11, whose job table had 4 entries). Each must fit the roles and pass the pose check.
// `s.buf` holds the game's model pose (RunJob reads it first).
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
            CountOwned(s, count);
            if (!OwnersNear(s, count, "the rig header's tree")) return false;
            std::snprintf(s.tree, sizeof(s.tree),
                          "the tree read from the rig's header +0x%X (int%d at %llX; the job's table has %u "
                          "entries), %u of %u joints owned by a role",
                          off, width, static_cast<unsigned long long>(found), jobRead ? n : 0u, s.owned, count);
            return true;
        }
        if (TreeFromBlocks(s.blocks, s.rig, count, parents) && Owners(parents, count, s.rig, s.owner)) {
            CountOwned(s, count, s.blocks.rootLevel);
            if (!OwnersNear(s, count, "the blocks by Jin's names")) return false;
            int worst = -1;
            float worstCm = 0.0f;
            FarOwned(s.buf, count, s.owner, s.rig, kOwnReachCm, &worst, &worstCm);
            std::snprintf(s.tree, sizeof(s.tree),
                          "the tree read from the blocks by Jin's names (the job's table has %u entries, not %u), "
                          "%u of %u joints owned by a role (over %.0f cm from it: %d re-owned to the nearest role, "
                          "%d left on the clip; %d root sockets on the clip), the farthest now %.0f cm (joint %d)",
                          jobRead ? n : 0u, count, s.owned, count, kPlausibleCm * s.reown.scale, s.reown.reowned,
                          s.reown.left, s.reown.rootLevel, worstCm, worst);
            return true;
        }
        if (!jobRead) {
            std::snprintf(s.tree, sizeof(s.tree), "the job's parent table not read, none in the rig's header, %s",
                          s.blocks.ok() ? "the blocks do not fit the roles" : BlockWhyName(s.blocks.why));
        } else {
            std::snprintf(s.tree, sizeof(s.tree),
                          "the job's parent table has %u entries, not %u; none in the rig's header; by Jin's names: %s",
                          n, count, s.blocks.ok() ? "the blocks do not fit the roles" : BlockWhyName(s.blocks.why));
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
    CountOwned(s, count);
    if (!OwnersNear(s, count, "the job's tree")) return false;
    std::snprintf(s.tree, sizeof(s.tree), "the tree read (int%d, %u of %u joints owned by a role)", width,
                  s.owned, count);
    return true;
}

void GiveBack(Slot& s, const char* why) {
    s.state = State::Released;
    std::snprintf(s.why, sizeof(s.why), "%s", why);
}

// Chooses how he dies, on the job that starts his ragdoll: `local` his pose, `s.anchor` its place. Any
// doubt: `no` says it, and he dies as before.
void ChooseAct(Slot& s, const Pose& local) {
    Slot::Shaped& a = s.death;
    a.judged = true;
    if (!a.wanted) return;
    if (!s.blow.known) {
        a.no = "the blow's place or motion is not known";
        return;
    }
    if (!Finite(a.striker)) {
        a.no = "the player's place was not read";
        return;
    }
    a.met = killshape::ReadBlow(local, s.blow.at - s.anchor, s.blow.velocity, a.thrust, a.striker - s.anchor);
    if (!a.met.known) {
        a.no = "his pose gives no left and right";
        return;
    }
    a.met.headless = a.headless;
    a.met.legless = a.legless;
    std::lock_guard guard(g_actsLock);
    a.plan = g_acts.Next(a.met, a.heavy, s.sw.act);
    if (!a.plan.on) a.no = "no act suits the blow";
}

// The skeleton to the game: `out` over the clip's `anim`. Null, or why not (nothing is written then).
const char* Put(Slot& s, const Pose& anim, const Pose& out, const float world[16], uint32_t count, uintptr_t joints) {
    float deltas[kRoles][16];
    uint32_t have = 0;
    if (!RoleDeltas(anim, out, world, 0.01f, deltas, &have)) return "the role moves are not finite";
    ApplyDeltas(s.buf, count, s.owner, deltas, have);
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    if (!SaneJoints(s.buf, count, origin, kMostModelCm)) {
        return "the written pose would not be sane (a NaN, or a joint over 6 m from his root)";
    }
    if (!Write(joints, s.buf, static_cast<size_t>(count) * 64)) return "the model pose could not be written";
    ++s.writes;
    s.wrote = true;
    tsv::heapwatch::Event("ragdoll: the pose written (pose job)");
    std::memcpy(s.writtenPelvis, s.ragPelvis, sizeof(s.ragPelvis));
    return nullptr;
}

void NotePelvis(Slot& s, const Pose& anim, const Pose& out) {
    const Vec3 c = anim.bone[kPelvis].p * 100.0f, r = out.bone[kPelvis].p * 100.0f;
    s.clipPelvis[0] = c.x;
    s.clipPelvis[1] = c.y;
    s.clipPelvis[2] = c.z;
    s.ragPelvis[0] = r.x;
    s.ragPelvis[1] = r.y;
    s.ragPelvis[2] = r.z;
}

void NoteSim(Slot& s, double took) {
    ++s.steps;
    s.simSeconds += took;
    if (took > s.simMost) s.simMost = took;
    const uint64_t ns = static_cast<uint64_t>(took * 1e9);
    g_simNs.fetch_add(ns, std::memory_order_relaxed);
    uint64_t most = g_simMostNs.load(std::memory_order_relaxed);
    while (ns > most && !g_simMostNs.compare_exchange_weak(most, ns, std::memory_order_relaxed)) {
    }
}

// A man in pieces (SliceKillGame.h): they move by themselves, and his skeleton goes with them (what hangs on it: his
// weapon, his hat, arrows). Nothing here gives him back: a job that cannot write leaves the clip's skeleton.
void RunPieces(Slot& s, const Pose& anim, const float world[16], uint32_t count, uintptr_t joints, double wall, float scale) {
    slicekill::Man& m = *s.cut;
    if (m.resting && !s.touched && !s.kicked && !s.giveBack.load(std::memory_order_relaxed)) {
        // Settled and asleep: nothing of his moves. His skeleton is written over the clip's as the last job had it, and
        // the pieces' poses are still the last frames'.
        s.time += s.clock.Next(wall, scale, s.sw.stall);
        NotePelvis(s, anim, m.rest);
        Put(s, anim, m.rest, world, count, joints);
        return;
    }
    if (s.touched) {
        for (int b = 0; b < kBodies; ++b) {
            if (Length(s.touchJ[b]) > 0.0f) slicekill::Push(m, b, s.touchAt[b] - s.anchor, s.touchJ[b]);
            s.touchJ[b] = s.touchAt[b] = Vec3{};
        }
        s.touched = false;
    }
    if (s.kicked) {
        if (s.kickBody >= 0 && Length(s.kickJ) > 0.0f) slicekill::Push(m, s.kickBody, s.kickAt - s.anchor, s.kickJ);
        s.kickJ = s.kickAt = Vec3{};
        s.kickBody = -1;
        s.kicked = false;
    }
    const float dt = s.clock.Next(wall, scale, s.sw.stall);
    const double t0 = Seconds();
    slicekill::StepApart(m, dt);
    if (dt > 0.0f) NoteSim(s, Seconds() - t0);
    for (int b = 0; b < kBodies; ++b) {
        alive::Shape& sh = s.shape[b];
        if (!slicekill::Shape(m, b, &sh.a, &sh.b, &sh.radius, &sh.va, &sh.vb, &s.bodyMass[b])) continue;
        sh.a = sh.a + s.anchor;
        sh.b = sh.b + s.anchor;
    }
    s.time += dt;
    s.weight = BlendWeight(s.time, s.sw.blendMs);
    s.asleep = m.body.stats().awake == 0;
    Pose out;
    const bool whole = slicekill::Compose(m, anim, s.weight, &out);
    const char* no = "not asked";
    if (whole && !s.giveBack.load(std::memory_order_relaxed)) {
        NotePelvis(s, anim, out);
        no = Put(s, anim, out, world, count, joints);
    }
    slicekill::Show(m, no ? anim : out);  // which skeleton this frame's draws have
    m.resting = !no && s.asleep && s.weight >= 1.0f && m.settled.load(std::memory_order_acquire);
    if (m.resting) m.rest = out;
}

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Armed && s.state != State::Running) return;
    ++s.jobs;
    // A man in pieces is never given back for one job's bad read: his pieces stay as the last job left them.
    const auto giveBack = [&s](const char* why) {
        if (!s.cut || !s.cut->apart) GiveBack(s, why);
    };
    uint64_t countField = 0;
    float world[16];
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, world, sizeof(world))) {
        giveBack("the job could not be read");
        return;
    }
    const uint32_t count = static_cast<uint32_t>(countField);
    if (count != s.rig.joints || count > kMostRigJoints) {
        giveBack("the job's joint count is not the rig's");
        return;
    }
    if (!Read(joints, s.buf, static_cast<size_t>(count) * 64)) {
        giveBack("the model pose could not be read");
        return;
    }
    Pose anim;
    if (!ReadPose(s.buf, count, world, s.rig, 0.01f, &anim)) {
        giveBack("the clip's pose is not readable (a bad matrix or a role)");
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
    if (s.cut && s.state == State::Running && slicekill::GoApart(*s.cut, localGround())) {
        RunPieces(s, anim, world, count, joints, wall, scale);
        return;
    }
    if (s.state == State::Armed) {
        if (!s.havePrev) {
            s.prev = local;
            s.havePrev = true;
            s.prevWall = wall;
            s.clock.Next(wall, scale, s.sw.stall);
            return;
        }
        const float dt = s.clock.Next(wall, scale, s.sw.stall);
        if (!s.live && !s.death.judged) ChooseAct(s, local);
        const killshape::Plan& plan = s.death.plan;
        const Config cfg = s.live ? liveragdoll::ConfigFor(ConfigOf(s.sw), s.liveSet)
                                  : killshape::ConfigFor(ConfigOf(s.sw), plan);
        const bool ok = s.rd.Init(local, dt > 0.0f ? &s.prev : nullptr, dt, cfg, localGround());
        if (!ok) {
            GiveBack(s, "Init refused the pose");
            return;
        }
        if (s.live) {
            s.rd.ApplyImpulse(s.liveAt - s.anchor, s.liveImpulse, -1, 0.2f);
        } else {
            // His act (KillShape.h) takes its share of what follows; none: all of it, as before.
            const bool acts = plan.on && s.death.player.Begin(plan, local, s.rd);
            const killshape::ActDef& act = killshape::Def(plan.act);
            const float pushed = acts ? act.pushed : 1.0f, thrown = acts ? act.thrown : 1.0f;
            const float spun = acts ? act.spun : 1.0f;
            // The dramatic death (RagdollAlive.h DeathKick): the blow's push at the point times
            // `impulse`, the throw (made in Arm), and the whole body's turn at his hips.
            if (s.blow.known) {
                s.rd.ApplyHit(s.blow.at - s.anchor, s.blow.velocity, s.blow.power,
                              alive::DramaTuning(s.kick.pointScale * pushed));
            }
            // The throw: every body by its mass (spread 1), so the whole man goes (ThrowOf).
            if (Length(s.blow.throwV) > 0.0f) {
                s.rd.ApplyImpulse(local.bone[kPelvis].p, s.blow.throwV * (thrown * s.rd.config().mass), -1, 1.0f);
            }
            if (Length(s.kick.spin) > 0.0f) {
                s.rd.ApplySpin(s.kick.spin * spun, local.bone[kPelvis].p);  // he turns at the hips
            }
            if (acts) killshape::Calm(&s.rd);  // no part of him flies off from the rest
        }
        s.state = State::Running;
    } else {
        if (s.groundNew) {
            s.rd.SetGround(localGround());
            s.groundNew = false;
        }
        // The camera's touches since the last job (RagdollAlive.h): each wakes him.
        if (s.touched) {
            for (int b = 0; b < kBodies; ++b) {
                if (Length(s.touchJ[b]) > 0.0f) s.rd.ApplyImpulse(s.touchAt[b] - s.anchor, s.touchJ[b], b, 0.0f);
                s.touchJ[b] = s.touchAt[b] = Vec3{};
            }
            s.touched = false;
        }
        // A hit on him (CorpseHit.h): the slash's push at its body, `kickSpread` to the whole man.
        if (s.kicked) {
            if (Length(s.kickJ) > 0.0f) s.rd.ApplyImpulse(s.kickAt - s.anchor, s.kickJ, s.kickBody, s.kickSpread);
            s.kickJ = s.kickAt = Vec3{};
            s.kickBody = -1;
            s.kicked = false;
        }
        const float dt = s.clock.Next(wall, scale, s.sw.stall);
        Pose asked;
        if (!s.live && s.death.player.on()) {
            if (!s.rd.asleep() && s.death.player.Targets(s.rd, s.rd.Time(), &asked)) s.rd.SetTargets(asked);
        } else if (s.live || s.rd.Time() < s.rd.config().limp) {
            s.rd.SetTargets(local);
        }
        const double t0 = Seconds();
        const bool ok = s.rd.Step(dt);
        const double took = Seconds() - t0;
        if (!ok) {
            GiveBack(s, "the solver failed (a NaN): undone");
            return;
        }
        // The leash: a body over kLeashM from the clip's pelvis is calmed, not given back.
        if (!s.live && s.rd.Leash(local.bone[kPelvis].p, kLeashM, kLeashKeep)) ++s.leashes;
        if (dt > 0.0f) NoteSim(s, took);
    }
    Pose rag, out;
    s.rd.GetPose(&rag);
    ShiftPose(&rag, s.anchor);
    // The capsules for the camera's touches (world m, m/s): a corpse's, not a living man's moment.
    if (!s.live && s.rd.ready()) {
        for (int b = 0; b < kBodies; ++b) {
            const Ragdoll::Body& body = s.rd.body(b);
            Vec3 a, z;
            s.rd.Capsule(b, &a, &z);
            alive::Shape& sh = s.shape[b];
            sh.va = body.v + Cross(body.w, a - body.x);
            sh.vb = body.v + Cross(body.w, z - body.x);
            sh.a = a + s.anchor;
            sh.b = z + s.anchor;
            sh.radius = body.radius;
            s.bodyMass[b] = body.mass;
        }
        s.shaped = true;
    }
    s.time = s.rd.Time();
    s.weight = s.live ? liveragdoll::Weight(s.liveSet, s.time) : BlendWeight(s.time, s.sw.blendMs);
    if (s.live && liveragdoll::Over(s.liveSet, s.time)) {
        GiveBack(s, "the live ragdoll is over: his own clip again (it was back at weight 0)");
        return;
    }
    if (s.backAt > 0.0) {
        const float back = suffering::BackWeight(wall - s.backAt);
        if (!(back > 0.0f)) {
            GiveBack(s, s.leaving ? "handed back to the game for a new death (eased, it was back at weight 0)"
                                  : "he is downed, not dead: the game has his body again (it was back at weight 0)");
            return;
        }
        s.weight *= back;
    }
    s.asleep = s.rd.asleep();
    BlendPose(anim, rag, s.weight, &out);
    NotePelvis(s, anim, out);
    if (s.sw.mode != Mode::On || !s.treeOk || s.giveBack.load(std::memory_order_relaxed)) return;
    if (const char* no = Put(s, anim, out, world, count, joints)) {
        GiveBack(s, no);
        return;
    }
    // slice.txt `kill`: his solids go where the ragdoll has him until his first cut is on the screen.
    if (s.cut && s.rd.ready()) {
        if (!s.cut->begun) slicekill::Begin(*s.cut, s.rd, s.anchor, s.sw.gravity);
        else slicekill::Carry(*s.cut, s.rd);
        slicekill::ShowTogether(*s.cut, out);
    }
}

// --- The camera's per-slot work --------------------------------------------------------------------

void Follow(int i, const Switch& sw, uintptr_t jin, uintptr_t ignore, double now) {
    Slot& s = g_slots[i];
    Track& t = g_tracks[i];
    if (!s.output.load(std::memory_order_acquire) || !t.on) return;
    // Snapshot.
    char why[160] = "", tree[320] = "";
    bool released = false, wrote = false, asleep = false, sayTree = false;
    uintptr_t person = 0, output = 0;
    float rag[3], clip[3], written[3];
    uint32_t jobs = 0, steps = 0, writes = 0, pelvisJoint = 0;
    float time = 0.0f, weight = 0.0f;
    double simAvg = 0.0;
    bool live = false, sayAct = false;
    killshape::Met met;
    killshape::Plan plan;
    const char *actNo = nullptr, *actVia = "";
    bool actHeavy = false;
    {
        std::lock_guard guard(s.lock);
        live = s.live;
        if (Slot::Shaped& a = s.death; a.wanted && a.judged && !a.said) {
            a.said = sayAct = true;
            met = a.met;
            plan = a.plan;
            actNo = a.no;
            actVia = a.via;
            actHeavy = a.heavy;
        }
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
    if (sayAct && plan.on) {
        const killshape::ActDef& act = killshape::Def(plan.act);
        Log("%s: %llX dies: %s (%s: %s, %s, driven to %s, from %s%s%s%s; tempo x%.2f, depth x%.2f, %s; %d act(s) "
            "suit it%s); of the blow's throw x%.2f, spin x%.2f, push x%.2f",
            kSwitchName, static_cast<unsigned long long>(person), act.name, actVia, killshape::ZoneName(met.zone),
            killshape::StrokeName(met.stroke), met.side > 0 ? "his left" : "his right",
            met.behind ? "behind" : "the front", actHeavy ? "; a brute" : "", met.headless ? "; the head off" : "",
            met.legless ? "; a leg off" : "", plan.tempo, plan.depth, plan.otherHand ? "hands swapped" : "hands as made",
            plan.suited, plan.forced ? ", FORCED by ragdoll.txt `act`" : "", act.thrown, act.spun, act.pushed);
    } else if (sayAct) {
        Log("%s: %llX dies as before, no act (%s): %s", kSwitchName, static_cast<unsigned long long>(person), actVia,
            actNo ? actNo : "his ragdoll began before the blow was handed to it");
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
    // Downed, not dead (Suffering.h): his pose goes back to the game at once, eased, so his body is
    // where he moans and the game's End Suffering reaches him.
    if (life == gamemove::kDowned && !InPieces(s)) {
        EndCut(i, "he is downed, not dead");
        bool began = false;
        {
            std::lock_guard guard(s.lock);
            if (!(s.backAt > 0.0)) {
                s.backAt = now;
                began = true;
            }
        }
        const float apart = Apart(rag, clip);
        if (began) {
            Log("%s: %llX is downed, not dead, with his body held%s: GIVEN BACK to the game over %.1f s "
                "(his drawn pelvis %.0f cm from the game's)",
                suffering::kName, static_cast<unsigned long long>(person), live ? " by a live ragdoll" : "",
                static_cast<double>(suffering::kBackSeconds), apart);
        }
        if (t.net.Check(true, apart, now)) {
            s.giveBack.store(true, std::memory_order_relaxed);
            Log("%s: %llX is downed and still drawn %.0f cm from where the game has him after %.0f s: PUT "
                "BACK at once (the safety net)",
                suffering::kName, static_cast<unsigned long long>(person), apart, suffering::kApartSeconds);
            Release(i, "the safety net: a downed man away from his place");
        }
        return;
    }
    if (live && life > gamemove::kDowned) {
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
            if (!ok && !InPieces(s)) {
                s.giveBack.store(true, std::memory_order_relaxed);
                Release(i, "the write did not stick (something after the hook undoes it)");
                return;
            }
        }
    }
    // Asleep and far: the slot goes back (ReleaseFar; no one sees the pop at 20 m).
    if (asleep && !InPieces(s) && ReleaseFar(ViewOf(i, jin))) {
        s.giveBack.store(true, std::memory_order_relaxed);
        Release(i, "asleep and over 20 m from Jin");
        return;
    }
    // The ground under him again, once he moved 60 cm from the last grid (not asleep).
    if (!asleep && !InPieces(s) && now - t.lastGround >= 0.25 && Apart(rag, t.groundAt) > 60.0f && std::isfinite(rag[0])) {
        t.lastGround = now;
        Ground g;
        if (CastGround(rag[0], rag[1], rag[2], ignore, &g)) {
            std::lock_guard guard(s.lock);
            s.ground = g;
            s.groundNew = true;
            std::memcpy(t.groundAt, rag, sizeof(rag));
        }
    }
    if (!sw.quiet && now - t.lastLog >= 1.0 && !(asleep && InPieces(s))) {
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

// One man's change of life state, its line (Suffering.h: one for each), and his death to the ragdoll.
void OnLife(Watched& w, int32_t life, const Switch& sw, uintptr_t jin, uintptr_t ignore, uint64_t tick) {
    const suffering::Step step = suffering::StepOf(w.life, life);
    const auto who = static_cast<unsigned long long>(w.person);
    float place[3] = {}, jinPlace[3] = {};
    const float apart = jin && Read(w.person + kPlace, place, sizeof(place)) &&
                                Read(jin + kPlace, jinPlace, sizeof(jinPlace))
                            ? Apart(place, jinPlace)
                            : NAN;
    const char* asked = suffering::Asked(w.person);
    switch (step) {
        case suffering::Step::Downed:
            w.downedAt = tick;
            Log("%s: %llX is DOWNED, not dead (life %d to %d), %.0f cm from Jin%s%s: the ragdoll is REFUSED, "
                "his body stays the game's; a swing into him ends it",
                suffering::kName, who, w.life, life, apart,
                asked ? ", ALTHOUGH a true death was asked for " : "", asked ? asked : "");
            break;
        case suffering::Step::Ended: {
            const bool move = realhit::Finishing() && realhit::FinishTarget() == w.person;
            Log("%s: %llX's suffering ENDED after %.1f s by %s: truly dead (life %d to %d), %.0f cm from Jin",
                suffering::kName, who, w.downedAt ? static_cast<double>(tick - w.downedAt) / 1000.0 : 0.0,
                asked ? asked : move ? "the game's End Suffering" : "the game (no blow of the mod's)", w.life, life,
                apart);
            break;
        }
        case suffering::Step::Died:
            Log("%s: %llX is truly dead (life %d to %d), never downed%s%s", suffering::kName, who, w.life, life,
                asked ? ": asked for " : "", asked ? asked : "");
            break;
        case suffering::Step::Up:
            Log("%s: %llX is no longer downed (life %d to %d) after %.1f s: up again, or another man now",
                suffering::kName, who, w.life, life,
                w.downedAt ? static_cast<double>(tick - w.downedAt) / 1000.0 : 0.0);
            w.downedAt = 0;
            break;
        case suffering::Step::None:
            break;
    }
    if (suffering::MayTake(step)) {
        const Armed r = Arm(w.person, w.life, life, step, sw, jin, ignore, tick, false);
        if (r == Armed::WaitSlot || r == Armed::WaitFinisher) {
            Wait(w.person, w.life, life, step, r == Armed::WaitSlot ? alive::WaitFor::Slot : alive::WaitFor::Finisher,
                 false, tick);
        }
    }
    w.life = life;
}

// --- The corpse that stays a ragdoll: touches, cuts and the census (RagdollAlive.h) ---------------

// The player's sources: 0 the katana's blade, 1 the tanto's, 2-3 the hands (the forearm's lower
// half to 8 cm past the hand), 4-5 the feet (the shin's lower half to the ankle). World m.
constexpr int kSources = 6;
constexpr float kBladeRadius = 0.02f, kHandRadius = 0.05f, kFootRadius = 0.07f;
constexpr float kSnapSpeed = 20.0f;  // m/s: faster between two images is a snap (a teleport), no push
constexpr float kCorpseReach = 1.3f;  // m from a corpse's middle: farther touches nothing of his
struct Source {
    bool ok = false;
    alive::By kind = alive::By::Blade;
    alive::Shape shape;
    alive::Shape back;  // half an image back (a fast blade between two images)
    bool tanto = false;
};
// This image's hands (world m), for the hand a blade's hit pulses (CorpseHit.h BladeHand).
Vec3 g_handAt[2];
bool g_handOk[2] = {};
struct SourcePrev {
    Vec3 a, b;
    bool ok = false;
};
SourcePrev g_srcPrev[kSources];
double g_srcPrevAt = 0.0;

bool JinJoint(uintptr_t palette, int joint, Vec3* out) {
    float p[3];
    if (joint < 0 || !Read(palette + kPaletteFirst + static_cast<uintptr_t>(joint) * 0x40 + 0x30, p, sizeof(p))) {
        return false;
    }
    *out = V3(p[0], p[1], p[2]) * 0.01f;
    return Finite(*out);
}

// This image's sources with their velocities from the image before. True if any is known.
bool Sources(uintptr_t jin, double now, Source out[kSources]) {
    Vec3 a[kSources], b[kSources];
    bool ok[kSources] = {};
    float f[3], l[3];
    g_handOk[0] = g_handOk[1] = false;
    if (realhit::HeldBladeEnds(false, f, l)) {
        a[0] = V3(f[0], f[1], f[2]) * 0.01f;
        b[0] = V3(l[0], l[1], l[2]) * 0.01f;
        ok[0] = Finite(a[0]) && Finite(b[0]);
    }
    if (realhit::HeldBladeEnds(true, f, l)) {
        a[1] = V3(f[0], f[1], f[2]) * 0.01f;
        b[1] = V3(l[0], l[1], l[2]) * 0.01f;
        ok[1] = Finite(a[1]) && Finite(b[1]);
    }
    uintptr_t palette = 0;
    if (jin && jin == g_hashJin && g_roleHashKnown && ReadValue(jin + kPalette, &palette) && palette >= 0x10000) {
        for (int side = 0; side < 2; ++side) {
            Vec3 fore, hand, knee, foot;
            const int i = 2 + side, k = 4 + side;
            if (JinJoint(palette, kJinRig.role[side ? kForearmR : kForearmL], &fore) &&
                JinJoint(palette, kJinRig.role[side ? kHandR : kHandL], &hand)) {
                a[i] = alive::Lerp(fore, hand, 0.5f);
                b[i] = hand + Unit(hand - fore, V3(0.0f, 0.0f, -1.0f)) * 0.08f;
                ok[i] = true;
                g_handAt[side] = hand;
                g_handOk[side] = true;
            }
            if (JinJoint(palette, kJinRig.role[side ? kShinR : kShinL], &knee) &&
                JinJoint(palette, kJinRig.role[side ? kFootR : kFootL], &foot)) {
                a[k] = alive::Lerp(knee, foot, 0.5f);
                b[k] = foot;
                ok[k] = true;
            }
        }
    }
    const double dt = now - g_srcPrevAt;
    const bool fresh = dt > 1e-4 && dt <= 0.1;
    bool any = false;
    for (int i = 0; i < kSources; ++i) {
        Source& s = out[i];
        s = Source{};
        s.kind = i < 2 ? alive::By::Blade : i < 4 ? alive::By::Hand : alive::By::Foot;
        s.tanto = i == 1;
        s.ok = ok[i];
        if (!ok[i]) {
            g_srcPrev[i].ok = false;
            continue;
        }
        any = true;
        s.shape.a = a[i];
        s.shape.b = b[i];
        s.shape.radius = i < 2 ? kBladeRadius : i < 4 ? kHandRadius : kFootRadius;
        if (fresh && g_srcPrev[i].ok) {
            const float inv = static_cast<float>(1.0 / dt);
            s.shape.va = (a[i] - g_srcPrev[i].a) * inv;
            s.shape.vb = (b[i] - g_srcPrev[i].b) * inv;
            if (!(Length(s.shape.va) < kSnapSpeed) || !(Length(s.shape.vb) < kSnapSpeed)) s.shape.va = s.shape.vb = Vec3{};
        }
        s.back = s.shape;
        const float half = fresh ? static_cast<float>(dt) * 0.5f : 0.0f;
        s.back.a = s.shape.a - s.shape.va * half;
        s.back.b = s.shape.b - s.shape.vb * half;
        g_srcPrev[i].a = a[i];
        g_srcPrev[i].b = b[i];
        g_srcPrev[i].ok = true;
    }
    g_srcPrevAt = now;
    return any;
}

// A blade entered a corpse's neck or arm (RagdollAlive.h CutsCorpse): a cut for the dismemberment,
// which decides it as any cut (its power, the angle across, the rows, the Blood option, the parts
// already off him) and logs why not.
// The blade's contact with a corpse's body as a hit (dismember.txt's and gash.txt's Blow): `via` says
// what it is for the log; `swung` gets the swing's speed and height (DamagePower.h).
dismember::Blow CorpseBlow(uintptr_t person, uintptr_t jin, const alive::Contact& c, const alive::Shape& body,
                           const Source& blade, const char* via, damagepower::Swing* swungOut) {
    dismember::Blow b;
    b.target = person;
    b.jin = jin;
    b.via = via;
    const Vec3 carry = alive::Lerp(body.va, body.vb, c.along);
    const auto cm = [](Vec3 v, float out[3]) {
        out[0] = v.x * 100.0f;
        out[1] = v.y * 100.0f;
        out[2] = v.z * 100.0f;
    };
    cm(c.at, b.at);
    cm(c.rel, b.move);
    cm(blade.shape.b - blade.shape.a, b.blade);
    cm(blade.shape.a, b.hilt);
    cm(body.b - body.a, b.axis);
    cm(carry, b.carry);
    b.weapon = realhit::JinWeapon();
    b.bladeId = blade.tanto ? 1 : 0;
    float feet[3];
    b.height = Read(person + kPlace, feet, sizeof(feet)) ? b.at[2] - feet[2] : NAN;
    damagepower::Swing swung;
    swung.speed = Length(c.rel) * 100.0f;
    swung.height = std::isfinite(b.height) ? b.height : 0.0f;
    b.power = damagepower::Power(damagepower::Current(), swung);
    b.killed = true;
    b.corpse = true;
    int32_t archetype = -1;
    b.archetype = ReadValue(person + animal::kArchetype, &archetype) ? animal::Name(archetype) : "unknown";
    b.boss = realhit::IsBoss(person);
    if (swungOut) *swungOut = swung;
    return b;
}

void CutCorpse(uintptr_t person, uintptr_t jin, alive::CutAt at, const alive::Contact& c, const alive::Shape& body,
               const Source& blade) {
    damagepower::Swing swung;
    dismember::Blow b = CorpseBlow(person, jin, c, body, blade, "a cut on a corpse (the ragdoll)", &swung);
    const Vec3 carry = alive::Lerp(body.va, body.vb, c.along);
    b.part = at == alive::CutAt::Neck ? dismember::Part::Head : dismember::Part::Arm;
    b.side = at == alive::CutAt::ArmL ? dismember::Side::Left
             : at == alive::CutAt::ArmR ? dismember::Side::Right
                                        : dismember::Side::Any;
    ++g_census.cuts;
    Log("%s: %llX: the %s's blade entered the corpse's %s at %.0f cm/s (power %.2f, the body moving %.0f cm/s): "
        "a cut for the dismemberment",
        kSwitchName, static_cast<unsigned long long>(person), blade.tanto ? "tanto" : "katana", alive::CutName(at),
        static_cast<double>(swung.speed), b.power, Length(carry) * 100.0f);
    dismember::NoteHit(b);
}

// --- A hit on a corpse (corpse_hits.txt, CorpseHit.h) ------------------------------------------------

// corpse_hits.txt as the camera update uses it: copied when the control thread changed it.
std::atomic<uint32_t> g_hitsVersion{0};
uint32_t g_hitsSeen = ~0u;
corpsehit::Settings g_hitsCam;
const corpsehit::Settings& HitsNow() {
    const uint32_t v = g_hitsVersion.load(std::memory_order_acquire);
    if (v != g_hitsSeen) {
        std::lock_guard guard(g_lock);
        g_hitsCam = g_hitsSet;
        g_hitsSeen = v;
    }
    return g_hitsCam;
}

// RealHit's rays that met a dead man (NoteDeadHit), for the next camera update.
struct DeadHit {
    uintptr_t person = 0;
    Vec3 at;        // world m
    Vec3 velocity;  // m/s; `known` false: the blade's own (its track here)
    bool known = false;
    alive::By kind = alive::By::Blade;
    char what[32] = "";
    uint64_t tick = 0;
};
constexpr int kMostDeadHits = 8;
constexpr uint64_t kDeadHitMs = 300;
DeadHit g_deadHits[kMostDeadHits];
std::mutex g_deadHitLock;

// A dead man who is not a ragdoll (no slot: the game's own body) still takes a hit's sound, pulse
// and blood: the last hit of each of a few, for corpse_hits.txt's gap.
struct Recent {
    uintptr_t person = 0;
    double at = -1e9;
};
Recent g_recent[8];
double* RecentOf(uintptr_t person) {
    Recent* oldest = &g_recent[0];
    for (Recent& r : g_recent) {
        if (r.person == person) return &r.at;
        if (r.at < oldest->at) oldest = &r;
    }
    *oldest = Recent{person, -1e9};
    return &oldest->at;
}

// One hit found this image, done after the touches (its sound, push, pulse, blood and line).
struct HitDone {
    int slot = -1;  // the corpse's ragdoll slot, or -1 (the game's own body: no push)
    uintptr_t person = 0;
    int body = -1;
    alive::Contact contact;
    alive::Shape shape;  // the body's capsule (or a point at the contact)
    corpsehit::Hit hit;
    alive::By kind = alive::By::Blade;
    int source = -1;   // the player's source (Sources), or -1
    bool ray = false;  // from RealHit's ray (NoteDeadHit), not the ragdoll's own touch
    char what[32] = "";
};
double g_lastHitSound = -1e9, g_lastHitLog = -1e9;
uint32_t g_hitsUnsaid = 0;

const char* HitWhat(const HitDone& d, const Source* src) {
    if (d.ray && d.what[0]) return std::strncmp(d.what, "a ", 2) == 0 ? d.what + 2 : d.what;  // "a fist": "fist"
    if (d.kind == alive::By::Blade) return d.source >= 0 && src[d.source].tanto ? "tanto" : "katana";
    if (d.kind == alive::By::Hand) return d.source == 2 ? "left fist" : "right fist";
    return d.source == 4 ? "left foot" : "right foot";
}

// The hit's sound, pulse, blood and line. The push is given by the caller (into the slot).
void DoHit(const corpsehit::Settings& hs, const HitDone& d, const Source* src, uintptr_t jin, double now,
           Vec3 kick) {
    if (d.kind == alive::By::Blade) {
        ++g_census.slashes;
        if (d.hit.tier == corpsehit::Tier::Firm) ++g_census.firm;
    } else {
        ++g_census.strikes;
    }
    // The sound: the game's own cues at the contact (CorpseHit.h CuesOf), one hit's across all corpses
    // each kSoundGapS.
    char heard[160] = "no sound";
    const corpsehit::Cues cues = corpsehit::CuesOf(hs, d.kind, d.hit);
    if (cues.count > 0 && jin && now - g_lastHitSound >= corpsehit::kSoundGapS) {
        g_lastHitSound = now;
        const float at[3] = {d.contact.at.x * 100.0f, d.contact.at.y * 100.0f, d.contact.at.z * 100.0f};
        int len = 0;
        for (int k = 0; k < cues.count; ++k) {
            const int made = chihomura::SoundPlayOnce(jin, cues.id[k], at);
            if (made == 1) ++g_census.sounds;
            else ++g_census.silent;
            len += std::snprintf(heard + len, sizeof(heard) - static_cast<size_t>(len), "%sthe game's %s %s",
                                 k ? " and " : "", cues.name[k],
                                 made == 1 ? "played" : made < 0 ? "NOT played (no audio code)" : "NOT played");
            if (len < 0 || len >= static_cast<int>(sizeof(heard))) break;
        }
    } else if (cues.count > 0) {
        std::snprintf(heard, sizeof(heard), "%s", jin ? "no sound (another hit's just played)" : "no sound (no Jin)");
    }
    // The pulse: the hand nearest the blade's hilt (or the fist's own hand; a foot none).
    int hand = -1;
    if (d.kind == alive::By::Blade) {
        Vec3 hilt = d.contact.at;
        if (d.source >= 0 && src[d.source].ok) hilt = src[d.source].shape.a;
        hand = corpsehit::BladeHand(hilt, g_handOk[0], g_handAt[0], g_handOk[1], g_handAt[1]);
    } else if (d.kind == alive::By::Hand) {
        hand = d.source == 2 ? 0 : d.source == 3 ? 1
             : corpsehit::BladeHand(d.contact.at, g_handOk[0], g_handAt[0], g_handOk[1], g_handAt[1]);
    }
    const float pulse = corpsehit::PulseOf(hs, d.kind, d.hit);
    if (hand >= 0 && pulse > 0.0f) xr::PunchPulse(hand, pulse);
    // The blood: a slash's, through gash.txt's own path (as a real hit's: blood.txt and the game's
    // Blood option decide, the blade gets its blood too).
    int spots = -1;
    if (hs.blood && d.kind == alive::By::Blade) {
        Source blade;
        if (d.source >= 0 && src[d.source].ok) {
            blade = src[d.source];
        } else {
            blade.shape.a = blade.shape.b = d.contact.at;
        }
        dismember::Blow b = CorpseBlow(d.person, jin, d.contact, d.shape, blade, "a slash on a corpse", nullptr);
        spots = gash::NoteHit(b);
        if (spots > 0) ++g_census.bled;
    }
    // The line: at most one each 0.3 s (the rest counted, and in the census).
    if (now - g_lastHitLog >= 0.3) {
        g_lastHitLog = now;
        Log("%s: %llX: corpse hit: the %s %s his %s at %.0f cm/s (%s%s): %s; push %.1f N s%s; pulse %.2f in the %s "
            "hand; blood %s",
            kSwitchName, static_cast<unsigned long long>(d.person), HitWhat(d, src),
            d.kind == alive::By::Blade ? "slashed" : "struck", d.body >= 0 ? kBodyDefs[d.body].name : "body",
            d.hit.speed * 100.0f, corpsehit::TierName(d.hit.tier), d.ray ? ", RealHit's ray (he has no health)" : "",
            heard, Length(kick), d.slot < 0 ? " (not pushed: no ragdoll body of his near the point)" : "", pulse,
            hand == 0 ? "left" : hand == 1 ? "right" : "no", spots < 0 ? "not asked" : spots > 0 ? "given" : "none");
        if (g_hitsUnsaid) {
            Log("%s: corpse hits: %u more since the last line (in the census)", kSwitchName, g_hitsUnsaid);
            g_hitsUnsaid = 0;
        }
    } else {
        ++g_hitsUnsaid;
    }
}

// The camera update: the player's blade, hands and feet, and the corpses against each other. The
// impulses go to each corpse's next pose job. At most kMostLive corpses, 6 sources, 12 bodies each.
void Touch(const Switch& sw, uintptr_t jin, double now) {
    const double t0 = Seconds();
    Source src[kSources];
    const bool sources = Sources(jin, now, src);
    const corpsehit::Settings& hs = HitsNow();
    HitDone done[kMostLive + kMostDeadHits];
    int doneCount = 0;
    struct Corpse {
        bool on = false, asleep = false;
        bool opened = false;  // slice.txt `kill` has him: a blade cuts him there, not at the neck and arms only
        uintptr_t person = 0;
        alive::Shape shape[kBodies];
        float mass[kBodies] = {};
        Vec3 centre;
        alive::Ball ball;
    };
    Corpse cs[kMostLive];
    int count = 0;
    slicekill::Toucher touch[kSources];  // for the small pieces of one who was sliced
    for (int k = 0; k < kSources; ++k) touch[k] = {src[k].ok, src[k].kind, src[k].shape, src[k].back};
    for (int i = 0; i < kMostLive; ++i) {
        Slot& s = g_slots[i];
        if (!s.output.load(std::memory_order_acquire)) continue;
        std::lock_guard guard(s.lock);
        if (s.live || s.leaving || !s.shaped || s.state != State::Running || s.sw.mode != Mode::On || !s.treeOk) continue;
        Corpse& c = cs[i];
        c.on = true;
        c.asleep = s.asleep;
        c.opened = s.cut != nullptr;
        if (const int pushed = s.cut && sources ? slicekill::Nudge(*s.cut, touch, kSources, sw.push) : 0) {
            s.touched = true;  // his next job moves them
            g_census.touches += pushed;
        }
        c.person = s.person;
        std::memcpy(c.shape, s.shape, sizeof(c.shape));
        std::memcpy(c.mass, s.bodyMass, sizeof(c.mass));
        c.centre = alive::Lerp(s.shape[kBAbdomen].a, s.shape[kBAbdomen].b, 0.5f);
        c.ball = alive::BallOf(c.shape, kBodies);
        ++count;
    }
    DeadHit rays[kMostDeadHits];
    {
        std::lock_guard guard(g_deadHitLock);
        for (int i = 0; i < kMostDeadHits; ++i) {
            rays[i] = g_deadHits[i];
            g_deadHits[i] = DeadHit{};
        }
    }
    const uint64_t tickNow = GetTickCount64();
    bool anyRay = false;
    for (const DeadHit& r : rays) anyRay = anyRay || (r.person && tickNow - r.tick <= kDeadHitMs);
    if ((count == 0 && !(hs.on && anyRay)) || !(sw.push > 0.0f || sw.corpseCut > 0.0f || hs.on)) {
        for (Track& t : g_tracks) std::memset(t.inside, 0, sizeof(t.inside));
        return;
    }
    Vec3 addJ[kMostLive][kBodies], addAt[kMostLive][kBodies];
    bool add[kMostLive] = {};
    const auto give = [&](int i, int b, Vec3 j, Vec3 at) {
        addJ[i][b] += j;
        addAt[i][b] = at;
        add[i] = true;
    };
    for (int i = 0; i < kMostLive && sources; ++i) {
        if (!cs[i].on) continue;
        Corpse& c = cs[i];
        Track& t = g_tracks[i];
        for (int k = 0; k < kSources; ++k) {
            const Source& so = src[k];
            uint16_t in = 0;
            float sa = 0.0f, sb = 0.0f;
            if (so.ok) ClosestSegments(so.shape.a, so.shape.b, c.centre, c.centre, &sa, &sb);
            if (!so.ok || Length(alive::Lerp(so.shape.a, so.shape.b, sa) - c.centre) > kCorpseReach) {
                t.inside[k] = 0;
                continue;
            }
            for (int b = 0; b < kBodies; ++b) {
                alive::Contact ct = alive::Meet(so.shape, c.shape[b]);
                if (!ct.met && so.kind == alive::By::Blade) ct = alive::Meet(so.back, c.shape[b]);
                if (!ct.met) continue;
                in = static_cast<uint16_t>(in | (1u << b));
                const bool wasIn = (t.inside[k] >> b) & 1u;
                if (!c.opened && alive::CutsCorpse(so.kind, ct, wasIn, sw.corpseCut, b) && now - t.lastCut >= alive::kCutGapS) {
                    t.lastCut = now;
                    CutCorpse(c.person, jin, alive::CutAtBody(b), ct, c.shape[b], so);
                }
                // corpse_hits.txt (CorpseHit.h): a slash or a strike entering him, heard and felt.
                if (hs.on && doneCount < kMostLive + kMostDeadHits) {
                    const corpsehit::Hit h = corpsehit::Judge(hs, so.kind, ct, wasIn, now - t.lastHit);
                    if (h.hit) {
                        t.lastHit = now;
                        HitDone& d = done[doneCount++];
                        d.slot = i;
                        d.person = c.person;
                        d.body = b;
                        d.contact = ct;
                        d.shape = c.shape[b];
                        d.hit = h;
                        d.kind = so.kind;
                        d.source = k;
                    }
                }
                const Vec3 j = alive::PushOf(so.kind, ct, c.mass[b], sw.push);
                if (!alive::Takes(c.asleep, j, c.mass[b])) continue;
                give(i, b, j, ct.at);
                ++g_census.touches;
                if (c.asleep) {
                    ++g_census.woken;
                    if (now - t.lastWakeSaid >= 1.0) {
                        t.lastWakeSaid = now;
                        Log("%s: %llX: the corpse WAKES to the player's %s (%.1f N s on his %s, %.1f m/s)", kSwitchName,
                            static_cast<unsigned long long>(c.person), alive::ByName(so.kind), Length(j),
                            kBodyDefs[b].name, Length(ct.rel));
                    }
                    c.asleep = false;  // one wake for this image
                }
            }
            t.inside[k] = in;
        }
    }
    // Corpses against each other: a body falling on another, one rolled into the next.
    for (int i = 0; i < kMostLive && sw.push > 0.0f; ++i) {
        if (!cs[i].on) continue;
        for (int k = i + 1; k < kMostLive; ++k) {
            if (!cs[k].on || (cs[i].asleep && cs[k].asleep) || Length(cs[i].centre - cs[k].centre) > 2.0f * kCorpseReach) {
                continue;
            }
            for (int bi = 0; bi < kBodies; ++bi) {
                if (!alive::MayMeet(cs[i].shape[bi], cs[k].ball)) continue;
                for (int bk = 0; bk < kBodies; ++bk) {
                    const alive::Contact ct = alive::Meet(cs[i].shape[bi], cs[k].shape[bk]);
                    if (!ct.met) continue;
                    const Vec3 j = alive::BodyPush(ct, cs[i].mass[bi], cs[k].mass[bk], sw.push);
                    if (!(Length(j) > 0.0f)) continue;
                    bool took = false;
                    if (alive::Takes(cs[k].asleep, j, cs[k].mass[bk])) {
                        give(k, bk, j, ct.at);
                        took = true;
                    }
                    if (alive::Takes(cs[i].asleep, j * -1.0f, cs[i].mass[bi])) {
                        give(i, bi, j * -1.0f, ct.at);
                        took = true;
                    }
                    if (took) ++g_census.bodyTouches;
                }
            }
        }
    }
    // RealHit's rays that met a dead man (NoteDeadHit): the ragdoll's own touch may have missed him (his
    // drawn body is elsewhere than the game's, or the blade passed between two images), so each is a
    // hit too unless he had one within `gap`.
    for (const DeadHit& r : rays) {
        if (!hs.on || !r.person || tickNow - r.tick > kDeadHitMs || doneCount >= kMostLive + kMostDeadHits) continue;
        int32_t life = -1;
        if (!ReadValue(r.person + kLifeState, &life) || life < gamemove::kDead) continue;  // downed: not here
        int slot = -1;
        for (int i = 0; i < kMostLive; ++i) {
            if (cs[i].on && cs[i].person == r.person) slot = i;
        }
        double* last = slot >= 0 ? &g_tracks[slot].lastHit : RecentOf(r.person);
        // His body nearest the point (a ragdoll's), and the motion across him.
        int body = -1;
        float best = 0.6f;  // m: farther, the ray met the game's body away from the drawn one
        if (slot >= 0) {
            for (int b = 0; b < kBodies; ++b) {
                float sa = 0.0f, sb = 0.0f;
                ClosestSegments(r.at, r.at, cs[slot].shape[b].a, cs[slot].shape[b].b, &sa, &sb);
                const float dist = Length(alive::Lerp(cs[slot].shape[b].a, cs[slot].shape[b].b, sb) - r.at);
                if (dist < best) {
                    best = dist;
                    body = b;
                }
            }
        }
        int source = -1;
        Vec3 velocity = r.velocity;
        if (r.kind == alive::By::Blade) {
            float nearest = 1e9f;
            for (int k = 0; k < 2; ++k) {
                if (!src[k].ok) continue;
                float sa = 0.0f, sb = 0.0f;
                ClosestSegments(src[k].shape.a, src[k].shape.b, r.at, r.at, &sa, &sb);
                const float dist = Length(alive::Lerp(src[k].shape.a, src[k].shape.b, sa) - r.at);
                if (dist < nearest) {
                    nearest = dist;
                    source = k;
                    if (!r.known) velocity = alive::Lerp(src[k].shape.va, src[k].shape.vb, sa);
                }
            }
        }
        alive::Contact ct;
        ct.met = true;
        ct.at = r.at;
        ct.rel = Finite(velocity) ? velocity : Vec3{};
        alive::Shape shape;
        shape.a = shape.b = r.at;
        if (body >= 0) {
            shape = cs[slot].shape[body];
            float sa = 0.0f, sb = 0.0f;
            ClosestSegments(r.at, r.at, shape.a, shape.b, &sa, &sb);
            ct.along = sb;
            ct.rel = ct.rel - alive::Lerp(shape.va, shape.vb, sb);
            if (!Finite(ct.rel)) ct.rel = Vec3{};
            ct.normal = Unit(alive::Lerp(shape.a, shape.b, sb) - r.at, ct.rel);
        } else {
            ct.normal = Unit(ct.rel, V3(0.0f, 0.0f, -1.0f));
        }
        // A blade cuts in any direction; a blunt blow's speed is along its own way (into him).
        if (r.kind != alive::By::Blade) ct.normal = Unit(ct.rel, ct.normal);
        const corpsehit::Hit h = corpsehit::Judge(hs, r.kind, ct, false, now - *last);
        if (!h.hit) continue;
        *last = now;
        HitDone& d = done[doneCount++];
        d.slot = body >= 0 ? slot : -1;
        d.person = r.person;
        d.body = body;
        d.contact = ct;
        d.shape = shape;
        d.hit = h;
        d.kind = r.kind;
        d.source = source;
        d.ray = true;
        std::snprintf(d.what, sizeof(d.what), "%s", r.what);
    }
    // The hits: their pushes into the slots (with the touches below), then each one's sound, pulse,
    // blood and line.
    Vec3 kickJ[kMostLive], kickAt[kMostLive];
    int kickBody[kMostLive];
    bool kicked[kMostLive] = {};
    for (int n = 0; n < doneCount; ++n) {
        const HitDone& d = done[n];
        Vec3 j;
        if (d.slot >= 0 && d.body >= 0) {
            j = corpsehit::KickOf(hs, d.kind, d.contact, d.hit.speed);
            if (Length(j) > 0.0f) {
                kickJ[d.slot] = kicked[d.slot] ? kickJ[d.slot] + j : j;
                kickAt[d.slot] = d.contact.at;
                kickBody[d.slot] = d.body;
                kicked[d.slot] = true;
                add[d.slot] = true;
            }
        }
        DoHit(hs, d, src, jin, now, j);
    }
    for (int i = 0; i < kMostLive; ++i) {
        if (!add[i]) continue;
        Slot& s = g_slots[i];
        std::lock_guard guard(s.lock);
        if (s.person != cs[i].person || s.state != State::Running) continue;
        if (kicked[i]) {
            s.kickJ = s.kicked ? s.kickJ + kickJ[i] : kickJ[i];
            s.kickAt = kickAt[i];
            s.kickBody = kickBody[i];
            s.kickSpread = hs.jolt;
            s.kicked = true;
        }
        for (int b = 0; b < kBodies; ++b) {
            if (!(Length(addJ[i][b]) > 0.0f)) continue;
            s.touchJ[b] += addJ[i][b];
            s.touchAt[b] = addAt[i][b];
            s.touched = true;
        }
    }
    const double took = Seconds() - t0;
    g_census.touchSeconds += took;
    if (took > g_census.touchMost) g_census.touchMost = took;
}

// slice.txt `kill`: this image's strokes through the men who are open for them, their blood, their meshes and their
// ground (SliceKillGame.h).
void Slice(uintptr_t jin, uintptr_t ignore, double now) {
    constexpr int kMost = 8;
    constexpr double kKillS = 0.35;  // a cut this soon is the killing stroke's own
    slicekill::Sweep();
    OpenWaiting(now);
    const slicekill::Words w = slicekill::Now();
    float eye[3] = {}, yaw = 0.0f;
    const bool viewKnown = overrun::LastView(eye, &yaw);  // nothing cut off flies into the player's face
    for (int i = 0; i < kMostLive; ++i) {
        Slot& s = g_slots[i];
        slicekill::Man* m = nullptr;
        pieces::Verdict v[kMost];
        int n = 0, pieceCount = 0, cuts = 0;
        uintptr_t person = 0;
        Vec3 anchor;
        bool noTree = false, eased = false, rests = false;
        {
            std::lock_guard guard(s.lock);
            m = s.cut;
            if (!m) continue;
            person = s.person;
            anchor = s.anchor;
            if (m->begun && m->owner.empty()) {  // begun: his skeleton is known and written
                m->owner.assign(s.owner, s.owner + s.rig.joints);
                std::memcpy(m->roleJoint, s.rig.role, sizeof(m->roleJoint));
            }
            noTree = s.treeTried && !s.treeOk;
            const bool first = m->cutAt == 0.0;
            m->body.SetEye(viewKnown ? V3(eye[0], eye[1], eye[2]) * 0.01f - anchor : V3(NAN, NAN, NAN));
            const bool settled = m->settled.load(std::memory_order_relaxed);
            rests = m->resting;
            if (slicekill::On() && !settled) n = slicekill::Strokes(*m, now, v, kMost);
            pieceCount = m->body.Pieces();
            cuts = m->body.Records();
            if (first && m->cutAt > 0.0 && now - m->beganAt < kKillS && !m->apart && s.rd.ready() && w.thrown < 1.0f) {
                // The killing stroke went through him: most of the throw goes, his halves fall where he stood.
                const killshape::ActDef& act = killshape::Def(s.death.plan.act);
                const bool acts = s.death.player.on();
                const float back = -(1.0f - w.thrown);
                s.rd.ApplyImpulse(s.rd.body(kBPelvis).x, s.blow.throwV * (back * (acts ? act.thrown : 1.0f) * s.rd.config().mass), -1, 1.0f);
                s.rd.ApplySpin(s.kick.spin * (back * (acts ? act.spun : 1.0f)), s.rd.body(kBPelvis).x);
                eased = true;
            }
        }
        for (int k = 0; k < n; ++k) {
            const pieces::Verdict& o = v[k];
            if (o.why != pieces::Why::Cut) {
                if (o.why == pieces::Why::Gone || now - m->lastNo < 0.5) continue;
                m->lastNo = now;
                Log("slice kill: %llX a stroke did NOT cut piece %u: %s (%.1f m/s, through %.0f%% of it)",
                    static_cast<unsigned long long>(person), o.piece, pieces::WhyName(o.why), o.speed, o.cover * 100.0f);
                continue;
            }
            int spots = -1;
            const Vec3 at = o.at + anchor;
            Source blade;
            blade.shape.a = blade.shape.b = at;
            float nearest = 0.6f;  // m
            for (int b = 0; b < pieces::kBlades; ++b) {
                Vec3 hilt, tip;
                float sa = 0.0f, sb = 0.0f;
                if (!slicekill::Blade(b, &hilt, &tip)) continue;
                ClosestSegments(hilt, tip, at, at, &sa, &sb);
                const float apart = Length(alive::Lerp(hilt, tip, sa) - at);
                if (apart > nearest) continue;
                nearest = apart;
                blade.shape.a = hilt;
                blade.shape.b = tip;
                blade.tanto = b == 1;
            }
            if (w.blood) {
                alive::Contact c;
                c.met = true;
                c.at = at;
                c.rel = o.way * o.speed;
                c.normal = Unit(o.way, V3(0.0f, 0.0f, -1.0f));
                alive::Shape body;
                body.a = body.b = at;
                spots = gash::NoteHit(CorpseBlow(person, jin, c, body, blade, "a cut through a body", nullptr));
            }
            Log("slice kill: %llX CUT %u: piece %u into %d by the %s at %.1f m/s, %.0f cm2 of flesh%s; he is in %d pieces, %d cuts; "
                "blood %s%s",
                static_cast<unsigned long long>(person), o.result.cut, o.result.parent, o.result.count, blade.tanto ? "tanto" : "katana",
                o.speed, o.result.area * 1.0e4f, now - m->beganAt < kKillS ? " (the killing stroke)" : "", pieceCount, cuts,
                spots < 0 ? "not asked" : spots > 0 ? "given" : "none", eased ? "; his throw eased" : "");
            eased = false;
        }
        const char* over = noTree ? "his skeleton cannot be written" : slicekill::Follow(*m);
        if (!over && !slicekill::On() && !InPieces(s)) over = "slice.txt says off";
        if (!over) {
            if (!rests) slicekill::Ground(*m, s.lock, ignore);
            continue;
        }
        bool apart = false;
        {
            std::lock_guard guard(s.lock);
            apart = m->apart;
        }
        Log("slice kill: %llX no longer cut: %s; %s", static_cast<unsigned long long>(person), over,
            apart ? "his body goes back to the game" : "his death goes on as before");
        if (apart) {
            s.giveBack.store(true, std::memory_order_relaxed);
            Release(i, over);
        } else {
            EndCut(i, over);
        }
    }
}

// Every 10 s while any corpse is live or anything happened: how many, and what they cost.
void SayCensus(double now) {
    ++g_census.frames;
    if (g_census.last == 0.0) g_census.last = now;
    if (now - g_census.last < 10.0) return;
    int used = 0, awake = 0, asleep = 0, leaving = 0, moments = 0;
    for (const Slot& s : g_slots) {
        if (!s.output.load(std::memory_order_acquire)) continue;
        if (s.live) {
            ++moments;
            continue;
        }
        ++used;
        leaving += s.leaving ? 1 : 0;
        if (s.asleep) ++asleep;
        else ++awake;
    }
    const uint64_t simNs = g_simNs.exchange(0, std::memory_order_relaxed);
    const uint64_t mostNs = g_simMostNs.exchange(0, std::memory_order_relaxed);
    Census& c = g_census;
    const bool news = used || moments || c.back || c.touches || c.bodyTouches || c.cuts || c.late || c.waited ||
                      c.slashes || c.strikes;
    if (news) {
        const double frames = c.frames ? static_cast<double>(c.frames) : 1.0;
        Log("%s: corpses now: %d live (%d moving, %d asleep, %d going back), %d live moments; in the last %.0f s: %u "
            "handed back (%u eased; the last: %s), %u touches by the player (%u woke a sleeper), %u between bodies, "
            "%u cuts on corpses, %u taken late, %u after a wait; the solver %.1f us an image (the most %.0f us a step), "
            "the touches %.1f us an image (the most %.0f us)",
            kSwitchName, used, awake, asleep, leaving, moments, now - c.last, c.back, c.backNear,
            c.lastBack[0] ? c.lastBack : "none", c.touches, c.woken, c.bodyTouches, c.cuts, c.late, c.waited,
            static_cast<double>(simNs) / 1000.0 / frames, static_cast<double>(mostNs) / 1000.0,
            c.touchSeconds * 1e6 / frames, c.touchMost * 1e6);
        if (c.slashes || c.strikes) {
            Log("%s: corpse hits in the last %.0f s: %u slashes (%u firm), %u strikes; %u sounds played, %u NOT "
                "played; blood given %u times",
                kSwitchName, now - c.last, c.slashes, c.firm, c.strikes, c.sounds, c.silent, c.bled);
        }
    }
    Census next;
    next.last = now;
    g_census = next;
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
    char words[800];
    DescribeSwitch(next, words, sizeof(words));
    Log("%s: %s%s", kSwitchName, words, exists ? " (ragdoll.txt)" : " (no ragdoll.txt)");
}

Switch Current() {
    std::lock_guard guard(g_lock);
    return g_switch;
}

void NoteHit(const dismember::Blow& blow) {
    if (!blow.target || blow.ally || blow.animal || blow.horse) return;
    if (!blow.killed) slicekill::Threaten(blow.target, nullptr);  // the next one may kill him
    std::lock_guard guard(g_hitLock);
    HitSeen& h = g_hits[g_hitNext];
    g_hitNext = (g_hitNext + 1) % 16;
    h.blow = blow;
    h.tick = GetTickCount64();
}

void SetHitsFile(bool exists, const std::string& text) {
    const corpsehit::Settings next = corpsehit::Parse(exists, text);
    {
        std::lock_guard guard(g_lock);
        if (g_hitsSaid && next == g_hitsSet) return;
        g_hitsSaid = true;
        g_hitsSet = next;
    }
    g_hitsVersion.fetch_add(1, std::memory_order_release);
    char words[512];
    corpsehit::Describe(next, words, sizeof(words));
    Log("%s: corpse hits %s%s", kSwitchName, words, exists ? " (corpse_hits.txt)" : " (no corpse_hits.txt)");
}

void NoteDeadHit(uintptr_t person, const float atCm[3], const float* velocityCmS, int kind, const char* what) {
    if (!person || !atCm || !std::isfinite(atCm[0] + atCm[1] + atCm[2])) return;
    const uint64_t tick = GetTickCount64();
    std::lock_guard guard(g_deadHitLock);
    DeadHit* into = nullptr;
    for (DeadHit& h : g_deadHits) {
        if (h.person == person && tick - h.tick <= kDeadHitMs) return;  // one a man until it is taken
        if (!into && (!h.person || tick - h.tick > kDeadHitMs)) into = &h;
    }
    if (!into) return;
    *into = DeadHit{};
    into->person = person;
    into->at = V3(atCm[0], atCm[1], atCm[2]) * 0.01f;
    if (velocityCmS && std::isfinite(velocityCmS[0] + velocityCmS[1] + velocityCmS[2])) {
        into->velocity = V3(velocityCmS[0], velocityCmS[1], velocityCmS[2]) * 0.01f;
        into->known = true;
    }
    into->kind = kind == 0 ? alive::By::Blade : alive::By::Hand;
    std::snprintf(into->what, sizeof(into->what), "%s", what ? what : "");
    into->tick = tick;
}

void Step(uintptr_t jin, uintptr_t ignore) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    const Switch sw = Current();
    const double now = Seconds();
    const uint64_t tick = GetTickCount64();
    ReleaseGone();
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
            for (Waiting& w : g_waiting) w = Waiting{};
        }
        g_lastMode = sw.mode;
    }
    if (sw.mode == Mode::Off) {
        slicekill::Sweep();
        return;
    }
    LearnJin(jin);
    slicekill::NoteBlades(now);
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
    const bool swinging = slicekill::Swinging();
    for (Watched& w : g_watched) {
        if (!w.person) continue;
        int32_t life = -1;
        if (!ReadValue(w.person + kLifeState, &life)) {
            w = Watched{};
            continue;
        }
        if (life != w.life) OnLife(w, life, sw, jin, ignore, tick);
        else if (swinging && life >= 0 && life < gamemove::kDead) {
            float feet[3] = {};
            if (Read(w.person + kPlace, feet, sizeof(feet))) slicekill::Threaten(w.person, feet);
        }
        // A downed man is followed until he dies: his death may still come (and the ragdoll's).
        if (life >= gamemove::kDead || (life != gamemove::kDowned && tick - w.seen > 5000)) w = Watched{};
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
    StepWaiting(sw, jin, ignore, tick);
    Touch(sw, jin, now);
    Slice(jin, ignore, now);
    for (int i = 0; i < kMostLive; ++i) Follow(i, sw, jin, ignore, now);
    SayCensus(now);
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

void OnTakenFromWorld(uintptr_t person) {
    if (!person || g_live.load(std::memory_order_relaxed) == 0) return;
    for (Slot& s : g_slots) {
        if (!s.output.load(std::memory_order_acquire) || s.person != person) continue;
        // The lock: a job that writes him now ends first. No code of the game's runs under it, so this waits for one
        // step at most.
        std::lock_guard guard(s.lock);
        if (s.person != person || !s.output.load(std::memory_order_relaxed)) continue;
        s.gone.store(true, std::memory_order_release);  // first: the slot never looks free between the two
        s.output.store(0, std::memory_order_release);
        s.state = State::Released;
        g_live.fetch_sub(1, std::memory_order_relaxed);
    }
}

bool Owns(uintptr_t output) {
    if (!output || g_live.load(std::memory_order_relaxed) == 0) return false;
    for (const Slot& s : g_slots) {
        if (s.output.load(std::memory_order_acquire) == output) return true;
    }
    return false;
}

bool RoleJoints(uintptr_t person, uintptr_t jin, int16_t roles[kRoles], uint32_t* joints) {
    if (!person || !roles) return false;
    LearnJin(jin);
    const RigEntry* e = MapRig(person);
    if (!e || !e->ok) return false;
    std::memcpy(roles, e->map.role, sizeof(e->map.role));
    if (joints) *joints = static_cast<uint32_t>(e->count);
    return true;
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
        // slice.txt `kill` (SliceKillGame.h): off and on, and its numbers, while the game runs.
        {
            switches::Stream file(v.Dir(), L"slice.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) text.resize(4096);
            }
            slicekill::SetFile(exists, text);
        }
        // corpse_hits.txt (CorpseHit.h): a hit on a corpse heard and felt; nothing of it without the file.
        {
            switches::Stream file(v.Dir(), L"corpse_hits.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            ragdoll::SetHitsFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::ragdoll
