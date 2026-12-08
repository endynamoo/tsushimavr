#include "game/GashGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/SigScan.h"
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

// The katana entity's root ([[model +0x68] +0x278] [0], Gash.h kModelEntityAt), where the
// renderer places a spot on joint -1 of a request with no actor. False: not readable, or the
// entity leaves joint spots out ([+0xE2] & 8): world places then.
bool KatanaRoot(uintptr_t model, float root[16], uintptr_t* entityOut) {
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

// The katana's blade in its entity's frame, from realhit's blade points (Gash.h LocateBlade).
BladeLocal LocateKatana(uintptr_t model, const float first[3], const float last[3],
                        uintptr_t* entity) {
    float root[16];
    if (!KatanaRoot(model, root, entity)) return BladeLocal{};
    return LocateBlade(root, first, last);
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

// The katana's level after its last hit (BloodyBlade): the next hit's line says what became of
// it since (kept, taken by a wipe, or the spots taken by the renderer).
uintptr_t g_bladeModel = 0;
float g_bladeLevelAfter = NAN;
ULONGLONG g_bladeTick = 0;
uint32_t g_bladeHits = 0;  // since the level was last seen to fall (a wipe or a clean)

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
    char words[600];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (gash.txt)" : " (no gash.txt: the defaults)");
}

// The katana's blood (Gash.h PlanBlade): spots on its model where it met him, through the
// game's model request, as its own blade blood goes. Not under OwnRequests: blood.txt takes them
// for the katana's and scales them by its `katana` factors. One line a hit.
void BloodyBlade(const Config& c, const dismember::Blow& blow) {
    if (blow.otherBlade) {
        static bool said = false;
        if (!said) {
            said = true;
            Log("%s: the katana's blood: none from the tanto's or the second hand's hits (their "
                "model is not known here); the katana's own hits only",
                kName);
        }
        return;
    }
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
    const BladePlan plan = PlanBlade(c, cut, spots);
    if (plan.count == 0) {
        if (c.katana) {
            Log("%s: the katana's blood: none by swing %u: %s", kName, blow.swing, plan.why);
        }
        return;
    }
    uintptr_t model = 0, def = 0, mask = 0;
    uint8_t flags = 0;
    if (!blow.weapon || !ReadValue(blow.weapon + kModelAt, &model) || model < 0x10000 ||
        !ReadValue(model + kModelDefAt, &def) || def < 0x10000 ||
        !ReadValue(def + kDefFlagsAt, &flags) || !ReadValue(def + kDefMaskAt, &mask) ||
        !(flags & kDefBlood) || !mask) {
        static bool said = false;
        if (!said) {
            said = true;
            Log("%s: the katana's blood: NONE: weapon %llX's model (%llX) %s", kName,
                static_cast<unsigned long long>(blow.weapon), static_cast<unsigned long long>(model),
                model >= 0x10000 ? "takes no blood (no blood flag or mask)" : "was not read");
        }
        return;
    }
    const Record before = ReadRecord(model);
    // What became of the level since the last hit's (bout 231: proves it lasts until a wipe).
    char since[200] = "the first hit on it";
    if (model == g_bladeModel && std::isfinite(g_bladeLevelAfter)) {
        const double ago = static_cast<double>(GetTickCount64() - g_bladeTick) / 1000.0;
        const bool fell = std::isfinite(before.level) && before.level < g_bladeLevelAfter - 0.01f;
        if (fell) g_bladeHits = 0;
        std::snprintf(since, sizeof(since), "%.3f after its last hit %.1f s ago, %s", g_bladeLevelAfter,
                      ago,
                      fell ? "FELL since (a wipe or the game's clean)"
                           : "kept since");
    } else {
        g_bladeHits = 0;
    }
    // Bout 234: in the katana's own frame (a spot on its entity's root, joint -1), so the
    // renderer puts it on the blade where the blade is when it draws (Gash.h, the katana's
    // blood); world places only when that frame is not known.
    const float first[3] = {cut.hilt[0], cut.hilt[1], cut.hilt[2]};
    const float last[3] = {cut.hilt[0] + cut.blade[0], cut.hilt[1] + cut.blade[1],
                           cut.hilt[2] + cut.blade[2]};
    uintptr_t entity = 0;
    const BladeLocal local = LocateKatana(model, first, last, &entity);
    float axis[3];
    LocalAxis(local, axis);
    int placed = 0;
    for (int i = 0; i < plan.count; ++i) {
        Request r;
        r.amount = spots[i].amount;
        std::memcpy(r.at, spots[i].at, sizeof(r.at));
        r.radius = spots[i].radius;
        std::memcpy(r.dir, spots[i].dir, sizeof(r.dir));
        if (LocalAt(local, plan.z[i], r.at)) {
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
            Log("%s: the game's model blood request FAULTED on the katana's model %llX: no more "
                "gashes or katana blood until the game restarts",
                kName, static_cast<unsigned long long>(model));
            break;
        }
        ++placed;
    }
    if (!placed) return;
    const Record after = ReadRecord(model);
    ++g_bladeHits;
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
    const auto ofBlade = [](float z) { return (z - kGuardZ) / (kTipZ - kGuardZ) * 100.0f; };
    float most = 0.0f;
    for (int i = 0; i < plan.count; ++i) most = std::fmax(most, spots[i].amount);
    Log("%s: the katana's blood: %d spot(s) on its model %llX by swing %u (%s%s, power %.2f, on "
        "%s), met at %.0f%% of the blade from the guard; spread from %.0f%% to %.0f%% of it "
        "(Z %.0f to %.0f cm along the sword), gathered at %.0f%%: amount %.2f to %.2f (the most "
        "there), limit %.2f, "
        "radius %.1f cm (then blood.txt's katana factors); placed in %s (entity %llX, the ends "
        "%.1f cm from the sword's frame: Z %.1f %.1f %.1f and %.1f %.1f %.1f); its level %.3f "
        "-> %.3f%s, %d spot(s) waiting (%d before); hit %u on it since its last clean; its level "
        "was %s",
        kName, placed, static_cast<unsigned long long>(model), blow.swing,
        blow.thrust ? "a thrust" : "a cut", blow.killed ? ", KILLING" : "", blow.power,
        blow.animal ? "an animal" : "a person", plan.share * 100.0f, ofBlade(plan.z[0]),
        ofBlade(plan.z[plan.count - 1]), plan.z[0], plan.z[plan.count - 1], plan.focus * 100.0f,
        spots[0].amount, most, spots[0].limit, spots[0].radius, FrameName(local.kind),
        static_cast<unsigned long long>(entity), local.off, local.from[0], local.from[1],
        local.from[2], local.to[0], local.to[1], local.to[2], before.level, after.level, took,
        after.spots, before.spots, g_bladeHits, since);
    g_bladeModel = model;
    g_bladeLevelAfter = after.level;
    g_bladeTick = GetTickCount64();
}

int NoteHit(const dismember::Blow& blow) {
    if (!g_installed.load(std::memory_order_acquire) || !blow.target) {
        return 0;
    }
    const Config c = Current();
    if (!c.on) {
        return 0;
    }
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
    // The katana's blood first, on every landed hit, whoever it met (bout 231: it waited on the
    // gash's Judge below, so the bear's hits, taken for a horse's, left it clean).
    if (const Why blade = JudgeBlade(c, v); blade == Why::Gash) {
        BloodyBlade(c, blow);
    } else if (c.probe || blade == Why::Faulted || blade == Why::CodeMissing ||
               blade == Why::BloodUnknown) {
        Log("%s: the katana's blood: none by swing %u (%s): %s", kName, blow.swing, blow.via,
            WhyText(blade));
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
    const Record after = ReadRecord(model);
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
        "amount %.2f each, limit %.2f; his record: %d -> %d spot(s) waiting, his body's level "
        "%.3f -> %.3f",
        kName, placed, static_cast<unsigned long long>(blow.target), blow.swing, blow.via,
        blow.animal ? "an animal" : "a person", blow.power, blow.killed ? ", KILLING" : "",
        blow.thrust ? ", a thrust" : "", blow.at[0], blow.at[1], blow.at[2],
        cut.axisKnown ? blow.at[2] - feet[2] : NAN, shape, spots[0].drawn, spots[0].radius,
        cut.radiusFactor, spots[0].amount, spots[0].limit, before.spots, after.spots, before.level,
        after.level);
    return placed;
}

// --- The wipe (blade_wipe.txt, BladeWipe.h): strips and the clean -------------------------------

namespace {

struct WipeOrder {
    float z = 0.0f;
    float strength = 0.0f;
};

constexpr int kMostWipeOrders = 32;
constexpr int kStripsPerStep = 4;        // at most this many a camera update (16 per model a frame)
constexpr uint64_t kWipeLineQuietMs = 400;  // a strips line once they stop this long

std::mutex g_wipeLock;
WipeOrder g_wipeOrders[kMostWipeOrders];  // g_wipeLock
int g_wipeCount = 0;                      // g_wipeLock
bool g_cleanWanted = false;               // g_wipeLock
uint32_t g_wipeDropped = 0;               // g_wipeLock

// The camera update's own: the strips since the last line.
struct StripRun {
    int count = 0;
    float zLow = 0.0f, zHigh = 0.0f;
    float levelFirst = NAN, levelLast = NAN;
    int spotsLast = -1;
    const char* frame = "";
    uint64_t lastTick = 0;
} g_run;

void SayStrips(const char* why) {
    if (g_run.count == 0) return;
    Log("%s: the wipe took blood off the katana: %d strip(s) from Z %.0f to %.0f cm along the "
        "sword (%.0f%% to %.0f%% of the blade), each a spot of the game's of a negative amount "
        "(radius %.0f cm) placed in %s; its level %.3f -> %.3f, %d spot(s) waiting%s",
        kName, g_run.count, g_run.zLow, g_run.zHigh,
        (g_run.zLow - kGuardZ) / (kTipZ - kGuardZ) * 100.0f,
        (g_run.zHigh - kGuardZ) / (kTipZ - kGuardZ) * 100.0f, kStripRadius, g_run.frame,
        g_run.levelFirst, g_run.levelLast, g_run.spotsLast, why);
    g_run = StripRun{};
}

// The katana's model ([weapon +0x2E8]) when it takes blood, or 0.
uintptr_t KatanaModel(uintptr_t weapon) {
    uintptr_t model = 0, def = 0, mask = 0;
    uint8_t flags = 0;
    if (!weapon || !ReadValue(weapon + kModelAt, &model) || model < 0x10000 ||
        !ReadValue(model + kModelDefAt, &def) || def < 0x10000 ||
        !ReadValue(def + kDefFlagsAt, &flags) || !ReadValue(def + kDefMaskAt, &mask) ||
        !(flags & kDefBlood) || !mask) {
        return 0;
    }
    return model;
}

}  // namespace

void QueueWipe(float z, float strength) {
    if (!std::isfinite(z) || !(strength > 0.0f)) return;
    std::lock_guard guard(g_wipeLock);
    if (g_wipeCount >= kMostWipeOrders) {
        ++g_wipeDropped;
        return;
    }
    g_wipeOrders[g_wipeCount++] = WipeOrder{z, strength};
}

void QueueClean() {
    std::lock_guard guard(g_wipeLock);
    g_cleanWanted = true;
}

void Step() {
    if (!g_installed.load(std::memory_order_acquire)) return;
    WipeOrder orders[kStripsPerStep];
    int count = 0;
    bool clean = false;
    uint32_t dropped = 0;
    {
        std::lock_guard guard(g_wipeLock);
        count = g_wipeCount < kStripsPerStep ? g_wipeCount : kStripsPerStep;
        for (int i = 0; i < count; ++i) orders[i] = g_wipeOrders[i];
        for (int i = count; i < g_wipeCount; ++i) g_wipeOrders[i - count] = g_wipeOrders[i];
        g_wipeCount -= count;
        // The clean waits for the strips before it, so the line says them first.
        if (g_cleanWanted && g_wipeCount == 0) {
            clean = true;
            g_cleanWanted = false;
        }
        dropped = g_wipeDropped;
        g_wipeDropped = 0;
    }
    const uint64_t now = GetTickCount64();
    if (count == 0 && !clean) {
        if (g_run.count && now - g_run.lastTick >= kWipeLineQuietMs) SayStrips("");
        return;
    }
    if (dropped) {
        Log("%s: the wipe: %u strip(s) dropped (more than %d waiting)", kName, dropped,
            kMostWipeOrders);
    }
    const auto refuse = [&](const char* why) {
        static uint64_t said = 0;
        if (now - said >= 2000) {
            said = now;
            Log("%s: the wipe: nothing taken off the katana: %s", kName, why);
        }
    };
    if (g_faulted) return refuse("the game's blood request faulted earlier");
    if (!g_found.request) return refuse("the game's blood request NOT found");
    if (count > 0 && !g_found.record) {
        refuse("the blood record's layout NOT as expected: no strips, the clean only");
        count = 0;
    }
    if (BloodOption() == 0) return refuse("the game's Blood option is off");
    const uintptr_t model = KatanaModel(realhit::JinWeapon());
    if (!model) return refuse("the katana's model is not known (or takes no blood)");
    float first[3], last[3];
    uintptr_t entity = 0;
    const BladeLocal local = realhit::KatanaEnds(first, last)
                                 ? LocateKatana(model, first, last, &entity)
                                 : BladeLocal{};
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
        if (LocalAt(local, orders[i].z, r.at)) {
            r.at[3] = 1.0f;
            r.onJoint = 1;
            r.joint = -1;
            std::memcpy(r.dir, axis, sizeof(axis));
        } else {
            // World places: the blade at this Z, as it is now.
            if (!realhit::KatanaEnds(first, last)) break;
            const float t = PointShare(orders[i].z);
            for (int k = 0; k < 3; ++k) {
                r.at[k] = first[k] + (last[k] - first[k]) * t;
                r.dir[k] = last[k] - first[k];
            }
            r.at[3] = 1.0f;
        }
        if (!CallRequest(model, &r)) {
            g_faulted = true;
            Log("%s: the game's model blood request FAULTED on the katana's model %llX (the "
                "wipe): no more gashes or katana blood until the game restarts",
                kName, static_cast<unsigned long long>(model));
            return;
        }
        const Record after = ReadRecord(model);
        if (g_run.count == 0) {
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
        Log("%s: the wipe's clean: SET_BLOOD_LEVEL's worker NOT found: the strips only (its "
            "level %.3f)", kName, before.level);
        return;
    }
    if (!CallSetLevel(model, 0.0f)) {
        g_faulted = true;
        Log("%s: the game's SET_BLOOD_LEVEL FAULTED on the katana's model %llX: no more gashes or "
            "katana blood until the game restarts",
            kName, static_cast<unsigned long long>(model));
        return;
    }
    const Record after = ReadRecord(model);
    float setTo = NAN;
    if (after.at) ReadValue(after.at + kRecordSetAt, &setTo);
    Log("%s: the wipe's clean: the game's SET_BLOOD_LEVEL 0 on the katana's model %llX "
        "(+0x%X): %s; its level %.3f -> %.3f, %d -> %d spot(s) waiting, its set level %.3f (the "
        "renderer sets the whole mask to it)",
        kName, static_cast<unsigned long long>(model), g_found.setLevel,
        before.at ? "it had blood" : "it had no blood record (already clean)", before.level,
        after.level, before.spots, after.spots, setTo);
    // The next hit's line: its level FELL since (the clean).
}

}  // namespace tsv::gash
