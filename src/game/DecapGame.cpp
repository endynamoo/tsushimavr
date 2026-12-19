#include "game/DecapGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <mutex>

#include "common/Log.h"
#include "game/HeapWatchGame.h"
#include "game/BlockHit.h"     // GameTimeScale
#include "game/BloodGame.h"    // Bloodless (blood.txt none)
#include "game/DeathProbe.h"   // the job's and the person's offsets
#include "game/Dismember.h"    // kHeadJoint
#include "game/GashGame.h"     // NeckSpots
#include "game/GroundRay.h"    // CastSolid
#include "game/RagdollDrive.h" // Clock
#include "game/RigMapGame.h"   // HisNamesFor: his names while the heroine's model is worn

// The flying head (Decap.h has the rules; docs/DECAPITATION.md the research).
namespace tsv::decap {
namespace {

using deathprobe::kJobCount;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;
using deathprobe::kPlace;

constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;  // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr int kMostRigJoints = 1024;
constexpr int kJinJoints = 655;
constexpr int kJinLastHead = 493;       // Jin's last head joint (HitReact.h kJinLastHead)
constexpr int kSlots = 8;
constexpr float kStall = 0.25f;         // s of wall time with no job: the clock stands (a pause)
constexpr uint64_t kFirstJobMs = 150;   // no job of his this soon after the cut: not flown
constexpr float kRayAbove = 80.0f;      // cm above the cut, down to kRayBelow under his feet
constexpr float kRayBelow = 300.0f;
constexpr float kGroundBelowFeet = 150.0f, kGroundAboveFeet = 100.0f;  // a ray's ground outside: his feet's
constexpr int kMostHides = 16;
constexpr int kMostBleeds = 8;

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
// A write that did not show in his palette: no more flights until the game restarts.
std::atomic<bool> g_demoted{false};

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

bool RigOf(uintptr_t person, int32_t* count, uintptr_t* hashes) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
           ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, count) && *count > 0 &&
           *count <= kMostRigJoints && ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

// His world joint (the palette: joint i is entry i + 1).
bool JointWorld(uintptr_t person, int joint, float out[3]) {
    uintptr_t palette = 0;
    return joint >= 0 && ReadValue(person + kPalette, &palette) &&
           Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, out, 12) &&
           std::isfinite(out[0] + out[1] + out[2]);
}

// Jin's last head joint's name (his joint 493), the end of the head block on any rig.
// And Jin's head (his skull's subtree, 17..493) and neck (12..16) by name, sorted (Decap.h Classify).
uintptr_t g_jin = 0;
uint64_t g_lastHash = 0;
constexpr int kJinNeck = 12, kJinSkull = 17;
constexpr int kJinHeads = kJinLastHead - kJinSkull + 1;  // 477
constexpr int kJinNecks = kJinSkull - kJinNeck;          // 5
uint64_t g_jinHead[kJinHeads] = {};
uint64_t g_jinNeck[kJinNecks] = {};
void LearnJin(uintptr_t jin) {
    if (!jin || (jin == g_jin && g_lastHash)) return;
    g_jin = jin;
    g_lastHash = 0;
    int32_t count = 0;
    uintptr_t hashes = 0;
    const bool read = RigOf(jin, &count, &hashes);
    if (read) rigmap::HisNamesFor(&count, &hashes);  // the heroine's rig worn: the hero's own names
    if (read && count == kJinJoints &&
        Read(hashes + static_cast<uintptr_t>(kJinSkull) * 8, g_jinHead, sizeof(g_jinHead)) &&
        Read(hashes + static_cast<uintptr_t>(kJinNeck) * 8, g_jinNeck, sizeof(g_jinNeck))) {
        g_lastHash = g_jinHead[kJinHeads - 1];
        std::sort(std::begin(g_jinHead), std::end(g_jinHead));
        std::sort(std::begin(g_jinNeck), std::end(g_jinNeck));
    }
    Log("%s: Jin's head by name: %d head joints (17-493, his skull's subtree), %d neck joints (12-16), the last "
        "%016llX (%d joints)%s",
        kName, kJinHeads, kJinNecks, static_cast<unsigned long long>(g_lastHash), count,
        g_lastHash ? "" : ": NOT read, no head can fly");
}

int IndexOf(uintptr_t hashes, int32_t count, uint64_t h) {
    static uint64_t all[kMostRigJoints];
    if (!h || count <= 0 || count > kMostRigJoints || !Read(hashes, all, static_cast<size_t>(count) * 8)) return -1;
    for (int i = 0; i < count; ++i) {
        if (all[i] == h) return i;
    }
    return -1;
}

int LowestNeck(uintptr_t hashes, int32_t count, int skull, int fallback) {
    static uint64_t all[kMostRigJoints];
    if (skull <= 0 || count <= 0 || count > kMostRigJoints || !Read(hashes, all, static_cast<size_t>(count) * 8)) {
        return fallback;
    }
    int low = -1;
    for (int i = 0; i < skull && i < count; ++i) {
        for (const uint64_t h : dismember::kNeckJoints) {
            if (all[i] == h && low < 0) low = i;
        }
    }
    return low >= 0 ? low : fallback;
}

// The highest joint named as the spine or chest below `below` (the spray's joint on the body: the
// neck's own joints are collapsed), or -1.
inline constexpr uint64_t kChestJoints[] = {
    dismember::GameHash("c_spine5"), dismember::GameHash("c_spine4"), dismember::GameHash("c_spine3"),
    dismember::GameHash("c_chest"),  dismember::GameHash("c_spine2")};
