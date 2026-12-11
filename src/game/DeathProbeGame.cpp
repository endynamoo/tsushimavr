#include "game/DeathProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/EnemyDefendGame.h"
#include "game/HeavySwing.h"

namespace tsv::deathprobe {
namespace {

uintptr_t g_base = 0;
std::wstring g_dir;
Found g_found;
std::atomic<bool> g_installed{false};
SafetyHookMid g_dropHook;

std::mutex g_lock;
Config g_config;  // g_lock
Anims g_anims;    // g_lock
bool g_saidProbe = false, g_saidAnims = false;

// No C++ objects here: it must not need unwinding.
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

double Seconds() {
    static LARGE_INTEGER frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) {
            return false;
        }
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// --- The pose hook's side ------------------------------------------------------------------------

// What the pose hook saw last of a traced corpse's job: its model-space key joints before any
// edit, and the job's world matrix.
struct Sample {
    uint64_t serial = 0;
    uintptr_t job = 0;
    uint32_t count = 0;
    float world[16] = {};
    float key[kKeys][3] = {};
};

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // the job's output (palette + 0x40), 0 free
    std::atomic<uint32_t> jobs{0};
    std::atomic<uint64_t> lastJob{0};   // GetTickCount64
    std::atomic<float> writeCm{0.0f};   // > 0: raise every joint this much at the hook
    std::atomic<float> baseZ{NAN};      // the pelvis's model height before the write test
    std::atomic<uint32_t> writes{0};
    std::atomic<uint32_t> persisted{0};  // the buffer still had the last write: not rebuilt
    std::atomic<bool> hunting{false};
    std::mutex lock;  // the rest
    Sample sample;
    float huntPlace[3] = {};
    uintptr_t found[4] = {};
    uint32_t foundCount[4] = {};
    int foundN = 0;
};
Slot g_slots[kMostTraces];
std::atomic<int> g_live{0};   // slots in use
std::atomic<int> g_hunts{0};  // slots hunting their job by place

bool ReadSample(uintptr_t job, uintptr_t joints, Sample* s) {
    uint64_t countField = 0;
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, s->world, sizeof(s->world))) {
        return false;
    }
    s->count = static_cast<uint32_t>(countField);
    if (s->count == 0 || s->count > kMostJoints) return false;
    s->job = job;
    for (int k = 0; k < kKeys; ++k) {
        const int j = KeyIndex(s->count, k);
        if (j < 0 || !Read(joints + static_cast<uintptr_t>(j) * 0x40 + 0x30, s->key[k], 12)) {
            s->key[k][0] = s->key[k][1] = s->key[k][2] = NAN;
        }
    }
    return true;
}

