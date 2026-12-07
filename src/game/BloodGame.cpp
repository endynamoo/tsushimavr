#include "game/BloodGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"

// More blood (Blood.h has the rules and the static notes). The owner, 2026-12-06: "Can we
// increase all blood effects by like 150%".
namespace tsv::blood {
namespace {

uintptr_t g_base = 0;
Found g_found;
SafetyHookMid g_amountHook, g_radiusHook, g_levelHook, g_particlesHook, g_gpuHook, g_shaderHook;

// The factors, for the hooks (any thread).
std::atomic<float> g_body{1.0f}, g_level{1.0f}, g_size{1.0f}, g_particles{1.0f}, g_shader{1.0f},
    g_blade{1.0f};
std::atomic<float> g_face{0.0f};  // cm above his feet (Blood.h AtFace); 0 none
std::atomic<float> g_katana{1.0f}, g_katanaSize{1.0f}, g_katanaNear{0.0f};
// The player's blade in the world (NoteBlade), for the katana's requests.
std::mutex g_bladeLock;
float g_bladeHilt[3] = {}, g_bladeTip[3] = {};
uint64_t g_bladeTick = 0;
constexpr uint64_t kBladeFreshMs = 250;
// What the face test and the katana did, for a line every 5 s (Summary).
std::atomic<uint32_t> g_faceKept{0}, g_faceSpots{0}, g_katanaScaled{0}, g_katanaSpots{0};
std::atomic<float> g_katanaLast[4] = {};  // amount before, after, radius before, after
std::atomic<uint64_t> g_summaryTick{0};
// The katana's model ([weapon+0x2E8]), or 0 when not known: then the place decides.
std::atomic<uintptr_t> g_katanaModel{0};
thread_local int t_own = 0;  // OwnRequests: the mod's own requests (the gash) on this thread
std::atomic<bool> g_probe{false};
std::atomic<bool> g_radiusHooked{false};
std::atomic<uint32_t> g_probeLines{0};
constexpr uint32_t kMostProbeLines = 200;

std::mutex g_lock;
Config g_config;  // g_lock
bool g_said = false;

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

// The player's Blood option, read fresh: 0 is off. -1 when it cannot be read.
int Option() {
    uint8_t v = 0;
    if (!g_found.option || !ReadValue(g_base + g_found.option, &v)) return -1;
    return v;
}

// The request's fields (Blood.h): +0x10 the place, +0x20 the radius, +0x48 the place is on a
// joint, +0x50 the actor, +0x58 the joint.
constexpr uintptr_t kReqPlace = 0x10, kReqRadius = 0x20, kReqOnJoint = 0x48, kReqActor = 0x50,
                    kReqJoint = 0x58;
// A person: his definition [+0x28], its rig ([def+0x190] -> [+0x18]: the joint count at +0x18,
// as DismemberGame.cpp Rig), his joints' world matrices [+0x278] (0x40 each, the first the
// root; the place at +0x30), his feet at +0x180.
constexpr int32_t kPersonJoints = 100;  // fewer: a weapon or a prop, not a person

enum class Kind { Plain, Face, Katana };

// What a blood request is for: his head or face (the place, or its joint, at least `face` cm
// over his feet), the katana (no actor, a spot within `katana_near` cm of the player's blade),
// or anything else. `above` the height over his feet, `nearBlade` the distance from the blade (or
// -1 each when not known).
Kind KindOf(uintptr_t request, uintptr_t model, float* above, float* nearBlade) {
    *above = -1.0f;
    *nearBlade = -1.0f;
    uint8_t onJoint = 0;
    uintptr_t actor = 0;
    int32_t joint = -1;
    float place[3] = {}, radius = 0.0f;
    if (!ReadValue(request + kReqOnJoint, &onJoint) || !ReadValue(request + kReqActor, &actor) ||
        !ReadValue(request + kReqJoint, &joint) || !Read(request + kReqPlace, place, 12) ||
        !ReadValue(request + kReqRadius, &radius)) {
        return Kind::Plain;
    }
    const bool spot = radius > 0.0f && radius < kWholeBody && std::isfinite(place[0] + place[1] + place[2]);
    const float face = g_face.load(std::memory_order_relaxed);
    if (actor >= 0x10000 && face > 0.0f) {
        uintptr_t def = 0, skeleton = 0, rig = 0;
        int32_t joints = 0;
        float feet[3] = {};
        if (ReadValue(actor + 0x28, &def) && ReadValue(def + 0x190, &skeleton) &&
            ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, &joints) &&
            joints >= kPersonJoints && joints <= 4096 && Read(actor + 0x180, feet, 12)) {
            float at[3] = {};
            uintptr_t palette = 0;
            bool known = false;
            if (onJoint && joint >= 0 && joint < joints) {
                known = ReadValue(actor + 0x278, &palette) &&
                        Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, at, 12);
            } else if (!onJoint && spot) {
                std::memcpy(at, place, sizeof(at));
                known = true;
            }
            if (known && std::isfinite(at[2] - feet[2])) {
                *above = at[2] - feet[2];
                if (AtFace(*above, face)) return Kind::Face;
            }
        }
    }
    const float reach = g_katanaNear.load(std::memory_order_relaxed);
    // The game's blood on a blade (+0x781B70) and ADD_BLOOD_AT_FIXED_POS (+0x586B80, the gash's
    // too) both leave the actor field 0: with the katana's model known, only its own requests.
    const uintptr_t katana = g_katanaModel.load(std::memory_order_relaxed);
    if (actor == 0 && !onJoint && spot && reach > 0.0f && t_own == 0 &&
        (!katana || model == katana)) {
        float hilt[3], tip[3];
        uint64_t tick = 0;
        {
            std::lock_guard guard(g_bladeLock);
            std::memcpy(hilt, g_bladeHilt, sizeof(hilt));
            std::memcpy(tip, g_bladeTip, sizeof(tip));
            tick = g_bladeTick;
        }
        if (tick && GetTickCount64() - tick <= kBladeFreshMs) {
            *nearBlade = dismember::SegmentDistance(place, hilt, tip, nullptr);
            if (*nearBlade <= reach) return Kind::Katana;
        }
    }
    return Kind::Plain;
}