uint64_t ChestJoint(uintptr_t hashes, int32_t count, int below, int* index) {
    static uint64_t all[kMostRigJoints];
    *index = -1;
    if (below <= 0 || count <= 0 || count > kMostRigJoints || !Read(hashes, all, static_cast<size_t>(count) * 8)) {
        return 0;
    }
    for (const uint64_t want : kChestJoints) {
        for (int i = below - 1; i >= 0; --i) {
            if (all[i] == want) {
                *index = i;
                return want;
            }
        }
    }
    return 0;
}

// --- The spray (the game's blood particle systems) -------------------------------------------------
//
// [static, build v1053.9.1110.1020, disassembled 2026-12-11]
//   SET_WEAPON_BLOOD_PSYS (+0xCF30C0 -> +0x657660 -> +0x635FC0) stores a particle system in the
//   blood manager's table (+0x14ACE68, +0x88 + i * 8; the lea at +0x657665 names it). The blood
//   manager's event +0x636610(manager, ., person, ., kind 0..8) ends (+0x637490) with the kind's
//   psys of that table started on the person: +0x5A3760(psys, 0x102, 0) makes the instance,
//   +0x849830(it, person, 0x20) puts it on him, +0x74D730(it, -1) starts it; it plays out on its own.
//   DISMEMBER puts its piece on one of his joints instead (+0x68F7A6): +0x58AD60(person, joint's
//   name hash) gives the joint's index, +0x93E340(it, person, index, 0x13) attaches it there. The
//   spray is the event's own three calls with that joint attach: the game's blood effect on his
//   upper chest at the neck, and on the flying head's skull.
struct SprayCode {
    uint32_t setter = 0x657660, store = 0x635FC0, make = 0x5A3760, index = 0x58AD60, attach = 0x93E340,
             start = 0x74D730;
    uintptr_t manager = 0;  // the blood manager (absolute)
    bool ok = false;
};
SprayCode g_spray;
uint32_t g_imageSize = 0;  // the image's size (its headers), for Playable
bool g_sprayFaulted = false;  // the camera's
bool g_sprayTableSaid = false;

bool Matches(uintptr_t at, const char* pattern) {
    uint8_t code[48] = {};
    if (!Read(at, code, sizeof(code))) return false;
    size_t i = 0;
    for (const char* p = pattern; *p;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (p[0] == '?') {
            p += 2;
        } else {
            const unsigned v = static_cast<unsigned>(std::strtoul(std::string(p, 2).c_str(), nullptr, 16));
            if (i >= sizeof(code) || code[i] != v) return false;
            p += 2;
        }
        ++i;
    }
    return true;
}

void FindSpray(uintptr_t base) {
    SprayCode& c = g_spray;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (ReadValue(base, &dos) && ReadValue(base + static_cast<uintptr_t>(dos.e_lfanew), &nt)) {
        g_imageSize = nt.OptionalHeader.SizeOfImage;
    }
    const bool setter = Matches(base + c.setter, "4C 8B C2 8B D1 48 8D 0D ?? ?? ?? ?? E9");
    const bool store = Matches(base + c.store, "48 63 C2 4C 89 84 C1 88 00 00 00 C3");
    const bool make = Matches(base + c.make, "48 89 74 24 10 57 48 83 EC 20 48 8B 01 48 63 F2 49 8B D0 FF 90 C0 01 00 00");
    const bool index = Matches(base + c.index, "40 53 48 83 EC 20 48 8B 81 80 05 00 00 48 8B DA");
    const bool attach = Matches(base + c.attach, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 41 8B E9 "
                                                 "41 8B F0 48 8B FA 48 8B D9");
    const bool start = Matches(base + c.start, "48 89 5C 24 08 57 48 83 EC 20 0F B6 81 E2 00 00 00 8B FA 48 8B D9");
    int32_t rel = 0;
    if (setter && ReadValue(base + c.setter + 8, &rel)) c.manager = base + c.setter + 12 + rel;
    c.ok = setter && store && make && index && attach && start && c.manager && g_imageSize;
    Log("%s: the spray's code %s (the blood psys table's setter +0x%X %s, store +0x%X %s, make +0x%X %s, joint "
        "index +0x%X %s, joint attach +0x%X %s, start +0x%X %s; the blood manager +0x%llX)%s",
        kName, c.ok ? "found" : "NOT found", c.setter, setter ? "ok" : "NOT", c.store, store ? "ok" : "NOT", c.make,
        make ? "ok" : "NOT", c.index, index ? "ok" : "NOT", c.attach, attach ? "ok" : "NOT", c.start,
        start ? "ok" : "NOT", static_cast<unsigned long long>(c.manager ? c.manager - base : 0),
        c.ok ? "" : ": no spray (the decals still bleed)");
}

// The table's psys for `kind` (-1: the first set), checked to be a particle system (kind 0x3C8 at
// +0x10). `*used` the entry. 0 when none.
//
// Bout 303: every entry set (0, 2-4, 6-8) failed the psys resource's kind check (0x3C8 at +0x10, name
// 0 at +0x18): the table does not hold the psys resource itself but an object the game makes its
// instance from through its own vtable (+0x5A3760: `call [vtable + 0x1C0]`). So an entry is taken as
// the game takes it: an object whose vtable lies in the image and whose +0x1C0 is the image's code.
bool Playable(uintptr_t entry, uintptr_t* vtable) {
    uintptr_t vt = 0, make = 0;
    *vtable = 0;
    if (entry < 0x10000 || !ReadValue(entry, &vt) || vt < g_base || vt - g_base >= g_imageSize ||
        !ReadValue(vt + 0x1C0, &make) || make < g_base || make - g_base >= g_imageSize) {
        return false;
    }
    *vtable = vt;
    return true;
}

