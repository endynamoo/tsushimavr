#include "game/RaikenGame.h"
#include "game/TrainingYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/KiGame.h"
#include "game/MushinGame.h"
#include "game/PsysLookupGame.h"
#include "game/RigMapGame.h"  // WornJoint: his joint numbers on the heroine's rig
#include "xr/HeadTracking.h"

namespace tsv::raiken {
namespace {

// --- The game's places (build v1053.9.1110.1020) --------------------------------------------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)

struct Code {
    uintptr_t offset;
    uint8_t bytes[32];
    size_t size;
};

// The particle systems, as grass touch starts them on Jin's joints (GrassTouchGame.cpp, the same
// code checked by the same bytes; EFFECT-CATALOGUE-2026-12-08.md): TriggerPsys(psys, entity)
// (+0x747E30) instances the psys as the entity's child and starts it; a count kept on the
// instance (+8, released by +0x7E0560 at 0) lets it be stopped later (StopPsys +0x74DC30); the
// instance (vtable +0x1148088) is a transform node whose parent's joint (+0xF0), attached flag
// (+0xF4), turn (+0x110) and place (+0x120) put it on one of Jin's joints, and its vtable +0x160
// (+0x93FD30) tells the running system it moved. (Decap's spray attaches a joint the game's way,
// +0x58AD60 and +0x93E340, but keeps no count: an effect that must be stopped needs this one.)
constexpr Code kPsysTrigger{0x747E30,
                            {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C,
                             0x8B, 0xC2, 0x45, 0x33, 0xC9, 0x48, 0x8B, 0x52},
                            19};
constexpr Code kPsysKindCheck{0x58DA86, {0x8B, 0x50, 0x10, 0x81, 0xC2, 0x38, 0xFC, 0xFF, 0xFF}, 9};
constexpr Code kPsysStop{0x74DC30,
                         {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
                          0x40, 0x48, 0x8B, 0x01},
                         16};
constexpr Code kRelease{0x7E0560,
                        {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA, 0x01, 0x00, 0x00,
                         0x00, 0x48, 0xFF, 0x60},
                        16};
constexpr Code kPsysVtableStore{0x73D053, {0x48, 0x8D, 0x05, 0x2E, 0xB0, 0xA0, 0x00, 0x48, 0x89, 0x07},
                                10};
constexpr uintptr_t kPsysVtable = 0x1148088;
constexpr Code kWorldRead{0x93FEDB,
                          {0x48, 0x8B, 0x4B, 0x38, 0x48, 0x85, 0xC9, 0x74, 0x5D, 0x80, 0xBB,
                           0xF4, 0x00, 0x00, 0x00, 0x00, 0x74, 0x54, 0x0F, 0x10, 0x8B, 0x20,
                           0x01, 0x00, 0x00, 0x48, 0x63, 0x83, 0xF0, 0x00, 0x00, 0x00},
                          32};
constexpr Code kNotify{0x93FD30,
                       {0xF6, 0x81, 0xE2, 0x00, 0x00, 0x00, 0x04, 0x74, 0x0A, 0x48, 0x8B, 0x01, 0x48,
                        0xFF, 0xA0, 0x58, 0x01, 0x00, 0x00, 0xC3},
                       20};
constexpr uintptr_t kVtNotify = 0x160;
constexpr uintptr_t kNodeJoint = 0xF0, kNodeAttached = 0xF4, kNodeRotation = 0x110, kNodePlace = 0x120;
constexpr uintptr_t kHandleRefs = 0x8;
constexpr uintptr_t kPsysRunning = 0x150;  // the running system; 0 once it is over

using PsysTriggerFn = uintptr_t (*)(uintptr_t psys, uintptr_t entity);
using PsysStopFn = void (*)(uintptr_t psys, int32_t mode, float fade);
using ReleaseFn = void (*)(uintptr_t handle);
using WeakFn = bool (*)(uintptr_t object);
using NotifyFn = void (*)(uintptr_t object);

constexpr uint64_t kTickMs = 50;
constexpr uint64_t kFindRetryMs = 2000;
constexpr uint64_t kStanceFreshMs = 500;
constexpr int kMostSpawned = kMostFx * FxSlots();

// --- Guarded reads and calls (no C++ objects in the functions with __try) -------------------------

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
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

bool Same(uintptr_t base, const Code& code) {
    uint8_t got[sizeof(code.bytes)] = {};
    return Read(base + code.offset, got, code.size) && std::memcmp(got, code.bytes, code.size) == 0;
}

// TriggerPsys on `entity`, a count kept on the instance (`*kept` false when its kind keeps none).
// 0 on failure or a fault.
uintptr_t CallTrigger(uintptr_t base, uintptr_t psys, uintptr_t entity, bool* kept) {
    *kept = false;
    __try {
        const uintptr_t object = reinterpret_cast<PsysTriggerFn>(base + kPsysTrigger.offset)(psys, entity);
        if (!object) return 0;
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        const WeakFn weak = *reinterpret_cast<const WeakFn*>(vt + 0x28);
        if (!weak(object)) {
            ++*reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
            *kept = true;
        }
        return object;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The instance put on `joint` of its parent at `place` (cm, the joint's frame). Only on the psys
// class read from the game's constructor.
bool Place(uintptr_t base, uintptr_t object, int32_t joint, const float place[4]) {
    __try {
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(object);
        if (vt != base + kPsysVtable) return false;
        *reinterpret_cast<int32_t*>(object + kNodeJoint) = joint;
        *reinterpret_cast<uint8_t*>(object + kNodeAttached) = 1;
        float* rot = reinterpret_cast<float*>(object + kNodeRotation);
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = 0.0f;
        rot[3] = 1.0f;
        std::memcpy(reinterpret_cast<void*>(object + kNodePlace), place, sizeof(float) * 4);
        const uintptr_t notify = *reinterpret_cast<const uintptr_t*>(vt + kVtNotify);
        if (notify == base + kNotify.offset) reinterpret_cast<NotifyFn>(notify)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A kept instance stopped (when `stop`) and its count given back.
bool LetPsys(uintptr_t base, uintptr_t object, bool stop) {
    if (!object) return false;
    __try {
        if (stop) reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
        volatile int32_t* refs = reinterpret_cast<volatile int32_t*>(object + kHandleRefs);
        if (--*refs == 0) reinterpret_cast<ReleaseFn>(base + kRelease.offset)(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// An instance with no count, stopped in the frame it was made (still alive then).
void StopNow(uintptr_t base, uintptr_t object) {
    __try {
        reinterpret_cast<PsysStopFn>(base + kPsysStop.offset)(object, 0, 0.0f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool PsysRuns(uintptr_t object) {
    uintptr_t running = 0;
    return ReadValue(object + kPsysRunning, &running) && running != 0;
}

// --- State ----------------------------------------------------------------------------------------

std::atomic<uintptr_t> g_base{0};
std::atomic<int> g_ready{-1};  // -1 not checked, 0 other bytes, 1 found

std::mutex g_lock;
Settings g_settings;
uint64_t g_settingsRev = 0;
std::atomic<bool> g_on{false};
std::atomic<float> g_heightCm{0.0f};  // calibration.ini's (0: none)

std::atomic<uint64_t> g_stanceAt{0};   // the XR thread: the stance's toggle, when
std::atomic<bool> g_active{false};     // Raiken's focus runs (Mushin.cpp says)

// The game's thread only.
struct Spawned {
    uintptr_t psys = 0;
    uintptr_t object = 0;  // counted
    int32_t joint = 0;
    float place[4] = {};
    uint64_t lastStart = 0;
};
Spawned g_spawned[kMostSpawned];
int g_spawnedCount = 0;
uintptr_t g_spawnedJin = 0;
uint64_t g_spawnedRev = ~0ull;
bool g_found = false;
uint64_t g_lastTick = 0, g_lastFind = 0;
bool g_faulted = false;

uintptr_t Jin(uintptr_t base) {
    uintptr_t jin = 0;
    return base && ReadValue(base + kLocalHero, &jin) && jin >= 0x10000 ? jin : 0;
}

bool Ours(uintptr_t object) {
    for (int i = 0; i < g_spawnedCount; ++i) {
        if (g_spawned[i].object == object) return true;
    }
    return false;
}

void StopAll(uintptr_t base, const char* why) {
    int stopped = 0;
    for (int i = 0; i < g_spawnedCount; ++i) {
        if (g_spawned[i].object && LetPsys(base, g_spawned[i].object, true)) ++stopped;
        g_spawned[i] = Spawned{};
    }
    if (g_spawnedCount) {
        Log("%s: the electricity stopped on Jin: %d effect(s) (%s)", kName, stopped, why);
    }
    g_spawnedCount = 0;
    g_spawnedJin = 0;
}

enum class Started { kNone, kUnplaced, kKept, kNoCount };

Started Start(uintptr_t base, uintptr_t jin, Spawned& sp, uint64_t now) {
    bool kept = false;
    const uintptr_t object = CallTrigger(base, sp.psys, jin, &kept);
    sp.lastStart = now;
    sp.object = 0;
    if (!object) return Started::kNone;
    alignas(16) float place[4];
    std::memcpy(place, sp.place, sizeof(place));
    // His joint number on the rig worn (the heroine's: by name, RigMapGame.h WornJoint; his: itself).
    if (!Place(base, object, rigmap::WornJoint(sp.joint), place)) {
        if (kept) LetPsys(base, object, true);
        else StopNow(base, object);
        return Started::kUnplaced;
    }
    if (!kept) {
        // No count: it could never be stopped at the exit. Stopped now, not used.
        StopNow(base, object);
        return Started::kNoCount;
    }
    sp.object = object;
    return Started::kKept;
}

const char* DefaultName(uint64_t hash) {
    for (const char* n : kFxDefaults) {
        if (NameHash(n) == hash) return n;
    }
    return "raiken.txt's fx_name";
}

void SpawnAll(uintptr_t base, uintptr_t jin, const Settings& s, uint64_t rev, uint64_t now) {
    const bool tell = jin != g_spawnedJin || rev != g_spawnedRev || g_found || s.probe;
    uintptr_t psys[kMostFx] = {};
    uint64_t hashes[kMostFx] = {};
    int found = 0;
    const int tries = s.fxNames + kFxDefaultCount;
    for (int k = 0; k < tries && found < kMostFx; ++k) {
        const uint64_t hash = k < s.fxNames ? s.fxName[k] : NameHash(kFxDefaults[k - s.fxNames]);
        bool twice = false;
        for (int i = 0; i < found; ++i) twice = twice || hashes[i] == hash;
        if (twice) continue;
        psyslookup::Found f;
        const uintptr_t res = psyslookup::Find(jin, 0, false, hash, &f, &Ours);
        if (res || (tell && s.probe)) {
            char where[192] = {};
            psyslookup::Describe(f, where, sizeof(where));
            Log("%s: electricity psys %016llX (%s): %s%s", kName, static_cast<unsigned long long>(hash),
                DefaultName(hash), res ? "found in " : "not found: ", where);
        }
        if (!res) continue;
        psys[found] = res;
        hashes[found] = hash;
        ++found;
    }
    g_spawnedJin = jin;
    g_spawnedRev = rev;
    g_lastFind = now;
    g_found = found > 0;
    if (!found) {
        if (tell) {
            Log("%s: no electricity psys found among %d name(s) (tried again every %.0f s): Raiken "
                "runs without it; name one in raiken.txt with `fx_name <name|hex>` (`probe` logs "
                "the search)",
                kName, tries, kFindRetryMs / 1000.0);
        }
        return;
    }
    g_spawnedCount = 0;
    int kept = 0, failed = 0, unplaced = 0, noCount = 0;
    for (int k = 0; k < found; ++k) {
        for (const FxJoint& j : kFxJoints) {
            for (int w = 0; w < j.weight && g_spawnedCount < kMostSpawned; ++w) {
                Spawned& sp = g_spawned[g_spawnedCount];
                sp = Spawned{};
                sp.psys = psys[k];
                sp.joint = j.index;
                FxPlace(w, sp.place);
                const Started got = Start(base, jin, sp, now);
                if (got == Started::kKept) {
                    ++kept;
                    ++g_spawnedCount;
                } else {
                    ++(got == Started::kNone ? failed : got == Started::kUnplaced ? unplaced : noCount);
                }
            }
        }
    }
    char ids[kMostFx * 40 + 4] = {};
    int at = 0;
    for (int k = 0; k < found && at < static_cast<int>(sizeof(ids)) - 40; ++k) {
        at += std::snprintf(ids + at, sizeof(ids) - static_cast<size_t>(at), "%s%s", k ? ", " : "",
                            DefaultName(hashes[k]));
    }
    Log("%s: the electricity on Jin: %d effect(s) of %d psys [%s] on %d joints (the fists two "
        "each): %d started and kept (a one-shot started again every %.2f s), %d not started, %d "
        "not placed, %d without a count (stopped: it could not be stopped at the exit)",
        kName, g_spawnedCount, found, ids, kFxJointCount, kept, s.fxEveryMs / 1000.0, failed, unplaced,
        noCount);
}

void FxTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || g_ready.load(std::memory_order_relaxed) != 1 || g_faulted) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastTick < kTickMs) return;
    g_lastTick = now;
    Settings s;
    uint64_t rev = 0;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
        rev = g_settingsRev;
    }
    const uintptr_t jin = Jin(base);
    const bool want = s.on && s.fx && jin != 0 && mushin::RaikenOn();
    if (!want) {
        if (g_spawnedCount) {
            StopAll(base, !mushin::RaikenOn() ? "Raiken ended" : !jin ? "Jin not there" : "raiken.txt");
        }
        g_spawnedJin = 0;
        g_found = false;
        g_lastFind = 0;
        return;
    }
    const bool findAgain = !g_found && now - g_lastFind >= kFindRetryMs;
    if (jin != g_spawnedJin || rev != g_spawnedRev || findAgain) {
        if (g_spawnedCount) StopAll(base, jin != g_spawnedJin ? "Jin changed" : "raiken.txt changed");
        SpawnAll(base, jin, s, rev, now);
        return;
    }
    // A one-shot that ended is let go and started again on its joint.
    for (int i = 0; i < g_spawnedCount; ++i) {
        Spawned& sp = g_spawned[i];
        if (sp.object && PsysRuns(sp.object)) continue;
        if (now - sp.lastStart < s.fxEveryMs) continue;
        if (sp.object) LetPsys(base, sp.object, false);
        sp.object = 0;
        Start(base, jin, sp, now);
    }
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    static bool told = false;
    static std::string last;
    const std::string key = std::string(exists ? "1" : "0") + text;
    {
        std::lock_guard lock(g_lock);
        if (told && key == last) return;
        g_settings = s;
        ++g_settingsRev;
    }
    last = key;
    told = true;
    g_on.store(s.on, std::memory_order_relaxed);
    Log("%s: raiken.txt %s: %s; the stance held %.1f s to begin, %.1f s to end; each fist %.0f to "
        "%.0f cm ahead of the head, %.0f to %.0f cm out, %.0f to %.0f cm below (x%.2f for the "
        "player's height%s); thumbs %s; the flurry's dash %s (reach %.1f m, cone %.0f deg, chain "
        "%.1f s); the electricity %s (%d psys named, every %.2f s)%s",
        kName, exists ? "there" : "not there (off)", s.on ? "ON" : "OFF", s.holdMs / 1000.0,
        s.holdOffMs / 1000.0, s.forward.min, s.forward.max, s.side.min, s.side.max, s.below.min,
        s.below.max, Scale(), s.heightCm > 0.0f ? ", raiken.txt's" : "", s.thumbs ? "on the rests" : "free",
        s.dash ? "ON" : "OFF", s.reach / 100.0f, s.cone, s.chain, s.fx ? "ON" : "OFF", s.fxNames,
        s.fxEveryMs / 1000.0, s.probe ? "; PROBE" : "");
    if (s.badLines) {
        Log("%s: raiken.txt: %d line(s) not understood, the first: \"%s\"", kName, s.badLines,
            s.firstBad.c_str());
    }
}

float CalibratedHeightCm() { return g_heightCm.load(std::memory_order_relaxed); }

void SetCalibration(const std::string& ini) {
    const float h = CalibratedHeight(ini);
    const float was = g_heightCm.exchange(h, std::memory_order_relaxed);
    if (was != h) {
        Log("%s: the player's height %.1f cm (calibration.ini%s): the stance's ranges x%.2f", kName, h,
            h > 0.0f ? "" : ": not there, the owner's", Scale());
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

float Cost() { return ki::Cost(ki::Ability::Raiken, 1.0f); }

float Scale() {
    float h = 0.0f;
    {
        std::lock_guard lock(g_lock);
        h = g_settings.heightCm;
    }
    if (!(h > 0.0f)) h = g_heightCm.load(std::memory_order_relaxed);
    return ScaleFor(h);
}

void UpdateStance(PoseInput in) {
    static Stance stance;
    const Settings s = Current();
    in.scale = Scale();
    in.active = g_active.load(std::memory_order_relaxed);
    const StanceOut out = stance.Update(s, in);
    if (out.began) {
        training::Note(training::Skill::Raiken);
        Log("%s: the stance TAKEN (left fist %.0f ahead, %.0f out, %.0f below; right %.0f, %.0f, "
            "%.0f cm; thumb rests %d/%d): holding %.1f s %s",
            kName, out.place[0].forward, out.place[0].side, out.place[0].below, out.place[1].forward,
            out.place[1].side, out.place[1].below, in.rest[0], in.rest[1],
            (in.active ? s.holdOffMs : s.holdMs) / 1000.0, in.active ? "to end Raiken" : "to begin");
    } else if (out.dropped && out.heldMs >= 100) {
        Log("%s: the stance let go after %.2f s (%s): nothing", kName, out.heldMs / 1000.0,
            MissName(out.miss));
    }
    if (out.fire) {
        g_stanceAt.store(in.now ? in.now : 1, std::memory_order_relaxed);
        Log("%s: the stance HELD %.2f s: %s", kName, out.heldMs / 1000.0,
            in.active ? "Raiken ends" : "Raiken begins (1 Ki)");
    }
}

bool TakeStance() {
    const uint64_t at = g_stanceAt.exchange(0, std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStanceFreshMs;
}

void NoteBegin() { g_active.store(true, std::memory_order_relaxed); }
void NoteEnd() { g_active.store(false, std::memory_order_relaxed); }

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "raiken"; }
    // The electricity on Jin's joints while Raiken runs (the game's thread).
    void OnBlend(const feature::BlendCtx&) override { FxTick(); }
    bool Install(const feature::InstallCtx& c) override {
        g_base.store(c.base, std::memory_order_relaxed);
        const bool trigger = Same(c.base, kPsysTrigger), kind = Same(c.base, kPsysKindCheck),
                   stop = Same(c.base, kPsysStop), release = Same(c.base, kRelease),
                   vtable = Same(c.base, kPsysVtableStore), world = Same(c.base, kWorldRead),
                   notify = Same(c.base, kNotify);
        const bool ready = trigger && kind && stop && release && vtable && world && notify;
        g_ready.store(ready ? 1 : 0);
        Log("%s: the game's particle code %s (trigger %s, kind check %s, stop %s, release %s, psys "
            "class %s, place fields %s, notify %s)",
            kName, ready ? "found: the electricity can go on Jin's joints" : "NOT found (another build?): no electricity",
            trigger ? "ok" : "NOT", kind ? "ok" : "NOT", stop ? "ok" : "NOT", release ? "ok" : "NOT",
            vtable ? "ok" : "NOT", world ? "ok" : "NOT", notify ? "ok" : "NOT");
        return true;
    }
    void Remove() override {
        std::lock_guard lock(g_lock);
        g_settings.fx = false;
        ++g_settingsRev;
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        // raiken.txt: Raiken (Raiken.h, docs/RAIKEN.md); on while there (shipped), `off` in it too.
        {
            switches::Stream file(v.Dir(), L"raiken.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) text.resize(4096);
            }
            SetSettings(exists, text);
        }
        // calibration.ini (AutoCalibrate.h): the player's height, for the stance's ranges.
        {
            switches::Stream file(v.Dir(), L"calibration.ini");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 8192) text.resize(8192);
            }
            SetCalibration(text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::raiken