bool RaiseAll(uintptr_t joints, uint32_t count, float cm) {
    __try {
        float* m = reinterpret_cast<float*>(joints);
        for (uint32_t j = 0; j < count; ++j) {
            m[j * 16 + 14] += cm;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Matched(Slot& slot, uintptr_t job, uintptr_t joints) {
    slot.jobs.fetch_add(1, std::memory_order_relaxed);
    slot.lastJob.store(GetTickCount64(), std::memory_order_relaxed);
    Sample s;
    if (!ReadSample(job, joints, &s)) {
        return;
    }
    if (slot.lock.try_lock()) {
        s.serial = slot.sample.serial + 1;
        slot.sample = s;
        slot.lock.unlock();
    }
    const float cm = slot.writeCm.load(std::memory_order_relaxed);
    if (cm > 0.0f) {
        const float base = slot.baseZ.load(std::memory_order_relaxed);
        if (std::isfinite(base) && s.key[0][2] > base + 0.5f * cm) {
            slot.persisted.fetch_add(1, std::memory_order_relaxed);  // never twice
        } else if (RaiseAll(joints, s.count, cm)) {
            slot.writes.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

// A job whose world place is near a slot's corpse, while its own job is not known.
void Hunt(uintptr_t job, uintptr_t output) {
    float world[16];
    uint64_t countField = 0;
    if (!Read(job, world, sizeof(world)) || !ReadValue(job + kJobCount, &countField)) return;
    for (Slot& slot : g_slots) {
        if (!slot.hunting.load(std::memory_order_acquire) || !slot.lock.try_lock()) continue;
        const float d = Apart(world + 12, slot.huntPlace);
        if (d < 60.0f && slot.foundN < 4) {
            bool known = false;
            for (int i = 0; i < slot.foundN; ++i) known = known || slot.found[i] == output;
            if (!known) {
                slot.found[slot.foundN] = output;
                slot.foundCount[slot.foundN] = static_cast<uint32_t>(countField);
                ++slot.foundN;
            }
        }
        slot.lock.unlock();
    }
}

// --- DROP_GADGET (log only) ------------------------------------------------------------------------

struct Drop {
    uintptr_t holder = 0, owner = 0, caller = 0;
    int kind = 0;
    uint64_t tick = 0;
};
std::mutex g_dropLock;
Drop g_drops[16];  // g_dropLock
int g_dropCount = 0;

void OnDropGadget(SafetyHookContext& ctx) {
    if (g_live.load(std::memory_order_relaxed) == 0) return;
    Drop d;
    d.holder = static_cast<uintptr_t>(ctx.rcx);
    d.kind = static_cast<int>(static_cast<int32_t>(ctx.rdx));
    d.tick = GetTickCount64();
    ReadValue(d.holder + kHolderOwner, &d.owner);
    uintptr_t back = 0;
    if (ReadValue(static_cast<uintptr_t>(ctx.rsp), &back) && back > g_base) d.caller = back - g_base;
    std::lock_guard guard(g_dropLock);
    if (g_dropCount < 16) g_drops[g_dropCount++] = d;
}

// --- Hits and shaped kills (the game's thread) ---------------------------------------------------

struct HitSeen {
    dismember::Blow blow;
    float bladeSpeed = 0.0f;
    uint64_t tick = 0;
};
struct KillShaped {
    uintptr_t target = 0;
    Shaped shaped;
    uint64_t tag = 0;
    uint64_t tick = 0;
};
constexpr int kHitsKept = 16;
HitSeen g_hits[kHitsKept];
int g_hitNext = 0;
KillShaped g_shaped[kHitsKept];
int g_shapedNext = 0;
std::mutex g_hitLock;  // g_hits, g_shaped

// --- Traces (the camera update's own) --------------------------------------------------------------

struct Transition {
    float t;
    int from, to;
};
struct ActionChange {
    float t;
    uint32_t action;
    uint64_t id;
};
constexpr int kMostWeaponSamples = 512;
constexpr int kMostChanges = 8;

enum class Phase : uint8_t { Off, Close, Watch };
enum class WriteStep : uint8_t { None, Writing, Done };

struct Trace {
    Phase phase = Phase::Off;
    uintptr_t person = 0;
    int slot = -1;
    double start = 0.0;
    uint64_t startTick = 0;
    // The killing hit.
    bool byMod = false, modKilled = false;
    HitSeen hit;
    bool shapedKnown = false;
    KillShaped shaped;
    // Life.
    int life = -1;
    Transition trans[kMostChanges];
    int transN = 0;
    float placeStart[3] = {}, placeNow[3] = {};
    float velocityStart[3] = {};
    uint32_t rigCount = 0;
    int32_t corpseKind0 = -1, corpseKind = -1;
    // The pose.
    uint64_t lastSerial = 0;
    uint32_t jobCount = 0;
    Motion motion;
    float lastSample = -1.0f;
    float firstJob = -1.0f;
    bool hunted = false, huntSaid = false;
    uint32_t jobsAtClose = 0;
    float closeAt = 0.0f;
    uint32_t jobsWindow = 0;
    float windowAt = 0.0f;
    float lastJobsSeen = -1.0f;  // s: the last second-window with a job in it
    float lastWatchLog = 0.0f;
    // The palette against model x world, outside the write test.
    int same = 0, differ = 0;
    float mostApart = 0.0f;
    // The write test.
    WriteStep write = WriteStep::None;
    float writeAt = 0.0f;
    double writeDz = 0.0;
    int writeDzN = 0;
    // Actions (leads).
    uint32_t action0 = 0;
    uint64_t animId0 = 0;
    uint32_t actionNow = 0;
    uint64_t animIdNow = 0;
    ActionChange changes[kMostChanges];
    int changeN = 0;
    // His weapon.
    uintptr_t weapon = 0;
    float weaponGravity[4] = {};
    WeaponSample ws[kMostWeaponSamples];
    int wsN = 0;
    bool dropped = false;
    float dropAt = 0.0f;
    int dropKind = 0;
    uintptr_t dropCaller = 0;
};
Trace g_traces[kMostTraces];

struct Watched {
    uintptr_t person = 0;
    int life = -1;
    uint64_t seen = 0;
};
constexpr int kMostWatched = 64;
Watched g_watched[kMostWatched];
uint64_t g_lastScan = 0;
FILE* g_csv = nullptr;
bool g_wasOn = false;

void Watch(uintptr_t person, uint64_t now) {
    if (!person) return;
    Watched* free = nullptr;
    for (Watched& w : g_watched) {
        if (w.person == person) {
            w.seen = now;
            return;
        }
        if (!w.person && !free) free = &w;
    }
    if (!free) return;
    free->person = person;
    free->seen = now;
    int32_t life = -1;
    free->life = ReadValue(person + kLifeState, &life) ? life : -1;
}

void ReadActions(uintptr_t person, uint32_t* action, uint64_t* id) {
    *action = 0;
    *id = 0;
    ReadValue(person + kAction, action);
    uintptr_t animator = 0, act = 0, owner = 0, resource = 0;
    if (ReadValue(person + kAnimator, &animator) && ReadValue(animator + kAnimatorAction, &act) &&
        ReadValue(act + kActionOwner, &owner) && owner == person &&
        ReadValue(act + kActionResource, &resource)) {
        ReadValue(resource + kResourceId, id);
    }
}

uintptr_t DrawnWeapon(uintptr_t person) {
    uintptr_t holder = 0, owner = 0, drawn = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + kHolderOwner, &owner) ||
        owner != person || !ReadValue(holder + kDrawn, &drawn) || drawn < 0x10000) {
        return 0;
    }
    return drawn;
}

uint32_t RigCount(uintptr_t person) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    int32_t count = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
                   ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, &count) && count > 0
               ? static_cast<uint32_t>(count)
               : 0;
}

void OpenCsv() {
    if (g_csv || g_dir.empty()) return;
    const std::wstring path = g_dir + L"death_trace.csv";
    const bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    g_csv = _wfopen(path.c_str(), L"ab");
    if (g_csv && fresh) {
        std::fprintf(g_csv, "tick_ms,person,t,life,jobs,joints,root_x,root_y,root_z");
        for (const KeyJoint& k : kKeyJoints) {
            std::fprintf(g_csv, ",%s_x,%s_y,%s_z", k.name, k.name, k.name);
        }
        std::fprintf(g_csv, ",palette_pelvis_x,palette_pelvis_y,palette_pelvis_z,writing,"
                            "weapon_attached,weapon_kind,weapon_z,weapon_vx,weapon_vy,weapon_vz,"
                            "weapon_spin\n");
    }
}

void CloseCsv() {
    if (g_csv) {
        std::fclose(g_csv);
        g_csv = nullptr;
    }
}

void FreeSlot(int i) {
    if (i < 0 || i >= kMostTraces) return;
    Slot& slot = g_slots[i];
    slot.writeCm.store(0.0f, std::memory_order_relaxed);
    if (slot.hunting.exchange(false)) g_hunts.fetch_sub(1, std::memory_order_relaxed);
    if (slot.output.exchange(0, std::memory_order_acq_rel)) {
        g_live.fetch_sub(1, std::memory_order_relaxed);
    }
}

const char* LifeName(int life) {
    return life == 0 ? "alive" : life == 2 ? "downed" : life == 3 ? "dead" : "?";
}

void StartTrace(uintptr_t person, int from, int to, const Config& c, uintptr_t jin) {
    for (const Trace& t : g_traces) {
        if (t.phase != Phase::Off && t.person == person) return;
    }
    int busy = 0;
    for (const Trace& t : g_traces) busy += t.phase != Phase::Off ? 1 : 0;
    float place[3] = {}, jinPlace[3] = {};
    const bool placed = Read(person + kPlace, place, sizeof(place));
    if (jin && placed && Read(jin + kPlace, jinPlace, sizeof(jinPlace)) &&
        !(Apart(place, jinPlace) <= c.range)) {
        return;
    }
    if (busy >= c.most) {
        Log("%s: %llX %s (life %d to %d): NOT traced, %d deaths traced already (max %d)", kName,
            static_cast<unsigned long long>(person), LifeName(to), from, to, busy, c.most);
        return;
    }
    int ti = -1, si = -1;
    for (int i = 0; i < kMostTraces && ti < 0; ++i) {
        if (g_traces[i].phase == Phase::Off) ti = i;
    }
    for (int i = 0; i < kMostTraces && si < 0; ++i) {
        if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
    }
    if (ti < 0 || si < 0) return;
    Trace& t = g_traces[ti];
    t = Trace{};
    t.phase = Phase::Close;
    t.person = person;
    t.slot = si;
    t.start = Seconds();
    t.startTick = GetTickCount64();
    t.life = to;
    t.trans[t.transN++] = Transition{0.0f, from, to};
    std::memcpy(t.placeStart, place, sizeof(place));
    std::memcpy(t.placeNow, place, sizeof(place));
    Read(person + kVelocity, t.velocityStart, sizeof(t.velocityStart));
    t.rigCount = RigCount(person);
    ReadValue(person + kCorpseKind, &t.corpseKind0);
    t.corpseKind = t.corpseKind0;
    ReadActions(person, &t.action0, &t.animId0);
    t.actionNow = t.action0;
    t.animIdNow = t.animId0;
    t.weapon = DrawnWeapon(person);
    if (t.weapon) Read(t.weapon + kGravity, t.weaponGravity, sizeof(t.weaponGravity));
    {
        std::lock_guard guard(g_hitLock);
        for (const HitSeen& h : g_hits) {
            if (h.blow.target == person && h.tick && t.startTick - h.tick <= 2000 &&
                (!t.byMod || h.tick > t.hit.tick)) {
                t.byMod = true;
                t.hit = h;
            }
        }
        for (const KillShaped& k : g_shaped) {
            if (k.target == person && k.tick && t.startTick - k.tick <= 2000) {
                t.shapedKnown = true;
                t.shaped = k;
            }
        }
    }
    t.modKilled = t.byMod && t.hit.blow.killed;
    // His pose job: [person+0x278] + 0x40 (Jin's way; a lead for enemies), else by its place.
    Slot& slot = g_slots[si];
    uintptr_t palette = 0;
    ReadValue(person + kPalette, &palette);
    {
        std::lock_guard guard(slot.lock);
        slot.sample = Sample{};
        slot.foundN = 0;
        std::memcpy(slot.huntPlace, place, sizeof(place));
    }
    slot.jobs.store(0, std::memory_order_relaxed);
    slot.writes.store(0, std::memory_order_relaxed);
    slot.persisted.store(0, std::memory_order_relaxed);
    slot.writeCm.store(0.0f, std::memory_order_relaxed);
    slot.baseZ.store(NAN, std::memory_order_relaxed);
    const uintptr_t output = palette >= 0x10000 ? palette + kPaletteFirst : 1;  // 1: no match
    slot.output.store(output, std::memory_order_release);
    g_live.fetch_add(1, std::memory_order_relaxed);
    if (c.csv) OpenCsv();

    char hit[320];
    if (t.byMod) {
        const dismember::Blow& b = t.hit.blow;
        const float move = std::sqrt(b.move[0] * b.move[0] + b.move[1] * b.move[1] + b.move[2] * b.move[2]);
        std::snprintf(hit, sizeof(hit),
                      "%s by the mod (%s, swing %u, %.0f ms before): the blade at %.0f cm/s, the "
                      "hit carried %.0f cm/s along (%.2f %.2f %.2f), the %s at %.0f cm, %.1f of "
                      "%.1f health, power %.2f%s",
                      b.killed ? "KILLED" : "last hit (not a kill by its numbers)", b.via, b.swing,
                      static_cast<double>(t.startTick - t.hit.tick), t.hit.bladeSpeed, move,
                      move > 0.0f ? b.move[0] / move : 0.0f, move > 0.0f ? b.move[1] / move : 0.0f,
                      move > 0.0f ? b.move[2] / move : 0.0f,
                      dismember::PartName(dismember::PartAtHeight(b.height)), b.height, b.amount,
                      b.health, b.power, b.thrust ? ", a thrust" : "");
    } else {
        std::snprintf(hit, sizeof(hit), "no real hit of the mod's in the last 2 s: the game's "
                                        "(X, a finisher, an arrow, a gadget or another's)");
    }
    char shaped[200] = "";
    if (t.shapedKnown) {
        std::snprintf(shaped, sizeof(shaped), "; death_anims: %.0f cm/s (was %.0f), %s, tag %016llX",
                      t.shaped.shaped.now, t.shaped.shaped.was,
                      t.shaped.shaped.outChanged ? "out against the swing" : "out the ray's normal",
                      static_cast<unsigned long long>(t.shaped.tag));
    }
    Log("%s: %llX %s (life %d to %d) %.0f cm from Jin: %s%s; rig %u joints%s; corpse kind %d; "
        "action %u, animator's action %016llX; drawn weapon %llX; place %.0f %.0f %.0f, moving "
        "%.0f %.0f %.0f cm/s; his pose job is looked for at %llX",
        kName, static_cast<unsigned long long>(person), LifeName(to), from, to,
        jin && Read(jin + kPlace, jinPlace, sizeof(jinPlace)) ? Apart(place, jinPlace) : -1.0f,
        hit, shaped, t.rigCount,
        t.rigCount == static_cast<uint32_t>(dismember::kJinJoints) ? " (as Jin's)" : "",
        t.corpseKind0, t.action0, static_cast<unsigned long long>(t.animId0),
        static_cast<unsigned long long>(t.weapon), place[0], place[1], place[2],
        t.velocityStart[0], t.velocityStart[1], t.velocityStart[2],
        static_cast<unsigned long long>(output));
}

void SampleWeapon(Trace& t, float since, WeaponSample* out) {
    WeaponSample s;
    s.t = since;
    uintptr_t parent = 0;
    s.attached = !ReadValue(t.weapon + kParent, &parent) || parent != 0;
    int32_t kind = -1;
    s.kind = ReadValue(t.weapon + kMotionKind, &kind) ? kind : -1;
    float m[16];
    if (Read(t.weapon + kMatrix, m, sizeof(m))) s.z = m[14];
    Read(t.weapon + kLinear, s.v, sizeof(s.v));
    Read(t.weapon + kAngular, s.w, sizeof(s.w));
    if (t.wsN < kMostWeaponSamples) t.ws[t.wsN++] = s;
    *out = s;
}

void CloseSummary(Trace& t, float since) {
    Slot& slot = g_slots[t.slot];
    const uint32_t jobs = slot.jobs.load(std::memory_order_relaxed);
    t.jobsAtClose = jobs;
    t.closeAt = since;
    char trans[160] = "";
    size_t used = 0;
    for (int i = 0; i < t.transN && used < sizeof(trans) - 32; ++i) {
        const int n = std::snprintf(trans + used, sizeof(trans) - used, "%s%d->%d at %.2f s",
                                    i ? ", " : "", t.trans[i].from, t.trans[i].to, t.trans[i].t);
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    char changes[400] = "";
    used = 0;
    for (int i = 0; i < t.changeN && used < sizeof(changes) - 48; ++i) {
        const int n = std::snprintf(changes + used, sizeof(changes) - used, "%s%.2f s: %u %016llX",
                                    i ? ", " : "", t.changes[i].t, t.changes[i].action,
                                    static_cast<unsigned long long>(t.changes[i].id));
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    const float rootMoved = Apart(t.placeStart, t.placeNow);
    float along = NAN;
    if (t.byMod) {
        const float* m = t.hit.blow.move;
        const float flat = std::sqrt(m[0] * m[0] + m[1] * m[1]);
        if (flat > 1.0f) {
            along = ((t.placeNow[0] - t.placeStart[0]) * m[0] + (t.placeNow[1] - t.placeStart[1]) * m[1]) / flat;
        }
    }
    char anim[160];
    if (t.motion.samples < 2) {
        std::snprintf(anim, sizeof(anim), "the pose NOT sampled");
    } else if (t.motion.lastMove < 0.0f) {
        std::snprintf(anim, sizeof(anim), "the pose never moved (most %.1f cm per sample)", t.motion.most);
    } else {
        std::snprintf(anim, sizeof(anim), "the pose moved until %.2f s (the animation's end, a lead; "
                      "most %.1f cm per sample)%s",
                      t.motion.lastMove, t.motion.most,
                      since - t.motion.lastMove < 0.2f ? ", STILL MOVING" : "");
    }
    Log("%s: %llX after %.1f s: life %s; corpse kind %d (was %d); %s; root moved %.0f cm (%.0f along "
        "the hit); %u pose jobs (%.1f/s) of %u joints%s, first after %.2f s; palette = model x world "
        "in %d of %d samples (most %.1f cm apart); action changes: %s",
        kName, static_cast<unsigned long long>(t.person), since, trans, t.corpseKind, t.corpseKind0,
        anim, rootMoved, along, jobs, PerSecond(jobs, since), t.jobCount,
        t.hunted ? " (found by its place)" : "", t.firstJob, t.same, t.same + t.differ,
        t.mostApart, t.changeN ? changes : "none");
    if (t.weapon) {
        const Fall f = AnalyseFall(t.ws, t.wsN);
        char fall[300];
        DescribeFall(f, fall, sizeof(fall));
        char drop[96] = "no DROP_GADGET for him";
        if (t.dropped) {
            std::snprintf(drop, sizeof(drop), "DROP_GADGET(kind %d) at %.2f s from +0x%llX",
                          t.dropKind, t.dropAt, static_cast<unsigned long long>(t.dropCaller));
        }
        Log("%s: %llX's weapon %llX (%d samples): %s; %s; its +0x370 reads %.0f %.0f %.0f", kName,
            static_cast<unsigned long long>(t.person), static_cast<unsigned long long>(t.weapon),
            t.wsN, fall, drop, t.weaponGravity[0], t.weaponGravity[1], t.weaponGravity[2]);
    } else {
        Log("%s: %llX had no drawn weapon to follow (holder +0x9C8, drawn +0x2B8)", kName,
            static_cast<unsigned long long>(t.person));
    }
    if (g_csv) std::fflush(g_csv);
}

void EndTrace(Trace& t, float since, const char* why) {
    if (t.phase == Phase::Close) CloseSummary(t, since);  // ended early: what there is
    Slot& slot = g_slots[t.slot];
    const uint32_t jobs = slot.jobs.load(std::memory_order_relaxed);
    const uint32_t after = jobs - t.jobsAtClose;
    const float watched = since - t.closeAt;
    char still[120];
    if (t.lastJobsSeen < 0.0f) {
        std::snprintf(still, sizeof(still), "no pose job of his was ever seen");
    } else if (t.motion.lastMove >= 0.0f) {
        std::snprintf(still, sizeof(still), "%.1f s after the pose last moved (%.2f s)",
                      t.lastJobsSeen - t.motion.lastMove, t.motion.lastMove);
    } else {
        std::snprintf(still, sizeof(still), "the pose never seen moving");
    }
    Log("%s: %llX done (%s) at %.1f s: %u more pose jobs in %.1f s (%.1f/s); the last at %.1f s, "
        "%s",
        kName, static_cast<unsigned long long>(t.person), why, since, after, watched,
        PerSecond(after, watched), t.lastJobsSeen, still);
    if (g_csv) std::fflush(g_csv);
    FreeSlot(t.slot);
    t.phase = Phase::Off;
}

void StepTrace(Trace& t, const Config& c, double now) {
    const float since = static_cast<float>(now - t.start);
    Slot& slot = g_slots[t.slot];
    int32_t life = -1;
    if (!ReadValue(t.person + kLifeState, &life)) {
        EndTrace(t, since, "he is gone: his life state cannot be read");
        return;
    }
    if (life != t.life) {
        if (t.transN < kMostChanges) t.trans[t.transN++] = Transition{since, t.life, life};
        t.life = life;
    }
    Read(t.person + kPlace, t.placeNow, sizeof(t.placeNow));
    ReadValue(t.person + kCorpseKind, &t.corpseKind);
    const uint32_t jobs = slot.jobs.load(std::memory_order_relaxed);
    if (jobs && t.firstJob < 0.0f) t.firstJob = since;
    // No job at [person+0x278]+0x40 yet: look for one by its place.
    if (!jobs && since > 0.3f && !t.hunted && !slot.hunting.load(std::memory_order_relaxed)) {
        {
            std::lock_guard guard(slot.lock);
            std::memcpy(slot.huntPlace, t.placeNow, sizeof(t.placeNow));
            slot.foundN = 0;
        }
        slot.hunting.store(true, std::memory_order_release);
        g_hunts.fetch_add(1, std::memory_order_relaxed);
        if (!t.huntSaid) {
            t.huntSaid = true;
            Log("%s: %llX: no pose job writes [+0x278]+0x40 (%llX) in 0.3 s: looking for one by "
                "its place", kName, static_cast<unsigned long long>(t.person),
                static_cast<unsigned long long>(slot.output.load()));
        }
    }
    if (slot.hunting.load(std::memory_order_acquire)) {
        std::lock_guard guard(slot.lock);
        int best = -1;
        for (int i = 0; i < slot.foundN; ++i) {
            if (slot.foundCount[i] > 16 && (best < 0 || slot.foundCount[i] > slot.foundCount[best])) best = i;
        }
        if (best >= 0) {
            char list[160] = "";
            size_t used = 0;
            for (int i = 0; i < slot.foundN && used < sizeof(list) - 40; ++i) {
                const int n = std::snprintf(list + used, sizeof(list) - used, "%s%llX (%u)", i ? ", " : "",
                                            static_cast<unsigned long long>(slot.found[i]), slot.foundCount[i]);
                used += n > 0 ? static_cast<size_t>(n) : 0;
            }
            Log("%s: %llX: jobs near him: %s: following %llX", kName,
                static_cast<unsigned long long>(t.person), list,
                static_cast<unsigned long long>(slot.found[best]));
            slot.output.store(slot.found[best], std::memory_order_release);
            slot.hunting.store(false, std::memory_order_release);
            g_hunts.fetch_sub(1, std::memory_order_relaxed);
            t.hunted = true;
        } else if (since > 2.0f) {
            slot.hunting.store(false, std::memory_order_release);
            g_hunts.fetch_sub(1, std::memory_order_relaxed);
            t.hunted = true;  // no more tries
            Log("%s: %llX: no pose job found near him either (%d candidates)", kName,
                static_cast<unsigned long long>(t.person), slot.foundN);
        }
    }
    // Once a second: whether jobs still come.
    if (since - t.windowAt >= 1.0f) {
        if (jobs > t.jobsWindow) t.lastJobsSeen = since;
        t.jobsWindow = jobs;
        t.windowAt = since;
    }
    // The samples.
    const float every = 1.0f / c.hz;
    if (since - t.lastSample >= every) {
        t.lastSample = since;
        Sample s;
        {
            std::lock_guard guard(slot.lock);
            s = slot.sample;
        }
        const uintptr_t output = slot.output.load(std::memory_order_acquire);
        float keys[kKeys][3];
        float pelvisPalette[3] = {NAN, NAN, NAN};
        const bool fresh = s.serial && s.serial != t.lastSerial;
        if (fresh) {
            t.lastSerial = s.serial;
            t.jobCount = s.count;
            for (int k = 0; k < kKeys; ++k) ModelToWorld(s.world, s.key[k], keys[k]);
            t.motion.Add(since, keys);
            const bool writing = t.write == WriteStep::Writing;
            for (int k = 0; k < kKeys; ++k) {
                const int j = KeyIndex(s.count, k);
                float p[3];
                if (j < 0 || output < 0x10000 ||
                    !Read(output + static_cast<uintptr_t>(j) * 0x40 + 0x30, p, sizeof(p)) ||
                    !std::isfinite(keys[k][0] + keys[k][1] + keys[k][2])) {
                    continue;
                }
                if (k == 0) std::memcpy(pelvisPalette, p, sizeof(p));
                if (writing) {
                    if (k == 0) {
                        t.writeDz += p[2] - keys[k][2];
                        ++t.writeDzN;
                    }
                    continue;
                }
                const float d = Apart(p, keys[k]);
                if (k == 0) {
                    if (d < 1.0f) ++t.same;
                    else ++t.differ;
                }
                if (d > t.mostApart) t.mostApart = d;
            }
        } else {
            for (auto& k : keys) k[0] = k[1] = k[2] = NAN;
        }
        // Actions (leads): when they change.
        uint32_t action = 0;
        uint64_t id = 0;
        ReadActions(t.person, &action, &id);
        if ((action != t.actionNow || id != t.animIdNow) && t.changeN < kMostChanges) {
            t.changes[t.changeN++] = ActionChange{since, action, id};
        }
        t.actionNow = action;
        t.animIdNow = id;
        WeaponSample w;
        if (t.weapon && t.phase == Phase::Close) SampleWeapon(t, since, &w);
        if (g_csv && t.phase == Phase::Close) {
            std::fprintf(g_csv, "%llu,%llX,%.4f,%d,%u,%u,%.2f,%.2f,%.2f",
                         static_cast<unsigned long long>(GetTickCount64()),
                         static_cast<unsigned long long>(t.person), since, life, jobs, t.jobCount,
                         t.placeNow[0], t.placeNow[1], t.placeNow[2]);
            for (const auto& k : keys) std::fprintf(g_csv, ",%.2f,%.2f,%.2f", k[0], k[1], k[2]);
            const float spin = t.weapon ? Length3(w.w) : NAN;
            std::fprintf(g_csv, ",%.2f,%.2f,%.2f,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.3f\n",
                         pelvisPalette[0], pelvisPalette[1], pelvisPalette[2],
                         t.write == WriteStep::Writing ? 1 : 0, t.weapon ? (w.attached ? 1 : 0) : -1,
                         t.weapon ? w.kind : -1, t.weapon ? w.z : NAN, t.weapon ? w.v[0] : NAN,
                         t.weapon ? w.v[1] : NAN, t.weapon ? w.v[2] : NAN, spin);
        }
    }
    // The write test: once, on a corpse still for 0.5 s; 1 s long.
    if (c.writeCm > 0.0f && t.write == WriteStep::None && since > 1.0f && t.jobCount &&
        t.motion.StillSince(since, 0.5f)) {
        Sample s;
        {
            std::lock_guard guard(slot.lock);
            s = slot.sample;
        }
        slot.baseZ.store(s.key[0][2], std::memory_order_relaxed);
        slot.writes.store(0, std::memory_order_relaxed);
        slot.persisted.store(0, std::memory_order_relaxed);
        slot.writeCm.store(c.writeCm, std::memory_order_release);
        t.write = WriteStep::Writing;
        t.writeAt = since;
        Log("%s: %llX: the write test: raising his model pose %.0f cm at the hook for 1 s (look: "
            "does the body float up?)",
            kName, static_cast<unsigned long long>(t.person), c.writeCm);
    } else if (t.write == WriteStep::Writing && since - t.writeAt >= 1.0f) {
        slot.writeCm.store(0.0f, std::memory_order_release);
        t.write = WriteStep::Done;
        const float dz = t.writeDzN ? static_cast<float>(t.writeDz / t.writeDzN) : NAN;
        const bool stuck = t.writeDzN && std::fabs(dz - c.writeCm) < 0.25f * c.writeCm;
        Log("%s: %llX: the write test: %u writes, %u images still had the last one (not rebuilt); "
            "the palette's pelvis %.1f cm above the hook's pose (of %.0f, %d samples): %s",
            kName, static_cast<unsigned long long>(t.person), slot.writes.load(), slot.persisted.load(),
            dz, c.writeCm, t.writeDzN,
            stuck ? "the write STUCK (nothing after the hook undid it)"
                  : t.writeDzN ? "the write did NOT reach the palette as written"
                               : "nothing to compare (no samples)");
    }
    if (t.phase == Phase::Close && since >= c.seconds) {
        CloseSummary(t, since);
        t.phase = Phase::Watch;
        t.lastWatchLog = since;
    } else if (t.phase == Phase::Watch) {
        if (since - t.lastWatchLog >= 5.0f) {
            t.lastWatchLog = since;
            const uint64_t last = slot.lastJob.load(std::memory_order_relaxed);
            Log("%s: %llX at %.0f s: %u pose jobs since %.0f s; the last %llu ms ago; the pose %s",
                kName, static_cast<unsigned long long>(t.person), since, jobs - t.jobsAtClose,
                t.closeAt, static_cast<unsigned long long>(last ? GetTickCount64() - last : 0),
                t.motion.StillSince(since, 1.0f) ? "still" : "moving");
        }
        uintptr_t palette = 0;
        if (since >= c.seconds + c.watch) {
            EndTrace(t, since, "the watch is over");
        } else if (!ReadValue(t.person + kPalette, &palette) || palette < 0x10000) {
            EndTrace(t, since, "his palette is gone");
        }
    }
}

void TakeDrops(double now) {
    Drop drops[16];
    int n = 0;
    {
        std::lock_guard guard(g_dropLock);
        n = g_dropCount;
        std::memcpy(drops, g_drops, sizeof(Drop) * static_cast<size_t>(n));
        g_dropCount = 0;
    }
    for (int i = 0; i < n; ++i) {
        const Drop& d = drops[i];
        bool traced = false;
        for (Trace& t : g_traces) {
            if (t.phase == Phase::Off || t.person != d.owner) continue;
            traced = true;
            if (!t.dropped) {
                t.dropped = true;
                t.dropAt = static_cast<float>(now - t.start);
                t.dropKind = d.kind;
                t.dropCaller = d.caller;
            }
        }
        Log("%s: DROP_GADGET(holder %llX of %llX, kind %d) from +0x%llX%s", kName,
            static_cast<unsigned long long>(d.holder), static_cast<unsigned long long>(d.owner),
            d.kind, static_cast<unsigned long long>(d.caller), traced ? " (a traced death)" : "");
    }
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    g_base = base;
    g_dir = dir;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: the game's .text NOT read: no DROP_GADGET hook (the probe still runs)", kName);
        g_installed.store(true, std::memory_order_release);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(textBegin) + textSize ||
            rva < textBegin) {
            return nullptr;
        }
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto find = [&](const char* pattern) -> uint32_t {
        sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = sigs::Parse(pattern, p)
                             ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin),
                                             textSize, p, where, 2)
                             : 0;
        return n == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
    };
    g_found = Locate(fetch, find);
    Log("%s: %s %s (+0x%X%s)", kName, kDropGadget.name, g_found.dropGadget ? "found" : "NOT found",
        g_found.dropGadget ? g_found.dropGadget : kDropGadget.rva,
        g_found.dropGadget && g_found.dropGadget != kDropGadget.rva ? ", by its signature" : "");
    if (g_found.dropGadget) {
        g_dropHook = safetyhook::create_mid(reinterpret_cast<void*>(base + g_found.dropGadget),
                                            &OnDropGadget);
    }
    Log("%s: the DROP_GADGET hook %s; the corpses' poses come from the pose hook +0xB2E6AC "
        "(ModelPoseDone, the camera's)",
        kName, g_dropHook ? "installed (log only)" : "NOT installed: weapon drops are not tied to it");
    g_installed.store(true, std::memory_order_release);
}

void Remove() {
    g_dropHook = {};
    for (int i = 0; i < kMostTraces; ++i) FreeSlot(i);
    CloseCsv();
}

void SetFile(bool exists, const std::string& text) {
    const Config next = Parse(exists, text);
    std::lock_guard guard(g_lock);
    if (g_saidProbe && next == g_config) return;
    g_saidProbe = true;
    g_config = next;
    char words[320];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (death_probe.txt)" : " (no death_probe.txt)");
}

void SetAnimsFile(bool exists, const std::string& text) {
    const Anims next = ParseAnims(exists, text);
    std::lock_guard guard(g_lock);
    if (g_saidAnims && next == g_anims) return;
    g_saidAnims = true;
    g_anims = next;
    char words[320];
    DescribeAnims(next, words, sizeof(words));
    Log("%s: %s%s", kAnimsName, words,
        exists ? " (death_anims.txt)" : " (no death_anims.txt: the defaults)");
}

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

Anims CurrentAnims() {
    std::lock_guard guard(g_lock);
    return g_anims;
}

void NoteHit(const dismember::Blow& blow, float bladeSpeed) {
    if (!blow.target || blow.ally || blow.animal) return;
    std::lock_guard guard(g_hitLock);
    HitSeen& h = g_hits[g_hitNext];
    g_hitNext = (g_hitNext + 1) % kHitsKept;
    h.blow = blow;
    h.bladeSpeed = bladeSpeed;
    h.tick = GetTickCount64();
}

void ShapeKill(uintptr_t target, uintptr_t weapon, const float raw[3], float speed[4],
               float out[4], uint64_t* tag) {
    const Anims a = CurrentAnims();
    if (!a.on) return;
    const Shaped s = ShapeKillingHit(a, raw, speed, out);
    uint64_t chosen = 0;
    if (a.tag == Tag::Heavy || a.tag == Tag::Light) {
        chosen = enemydefend::HitTag(weapon, heavy::KeyFor(a.tag == Tag::Heavy));
    } else if (a.tag == Tag::Hash) {
        chosen = a.hash;
    }
    const uint64_t was = tag ? *tag : 0;
    if (chosen && tag) *tag = chosen;
    Log("%s: the mod's killing hit on %llX: %.0f cm/s (was %.0f), out %s, tag %016llX (%s; was "
        "%016llX)",
        kAnimsName, static_cast<unsigned long long>(target), s.now, s.was,
        s.outChanged ? "against the swing" : "the ray's normal",
        static_cast<unsigned long long>(chosen ? chosen : was), TagName(a.tag),
        static_cast<unsigned long long>(was));
    std::lock_guard guard(g_hitLock);
    KillShaped& k = g_shaped[g_shapedNext];
    g_shapedNext = (g_shapedNext + 1) % kHitsKept;
    k.target = target;
    k.shaped = s;
    k.tag = chosen ? chosen : was;
    k.tick = GetTickCount64();
}

void Step(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    const Config c = Current();
    const double now = Seconds();
    const uint64_t tick = GetTickCount64();
    if (!c.on) {
        if (g_wasOn) {
            g_wasOn = false;
            for (Trace& t : g_traces) {
                if (t.phase != Phase::Off) EndTrace(t, static_cast<float>(now - t.start), "the probe was turned off");
            }
            for (Watched& w : g_watched) w = Watched{};
            CloseCsv();
        }
        return;
    }
    g_wasOn = true;
    // The living hostile people near Jin, 5 times a second, and those the mod hit.
    if (tick - g_lastScan >= 200) {
        g_lastScan = tick;
        debugtools::NearFoe foes[48];
        const int n = debugtools::AllFoesNear(foes, 48, c.range, nullptr);
        for (int i = 0; i < n; ++i) Watch(foes[i].who, tick);
        {
            std::lock_guard guard(g_hitLock);
            for (const HitSeen& h : g_hits) {
                if (h.tick && tick - h.tick <= 1000) Watch(h.blow.target, tick);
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
            if (life >= 2 && w.life >= 0 && w.life < 2) StartTrace(w.person, w.life, life, c, jin);
            w.life = life;
        }
        bool traced = false;
        for (const Trace& t : g_traces) traced = traced || (t.phase != Phase::Off && t.person == w.person);
        if (!traced && (life >= 2 || tick - w.seen > 5000)) w = Watched{};
    }
    TakeDrops(now);
    for (Trace& t : g_traces) {
        if (t.phase != Phase::Off) StepTrace(t, c, now);
    }
}

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_live.load(std::memory_order_relaxed) == 0) return;
    for (Slot& slot : g_slots) {
        const uintptr_t o = slot.output.load(std::memory_order_acquire);
        if (o && o == output) {
            Matched(slot, job, joints);
            return;
        }
    }
    if (g_hunts.load(std::memory_order_relaxed) > 0) Hunt(job, output);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "deathprobe"; }
    // death_probe.txt / death_anims.txt: DROP_GADGET's log-only hook.
    bool Install(const feature::InstallCtx& c) override {
        deathprobe::Install(c.base, c.dir);
        return true;
    }
    void Remove() override {
        deathprobe::Remove();
    }
    // The image's body block (P5): enemies dying near Jin, traced.
    void OnBody(const feature::BodyCtx& c) override {
        deathprobe::Step(c.jin);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // death_probe.txt (off without it) and death_anims.txt (on without it): deaths traced,
        // and the mod's killing hits with the blade's real speed (DeathProbe.h).
        for (const bool anims : {false, true}) {
            switches::Stream file(v.Dir(), (anims ? L"death_anims.txt" : L"death_probe.txt"));
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            if (anims) {
                deathprobe::SetAnimsFile(exists, text);
            } else {
                deathprobe::SetFile(exists, text);
            }
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::deathprobe