uintptr_t SprayPsys(int kind, int* used) {
    *used = -1;
    if (!g_spray.ok) return 0;
    for (int i = kind < 0 ? 0 : kind; i <= (kind < 0 ? 8 : kind); ++i) {
        uintptr_t entry = 0, vt = 0;
        if (ReadValue(g_spray.manager + 0x88 + static_cast<uintptr_t>(i) * 8, &entry) && Playable(entry, &vt)) {
            *used = i;
            return entry;
        }
    }
    return 0;
}

// The table, once, for the log (which entry is which is learned in the headset: `spray_kind`).
void SayTable() {
    if (g_sprayTableSaid || !g_spray.ok) return;
    g_sprayTableSaid = true;
    char line[800];
    size_t used = 0;
    line[0] = '\0';
    for (int i = 0; i < 9 && used + 64 < sizeof(line); ++i) {
        uintptr_t entry = 0, vt = 0;
        int32_t type = 0;
        ReadValue(g_spray.manager + 0x88 + static_cast<uintptr_t>(i) * 8, &entry);
        const bool playable = Playable(entry, &vt);
        if (entry >= 0x10000) ReadValue(entry + 0x10, &type);
        const int n = std::snprintf(line + used, sizeof(line) - used, "%s%d:%s(vtable +0x%llX, +0x10 %X)", i ? " " : "",
                                    i, entry < 0x10000 ? "none" : playable ? "PLAYABLE" : "not playable",
                                    static_cast<unsigned long long>(vt ? vt - g_base : 0), type);
        used += n > 0 ? static_cast<size_t>(n) : 0;
    }
    Log("%s: the game's blood psys table (blood manager +0x88, by kind 0-8): %s", kName, line);
}

using MakeFn = uintptr_t(__fastcall*)(uintptr_t psys, int32_t kind, uintptr_t zero);
using IndexFn = int32_t(__fastcall*)(uintptr_t person, uint64_t joint);
using AttachFn = void(__fastcall*)(uintptr_t object, uintptr_t person, int32_t index, int32_t flags);
using StartFn = void(__fastcall*)(uintptr_t object, int32_t mode);

