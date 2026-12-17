#include "game/GashGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SigScan.h"
#include "feature/Feature.h"
#include "game/BladeCleaningGame.h"
#include "game/BloodGame.h"
#include "game/RealHit.h"

// Sword gashes (Gash.h has the rules and the static notes). The owner, 2026-12-06: "research
// adding gash impacts from the swords".
namespace tsv::gash {
namespace {

constexpr uintptr_t kFeetAt = 0x180;  // his place (RealHit reads his feet there)
constexpr uint32_t kMostProbeLines = 400;

using WorkerFn = void(__fastcall*)(uintptr_t actor, float amount, const float* at, float radius,
                                   const float* dir, float angle1, float angle2, float limit,
                                   bool fade, float floor);

// The model's blood request +0x9D6B30(model, mode, request): the game's own blade blood calls it
// with no actor (Gash.h, the katana's blood).
using RequestFn = void(__fastcall*)(uintptr_t model, int32_t mode, void* request);

// The request (Blood.h): 0x70 bytes.
struct alignas(16) Request {
    float amount = 0.0f;        // +0
    float pad0[3] = {};
    float at[4] = {};           // +0x10
    float radius = 0.0f;        // +0x20
    float pad1[3] = {};
    float dir[4] = {};          // +0x30
    float angle1 = kNoAngle;    // +0x40
    float angle2 = kNoAngle;    // +0x44
    uint8_t onJoint = 0;        // +0x48
    uint8_t pad2[7] = {};
    uintptr_t actor = 0;        // +0x50
    int32_t joint = -1;         // +0x58
    float limit1 = 0.0f;        // +0x5C
    float limit2 = 0.0f;        // +0x60
    int32_t fade = 1;           // +0x64
    float floor = kFloor;       // +0x68
    float pad3 = 0.0f;
};
static_assert(sizeof(Request) == 0x70, "the game's blood request is 0x70 bytes");
static_assert(offsetof(Request, actor) == 0x50 && offsetof(Request, limit1) == 0x5C &&
                  offsetof(Request, floor) == 0x68,
              "the request's fields");

uintptr_t g_base = 0;
Found g_found;
uint32_t g_option = 0;  // the Blood option's byte, or 0
std::atomic<bool> g_installed{false};
bool g_faulted = false;  // the camera update's own
std::atomic<uint32_t> g_probeLines{0};

std::mutex g_lock;
Config g_config;  // g_lock
bool g_said = false;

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

// One float into the game's memory, under SEH. False if it faulted.
bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The image's .text, from its own headers.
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

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

int BloodOption() {
    uint8_t v = 0;
    if (!g_option || !ReadValue(g_base + g_option, &v)) return -1;
    return v ? 1 : 0;
}

// The game's worker, under SEH. False if it faulted.
bool CallWorker(uintptr_t actor, const Spot& s, float angle1, float angle2) {
    __try {
        reinterpret_cast<WorkerFn>(g_base + g_found.worker)(actor, s.amount, s.at, s.radius, s.dir,
                                                            angle1, angle2, s.limit, true, kFloor);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's model request under SEH. False if it faulted.
bool CallRequest(uintptr_t model, Request* r) {
    __try {
        reinterpret_cast<RequestFn>(g_base + g_found.request)(model, 1, r);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// SET_BLOOD_LEVEL's model worker (Gash.h kSetLevel) under SEH. False if it faulted.
using SetLevelFn = void(__fastcall*)(uintptr_t model, int32_t mode, float level);

bool CallSetLevel(uintptr_t model, float level) {
    __try {
        reinterpret_cast<SetLevelFn>(g_base + g_found.setLevel)(model, 1, level);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A blade entity's root ([[model +0x68] +0x278] [0], Gash.h kModelEntityAt), where the
// renderer places a spot on joint -1 of a request with no actor. False: not readable, or the
// entity leaves joint spots out ([+0xE2] & 8): world places then.
bool BladeRoot(uintptr_t model, float root[16], uintptr_t* entityOut) {
    uintptr_t entity = 0, palette = 0;
    uint8_t flags = 0;
    *entityOut = 0;
    if (!ReadValue(model + kModelEntityAt, &entity) || entity < 0x10000 ||
        !ReadValue(entity + kEntityFlagsAt, &flags) || (flags & kEntityNoJointSpots) != 0 ||
        !ReadValue(entity + kEntityPaletteAt, &palette) || palette < 0x10000 ||
        !Read(palette, root, 16 * sizeof(float))) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(root[i])) return false;
    }
    *entityOut = entity;
    return true;
}

// The blade in its entity's frame, from realhit's blade points (WeaponBlood.h LocateBlade).
BladeLocal LocateOn(const BloodProfile& p, uintptr_t model, const float first[3],
                    const float last[3], uintptr_t* entity) {
    float root[16];
    if (!BladeRoot(model, root, entity)) return BladeLocal{};
    return LocateBlade(root, first, last, p);
}

// A blade's model ([thing +0x2E8]) when it takes blood (its definition's flag and mask), or 0.
uintptr_t BladeModel(uintptr_t thing) {
    uintptr_t model = 0, def = 0, mask = 0;
    uint8_t flags = 0;
    if (!thing || !ReadValue(thing + kModelAt, &model) || model < 0x10000 ||
        !ReadValue(model + kModelDefAt, &def) || def < 0x10000 ||
        !ReadValue(def + kDefFlagsAt, &flags) || !ReadValue(def + kDefMaskAt, &mask) ||
        !(flags & kDefBlood) || !mask) {
        return 0;
    }
    return model;
}

// Jin's things (RE-NOTES.md "Jin's things", RealHit FindKatana): [Jin + 0x9C8] their holder,
// its +0x40 a list of them and +0x48 how many; a thing's type [[thing + 0x28] + 0x330], its
// holder [thing + 0x5A8] whose +0x28 is Jin.
constexpr uintptr_t kJinThings = 0x9C8, kThingList = 0x40, kThingCount = 0x48;
constexpr uintptr_t kThingHolder = 0x5A8, kHolderOwner = 0x28, kThingData = 0x28, kDataType = 0x330;
constexpr int32_t kMostThings = 64;

bool ThingType(uintptr_t thing, int32_t* type) {
    uintptr_t data = 0;
    return thing && ReadValue(thing + kThingData, &data) && ReadValue(data + kDataType, type);
}

// The thing that is the profile's blade (WeaponBlood.h): the game's hit weapon when it is that
// blade (the katana, as before), else Jin's thing of its type whose model takes blood (the
// tanto), else his first of its type; 0 when none.
uintptr_t BladeThing(const BloodProfile& p, uintptr_t jin, uintptr_t weapon) {
    int32_t type = -1;
    if (weapon && (p.hitWeapon || (ThingType(weapon, &type) && type == p.thingType))) {
        return weapon;
    }
    uintptr_t holder = 0, owner = 0, items = 0;
    int32_t count = 0;
    if (!jin || !ReadValue(jin + kJinThings, &holder) || !ReadValue(holder + kHolderOwner, &owner) ||
        owner != jin || !ReadValue(holder + kThingList, &items) ||
        !ReadValue(holder + kThingCount, &count) || count <= 0 || count > kMostThings) {
        return 0;
    }
    uintptr_t firstOfType = 0;
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, itemHolder = 0, itemOwner = 0;
        if (!ReadValue(items + i * sizeof(item), &item) || !ThingType(item, &type) ||
            type != p.thingType || !ReadValue(item + kThingHolder, &itemHolder) ||
            !ReadValue(itemHolder + kHolderOwner, &itemOwner) || itemOwner != jin) {
            continue;
        }
        if (BladeModel(item)) return item;
        if (!firstOfType) firstOfType = item;
    }
    return firstOfType;
}

// His model's blood record: its spots waiting for the renderer and its level (the probe).
struct Record {
    uintptr_t at = 0;
    int32_t spots = -1;
    float level = NAN;
};

Record ReadRecord(uintptr_t model) {
    Record r;
    if (!g_found.record || !ReadValue(model + kRecordAt, &r.at) || r.at < 0x10000) {
        r.at = 0;
        return r;
    }
    ReadValue(r.at + kRecordSpotsAt, &r.spots);
    ReadValue(r.at + kRecordLevelAt, &r.level);
    return r;
}

// Each blade's level after its last hit (BloodyBlade): the next hit's line says what became of
// it since (kept, taken by a wipe, or the spots taken by the renderer). By weapon::BladeId.
struct BladeState {
    uintptr_t model = 0;
    float levelAfter = NAN;
    ULONGLONG tick = 0;
    uint32_t hits = 0;  // since the level was last seen to fall (a wipe or a clean)
};
BladeState g_blades[weapon::kBloodBlades];
std::atomic<uintptr_t> g_jin{0};  // the last hit's Jin (the wipe finds the tanto's thing by him)

bool Probing() {
    return g_probeLines.fetch_add(1, std::memory_order_relaxed) < kMostProbeLines;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: NOT found (the game's .text not read): no gashes", kName);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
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
    const Found f = Locate(fetch, find);
    // The Blood option's byte, from the prefs writer (Dismember.h).
    const dismember::Found options = dismember::Locate(fetch, find);
    g_option = options.bloodOption < image ? options.bloodOption : 0;
    g_found = f;
    const auto said = [&](uint32_t at, const Piece& p) {
        Log("%s: %s %s (+0x%X%s)", kName, p.name, at ? "found" : "NOT found", at ? at : p.rva,
            at && at != p.rva ? ", by its signature" : "");
    };
    said(f.worker, kWorker);
    said(f.hub, kHub);
    said(f.request, kRequest);
    said(f.setLevel, kSetLevel);
    Log("%s: the blood record's layout (+0x%X, spots +0x%X, level +0x%X) %s; the Blood option "
        "%s (+0x%X)",
        kName, kRecordAt, kRecordSpotsAt, kRecordLevelAt,
        f.record ? "as expected" : "NOT as expected: the probe does not read it",
        g_option ? "found" : "NOT found: no gashes", g_option ? g_option : dismember::kBloodOptionByte);
    if (!f.ok()) {
        Log("%s: the game's blood spot code NOT found (or not as expected): no gashes", kName);
    }
    g_installed.store(true, std::memory_order_release);
}

void SetFile(bool exists, const std::string& text) {
    const Config next = exists ? Parse(text) : Config{};
    std::lock_guard guard(g_lock);
    if (g_said && next == g_config) {
        return;
    }
    g_said = true;
    g_config = next;
    g_probeLines.store(0, std::memory_order_relaxed);
    char words[800];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (gash.txt)" : " (no gash.txt: the defaults)");
}

// A blade's blood (Gash.h PlanBlade, by its profile in the weapon system: WeaponBlood.h): spots on
// the model of the blade that made the hit, where it met him, through the game's model request,
// as its own blade blood goes. Not under OwnRequests: blood.txt takes them for a blade's and
// scales them by its `katana` factors. One line a hit, naming the blade.
void BloodyBlade(const Config& c, const dismember::Blow& blow) {
    const BladeId id = static_cast<BladeId>(blow.bladeId);
    const char* refused = "";
    const BloodProfile* prof =
        weapon::ProfileForHit(weapon::Blood(), id, blow.secondHand, &refused);
    const char* hand = blow.secondHand ? "the second hand's" : "the main hand's";
    if (!prof) {
        static uint8_t said = 0;
        const uint8_t bit = static_cast<uint8_t>(1u << (blow.bladeId & 7));
        if (!(said & bit)) {
            said |= bit;
            Log("%s: %s's blood: none from its hits (%s): %s", kName, weapon::BladeName(id), hand,
                refused);
        }
        return;
    }
    const int slot = static_cast<int>(prof->id);
    BladeCut cut;
    for (int k = 0; k < 3; ++k) {
        cut.at[k] = blow.at[k];
        cut.hilt[k] = blow.hilt[k];
        cut.blade[k] = blow.blade[k];
        cut.move[k] = blow.move[k];
    }
    cut.power = blow.power;
    cut.killed = blow.killed;
    cut.thrust = blow.thrust;
    Spot spots[kMostBladeSpots];
    const BladePlan plan = PlanBlade(c, cut, spots, *prof);
    const BloodProfile& b = plan.blade;  // fitted to the measured blade
    if (plan.count == 0) {
        if (BladeOn(c, prof->id)) {
            Log("%s: %s's blood: none by swing %u (%s): %s", kName, prof->name, blow.swing, hand,
                plan.why);
        }
        return;
    }
    const uintptr_t thing = BladeThing(*prof, blow.jin, blow.weapon);
    const uintptr_t model = BladeModel(thing);
    if (!model) {
        static uint8_t said = 0;
        const uint8_t bit = static_cast<uint8_t>(1u << slot);
        if (!(said & bit)) {
            said |= bit;
            Log("%s: %s's blood: NONE: %s", kName, prof->name,
                thing ? "its thing's model takes no blood (no blood flag or mask), or was not read"
                      : "Jin's thing of its type was not found (WeaponBlood.h: [Jin+0x9C8]+0x40, "
                        "type at [[thing+0x28]+0x330])");
        }
        return;
    }
    if (!prof->hitWeapon) blood::NoteBladeModel(model);
    BladeState& st = g_blades[slot];
    if (st.model != model) {
        Log("%s: %s's blood: its model %llX (thing %llX, type %d%s)", kName, prof->name,
            static_cast<unsigned long long>(model), static_cast<unsigned long long>(thing),
            prof->thingType, thing == blow.weapon ? ", the game's hit weapon" : ", from Jin's things");
    }
    const Record before = ReadRecord(model);
    // What became of the level since the last hit's (bout 231: proves it lasts until a wipe).
    char since[200] = "the first hit on it";
    if (model == st.model && std::isfinite(st.levelAfter)) {
        const double ago = static_cast<double>(GetTickCount64() - st.tick) / 1000.0;
        const bool fell = std::isfinite(before.level) && before.level < st.levelAfter - 0.01f;
        if (fell) st.hits = 0;
        std::snprintf(since, sizeof(since), "%.3f after its last hit %.1f s ago, %s", st.levelAfter,
                      ago,
                      fell ? "FELL since (a wipe or the game's clean)"
                           : "kept since");
    } else {
        st.hits = 0;
    }
    // Bout 234: in the blade's own frame (a spot on its entity's root, joint -1), so the
    // renderer puts it on the blade where the blade is when it draws (Gash.h, the katana's
    // blood); world places only when that frame is not known.
    const float first[3] = {cut.hilt[0], cut.hilt[1], cut.hilt[2]};
    const float last[3] = {cut.hilt[0] + cut.blade[0], cut.hilt[1] + cut.blade[1],
                           cut.hilt[2] + cut.blade[2]};
    uintptr_t entity = 0;
    const BladeLocal local = LocateOn(b, model, first, last, &entity);
    float axis[3];
    LocalAxis(local, axis);
    int placed = 0;
    for (int i = 0; i < plan.count; ++i) {
        Request r;
        r.amount = spots[i].amount;
        std::memcpy(r.at, spots[i].at, sizeof(r.at));
        r.radius = spots[i].radius;
        std::memcpy(r.dir, spots[i].dir, sizeof(r.dir));
        if (LocalAt(local, plan.z[i], r.at, b)) {
            r.at[3] = 1.0f;
            r.onJoint = 1;
            r.joint = -1;
            std::memcpy(r.dir, axis, sizeof(axis));  // along the blade, in its frame
            r.dir[3] = 0.0f;
        }
        r.angle1 = c.angle;
        r.angle2 = c.angle2;
        r.limit1 = spots[i].limit;
        r.limit2 = spots[i].limit;
        if (!CallRequest(model, &r)) {
            g_faulted = true;
            Log("%s: the game's model blood request FAULTED on %s's model %llX: no more "
                "gashes or blade blood until the game restarts",
                kName, prof->name, static_cast<unsigned long long>(model));
            break;
        }
        ++placed;
    }
    if (!placed) return;
    const Record after = ReadRecord(model);
    ++st.hits;
    // Did the request reach its record? The level up, or new spots waiting for the renderer.
    const char* took = "";
    if (!std::isfinite(after.level)) {
        took = ": its record NOT read (the level is not known)";
    } else if (after.level > before.level + 1.0e-4f) {
        took = ": RAISED";
    } else if (after.spots > before.spots) {
        took = after.level >= 0.999f ? ": at its most (1), the spots still go to its mask"
                                     : ": the level UNCHANGED, the spots still go to its mask";
    } else {
        took = ": UNCHANGED (no level, no spot: the request did not take)";
    }
    const auto ofBlade = [&b](float z) { return (z - b.guardZ) / (b.tipZ - b.guardZ) * 100.0f; };
    float most = 0.0f;
    for (int i = 0; i < plan.count; ++i) most = std::fmax(most, spots[i].amount);
    Log("%s: %s's blood: %d spot(s) at Z %.0f to %.0f cm (blade %.0f..%.1f, hilt %.0f..%.0f: "
        "%s) on its model %llX by swing %u (%s; %s%s, power %.2f, on "
        "%s), met at %.0f%% of the blade from the guard; spread from %.0f%% to %.0f%% of it, "
        "gathered at %.0f%%: amount %.2f to "
        "%.2f (the most there), limit %.2f, "
        "radius %.1f cm (then blood.txt's katana factors); placed in %s (entity %llX, the ends "
        "%.1f cm from its own frame: Z %.1f %.1f %.1f and %.1f %.1f %.1f); its level %.3f "
        "-> %.3f%s, %d spot(s) waiting (%d before); hit %u on it since its last clean; its level "
        "was %s",
        kName, prof->name, placed, plan.z[0], plan.z[plan.count - 1], b.guardZ, b.tipZ, b.hiltZ,
        b.guardZ, weapon::OnBlade(b, plan.z, plan.count) ? "all on the blade" : "NOT all on the blade",
        static_cast<unsigned long long>(model), blow.swing, hand,
        blow.thrust ? "a thrust" : "a cut", blow.killed ? ", KILLING" : "", blow.power,
        blow.animal ? "an animal" : "a person", plan.share * 100.0f, ofBlade(plan.z[0]),
        ofBlade(plan.z[plan.count - 1]), plan.focus * 100.0f, spots[0].amount, most, spots[0].limit, spots[0].radius,
        FrameName(local.kind), static_cast<unsigned long long>(entity), local.off, local.from[0],
        local.from[1], local.from[2], local.to[0], local.to[1], local.to[2], before.level,
        after.level, took, after.spots, before.spots, st.hits, since);
    st.model = model;
    st.levelAfter = after.level;
    st.tick = GetTickCount64();
}

int NoteHit(const dismember::Blow& blow) {
    // The blade cleaning system's count, and its flick never taken from a swing that met something
    // (BladeCleaning.h), whatever gash.txt says.
    if (blow.target) bladeclean::NoteHit(static_cast<BladeId>(blow.bladeId), blow.killed);
    if (!g_installed.load(std::memory_order_acquire) || !blow.target) {
        return 0;
    }
    const Config c = Current();
    if (!c.on) {
        return 0;
    }
    if (blow.jin) g_jin.store(blow.jin, std::memory_order_relaxed);
    uintptr_t model = 0, def = 0, mask = 0;
    uint8_t flags = 0;
    const bool modelRead = ReadValue(blow.target + kModelAt, &model) && model >= 0x10000 &&
                           ReadValue(model + kModelDefAt, &def) && def >= 0x10000 &&
                           ReadValue(def + kDefFlagsAt, &flags) && ReadValue(def + kDefMaskAt, &mask);
    Victim v;
    v.jin = blow.target == blow.jin;
    v.ally = blow.ally;
    v.horse = blow.horse;
    v.bloodOption = BloodOption();
    v.codeFound = g_found.ok();
    v.faulted = g_faulted;
    v.model = modelRead;
    v.bleeds = (flags & kDefBlood) != 0 && mask != 0;
    v.power = blow.power;
    // The blade's blood first (the blade that made the hit: WeaponBlood.h), on every landed hit,
    // whoever it met (bout 231: it waited on the gash's Judge below, so the bear's hits, taken
    // for a horse's, left it clean).
    const BladeId bladeId = static_cast<BladeId>(blow.bladeId);
    if (const Why blade = JudgeBlade(c, v, bladeId); blade == Why::Gash) {
        BloodyBlade(c, blow);
    } else if (c.probe || blade == Why::Faulted || blade == Why::CodeMissing ||
               blade == Why::BloodUnknown) {
        Log("%s: %s's blood: none by swing %u (%s): %s", kName, weapon::BladeName(bladeId),
            blow.swing, blow.via, WhyText(blade));
    }
    v.faulted = g_faulted;
    if (const Why why = Judge(c, v); why != Why::Gash) {
        // The quiet ones (Jin, allies, horses, the option off) only with the probe.
        if (c.probe || why == Why::NoModel || why == Why::NoBlood || why == Why::Faulted ||
            why == Why::Weak) {
            Log("%s: no gash on %llX by swing %u (%s, power %.2f%s): %s", kName,
                static_cast<unsigned long long>(blow.target), blow.swing, blow.via, blow.power,
                blow.animal ? ", an animal" : "", WhyText(why));
        }
        return 0;
    }
    Cut cut;
    for (int k = 0; k < 3; ++k) {
        cut.at[k] = blow.at[k];
        cut.move[k] = blow.move[k];
        cut.blade[k] = blow.blade[k];
    }
    float feet[3] = {};
    cut.axisKnown = ReadValue(blow.target + kFeetAt, &feet) && std::isfinite(feet[0] + feet[1]);
    cut.axis[0] = feet[0];
    cut.axis[1] = feet[1];
    cut.power = blow.power;
    cut.killed = blow.killed;
    cut.thrust = blow.thrust;
    cut.radiusFactor = blood::SpotRadiusFactor();
    Spot spots[kMostSpots];
    Plan plan = PlanSpots(c, cut, spots);
    if (plan.count == 0) {
        Log("%s: none on %llX by swing %u (%s): %s", kName,
            static_cast<unsigned long long>(blow.target), blow.swing, blow.via, plan.why);
        return 0;
    }
    // On his head or face (`face`): the game's own amount there, not blood.txt's (a normal gash).
    const float body = blood::BodyAmount();
    const int calmed = CalmFace(spots, plan.count, cut.axisKnown ? feet[2] : NAN, c.face, body,
                                blood::OthersLimitScale());
    if (calmed > 0) {
        Log("%s: %d of %d spot(s) on %llX by swing %u at his head or face (%.0f cm or more above "
            "his feet): the game's own amount (blood.txt's x%.2f taken back), a normal gash",
            kName, calmed, plan.count, static_cast<unsigned long long>(blow.target), blow.swing,
            c.face, body);
    }
    // His record before and after, every gash (bout 231): the spots reach his mask, and how far
    // his whole body's level (his face's too) rose.
    const Record before = ReadRecord(model);
    if (c.probe) {
        uint8_t bloody = 0;
        uintptr_t personDef = 0;
        if (ReadValue(blow.target + dismember::kDefAt, &personDef)) {
            ReadValue(personDef + dismember::kBloodyAt, &bloody);
        }
        if (Probing()) {
            Log("%s: probe %llX (%s): model %llX, definition %llX (flags %02X, mask %llX), "
                "IS_BLOODY %u; record %llX: %d spot(s) waiting, level %.3f",
                kName, static_cast<unsigned long long>(blow.target), blow.via,
                static_cast<unsigned long long>(model), static_cast<unsigned long long>(def), flags,
                static_cast<unsigned long long>(mask), static_cast<unsigned>(bloody),
                static_cast<unsigned long long>(before.at), before.spots, before.level);
        }
    }
    int placed = 0;
    const blood::OwnRequests own;  // the gash's spots are never the katana's (blood.txt)
    for (int i = 0; i < plan.count; ++i) {
        if (!CallWorker(blow.target, spots[i], c.angle, c.angle2)) {
            g_faulted = true;
            Log("%s: the game's ADD_BLOOD_AT_FIXED_POS FAULTED on %llX (spot %d): no more gashes "
                "until the game restarts",
                kName, static_cast<unsigned long long>(blow.target), i);
            break;
        }
        ++placed;
        if (c.probe && Probing()) {
            const Record after = ReadRecord(model);
            Log("%s: probe spot %d at %.1f %.1f %.1f, dir %.2f %.2f %.2f, radius %.2f (sent "
                "%.2f), amount %.2f, limit %.2f, angles %.0f %.0f: record %llX, %d spot(s) "
                "waiting, level %.3f",
                kName, i, spots[i].at[0], spots[i].at[1], spots[i].at[2], spots[i].dir[0],
                spots[i].dir[1], spots[i].dir[2], spots[i].drawn, spots[i].radius,
                spots[i].amount, spots[i].limit, c.angle, c.angle2,
                static_cast<unsigned long long>(after.at), after.spots, after.level);
        }
    }
    if (placed == 0) return 0;
    Record after = ReadRecord(model);
    // Bout 240 (Gash.h GashMark): the spots go at the wound's own limit (`mark`), so they show
    // over the game's own blood on him; his level, which the request raised by the same limit,
    // is held where `limit` would have let it go.
    const float raised = after.level;
    const float held = HeldLevel(before.level, after.level, plan.levelCap);
    const bool heldOk = std::isfinite(held) && after.at &&
                        WriteFloat(after.at + kRecordLevelAt, held);
    if (heldOk) after.level = held;
    char levelNote[200];
    if (heldOk) {
        std::snprintf(levelNote, sizeof(levelNote),
                      " (raised to %.3f by the wound's limit, held at %.3f: `limit` %.2f)", raised,
                      held, plan.levelCap);
    } else if (std::isfinite(held)) {
        std::snprintf(levelNote, sizeof(levelNote),
                      " (raised to %.3f; NOT held at %.3f: the record not written)", raised, held);
    } else {
        levelNote[0] = '\0';
    }
    // Would the old cap (`limit`) have drawn anything here? (Bout 240: no, on all 13.)
    const bool oldShows = MarkShows(plan.levelCap, before.level);
    char shape[160];
    if (plan.single) {
        std::snprintf(shape, sizeof(shape), "one deep spot (%s)", plan.why);
    } else {
        std::snprintf(shape, sizeof(shape), "%.0f cm along %.2f %.2f %.2f%s", plan.length,
                      plan.along[0], plan.along[1], plan.along[2],
                      plan.wrapped ? ", bent around him" : "");
    }
    Log("%s: GASH: %d spot(s) on %llX by swing %u (%s; %s; power %.2f%s%s) at %.0f %.0f %.0f, "
        "%.0f cm above his feet: %s; radius %.1f cm by power (sent %.2f: blood.txt's x%.2f), "
        "amount %.2f each, the wound's limit %.2f in his mask (%s over his level: a limit of "
        "%.2f %s); his record: %d -> %d spot(s) waiting (the renderer takes them each frame), "
        "his body's level %.3f -> %.3f%s",
        kName, placed, static_cast<unsigned long long>(blow.target), blow.swing, blow.via,
        blow.animal ? "an animal" : "a person", blow.power, blow.killed ? ", KILLING" : "",
        blow.thrust ? ", a thrust" : "", blow.at[0], blow.at[1], blow.at[2],
        cut.axisKnown ? blow.at[2] - feet[2] : NAN, shape, spots[0].drawn, spots[0].radius,
        cut.radiusFactor, spots[0].amount, spots[0].limit,
        MarkShows(spots[0].limit, before.level) ? "SHOWS" : "does NOT show", plan.levelCap,
        oldShows ? "would have shown too" : "would have drawn nothing (bout 240)", before.spots,
        after.spots, before.level, after.level, levelNote);
    return placed;
}

int NeckSpots(uintptr_t person, const float (*at)[3], int count, float radius, float amount, char* why,
              size_t whySize) {
    const auto refuse = [&](const char* reason) {
        std::snprintf(why, whySize, "%s", reason);
        return 0;
    };
    if (!g_installed.load(std::memory_order_acquire) || !person) return refuse("gash.txt's code is not in");
    if (!g_found.ok()) return refuse("the game's blood request was not found");
    if (g_faulted) return refuse("the game's blood request faulted earlier");
    const int option = BloodOption();
    if (option == 0) return refuse("the game's Blood option is off");
    if (option < 0) return refuse("the game's Blood option is not known");
    uintptr_t model = 0, def = 0, mask = 0;
    uint8_t flags = 0;
    if (!ReadValue(person + kModelAt, &model) || model < 0x10000 || !ReadValue(model + kModelDefAt, &def) ||
        def < 0x10000 || !ReadValue(def + kDefFlagsAt, &flags) || !ReadValue(def + kDefMaskAt, &mask)) {
        return refuse("his model is not read");
    }
    if (!(flags & kDefBlood) || !mask) return refuse("his model takes no blood");
    const Config c = Current();
    const float factor = blood::SpotRadiusFactor();
    int placed = 0;
    const blood::OwnRequests own;  // never the katana's (blood.txt)
    for (int i = 0; i < count; ++i) {
        Spot s;
        for (int k = 0; k < 3; ++k) s.at[k] = at[i][k];
        s.dir[2] = -1.0f;
        s.drawn = radius;
        s.radius = factor > 0.0f ? radius / factor : radius;
        s.amount = amount;
        s.limit = c.mark;
        if (!std::isfinite(s.at[0] + s.at[1] + s.at[2])) continue;
        if (!CallWorker(person, s, kNoAngle, kNoAngle)) {
            g_faulted = true;
            Log("%s: the game's ADD_BLOOD_AT_FIXED_POS FAULTED on %llX (the neck's spot %d): no more gashes "
                "until the game restarts",
                kName, static_cast<unsigned long long>(person), i);
            return refuse("the game's blood request FAULTED");
        }
        ++placed;
    }
    if (!placed) return refuse("no spot had a place");
    why[0] = '\0';
    return placed;
}

// --- The wipe (blade_wipe.txt, BladeWipe.h): strips and the clean -------------------------------
//
// On whichever blade is wiped (its profile, WeaponBlood.h): its model as a hit finds it
// (BladeThing), its own frame from its points as realhit has them now (HeldBladeEnds).

namespace {

struct WipeOrder {
    BladeId blade = BladeId::Katana;
    float z = 0.0f;
    float strength = 0.0f;
};

constexpr int kMostWipeOrders = 64;  // a wipe's sweep, the hilt's strips and a flick's together
constexpr int kStripsPerStep = 4;        // at most this many a camera update (16 per model a frame)
constexpr uint64_t kWipeLineQuietMs = 400;  // a strips line once they stop this long

std::mutex g_wipeLock;
WipeOrder g_wipeOrders[kMostWipeOrders];  // g_wipeLock
int g_wipeCount = 0;                      // g_wipeLock
bool g_cleanWanted[weapon::kBloodBlades] = {};  // g_wipeLock
// BladeCleaning.h: a second clean this long after the first (the hand's blood the game passes on
// to the hilt, and spots the renderer had not taken yet, come back after the first).
constexpr uint64_t kRecleanMs = 300;
uint64_t g_recleanAt[weapon::kBloodBlades] = {};  // g_wipeLock; 0: none
uint32_t g_wipeDropped = 0;               // g_wipeLock

// The camera update's own: the strips since the last line.
struct StripRun {
    const BloodProfile* blade = nullptr;
    int count = 0;
    float zLow = 0.0f, zHigh = 0.0f;
    float levelFirst = NAN, levelLast = NAN;
    int spotsLast = -1;
    const char* frame = "";
    uint64_t lastTick = 0;
} g_run;

void SayStrips(const char* why) {
    if (g_run.count == 0 || !g_run.blade) return;
    const BloodProfile& b = *g_run.blade;
    Log("%s: the wipe took blood off %s: %d strip(s) from Z %.0f to %.0f cm along it (%.0f%% to "
        "%.0f%% of the blade), each a spot of the game's of a negative amount (radius %.0f cm) "
        "placed in %s; its level %.3f -> %.3f, %d spot(s) waiting%s",
        kName, b.name, g_run.count, g_run.zLow, g_run.zHigh,
        (g_run.zLow - b.guardZ) / (b.tipZ - b.guardZ) * 100.0f,
        (g_run.zHigh - b.guardZ) / (b.tipZ - b.guardZ) * 100.0f, kStripRadius, g_run.frame,
        g_run.levelFirst, g_run.levelLast, g_run.spotsLast, why);
    g_run = StripRun{};
}

// The wiped blade's model (BladeThing: the katana's from Jin's newest weapon, as before), or 0.
uintptr_t WipedModel(const BloodProfile& p) {
    return BladeModel(BladeThing(p, g_jin.load(std::memory_order_relaxed), realhit::JinWeapon()));
}

// Its points in the world now: the katana's as before (KatanaEnds), any other blade in
// whichever hand holds it.
bool WipedEnds(const BloodProfile& p, float first[3], float last[3]) {
    return p.id == BladeId::Katana ? realhit::KatanaEnds(first, last)
                                   : realhit::HeldBladeEnds(p.id == BladeId::Tanto, first, last);
}

// One blade's strips and clean (the orders all on it).
void WipeBlade(const BloodProfile& prof, const WipeOrder* orders, int count, bool clean,
               uint64_t now) {
    const auto refuse = [&](const char* why) {
        static uint64_t said = 0;
        if (now - said >= 2000) {
            said = now;
            Log("%s: the wipe: nothing taken off %s: %s", kName, prof.name, why);
        }
    };
    if (g_faulted) return refuse("the game's blood request faulted earlier");
    if (!g_found.request) return refuse("the game's blood request NOT found");
    if (count > 0 && !g_found.record) {
        refuse("the blood record's layout NOT as expected: no strips, the clean only");
        count = 0;
    }
    if (BloodOption() == 0) return refuse("the game's Blood option is off");
    const uintptr_t model = WipedModel(prof);
    if (!model) return refuse("its model is not known (or takes no blood)");
    float first[3], last[3];
    uintptr_t entity = 0;
    BloodProfile b = prof;
    BladeLocal local;
    if (WipedEnds(prof, first, last)) {
        const float d[3] = {last[0] - first[0], last[1] - first[1], last[2] - first[2]};
        b = weapon::FitBlade(prof, Len3(d));
        local = LocateOn(b, model, first, last, &entity);
    }
    float axis[3];
    LocalAxis(local, axis);
    for (int i = 0; i < count; ++i) {
        const Record before = ReadRecord(model);
        if (!before.at) break;  // no blood record: nothing on it to take off
        const Strip strip = WipeStrip(orders[i].strength, before.level);
        Request r;
        r.amount = strip.amount;
        r.radius = strip.radius;
        r.floor = strip.floor;
        r.limit1 = 1.0f;
        r.limit2 = 1.0f;
        r.fade = 0;
        if (LocalAt(local, orders[i].z, r.at, b)) {
            r.at[3] = 1.0f;
            r.onJoint = 1;
            r.joint = -1;
            std::memcpy(r.dir, axis, sizeof(axis));
        } else {
            // World places: the blade at this Z, as it is now.
            if (!WipedEnds(prof, first, last)) break;
            const float t = weapon::PointShare(b, orders[i].z);
            for (int k = 0; k < 3; ++k) {
                r.at[k] = first[k] + (last[k] - first[k]) * t;
                r.dir[k] = last[k] - first[k];
            }
            r.at[3] = 1.0f;
        }
        if (!CallRequest(model, &r)) {
            g_faulted = true;
            Log("%s: the game's model blood request FAULTED on %s's model %llX (the wipe): no more "
                "gashes or blade blood until the game restarts",
                kName, prof.name, static_cast<unsigned long long>(model));
            return;
        }
        const Record after = ReadRecord(model);
        if (g_run.count == 0) {
            g_run.blade = &prof;
            g_run.zLow = g_run.zHigh = orders[i].z;
            g_run.levelFirst = before.level;
        }
        ++g_run.count;
        g_run.zLow = std::fmin(g_run.zLow, orders[i].z);
        g_run.zHigh = std::fmax(g_run.zHigh, orders[i].z);
        g_run.levelLast = after.level;
        g_run.spotsLast = after.spots;
        g_run.frame = FrameName(local.kind);
        g_run.lastTick = now;
    }
    if (!clean) return;
    SayStrips(", then the clean");
    const Record before = ReadRecord(model);
    if (!g_found.setLevel) {
        Log("%s: the wipe's clean: SET_BLOOD_LEVEL's worker NOT found: the strips only on %s (its "
            "level %.3f)", kName, prof.name, before.level);
        return;
    }
    if (!CallSetLevel(model, 0.0f)) {
        g_faulted = true;
        Log("%s: the game's SET_BLOOD_LEVEL FAULTED on %s's model %llX: no more gashes or "
            "blade blood until the game restarts",
            kName, prof.name, static_cast<unsigned long long>(model));
        return;
    }
    const Record after = ReadRecord(model);
    float setTo = NAN;
    if (after.at) ReadValue(after.at + kRecordSetAt, &setTo);
    Log("%s: the wipe's clean: the game's SET_BLOOD_LEVEL 0 on %s's model %llX "
        "(+0x%X): %s; its level %.3f -> %.3f, %d -> %d spot(s) waiting, its set level %.3f (the "
        "renderer sets the whole mask to it)",
        kName, prof.name, static_cast<unsigned long long>(model), g_found.setLevel,
        before.at ? "it had blood" : "it had no blood record (already clean)", before.level,
        after.level, before.spots, after.spots, setTo);
    // The next hit's line: its level FELL since (the clean).
}

}  // namespace

void NoteBladeThing(BladeId blade, uintptr_t thing) {
    static uintptr_t noted[weapon::kBloodBlades] = {};  // the camera update only
    const int i = static_cast<int>(blade);
    if (!g_installed.load(std::memory_order_acquire) || i < 0 || i >= weapon::kBloodBlades ||
        !thing || noted[i] == thing) {
        return;
    }
    const BloodProfile* p = weapon::Blood().Of(blade);
    if (!p || p->hitWeapon) return;  // the katana's is the game's weapon (blood.txt finds it)
    const uintptr_t model = BladeModel(thing);
    if (!model) return;  // not (yet) a model that takes blood: asked again next image
    noted[i] = thing;
    blood::NoteBladeModel(model);
}

void QueueWipe(BladeId blade, float z, float strength) {
    if (!std::isfinite(z) || !(strength > 0.0f)) return;
    std::lock_guard guard(g_wipeLock);
    if (g_wipeCount >= kMostWipeOrders) {
        ++g_wipeDropped;
        return;
    }
    g_wipeOrders[g_wipeCount++] = WipeOrder{blade, z, strength};
}

void QueueClean(BladeId blade, bool again) {
    const int i = static_cast<int>(blade);
    if (i < 0 || i >= weapon::kBloodBlades) return;
    std::lock_guard guard(g_wipeLock);
    g_cleanWanted[i] = true;
    g_recleanAt[i] = again ? GetTickCount64() + kRecleanMs : 0;
}

void Step() {
    if (!g_installed.load(std::memory_order_acquire)) return;
    WipeOrder orders[kStripsPerStep];
    int count = 0;
    bool clean[weapon::kBloodBlades] = {};
    uint32_t dropped = 0;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard guard(g_wipeLock);
        // The orders on one blade at a time: the first's, in a row.
        while (count < kStripsPerStep && count < g_wipeCount &&
               g_wipeOrders[count].blade == g_wipeOrders[0].blade) {
            orders[count] = g_wipeOrders[count];
            ++count;
        }
        for (int i = count; i < g_wipeCount; ++i) g_wipeOrders[i - count] = g_wipeOrders[i];
        g_wipeCount -= count;
        // A clean waits for the strips before it, so the line says them first.
        for (int b = 0; b < weapon::kBloodBlades; ++b) {
            bool waiting = false;
            for (int i = 0; i < g_wipeCount; ++i) {
                waiting = waiting || static_cast<int>(g_wipeOrders[i].blade) == b;
            }
            if (g_cleanWanted[b] && !waiting) {
                clean[b] = true;
                g_cleanWanted[b] = false;
            } else if (g_recleanAt[b] != 0 && now >= g_recleanAt[b] && !g_cleanWanted[b] &&
                       !waiting) {
                clean[b] = true;  // the second clean (BladeCleaning.h)
                g_recleanAt[b] = 0;
            }
        }
        dropped = g_wipeDropped;
        g_wipeDropped = 0;
    }
    bool anyClean = false;
    for (bool c : clean) anyClean = anyClean || c;
    if (count == 0 && !anyClean) {
        if (g_run.count && now - g_run.lastTick >= kWipeLineQuietMs) SayStrips("");
        return;
    }
    if (dropped) {
        Log("%s: the wipe: %u strip(s) dropped (more than %d waiting)", kName, dropped,
            kMostWipeOrders);
    }
    // A run of strips on another blade ends the line of the last one's.
    if (count > 0 && g_run.count && g_run.blade && g_run.blade->id != orders[0].blade) SayStrips("");
    const weapon::BloodTable& table = weapon::Blood();
    if (count > 0) {
        const BloodProfile* p = table.Of(orders[0].blade);
        const int slot = static_cast<int>(orders[0].blade);
        const bool cleanToo = slot >= 0 && slot < weapon::kBloodBlades && clean[slot];
        if (p) {
            WipeBlade(*p, orders, count, cleanToo, now);
        } else {
            Log("%s: the wipe: %s has no blood profile: nothing taken off", kName,
                weapon::BladeName(orders[0].blade));
        }
        if (cleanToo) clean[slot] = false;
    }
    for (int b = 0; b < weapon::kBloodBlades; ++b) {
        if (!clean[b]) continue;
        if (const BloodProfile* p = table.Of(static_cast<BladeId>(b))) {
            WipeBlade(*p, nullptr, 0, true, now);
        }
    }
}

// --- The player's own blood (SelfBlood.h) -----------------------------------------------------------

namespace {

constexpr int32_t kSelfSpotsRoom = 12;       // more spots waiting than this (16 fit): the seams wait
constexpr uint64_t kSeamLineMs = 2000;       // at most one seam line in this long
constexpr uintptr_t kMaskExtents = 0x30;     // [[definition +0xD0] +0x30]: the volume's size, cm
constexpr uintptr_t kRecordVolume = 0x718;   // three 16-bit counts of texels

struct SelfState {
    uintptr_t model = 0;
    float said = 0.0f;  // the level last logged
    blood::SeamWait wait[2];
    bool volumeSaid = false;
    uint64_t lineTick = 0;
    int unsaid = 0;
} g_self;                    // the camera update's own
bool g_selfFaulted = false;  // the same

void SayWhyNoSeam(const char* why) {
    static const char* said = nullptr;
    if (said == why) return;
    said = why;
    Log("%s: the seams on your forearms are NOT faded: %s", blood::kName, why);
}

// The blood volume's texel, once a body: the seam's reach should be a few of them.
void SayVolume(uintptr_t model, uintptr_t record) {
    uintptr_t def = 0, mask = 0;
    uint16_t n[3] = {};
    float size[3] = {};
    if (!Read(record + kRecordVolume, n, sizeof(n)) || !ReadValue(model + kModelDefAt, &def) ||
        !ReadValue(def + kDefMaskAt, &mask) || !Read(mask + kMaskExtents, size, sizeof(size)) ||
        !n[0] || !n[1] || !n[2]) {
        return;
    }
    g_self.volumeSaid = true;
    Log("%s: your blood mask: %u x %u x %u texels over %.0f x %.0f x %.0f cm: %.1f x %.1f x %.1f cm "
        "each",
        blood::kName, static_cast<unsigned>(n[0]), static_cast<unsigned>(n[1]),
        static_cast<unsigned>(n[2]), size[0], size[1], size[2], size[0] / n[0], size[1] / n[1],
        size[2] / n[2]);
}

// One forearm's spot, when it is due. True: sent.
bool FadeSeam(int side, uintptr_t palette, const blood::SelfWords& words, uint64_t now) {
    blood::SeamWait& wait = g_self.wait[side];
    float elbow[16], middle[16], hand[16];
    const auto joint = [&](int32_t j, float m[16]) {
        return Read(palette + static_cast<uintptr_t>(j + 1) * 0x40, m, 16 * sizeof(float));
    };
    if (!joint(blood::kSeamElbow[side], elbow) || !joint(blood::kSeamJoint[side], middle) ||
        !joint(blood::kSeamHand[side], hand) ||
        !blood::IsForearm(elbow + 12, middle + 12, hand + 12)) {
        SayWhyNoSeam("a forearm's joints are not where they should be on this body");
        return false;
    }
    const Record record = ReadRecord(g_self.model);
    if (!wait.Step(now, middle + 12,
                   record.at && record.spots >= 0 && record.spots <= kSelfSpotsRoom)) {
        return false;
    }
    const blood::SeamSpot spot = blood::PlanSeam(side, words.seam, words.seamReach, words.seamAt);
    if (!(spot.amount < 0.0f)) return false;
    Request r;  // no actor: the renderer takes the model's own skeleton
    r.amount = spot.amount;
    r.radius = spot.radius;
    r.floor = 0.0f;  // nothing off the rest of the body
    r.limit1 = 1.0f;
    r.limit2 = 1.0f;
    r.fade = 0;
    r.at[0] = spot.alongX;
    r.at[3] = 1.0f;
    r.dir[0] = 1.0f;
    r.onJoint = 1;
    r.joint = blood::kSeamJoint[side];
    if (!CallRequest(g_self.model, &r)) {
        g_selfFaulted = true;
        Log("%s: the game's blood request FAULTED on your model %llX: the seams are left until the "
            "game restarts",
            blood::kName, static_cast<unsigned long long>(g_self.model));
        return false;
    }
    return true;
}

void ForgetSeams() {
    for (blood::SeamWait& w : g_self.wait) w.Clear();
}

}  // namespace

void SelfStep(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire) || g_selfFaulted) return;
    blood::NoteJin(jin);
    const uintptr_t model = jin ? BladeModel(jin) : 0;  // his, when it takes blood
    if (!model) return;
    if (model != g_self.model) {
        g_self = SelfState{};
        g_self.model = model;
    }
    const uint64_t now = GetTickCount64();
    const blood::SelfWords words = blood::Self();
    uint32_t requests = 0;
    float uncapped = 0.0f;
    bool landed = blood::TakeSelfRequests(&requests, &uncapped);
    float test = 0.0f;
    if (blood::TakeSelfTest(&test)) {
        bool ok = false;
        if (g_found.setLevel && BloodOption() != 0) {
            blood::OwnRequests own;
            ok = CallSetLevel(model, test);
        }
        Log("%s: self_test: your blood %s %.2f everywhere (the game's SET_BLOOD_LEVEL)",
            blood::kName, ok ? "set to" : "could NOT be set to", test);
        if (ok) {
            ForgetSeams();
            landed = test > 0.0f;
            uncapped = test;
        }
    }
    if (landed) {
        for (blood::SeamWait& w : g_self.wait) w.Landed(now);
    }
    if (!g_found.record) {
        if (landed) SayWhyNoSeam("the blood record's layout is not as expected");
        return;
    }
    const Record record = ReadRecord(model);
    const float level =
        record.at && std::isfinite(record.level) && record.level > 0.0f ? record.level : 0.0f;
    if (blood::LevelNews(g_self.said, level)) {
        if (level > g_self.said) {
            Log("%s: your blood level %.3f -> %.3f by %u request(s); without the cap (self_most "
                "%.2f) %.3f",
                blood::kName, g_self.said, level, requests, words.most, std::fmax(level, uncapped));
        } else {
            Log("%s: your blood level %.3f -> %.3f: dried, washed or cleaned by the game",
                blood::kName, g_self.said, level);
        }
        g_self.said = level;
    }
    if (record.at && !g_self.volumeSaid) SayVolume(model, record.at);
    if (!g_self.wait[0].due() && !g_self.wait[1].due()) return;
    if (!(words.seam > 0.0f) || !record.at) {  // not wanted, or the game took the last of it
        ForgetSeams();
        return;
    }
    if (BloodOption() == 0) return;
    float root[16];
    uintptr_t entity = 0, palette = 0;
    if (!g_found.request || !BladeRoot(model, root, &entity) ||
        !ReadValue(entity + kEntityPaletteAt, &palette)) {
        SayWhyNoSeam("your skeleton was not read, or the game's blood request was not found");
        return;
    }
    const uint64_t waited[2] = {g_self.wait[0].waited(now), g_self.wait[1].waited(now)};
    const bool left = FadeSeam(0, palette, words, now);
    const bool right = !g_selfFaulted && FadeSeam(1, palette, words, now);
    if (!left && !right) return;
    g_self.unsaid += (left ? 1 : 0) + (right ? 1 : 0);
    if (now - g_self.lineTick < kSeamLineMs) return;
    const int side = left ? 0 : 1;
    Log("%s: the seam faded on your %s (%.0f%% off, %.1f cm from the wrist, %.1f cm each way; %d "
        "spot(s) since the last line); %llu ms after the blood, the arm at %.0f cm/s",
        blood::kName,
        left && right ? "left and right forearms" : left ? "left forearm" : "right forearm",
        words.seam * 100.0f, words.seamAt, words.seamReach, g_self.unsaid,
        static_cast<unsigned long long>(waited[side]), g_self.wait[side].speed());
    g_self.lineTick = now;
    g_self.unsaid = 0;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "gash"; }
    // gash.txt: the game's ADD_BLOOD_AT_FIXED_POS for spots along a cut.
    bool Install(const feature::InstallCtx& c) override {
        gash::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // gash.txt: on without it (blood spots along a blade's cut, only with the game's Blood
        // option on), `off` or `probe` in it (Gash.h).
        {
            switches::Stream file(v.Dir(), L"gash.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            gash::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

// The body row (P5): blade_wipe.txt, the wipe's strips and its clean, on the katana's blood.
class WipeRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "gashwipe"; }
    void OnBody(const feature::BodyCtx& c) override {
        gash::Step();
        gash::SelfStep(c.jin);  // blood.txt's own: the seams on the forearms
    }
};
WipeRowFeature g_wipeRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }
feature::Feature& WipeRow() { return g_wipeRow; }

}  // namespace tsv::gash