bool Probing() {
    return g_probe.load(std::memory_order_relaxed) &&
           g_probeLines.fetch_add(1, std::memory_order_relaxed) < kMostProbeLines;
}

// In +0x9D6B30, mode 1, after the amount and the first limit were scaled by the game.
// rbx is the request there (+0x9D6B50: mov rbx, r8), as at the spot's store.
void OnAmount(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    float above = -1.0f, nearBlade = -1.0f;
    const Kind kind = KindOf(ctx.rbx, ctx.rdi, &above, &nearBlade);
    if (kind == Kind::Face) {
        if (ctx.xmm7.f32[0] > 0.0f) g_faceKept.fetch_add(1, std::memory_order_relaxed);
        if (Probing()) {
            Log("%s: request on model %llX at his head or face (%.0f cm over his feet): the "
                "game's own amount %.3f",
                kName, static_cast<unsigned long long>(ctx.rdi), above, ctx.xmm7.f32[0]);
        }
        return;  // the game's own amount and limits
    }
    const float k = kind == Kind::Katana ? g_katana.load(std::memory_order_relaxed)
                                         : g_body.load(std::memory_order_relaxed);
    float amount = ctx.xmm7.f32[0], limit = ctx.xmm9.f32[0], read = ctx.xmm0.f32[0];
    const float before = amount;
    if (!ScaleRequest(k, &amount, &limit, &read)) return;
    ctx.xmm7.f32[0] = amount;
    ctx.xmm9.f32[0] = limit;
    ctx.xmm0.f32[0] = read;
    if (kind == Kind::Katana) {
        g_katanaScaled.fetch_add(1, std::memory_order_relaxed);
        g_katanaLast[0].store(before, std::memory_order_relaxed);
        g_katanaLast[1].store(amount, std::memory_order_relaxed);
    }
    if (Probing()) {
        Log("%s: request on model %llX%s: amount %.3f -> %.3f, limit %.3f (x%.2f)", kName,
            static_cast<unsigned long long>(ctx.rdi),
            kind == Kind::Katana ? " (the katana)" : "", before, amount, limit, k);
    }
}

// In +0x9D6B30, the spot stored: xmm1 the radius, xmm7 the amount, rsi the mode.
void OnRadius(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    float above = -1.0f, nearBlade = -1.0f;
    const Kind kind = KindOf(ctx.rbx, ctx.rdi, &above, &nearBlade);
    if (kind == Kind::Face) {
        g_faceSpots.fetch_add(1, std::memory_order_relaxed);
        return;  // the game's own size
    }
    const float k = kind == Kind::Katana ? g_katanaSize.load(std::memory_order_relaxed)
                                         : g_size.load(std::memory_order_relaxed);
    const float radius = ctx.xmm1.f32[0];
    const float scaled = ScaleRadius(radius, ctx.rsi, ctx.xmm7.f32[0], k);
    if (scaled == radius) return;
    ctx.xmm1.f32[0] = scaled;
    if (kind == Kind::Katana) {
        g_katanaSpots.fetch_add(1, std::memory_order_relaxed);
        g_katanaLast[2].store(radius, std::memory_order_relaxed);
        g_katanaLast[3].store(scaled, std::memory_order_relaxed);
    }
    if (Probing()) {
        Log("%s: spot on model %llX%s: radius %.2f -> %.2f, amount %.3f (%.1f cm from the blade)",
            kName, static_cast<unsigned long long>(ctx.rdi),
            kind == Kind::Katana ? " (the katana)" : "", radius, scaled, ctx.xmm7.f32[0], nearBlade);
    }
}