// 1 started, 0 no joint of that name on him or no instance made, -1 a fault.
int CallSpray(uintptr_t psys, uintptr_t person, uint64_t joint) {
    __try {
        const int32_t index = reinterpret_cast<IndexFn>(g_base + g_spray.index)(person, joint);
        if (index < 0) return 0;
        const uintptr_t object = reinterpret_cast<MakeFn>(g_base + g_spray.make)(psys, 0x102, 0);
        if (!object) return 0;
        reinterpret_cast<AttachFn>(g_base + g_spray.attach)(object, person, index, 0x13);
        reinterpret_cast<StartFn>(g_base + g_spray.start)(object, -1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// One spray on `person` at `joint` (a name hash). `why` the reason when none.
bool Spray(const Settings& s, uintptr_t person, uint64_t joint, char* why, size_t size) {
    if (!s.spray) return std::snprintf(why, size, "`head_spray off`"), false;
    if (blood::Bloodless()) return std::snprintf(why, size, "bloodless (blood.txt none)"), false;
    if (!g_spray.ok) return std::snprintf(why, size, "the spray's code was not found"), false;
    if (g_sprayFaulted) return std::snprintf(why, size, "the spray faulted earlier"), false;
    if (!joint) return std::snprintf(why, size, "no joint for it"), false;
    SayTable();
    int used = -1;
    const uintptr_t psys = SprayPsys(s.sprayKind, &used);
    if (!psys) return std::snprintf(why, size, "no playable blood psys in the table (kind %d)", s.sprayKind), false;
    const int r = CallSpray(psys, person, joint);
    if (r < 0) {
        g_sprayFaulted = true;
        Log("%s: the spray FAULTED on %llX (psys %d): no more sprays until the game restarts", kName,
            static_cast<unsigned long long>(person), used);
        return std::snprintf(why, size, "the spray FAULTED"), false;
    }
    if (r == 0) return std::snprintf(why, size, "his joint %016llX not found, or no instance made",
                                     static_cast<unsigned long long>(joint)), false;
    std::snprintf(why, size, "blood psys %d", used);
    return true;
}

// --- The slots ------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Flying, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};   // his job's output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};  // the camera says: stop writing
    std::mutex lock;                    // all below
    // Set when taken (the camera).
    State state = State::Free;
    uintptr_t person = 0;
    int32_t count = 0;
    Block block;
    Flight flight;
    float launchAt[3] = {};
    bool collapse = true;
    uint64_t takeTick = 0;
    // The hook's own.
    ragdoll::Clock clock;
    bool started = false;
    float shift[3] = {};  // the skull's place at the first job less the planned start
    float age = 0.0f;
    int headJoints = 0;
    uint8_t role[kMostBlock] = {};  // Decap.h Role, by name at the take, extras placed at the first job
    int named = 0;                  // joints named as Jin's head
    int extrasFlew = 0, extrasStayed = 0, farStayed = 0;
    Rigid rigid[kMostBlock];
    float buf[kMostBlock * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, writes = 0, refused = 0;
    uint64_t lastJobTick = 0;
    bool wrote = false;
    float writtenSkull[3] = {}, earlierSkull[3] = {}, gameSkull[3] = {};
    char why[160] = "";
    // The camera's own.
    bool landSaid = false, restSaid = false;
};
Slot g_slots[kSlots];
std::atomic<int> g_active{0};

StickCheck g_check;  // the camera's
bool g_checkSaid = false;

struct Hide {
    uintptr_t person = 0;
    char why[160] = "";
};
Hide g_hides[kMostHides];  // the camera's
int g_hideCount = 0;

struct Bleeding {
    uintptr_t person = 0;
    int joint = -1;  // the stump's joint
    uint64_t start = 0;
    int next = 1, pulses = 0, placed = 0;
    char last[96] = "";
    // The spray (Settings.spray): on his chest's joint, and on the flying head's skull for the
    // first kTrailPulses pulses.
    Settings s;
    uint64_t chest = 0, skull = 0;
    bool spray = false, trail = false;
    int sprays = 0, trails = 0, tried = 0;
    char sprayWhy[96] = "";
};
constexpr int kTrailPulses = 3;
Bleeding g_bleeds[kMostBleeds];  // the camera's

void QueueHide(uintptr_t person, const char* why) {
    if (!person) return;
    for (int i = 0; i < g_hideCount; ++i) {
        if (g_hides[i].person == person) return;
    }
    if (g_hideCount >= kMostHides) {
        Log("%s: %llX: the hide queue is full: his head stays on his neck (%s)", kName,
            static_cast<unsigned long long>(person), why);
        return;
    }
    Hide& h = g_hides[g_hideCount++];
    h.person = person;
    std::snprintf(h.why, sizeof(h.why), "%s", why);
}

void Free(int i) {
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    s.state = State::Free;
    s.person = 0;
}

// Still the man we took: his palette where it was.
bool StillThere(uintptr_t person, uintptr_t output) {
    uintptr_t palette = 0;
    return ReadValue(person + kPalette, &palette) && palette + kPaletteFirst == output;
}

void GiveBack(Slot& s, const char* why) {
    s.state = State::Released;
    std::snprintf(s.why, sizeof(s.why), "%s", why);
}

// --- The hook's side ------------------------------------------------------------------------------

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Flying) return;
    ++s.jobs;
    s.lastJobTick = GetTickCount64();
    uint64_t countField = 0;
    float world[16];
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, world, sizeof(world))) {
        GiveBack(s, "his job could not be read");
        return;
    }
    if (static_cast<int32_t>(countField) != s.count) {
        GiveBack(s, "his job's joint count is not his rig's");
        return;
    }
    // Written: his joints low .. last. From `first` (index `mv` here) they move with the head.
    const int n = s.block.size();
    const int mv = s.block.first - s.block.low;
    const int moved = s.block.moved();
    const int skull = s.block.skull - s.block.low;
    const uintptr_t at = joints + static_cast<uintptr_t>(s.block.low) * 0x40;
    if (n <= 0 || n > kMostBlock || !Read(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his head block could not be read");
        return;
    }
    float gameSkull[3];
    ModelToWorld(world, s.buf + static_cast<size_t>(skull) * 16 + 12, gameSkull);
    if (!s.started) {
        // The head as it was at the cut, in the world: each joint's rows and its place from the
        // skull's. From here on the body may fall as it will; the head is the flight's.
        // Which joints fly (Decap.h, bout 303): Jin's head names within kNearSkullCm of his skull,
        // and his own extras above the neck's middle near the skull; the rest stay with his body.
        const float* base = s.buf + 12;  // his neck's lowest joint (the block's `low`)
        const float* skullAt = s.buf + static_cast<size_t>(skull) * 16 + 12;
        s.headJoints = 0;
        for (int i = mv; i < n; ++i) {
            const float* p = s.buf + static_cast<size_t>(i) * 16 + 12;
            if (!std::isfinite(p[0] + p[1] + p[2])) {
                std::snprintf(s.why, sizeof(s.why), "joint %d of his head block has no place", s.block.low + i);
                s.state = State::Released;
                return;
            }
            Role r = static_cast<Role>(s.role[i]);
            if (r == Role::Extra) {
                const bool head = ExtraIsHead(p, base, skullAt);
                r = head ? Role::Head : Role::Stay;
                ++(head ? s.extrasFlew : s.extrasStayed);
            } else if (r == Role::Head && i != skull && Apart(p, skullAt) > kNearSkullCm) {
                r = Role::Stay;
                ++s.farStayed;
            }
            s.role[i] = static_cast<uint8_t>(r);
            if (r == Role::Head) ++s.headJoints;
        }
        const int namedNear = s.headJoints - s.extrasFlew;
        if (namedNear < static_cast<int>(kLeastHeadShare * static_cast<float>(s.named))) {
            std::snprintf(s.why, sizeof(s.why),
                          "the head block %d-%d is not a head (%d of %d joints named as Jin's head within %.0f cm "
                          "of his skull)",
                          s.block.first, s.block.last, namedNear, s.named, kNearSkullCm);
            s.state = State::Released;
            return;
        }
        for (int i = mv; i < n; ++i) {
            const Role r = static_cast<Role>(s.role[i]);
            if (r == Role::Head || r == Role::Neck) {
                ToRigid(world, s.buf + static_cast<size_t>(i) * 16, gameSkull, &s.rigid[i]);
            }
        }
        for (int k = 0; k < 3; ++k) s.shift[k] = gameSkull[k] - s.launchAt[k];
        s.started = true;
        s.clock = ragdoll::Clock{};
        s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    } else {
        s.age += s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    }
    float pos[3], angle = 0.0f;
    At(s.flight, s.age, pos, &angle);
    for (int k = 0; k < 3; ++k) pos[k] += s.shift[k];
    // P: the body's side of the cut, the lowest neck joint where the game has it this job.
    float body[3];
    std::memcpy(body, s.buf + 12, sizeof(body));
    for (int i = mv; i < n; ++i) {
        const Role r = static_cast<Role>(s.role[i]);
        if (r != Role::Head && r != Role::Neck) continue;  // stays: the game's own, written back as read
        if (!FromRigid(world, s.rigid[i], pos, s.flight.axis, angle, s.buf + static_cast<size_t>(i) * 16)) {
            ++s.refused;
            return;  // nothing written this job
        }
    }
    if (s.collapse) {
        tsv::heapwatch::Event("decap: the seam collapse written (pose job)");
        // Q: the head's neck, the moved first joint's place.
        float neck[3];
        std::memcpy(neck, s.buf + static_cast<size_t>(mv) * 16 + 12, sizeof(neck));
        for (int i = 0; i < n; ++i) {
            const Role r = static_cast<Role>(s.role[i]);
            if (r == Role::Body) Collapse(s.buf + static_cast<size_t>(i) * 16, body);
            else if (r == Role::Neck) Collapse(s.buf + static_cast<size_t>(i) * 16, neck);
        }
    }
    if (s.giveBack.load(std::memory_order_relaxed)) return;
    if (!Write(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his model pose could not be written");
        return;
    }
    ++s.writes;
    s.wrote = true;
    std::memcpy(s.earlierSkull, s.writtenSkull, sizeof(s.earlierSkull));
    std::memcpy(s.writtenSkull, pos, sizeof(pos));
    std::memcpy(s.gameSkull, gameSkull, sizeof(gameSkull));
}

}  // namespace

// --- The game's thread ----------------------------------------------------------------------------

void Install(uintptr_t base) {
    g_base = base;
    FindSpray(base);
    fragment::Install(base);
    g_installed.store(true, std::memory_order_release);
}

void HideLater(uintptr_t person, const char* why) { QueueHide(person, why); }

void Remove() {
    fragment::Remove();
    for (int i = 0; i < kSlots; ++i) {
        g_slots[i].giveBack.store(true, std::memory_order_relaxed);
        Free(i);
    }
    g_installed.store(false, std::memory_order_release);
}

bool CanFly(const Settings& s, char* why, size_t size) {
    const char* no = !g_installed.load(std::memory_order_acquire) ? "the flight's code is not in"
                     : s.fly != Fly::Puppet                       ? "not `head_fly puppet`"
                     : g_demoted.load(std::memory_order_relaxed)
                         ? "an earlier flight's write did not show (until the game restarts)"
                         : nullptr;
    if (no) std::snprintf(why, size, "%s", no);
    return no == nullptr;
}

// The flight for a neck kill (both ways a head flies): the launch from his skull now, along the
// blade and away from the player, and one ray at the planned landing for the ground there. False
// (the reason in `ground`) when his skull's place is not read.
bool PlanFlight(const Cut& cut, const Settings& s, uintptr_t ignore, int skull, Launch* l, Flight* f, float* speed,
                char* ground, size_t size) {
    if (!JointWorld(cut.person, skull, l->at)) {
        std::snprintf(ground, size, "his skull's place is not read");
        return false;
    }
    // dismember (2026-12-14): away from the player across the ground when the blade gives no way
    // (Kage-Kubi's kill), never down into his chest (LaunchVelocity's `away`).
    float away[3] = {1.0f, 0.0f, 0.0f};
    {
        float him[3] = {}, jin[3] = {};
        if (ReadValue(cut.person + kPlace, &him) && cut.jin && ReadValue(cut.jin + kPlace, &jin)) {
            away[0] = him[0] - jin[0];
            away[1] = him[1] - jin[1];
        }
    }
    *speed = LaunchVelocity(s, cut.move, l->vel, away);
    SpinAxis(l->vel, cut.blade, cut.move, l->axis);
    const float swing = Length(cut.move);
    const float strength = std::clamp(std::isfinite(swing) ? swing / 1000.0f : 0.0f, 0.25f, 1.25f);
    l->spin = s.spin * strength * kDegree;
    l->most = s.flyMost;
    l->pop = s.pop;
    l->popS = static_cast<float>(s.popMs) / 1000.0f;
    float feet[3] = {};
    const bool feetRead = ReadValue(cut.person + kPlace, &feet) && std::isfinite(feet[2]);
    l->ground = feetRead ? feet[2] : l->at[2] - 160.0f;
    // One ray at the planned landing for the ground there.
    float spot[3];
    Guess(*l, spot);
    std::snprintf(ground, size, "his feet's %s", feetRead ? "height" : "(guessed)");
    if (groundray::CanCast()) {
        const float from[3] = {spot[0], spot[1], l->at[2] + kRayAbove};
        const float to[3] = {spot[0], spot[1], l->ground - kRayBelow};
        float hit[3], normal[3];
        int surface = -1;
        if (groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, hit, normal, &surface) &&
            std::isfinite(hit[2]) && hit[2] > l->ground - kGroundBelowFeet && hit[2] < l->ground + kGroundAboveFeet) {
            std::snprintf(ground, size, "a ray at the landing, %+.0f cm from his feet", hit[2] - l->ground);
            l->ground = hit[2];
        } else {
            std::snprintf(ground, size, "his feet's (the ray at the landing met no ground near)");
        }
    } else {
        std::snprintf(ground, size, "his feet's (no ray on this thread)");
    }
    *f = Plan(*l);
    return true;
}