// In +0x9DABF0 (SET_BLOOD_LEVEL), the level about to be stored: xmm6, rdi the mode.
void OnLevel(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    const float level = ctx.xmm6.f32[0];
    const float scaled = ScaleLevel(level, ctx.rdi, g_level.load(std::memory_order_relaxed));
    if (scaled == level) return;
    ctx.xmm6.f32[0] = scaled;
    if (Probing()) {
        Log("%s: SET_BLOOD_LEVEL on model %llX: %.3f -> %.3f (shown at most 1)", kName,
            static_cast<unsigned long long>(ctx.rbx), level, scaled);
    }
}

void OnParticles(SafetyHookContext& ctx) {
    ctx.xmm0.f32[0] = ScaleRead(ctx.xmm0.f32[0], g_particles.load(std::memory_order_relaxed));
}

void OnShader(SafetyHookContext& ctx) {
    ctx.xmm0.f32[0] = ScaleRead(ctx.xmm0.f32[0], g_shader.load(std::memory_order_relaxed));
}

void Apply(const Config& c) {
    const Factors f = Resolve(c);
    g_body.store(f.body, std::memory_order_relaxed);
    g_level.store(f.level, std::memory_order_relaxed);
    g_size.store(f.size, std::memory_order_relaxed);
    g_particles.store(f.particles, std::memory_order_relaxed);
    g_shader.store(f.shader, std::memory_order_relaxed);
    g_blade.store(f.blade, std::memory_order_relaxed);
    g_face.store(f.face, std::memory_order_relaxed);
    g_katana.store(f.katana, std::memory_order_relaxed);
    g_katanaSize.store(f.katanaSize, std::memory_order_relaxed);
    g_katanaNear.store(f.katanaNear, std::memory_order_relaxed);
    g_probe.store(c.on && c.probe, std::memory_order_relaxed);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: NOT found (the game's .text not read): the game's own blood", kName);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto findAll = [&](const char* pattern, uint32_t* out, size_t max) -> size_t {
        sigs::Pattern p;
        size_t where[8] = {};
        if (max > 8) max = 8;
        const size_t n = sigs::Parse(pattern, p)
                             ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin),
                                             textSize, p, where, max)
                             : 0;
        for (size_t i = 0; i < n && i < max; ++i) out[i] = textBegin + static_cast<uint32_t>(where[i]);
        return n > max ? max : n;
    };
    // The Blood option's byte, from the prefs writer (Dismember.h).
    const dismember::Found options = dismember::Locate(
        fetch, [&](const char* pattern) -> uint32_t {
            uint32_t at[2] = {};
            return findAll(pattern, at, 2) == 1 ? at[0] : 0;
        });
    const uint32_t option = options.bloodOption < image ? options.bloodOption : 0;
    const Found f = Locate(fetch, findAll, option);
    g_found = f;
    Log("%s: the Blood option %s (+0x%X); the blood scale's getter %s (+0x%X); the blood manager "
        "+0x%X",
        kName, option ? "found" : "NOT found", option ? option : dismember::kBloodOptionByte,
        f.getter ? "found" : "NOT found", f.getter ? f.getter : kGetter.rva, f.manager);
    const auto hook = [&](uint32_t at, const Site& s, SafetyHookMid& h, safetyhook::MidHookFn fn) {
        if (at) {
            h = safetyhook::create_mid(reinterpret_cast<void*>(base + at), fn);
        }
        const uint32_t shown = at ? at : s.rva + static_cast<uint32_t>(s.hook);
        Log("%s: %s %s (+0x%X)%s", kName, s.name, at ? (h ? "found, hooked" : "found, NOT hooked")
                                                     : "NOT found",
            shown, at && h ? "" : ": the game's own amount there");
    };
    hook(f.amount, kAmount, g_amountHook, &OnAmount);
    hook(f.radius, kRadius, g_radiusHook, &OnRadius);
    hook(f.level, kLevel, g_levelHook, &OnLevel);
    hook(f.particles, kParticles, g_particlesHook, &OnParticles);
    hook(f.gpu, kGpu, g_gpuHook, &OnParticles);
    hook(f.shader, kShader, g_shaderHook, &OnShader);
    g_radiusHooked.store(static_cast<bool>(g_radiusHook), std::memory_order_relaxed);
    std::lock_guard guard(g_lock);
    Apply(g_config);
}

void SetFile(bool exists, const std::string& text) {
    const Config next = exists ? Parse(text) : Config{};
    std::lock_guard guard(g_lock);
    Apply(next);
    if (g_said && next == g_config) {
        return;
    }
    g_said = true;
    g_config = next;
    g_probeLines.store(0, std::memory_order_relaxed);
    char words[1200];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (blood.txt)" : " (no blood.txt: the defaults)");
}

float BodyAmount() {
    return g_body.load(std::memory_order_relaxed);
}

OwnRequests::OwnRequests() { ++t_own; }
OwnRequests::~OwnRequests() { --t_own; }

void NoteBlade(const float hilt[3], const float tip[3], uintptr_t weapon) {
    if (!hilt || !tip || !std::isfinite(hilt[0] + hilt[1] + hilt[2] + tip[0] + tip[1] + tip[2])) {
        return;
    }
    // The katana's model: [weapon+0x2E8] as a person's, if its definition takes blood
    // ([+0x48] +0xE1 & 4, as the request checks). Logged when it changes.
    {
        uintptr_t model = 0, def = 0;
        uint8_t flags = 0;
        const bool known = weapon && ReadValue(weapon + 0x2E8, &model) && model >= 0x10000 &&
                           ReadValue(model + 0x48, &def) && def >= 0x10000 &&
                           ReadValue(def + 0xE1, &flags) && (flags & 4) != 0;
        const uintptr_t use = known ? model : 0;
        static uintptr_t weaponWas = 0;
        if (g_katanaModel.exchange(use, std::memory_order_relaxed) != use || weapon != weaponWas) {
            weaponWas = weapon;
            Log("%s: the katana's blood: %s", kName,
                known ? "its model is known ([weapon+0x2E8]): only requests on it are the katana's"
                : weapon ? "its model is NOT known (no model at [weapon+0x2E8] that takes blood): "
                           "a spot with no actor near the blade is taken for the katana's"
                         : "Jin's weapon is not known yet: a spot with no actor near the blade is "
                           "taken for the katana's");
        }
    }
    {
        std::lock_guard guard(g_bladeLock);
        std::memcpy(g_bladeHilt, hilt, sizeof(g_bladeHilt));
        std::memcpy(g_bladeTip, tip, sizeof(g_bladeTip));
        g_bladeTick = GetTickCount64();
    }
    // What the face test and the katana did: one line every 5 s, when either did anything.
    const uint64_t now = GetTickCount64();
    uint64_t last = g_summaryTick.load(std::memory_order_relaxed);
    if (now - last < 5000 || !g_summaryTick.compare_exchange_strong(last, now)) return;
    const uint32_t kept = g_faceKept.exchange(0), spots = g_faceSpots.exchange(0);
    const uint32_t katana = g_katanaScaled.exchange(0), katanaSpots = g_katanaSpots.exchange(0);
    if (kept + spots + katana + katanaSpots == 0) return;
    Log("%s: in the last 5 s: %u request(s) at a head or face kept the game's own amount (%u "
        "spot(s) their size); %u on the katana scaled x%.2f (the last %.3f -> %.3f), %u katana "
        "spot(s) x%.2f (the last radius %.2f -> %.2f cm)",
        kName, kept, spots, katana, g_katana.load(std::memory_order_relaxed),
        g_katanaLast[0].load(std::memory_order_relaxed), g_katanaLast[1].load(std::memory_order_relaxed),
        katanaSpots, g_katanaSize.load(std::memory_order_relaxed),
        g_katanaLast[2].load(std::memory_order_relaxed), g_katanaLast[3].load(std::memory_order_relaxed));
}

float BladeAmount() {
    return g_blade.load(std::memory_order_relaxed);
}

float SpotRadiusFactor() {
    if (!g_radiusHooked.load(std::memory_order_relaxed)) return 1.0f;
    const float k = g_size.load(std::memory_order_relaxed);
    // ScaleRadius leaves the radius alone for a factor of 0 or less (or not a number).
    return k > 0.0f && std::isfinite(k) ? k : 1.0f;
}

}  // namespace tsv::blood