bool Take(const Cut& cut, const Settings& s, uintptr_t ignore, char* text, size_t size) {
    tsv::heapwatch::Event("decap: a flying head taken");
    const auto refuse = [&](const char* why) {
        std::snprintf(text, size, "%s", why);
        return false;
    };
    if (!CanFly(s, text, size)) return false;
    LearnJin(cut.jin);
    if (!g_lastHash) return refuse("Jin's last head joint is not read");
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(cut.person, &count, &hashes)) return refuse("his rig cannot be read");
    const int skull = cut.skull >= 0 ? cut.skull : IndexOf(hashes, count, dismember::kHeadJoint);
    const int last = IndexOf(hashes, count, g_lastHash);
    // The neck's lowest joint by name below his skull (c_neck, c_neck1 ...; dismember's base, which
    // prefers c_neck1, otherwise): the seam is above it, and it is the body's side of the cut.
    const int neck = LowestNeck(hashes, count, skull, cut.neck);
    const Block block = PickBlock(s.seam, neck, skull, last);
    if (!block.ok()) {
        char why[160];
        std::snprintf(why, sizeof(why), "%s (neck %d, skull %d, last %d of %d joints)", BlockWhyName(block.why),
                      neck, skull, last, count);
        return refuse(why);
    }
    // The joints' roles by name (Decap.h Classify, bout 303).
    static uint64_t all[kMostRigJoints];
    static uint8_t roles[kMostBlock];
    int counts[5] = {};
    if (!Read(hashes, all, static_cast<size_t>(count) * 8)) return refuse("his rig's names cannot be read");
    Classify(block, all, g_jinHead, kJinHeads, g_jinNeck, kJinNecks, roles, counts);
    uintptr_t palette = 0;
    if (!ReadValue(cut.person + kPalette, &palette) || palette < 0x10000) return refuse("his pose cannot be found");
    const uintptr_t output = palette + kPaletteFirst;
    Launch l;
    Flight f;
    float speed = 0.0f;
    char ground[96];
    if (!PlanFlight(cut, s, ignore, skull, &l, &f, &speed, ground, sizeof(ground))) return refuse(ground);
    // A slot: a free one, else the one resting longest (its head is hidden on his body instead).
    int si = -1;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        if (g_slots[i].output.load(std::memory_order_acquire) == output) return refuse("his head flies already");
    }
    for (int i = 0; i < kSlots && si < 0; ++i) {
        if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
    }
    if (si < 0) {
        uint64_t oldest = ~0ULL;
        for (int i = 0; i < kSlots; ++i) {
            std::lock_guard guard(g_slots[i].lock);
            if (g_slots[i].takeTick < oldest) {
                oldest = g_slots[i].takeTick;
                si = i;
            }
        }
        Slot& old = g_slots[si];
        old.giveBack.store(true, std::memory_order_relaxed);
        uintptr_t who = 0;
        {
            std::lock_guard guard(old.lock);
            who = old.person;
        }
        QueueHide(who, "8 heads fly or lie about: the oldest goes back to being hidden on his body");
        Free(si);
    }
    Slot& slot = g_slots[si];
    {
        std::lock_guard guard(slot.lock);
        slot.state = State::Flying;
        slot.person = cut.person;
        slot.count = count;
        slot.block = block;
        slot.flight = f;
        slot.collapse = s.collapse;
        std::memcpy(slot.role, roles, static_cast<size_t>(block.size()));
        slot.named = counts[static_cast<int>(Role::Head)];
        slot.extrasFlew = slot.extrasStayed = slot.farStayed = 0;
        std::memcpy(slot.launchAt, l.at, sizeof(l.at));
        slot.takeTick = GetTickCount64();
        slot.started = false;
        slot.age = 0.0f;
        slot.headJoints = 0;
        slot.jobs = slot.writes = slot.refused = 0;
        slot.lastJobTick = 0;
        slot.wrote = false;
        for (int k = 0; k < 3; ++k) slot.writtenSkull[k] = slot.earlierSkull[k] = slot.gameSkull[k] = NAN;
        slot.why[0] = '\0';
        slot.landSaid = slot.restSaid = false;
        slot.giveBack.store(false, std::memory_order_relaxed);
    }
    slot.output.store(output, std::memory_order_release);
    g_active.fetch_add(1, std::memory_order_relaxed);
    std::snprintf(text, size,
                  "slot %d, head block %d-%d (skull %d, %d joints: by name %d head, %d neck, %d his own (placed at the first "
                  "job: they fly only above the neck's middle near the skull); the neck's %s; seam %s: body side %d-%d "
                  "onto the stump's point, head's neck %d-%d onto the head's), pops %.0f cm in %d ms, launched "
                  "%.0f cm/s (%.0f %.0f %.0f), tumble %.0f deg/s; plans to land %.0f cm out after %.0f ms, %d "
                  "bounce(s), rest %.0f cm from the neck after %.0f ms (across the ground x%.2f for `fly_most` "
                  "%.0f); ground %s",
                  si + 1, block.first, block.last, block.skull, block.moved(), counts[static_cast<int>(Role::Head)],
                  counts[static_cast<int>(Role::Neck)], counts[static_cast<int>(Role::Extra)], SeamName(s.seam),
                  s.collapse ? "COLLAPSED" : "NOT collapsed", block.low, block.first - 1, block.first,
                  block.skull - 1, s.pop, s.popMs, speed, l.vel[0], l.vel[1], l.vel[2], l.spin / kDegree,
                  f.landAt >= 0.0f ? std::hypot(f.landed[0] - l.at[0], f.landed[1] - l.at[1]) : 0.0f,
                  f.landAt * 1000.0f, f.bounces, f.reach, f.restAt * 1000.0f, f.scaled, s.flyMost, ground);
    return true;
}

void Bleed(const Cut& cut, const Settings& s, bool flying, int bloodOption, char* text, size_t size) {
    if (!s.bleed) {
        std::snprintf(text, size, "the neck does not bleed (`head_bleed off`)");
        return;
    }
    // At the cut: the neck between its base and the skull (the stump's top and the head's
    // underside, both there now), and the base.
    float skull[3], neck[3], spots[2][3];
    int count = 0;
    const bool skullRead = JointWorld(cut.person, cut.skull, skull);
    const bool neckRead = JointWorld(cut.person, cut.neck, neck);
    if (skullRead && neckRead) {
        for (int k = 0; k < 3; ++k) spots[0][k] = 0.5f * (skull[k] + neck[k]);
        std::memcpy(spots[1], neck, sizeof(neck));
        count = 2;
    } else if (skullRead || neckRead) {
        std::memcpy(spots[0], skullRead ? skull : neck, sizeof(skull));
        spots[0][2] -= skullRead ? 8.0f : 0.0f;
        count = 1;
    }
    char why[96] = "";
    const int placed = count ? gash::NeckSpots(cut.person, spots, count, 9.0f, 1.5f, why, sizeof(why)) : 0;
    const int pulses = Pulses(s.bleedMs);
    // The spray: the game's blood effect on his chest's joint (the neck's own are collapsed) now, on
    // the flying head too, and again at each pulse. Only with the game's Blood option on.
    int32_t joints = 0;
    uintptr_t hashes = 0;
    int chestIndex = -1;
    const int low = cut.neck >= 0 ? cut.neck : cut.skull;
    uint64_t chest = RigOf(cut.person, &joints, &hashes) ? ChestJoint(hashes, joints, low, &chestIndex) : 0;
    // dismember (2026-12-14): with the head hidden (`head_fly clean`) the neck is not collapsed, so
    // the spray goes on the stump's own joint, his neck's base.
    if (!flying && hashes && cut.neck >= 0 && cut.neck < joints) {
        uint64_t neckHash = 0;
        if (ReadValue(hashes + static_cast<uintptr_t>(cut.neck) * 8, &neckHash) && neckHash) {
            chest = neckHash;
            chestIndex = cut.neck;
        }
    }
    char spray[200];
    bool sprayOn = false, trailOn = false;
    if (bloodOption != 1) {
        std::snprintf(spray, sizeof(spray), "no spray (the game's Blood option is %s)",
                      bloodOption == 0 ? "off" : "not known");
    } else {
        char sw[96] = "", tw[96] = "";
        sprayOn = Spray(s, cut.person, chest, sw, sizeof(sw));
        trailOn = flying && s.trail && Spray(s, cut.person, dismember::kHeadJoint, tw, sizeof(tw));
        std::snprintf(spray, sizeof(spray), "the spray %s on his %s (joint %d)%s%s%s", sprayOn ? "STARTED" : "NOT started",
                      chestIndex == cut.neck && !flying ? "neck stump" : "chest", chestIndex,
                      sprayOn ? "" : ": ", sprayOn ? "" : sw,
                      !flying || !s.trail ? "" : trailOn ? ", and on the flying head" : ", NOT on the flying head");
        if (sprayOn) std::snprintf(spray + std::strlen(spray), sizeof(spray) - std::strlen(spray), " (%s)", sw);
    }
    if (!placed && !sprayOn) {
        std::snprintf(text, size, "the neck's blood NOT placed (%s); %s", count ? why : "his neck's place is not read",
                      spray);
        return;
    }
    const int stump = neckRead ? cut.neck : cut.skull;
    int bi = -1;
    for (int i = 0; i < kMostBleeds && bi < 0; ++i) {
        if (!g_bleeds[i].person) bi = i;
    }
    if (bi >= 0 && pulses > 1) {
        Bleeding& b = g_bleeds[bi];
        b = Bleeding{};
        b.person = cut.person;
        b.joint = stump;
        b.start = GetTickCount64();
        b.pulses = pulses;
        b.s = s;
        b.chest = chest;
        b.skull = dismember::kHeadJoint;
        b.spray = sprayOn;
        b.trail = trailOn;
    }
    std::snprintf(text, size, "the neck bleeds: %d spot(s) of the game's blood at the cut, then %d pulse(s) at the "
                  "stump (joint %d) over %d ms%s; %s",
                  placed, pulses > 1 ? pulses - 1 : 0, stump, s.bleedMs,
                  bi < 0 && pulses > 1 ? " NOT queued (8 stumps bleed already)" : "", spray);
}

void Step(uint64_t now) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    fragment::Step(now);
    // The stumps' pulses.
    for (Bleeding& b : g_bleeds) {
        if (!b.person) continue;
        if (b.next >= b.pulses) {
            Log("%s: %llX the stump bled %d of %d pulse(s)%s%s; sprays: %d of %d at his neck (chest or stump), %d on the flying "
                "head%s%s",
                kName, static_cast<unsigned long long>(b.person), b.placed, b.pulses - 1,
                b.last[0] ? "; the last refused: " : "", b.last, b.sprays, b.tried, b.trails,
                b.sprayWhy[0] ? "; the last spray refused: " : "", b.sprayWhy);
            b.person = 0;
            continue;
        }
        if (now < b.start + static_cast<uint64_t>(b.next) * kPulseMs) continue;
        float at[2][3];
        if (JointWorld(b.person, b.joint, at[0])) {
            char why[96] = "";
            // No spray playing (none playable, or it refused): the gash's blood alone, more of it,
            // running down from the stump.
            const int spots = b.spray ? 1 : 2;
            std::memcpy(at[1], at[0], sizeof(at[0]));
            at[1][2] -= 10.0f;
            if (gash::NeckSpots(b.person, at, spots, b.spray ? 7.0f : 9.0f,
                                PulseAmount(b.next, b.pulses) * (b.spray ? 1.0f : 1.5f), why, sizeof(why)) > 0) {
                ++b.placed;
            } else {
                std::snprintf(b.last, sizeof(b.last), "%s", why);
            }
        } else {
            std::snprintf(b.last, sizeof(b.last), "his stump's place is not read");
        }
        if (b.spray) {
            ++b.tried;
            char why[96] = "";
            if (Spray(b.s, b.person, b.chest, why, sizeof(why))) ++b.sprays;
            else std::snprintf(b.sprayWhy, sizeof(b.sprayWhy), "%s", why);
            if (b.trail && b.next < kTrailPulses && Spray(b.s, b.person, b.skull, why, sizeof(why))) ++b.trails;
        }
        ++b.next;
    }
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        const uintptr_t output = s.output.load(std::memory_order_acquire);
        if (!output) continue;
        State state;
        char why[160];
        uintptr_t person = 0;
        uint32_t jobs = 0, writes = 0, refused = 0;
        uint64_t take = 0;
        float age = 0.0f;
        bool wrote = false;
        float written[3], earlier[3], game[3], launch[3];
        int skull = -1, headJoints = 0, size = 0, extrasFlew = 0, extrasStayed = 0, farStayed = 0;
        Flight f;
        {
            std::lock_guard guard(s.lock);
            state = s.state;
            std::memcpy(why, s.why, sizeof(why));
            person = s.person;
            jobs = s.jobs;
            writes = s.writes;
            refused = s.refused;
            take = s.takeTick;
            age = s.age;
            wrote = s.wrote;
            s.wrote = false;
            std::memcpy(written, s.writtenSkull, sizeof(written));
            std::memcpy(earlier, s.earlierSkull, sizeof(earlier));
            std::memcpy(game, s.gameSkull, sizeof(game));
            std::memcpy(launch, s.launchAt, sizeof(launch));
            skull = s.block.skull;
            headJoints = s.headJoints;
            extrasFlew = s.extrasFlew;
            extrasStayed = s.extrasStayed;
            farStayed = s.farStayed;
            size = s.block.size();
            f = s.flight;
        }
        const unsigned long long who = person;
        const bool there = StillThere(person, output);
        const auto stop = [&](const char* reason) {
            s.giveBack.store(true, std::memory_order_relaxed);
            Log("%s: %llX head NOT flown%s: %s (%u job(s), %u write(s), %u refused)%s", kName, who,
                writes ? " any more" : "", reason, jobs, writes, refused,
                there ? ": his head is hidden on his body instead (stage 1)" : "; he is gone");
            if (there) QueueHide(person, reason);
            Free(i);
        };
        if (!there) {
            Log("%s: %llX gone (his palette moved or freed) after %.2f s of flight: the slot freed (%u jobs, %u "
                "writes)",
                kName, who, age, jobs, writes);
            s.giveBack.store(true, std::memory_order_relaxed);
            Free(i);
            continue;
        }
        if (state == State::Released) {
            stop(why[0] ? why : "given back");
            continue;
        }
        if (jobs == 0 && now - take > kFirstJobMs) {
            stop("no pose job of his in 150 ms");
            continue;
        }
        // Does the write show? His palette's skull (what is drawn) against the written one.
        if (wrote && skull >= 0 && !g_check.Known()) {
            float drawn[3];
            if (Read(output + static_cast<uintptr_t>(skull) * 0x40 + 0x30, drawn, sizeof(drawn))) {
                g_check.Add(std::fmin(Apart(drawn, written), Apart(drawn, earlier)), Apart(written, game));
            }
            if (g_check.Known() && !g_checkSaid) {
                g_checkSaid = true;
                const bool sticks = g_check.Sticks();
                Log("%s: %llX the flying head's write %s (his drawn skull against the written one: %d of %d "
                    "checks)%s",
                    kName, who, sticks ? "STICKS" : "does NOT stick", g_check.matched(), g_check.checks(),
                    sticks ? "" : ": no more flights until the game restarts; the flying heads are hidden instead");
                if (!sticks) {
                    g_demoted.store(true, std::memory_order_relaxed);
                    for (int k = 0; k < kSlots; ++k) {
                        Slot& o = g_slots[k];
                        if (!o.output.load(std::memory_order_acquire)) continue;
                        o.giveBack.store(true, std::memory_order_relaxed);
                        uintptr_t p = 0;
                        {
                            std::lock_guard guard(o.lock);
                            p = o.person;
                        }
                        QueueHide(p, "the flying head's write does not show");
                        Free(k);
                    }
                    return;
                }
            }
        }
        if (!s.landSaid && f.landAt >= 0.0f && age >= f.landAt) {
            s.landSaid = true;
            Log("%s: %llX head lands %.0f cm from the neck after %.0f ms (%u jobs, %u writes, %d of %d block "
                "joints flew as the head; of his own joints %d flew and %d STAYED with his body (below the neck's "
                "middle or far from the skull: collar and shoulder armour), %d named as Jin's head stayed (far); %u "
                "refused)",
                kName, who, std::hypot(f.landed[0] - launch[0], f.landed[1] - launch[1]), f.landAt * 1000.0f, jobs,
                writes, headJoints, size, extrasFlew, extrasStayed, farStayed, refused);
        }
        if (!s.restSaid && age >= f.restAt) {
            s.restSaid = true;
            Log("%s: %llX head rests %.0f cm from the neck after %.0f ms, %d bounce(s); %.0f cm drawn from where "
                "the game has his skull",
                kName, who, f.reach, f.restAt * 1000.0f, f.bounces, Apart(written, game));
        }
    }
}

bool NextHide(uintptr_t* person, char* why, size_t size) {
    if (g_hideCount <= 0) return false;
    const Hide h = g_hides[0];
    for (int i = 1; i < g_hideCount; ++i) g_hides[i - 1] = g_hides[i];
    --g_hideCount;
    *person = h.person;
    std::snprintf(why, size, "%s", h.why);
    return true;
}

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_active.load(std::memory_order_relaxed) == 0 || !joints) return;
    for (Slot& s : g_slots) {
        const uintptr_t o = s.output.load(std::memory_order_acquire);
        if (o && o == output) {
            std::lock_guard guard(s.lock);
            if (s.output.load(std::memory_order_relaxed) == output) RunJob(s, job, joints);
        }
    }
}

}  // namespace tsv::decap
