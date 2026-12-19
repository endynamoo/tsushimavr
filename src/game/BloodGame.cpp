#include "game/BloodGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "feature/Feature.h"

// More blood (Blood.h has the rules and the static notes). The owner, 2026-12-06: "Can we
// increase all blood effects by like 150%".
namespace tsv::blood {
namespace {

uintptr_t g_base = 0;
Found g_found;
SafetyHookMid g_amountHook, g_radiusHook, g_levelHook, g_particlesHook, g_gpuHook, g_shaderHook;
SafetyHookMid g_loadHook, g_showFlagHook;  // bloodless (Blood.h kGetterLoad, kShowFlag)
// Bloodless (Mode::None): the getter's load reads this 0 instead of the scale.
alignas(16) const float kZeroScale[4] = {};
std::atomic<bool> g_none{false};
std::atomic<bool> g_installed{false};

// The factors, for the hooks (any thread).
std::atomic<float> g_body{1.0f}, g_level{1.0f}, g_size{1.0f}, g_particles{1.0f}, g_shader{1.0f},
    g_blade{1.0f};
std::atomic<float> g_face{0.0f};  // cm above his feet (Blood.h AtFace); 0 none
std::atomic<float> g_katana{1.0f}, g_katanaSize{1.0f}, g_katanaNear{0.0f};
std::atomic<float> g_katanaHand{1.0f};  // a body's request passed on to the katana (bout 234)
// Those passed on to the katana since the last summary: how many, how many whole-body, and where
// the last spot lay on the blade (0 its first point, 1 its last; NAN on a joint or whole).
std::atomic<uint32_t> g_handOnKatana{0}, g_handWhole{0};
std::atomic<float> g_handShare{NAN};
std::atomic<float> g_levelOthers{1.0f}, g_limits{1.0f};  // anyone but Jin (bout 231)
// The player's own blood (SelfBlood.h): blood.txt's words, the requests on his model since the last
// TakeSelfRequests with the level they would have left without the cap, and `self_test` (-1 none).
std::atomic<float> g_selfMost{1.0f}, g_selfAmount{1.0f}, g_seam{0.0f}, g_seamReach{kSeamReach},
    g_seamAt{kSeamFromWrist};
std::atomic<uint32_t> g_selfRequests{0};
std::atomic<float> g_selfUncapped{0.0f};
std::atomic<float> g_selfTest{-1.0f};
// Jin and his model ([jin+0x2E8]), from NoteBlade: his level and limits keep blood.txt's.
std::atomic<uintptr_t> g_jin{0}, g_jinModel{0};
// The player's blade in the world (NoteBlade), for the katana's requests.
std::mutex g_bladeLock;
float g_bladeHilt[3] = {}, g_bladeTip[3] = {};
uint64_t g_bladeTick = 0;
constexpr uint64_t kBladeFreshMs = 250;
// What the face test and the katana did, for a line every 5 s (Summary).
std::atomic<uint32_t> g_faceKept{0}, g_faceSpots{0}, g_katanaScaled{0}, g_katanaSpots{0};
// Bout 231: SET_BLOOD_LEVEL on Jin and on others, and the requests on others whose limits kept
// the game's own (their level is the whole body's, the face's too).
std::atomic<uint32_t> g_levelJin{0}, g_levelOthersSeen{0}, g_limitsKept{0};
std::atomic<float> g_levelOthersLast{-1.0f};
std::atomic<float> g_katanaLast[4] = {};  // amount before, after, radius before, after
std::atomic<uint64_t> g_summaryTick{0};
// The katana's model ([weapon+0x2E8]), or 0 when not known: then the place decides.
std::atomic<uintptr_t> g_katanaModel{0};
// Another blade's model (the tanto's, NoteBladeModel), or 0: its own requests (no actor) are a
// blade's too, scaled as the katana's.
std::atomic<uintptr_t> g_otherBladeModel{0};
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
                    kReqJoint = 0x58, kReqFloor = 0x68;
// A model's blood record and its level (Gash.h kRecordAt, kRecordLevelAt).
constexpr uintptr_t kSelfRecord = 0xA8, kSelfLevel = 0x714;
// A person: his definition [+0x28], its rig ([def+0x190] -> [+0x18]: the joint count at +0x18,
// as DismemberGame.cpp Rig), his joints' world matrices [+0x278] (0x40 each, the first the
// root; the place at +0x30), his feet at +0x180.
constexpr int32_t kPersonJoints = 100;  // fewer: a weapon or a prop, not a person

enum class Kind { Plain, Face, Katana, KatanaHand };

// What a blood request is for: his head or face (the place, or its joint, at least `face` cm
// over his feet), the katana (no actor, a spot within `katana_near` cm of the player's blade),
// or anything else. `above` the height over his feet, `nearBlade` the distance from the blade (or
// -1 each when not known).
Kind KindOf(uintptr_t request, uintptr_t model, float* above, float* nearBlade,
            uintptr_t* actorOut = nullptr) {
    *above = -1.0f;
    *nearBlade = -1.0f;
    uint8_t onJoint = 0;
    uintptr_t actor = 0;
    if (actorOut) *actorOut = 0;
    int32_t joint = -1;
    float place[3] = {}, radius = 0.0f;
    if (!ReadValue(request + kReqOnJoint, &onJoint) || !ReadValue(request + kReqActor, &actor) ||
        !ReadValue(request + kReqJoint, &joint) || !Read(request + kReqPlace, place, 12) ||
        !ReadValue(request + kReqRadius, &radius)) {
        return Kind::Plain;
    }
    if (actorOut) *actorOut = actor;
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
    // With the katana's model known: a request on it with no actor is the katana's own (the
    // gash's in its own frame too, on a joint: bout 234); one with an actor is a body's passed
    // on to it (+0x5874D0: Jin's hand's and arm's blood on the hilt).
    if (const uintptr_t known = g_katanaModel.load(std::memory_order_relaxed);
        known && model == known && t_own == 0) {
        if (actor >= 0x10000) {
            float hilt[3], tip[3];
            {
                std::lock_guard guard(g_bladeLock);
                std::memcpy(hilt, g_bladeHilt, sizeof(hilt));
                std::memcpy(tip, g_bladeTip, sizeof(tip));
            }
            float t = NAN;
            if (!onJoint && spot) {
                dismember::SegmentDistance(place, hilt, tip, &t);
            }
            *nearBlade = std::isfinite(t) ? t : -1.0f;  // here: the share along the blade
            return Kind::KatanaHand;
        }
        if (actor == 0 && (onJoint || spot)) {
            *nearBlade = 0.0f;
            return Kind::Katana;
        }
    }
    // Another blade (the tanto, WeaponBlood.h): its own requests, as the katana's; and, as on the
    // katana, a body's passed on to it (Jin's hand's blood on its hilt) x`katana_hand`
    // (BladeRequestKind). Until 2026-12-10 those fell through to Jin's own, x`body` (2.5): ten
    // times the katana's hilt blood, so the tanto's hilt was the bloodiest part of it.
    if (const uintptr_t other = g_otherBladeModel.load(std::memory_order_relaxed); other) {
        switch (BladeRequestKind(model == other, actor >= 0x10000, actor == 0, onJoint || spot)) {
            case BladeRequest::Hand:
                *nearBlade = -1.0f;
                return Kind::KatanaHand;
            case BladeRequest::Own:
                *nearBlade = 0.0f;
                return Kind::Katana;
            default:
                break;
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

// The player's own request that adds blood: its limits at most `self_most`, so neither his mask nor
// his level goes above it (SelfBlood.h). xmm9 limit 1, xmm8 limit 2 before its factor, which the
// game makes from xmm0. Counted when it is on his model (not a thing attached to him).
void CapSelf(SafetyHookContext& ctx, bool hisModel) {
    if (!(ctx.xmm7.f32[0] > 0.0f)) return;
    float limit1 = ctx.xmm9.f32[0], limit2 = ctx.xmm8.f32[0];
    const float read = ctx.xmm0.f32[0];
    if (hisModel) {
        uintptr_t record = 0;
        float level = 0.0f, floor = 0.0f;
        if (ReadValue(ctx.rdi + kSelfRecord, &record) && record >= 0x10000) {
            ReadValue(record + kSelfLevel, &level);
        }
        ReadValue(ctx.rbx + kReqFloor, &floor);
        const float uncapped = LevelAfter(level, ctx.xmm7.f32[0], floor,
                                          std::fmax(limit1, limit2 * (0.5f * read + 0.5f)));
        float was = g_selfUncapped.load(std::memory_order_relaxed);
        while (uncapped > was && !g_selfUncapped.compare_exchange_weak(was, uncapped)) {
        }
        g_selfRequests.fetch_add(1, std::memory_order_relaxed);
    }
    if (CapLimits(g_selfMost.load(std::memory_order_relaxed), &limit1, &limit2, read)) {
        ctx.xmm9.f32[0] = limit1;
        ctx.xmm8.f32[0] = limit2;
    }
}

// In +0x9D6B30, mode 1, after the amount and the first limit were scaled by the game.
// rbx is the request there (+0x9D6B50: mov rbx, r8), as at the spot's store.
void OnAmount(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    if (g_none.load(std::memory_order_relaxed)) {
        // Bloodless: the getter's hook gave the scale 0 already; if it is not in, as the game does
        // with its option off: nothing added (a request that takes blood off is left alone).
        if (ctx.xmm7.f32[0] > 0.0f) {
            ctx.xmm7.f32[0] = 0.0f;
            ctx.xmm0.f32[0] = 0.0f;
        }
        return;
    }
    float above = -1.0f, nearBlade = -1.0f;
    uintptr_t actor = 0;
    const Kind kind = KindOf(ctx.rbx, ctx.rdi, &above, &nearBlade, &actor);
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const uintptr_t jinModel = g_jinModel.load(std::memory_order_relaxed);
    const bool onJin = (jin && actor == jin) || (jinModel && ctx.rdi == jinModel);
    if (kind == Kind::Face) {
        if (onJin) CapSelf(ctx, ctx.rdi == jinModel);  // a raised arm is as high as a face
        if (ctx.xmm7.f32[0] > 0.0f) g_faceKept.fetch_add(1, std::memory_order_relaxed);
        if (Probing()) {
            Log("%s: request on model %llX at his head or face (%.0f cm over his feet): the "
                "game's own amount %.3f",
                kName, static_cast<unsigned long long>(ctx.rdi), above, ctx.xmm7.f32[0]);
        }
        return;  // the game's own amount and limits
    }
    if (kind == Kind::KatanaHand) {
        // Bout 234: a body's blood passed on to the katana (the hilt): x`katana_hand`.
        if (ctx.xmm7.f32[0] > 0.0f) {
            g_handOnKatana.fetch_add(1, std::memory_order_relaxed);
            float radius = 0.0f;
            if (ReadValue(ctx.rbx + kReqRadius, &radius) && radius >= kWholeBody) {
                g_handWhole.fetch_add(1, std::memory_order_relaxed);
            }
            g_handShare.store(nearBlade, std::memory_order_relaxed);
        }
        const float kh = g_katanaHand.load(std::memory_order_relaxed);
        float amount = ctx.xmm7.f32[0], limit = ctx.xmm9.f32[0], read = ctx.xmm0.f32[0];
        if (ScaleRequest(kh, kh, &amount, &limit, &read)) {
            ctx.xmm7.f32[0] = amount;
            ctx.xmm9.f32[0] = limit;
            ctx.xmm0.f32[0] = read;
        }
        return;
    }
    const bool self = kind == Kind::Plain && onJin;
    const float k = kind == Kind::Katana ? g_katana.load(std::memory_order_relaxed)
                    : self               ? g_selfAmount.load(std::memory_order_relaxed)
                                         : g_body.load(std::memory_order_relaxed);
    // Anyone but Jin: his level is his whole body's, his face's too (bout 231): the limits
    // `limits` (the game's own by default); the amount (his mask's spots) still x`body`.
    // Jin's by `body`'s, then at most `self_most` (CapSelf).
    const bool others = kind == Kind::Plain && !onJin;
    const float kLimits = others ? g_limits.load(std::memory_order_relaxed)
                          : self ? g_body.load(std::memory_order_relaxed)
                                 : k;
    float amount = ctx.xmm7.f32[0], limit = ctx.xmm9.f32[0], read = ctx.xmm0.f32[0];
    const float before = amount;
    if (others && kLimits == 1.0f && amount > 0.0f) {
        g_limitsKept.fetch_add(1, std::memory_order_relaxed);
    }
    const bool scaled = ScaleRequest(k, kLimits, &amount, &limit, &read);
    if (scaled) {
        ctx.xmm7.f32[0] = amount;
        ctx.xmm9.f32[0] = limit;
        ctx.xmm0.f32[0] = read;
    }
    if (self) {
        CapSelf(ctx, ctx.rdi == jinModel);
        limit = ctx.xmm9.f32[0];
    }
    if (!scaled) return;
    if (kind == Kind::Katana) {
        g_katanaScaled.fetch_add(1, std::memory_order_relaxed);
        g_katanaLast[0].store(before, std::memory_order_relaxed);
        g_katanaLast[1].store(amount, std::memory_order_relaxed);
    }
    if (Probing()) {
        Log("%s: request on model %llX%s: amount %.3f -> %.3f, limit %.3f (x%.2f, limits x%.2f)",
            kName, static_cast<unsigned long long>(ctx.rdi),
            kind == Kind::Katana ? " (the katana)" : onJin ? " (Jin)" : "", before, amount, limit,
            k, kLimits);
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
    if (g_none.load(std::memory_order_relaxed)) {
        if (ctx.rdi == 1 && level > 0.0f) ctx.xmm6.f32[0] = 0.0f;  // bloodless: no blood level
        return;
    }
    if (t_own != 0) return;  // the mod's own (`self_test`): as it is
    // Bout 231: a level is the whole body's, so only Jin's is raised (`level`); anyone else's
    // `level_others` (the game's own by default), so that his face is not bloodier.
    const uintptr_t jinModel = g_jinModel.load(std::memory_order_relaxed);
    const bool onJin = jinModel && ctx.rbx == jinModel;
    if (ctx.rdi == 1 && level > 0.0f) {
        if (onJin) {
            g_levelJin.fetch_add(1, std::memory_order_relaxed);
        } else {
            g_levelOthersSeen.fetch_add(1, std::memory_order_relaxed);
            g_levelOthersLast.store(level, std::memory_order_relaxed);
        }
    }
    const float k = LevelFactorFor(ctx.rbx, jinModel, g_level.load(std::memory_order_relaxed),
                                   g_levelOthers.load(std::memory_order_relaxed));
    float scaled = ScaleLevel(level, ctx.rdi, k);
    if (onJin && ctx.rdi == 1 && level > 0.0f) {
        g_selfUncapped.store(std::fmin(1.0f, scaled), std::memory_order_relaxed);
        g_selfRequests.fetch_add(1, std::memory_order_relaxed);
        scaled = CapLevel(scaled, g_selfMost.load(std::memory_order_relaxed));
    }
    if (scaled == level) return;
    ctx.xmm6.f32[0] = scaled;
    if (Probing()) {
        Log("%s: SET_BLOOD_LEVEL on model %llX%s: %.3f -> %.3f (shown at most 1)", kName,
            static_cast<unsigned long long>(ctx.rbx), onJin ? " (Jin)" : "", level, scaled);
    }
}

void OnParticles(SafetyHookContext& ctx) {
    if (g_none.load(std::memory_order_relaxed)) {
        ctx.xmm0.f32[0] = 0.0f;  // bloodless
        return;
    }
    ctx.xmm0.f32[0] = ScaleRead(ctx.xmm0.f32[0], g_particles.load(std::memory_order_relaxed));
}

void OnShader(SafetyHookContext& ctx) {
    if (g_none.load(std::memory_order_relaxed)) {
        ctx.xmm0.f32[0] = 0.0f;  // bloodless
        return;
    }
    ctx.xmm0.f32[0] = ScaleRead(ctx.xmm0.f32[0], g_shader.load(std::memory_order_relaxed));
}

// The getter's load (movss xmm0, [rcx]): bloodless reads a 0, for every reader of the scale.
void OnLoad(SafetyHookContext& ctx) {
    if (g_none.load(std::memory_order_relaxed)) ctx.rcx = reinterpret_cast<uintptr_t>(kZeroScale);
}

// The materials' show-blood flag's store (mov [rbx], al): bloodless stores 0.
void OnShowFlag(SafetyHookContext& ctx) {
    if (g_none.load(std::memory_order_relaxed)) ctx.rax &= ~static_cast<uintptr_t>(0xFF);
}

// Bloodless's two hooks, put in the first time `none` is chosen (never for a player who does not
// choose it: the getter is read by every blood particle's expression, so no hook there unless needed).
// g_lock held.
bool g_bloodlessTried = false;
void HookBloodless() {
    if (g_bloodlessTried || !g_installed.load(std::memory_order_relaxed)) return;
    g_bloodlessTried = true;
    const auto hook = [](uint32_t at, const char* name, uint32_t was, SafetyHookMid& h, safetyhook::MidHookFn fn) {
        if (at) h = safetyhook::create_mid(reinterpret_cast<void*>(g_base + at), fn);
        Log("%s: bloodless: %s %s (+0x%X)", kName, name,
            at ? (h ? "found, hooked" : "found, NOT hooked") : "NOT found", at ? at : was);
    };
    hook(g_found.load, "the blood scale getter's load", kGetter.rva + kGetterLoad, g_loadHook, &OnLoad);
    hook(g_found.showFlag, kShowFlag.name, kShowFlag.rva + kShowFlag.hook, g_showFlagHook, &OnShowFlag);
}

// Bloodless, once each time it is chosen (and at the install, if chosen before it): its hooks, what
// it turned off and what it could not reach.
void SayNone() {
    if (!g_installed.load(std::memory_order_relaxed)) return;  // Install says it
    HookBloodless();
    const bool load = static_cast<bool>(g_loadHook), flag = static_cast<bool>(g_showFlagHook);
    Log("%s: NONE (bloodless) turned off: %s; the materials' show-blood flag %s; the blood "
        "requests %s, SET_BLOOD_LEVEL %s, the particles' expressions %s, the GPU particles %s, the "
        "materials' constant %s (0 there too); through those the game's hits, kills, finishers and "
        "weapons, the gash's spots, dismember's blood and the onryō's own; the neck sprays not "
        "started (decap); the game's Blood option left as set (+0x%X, now %d), so dismemberment "
        "goes on",
        kName,
        load ? "every reader of the game's blood scale reads 0 (the getter's load hooked)"
             : "the game's blood scale's getter NOT hooked: only the hooked readers below are 0",
        flag ? "0" : "NOT hooked (left as the game's)", g_amountHook ? "0" : "NOT hooked",
        g_levelHook ? "0" : "NOT hooked", g_particlesHook ? "0" : "NOT hooked",
        g_gpuHook ? "0" : "NOT hooked", g_shaderHook ? "0" : "NOT hooked", g_found.option,
        Option());
    Log("%s: NONE (bloodless) could not reach: blood effects whose data does not read the scale "
        "(their counts are in the effect files: any still seen are those), the cut faces of "
        "dismembered pieces and stumps (their own mesh and material, not the blood mask), and the "
        "peripheral cues' red hit flash (a hit cue, kept)",
        kName);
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
    g_katanaHand.store(f.katanaHand, std::memory_order_relaxed);
    g_levelOthers.store(f.levelOthers, std::memory_order_relaxed);
    g_limits.store(f.limits, std::memory_order_relaxed);
    g_selfMost.store(f.selfMost, std::memory_order_relaxed);
    g_selfAmount.store(f.selfAmount, std::memory_order_relaxed);
    g_seam.store(f.seam, std::memory_order_relaxed);
    g_seamReach.store(f.seamReach, std::memory_order_relaxed);
    g_seamAt.store(f.seamAt, std::memory_order_relaxed);
    g_probe.store(c.on && c.probe && !f.none, std::memory_order_relaxed);
    g_none.store(f.none, std::memory_order_relaxed);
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
    // Bloodless's two (Blood.h kGetterLoad, kShowFlag): found now, hooked when `none` is first chosen
    // (HookBloodless).
    Log("%s: bloodless: the blood scale getter's load %s (+0x%X), %s %s (+0x%X); hooked when blood.txt "
        "first says none",
        kName, f.load ? "found" : "NOT found", f.load ? f.load : kGetter.rva + kGetterLoad, kShowFlag.name,
        f.showFlag ? "found" : "NOT found", f.showFlag ? f.showFlag : kShowFlag.rva + kShowFlag.hook);
    g_radiusHooked.store(static_cast<bool>(g_radiusHook), std::memory_order_relaxed);
    std::lock_guard guard(g_lock);
    Apply(g_config);
    g_installed.store(true, std::memory_order_relaxed);
    if (g_said && g_config.mode == Mode::None) SayNone();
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
    DescribeOwn(next, words, sizeof(words));
    Log("%s: %s", kName, words);
    if (next.on && next.mode != Mode::None) g_selfTest.store(next.selfTest, std::memory_order_relaxed);
    if (next.mode == Mode::None) SayNone();
}

bool Bloodless() {
    return g_none.load(std::memory_order_relaxed);
}

float BodyAmount() {
    return g_body.load(std::memory_order_relaxed);
}

void NoteBladeModel(uintptr_t model) {
    if (g_otherBladeModel.exchange(model, std::memory_order_relaxed) != model && model) {
        Log("%s: another blade's model %llX (the tanto's): its own blood requests are scaled as "
            "the katana's",
            kName, static_cast<unsigned long long>(model));
    }
}

OwnRequests::OwnRequests() { ++t_own; }
OwnRequests::~OwnRequests() { --t_own; }

SelfWords Self() {
    SelfWords w;
    w.most = g_selfMost.load(std::memory_order_relaxed);
    w.seam = g_seam.load(std::memory_order_relaxed);
    w.seamReach = g_seamReach.load(std::memory_order_relaxed);
    w.seamAt = g_seamAt.load(std::memory_order_relaxed);
    return w;
}

bool TakeSelfRequests(uint32_t* count, float* uncapped) {
    *count = g_selfRequests.exchange(0, std::memory_order_relaxed);
    if (*count == 0) return false;
    *uncapped = g_selfUncapped.exchange(0.0f, std::memory_order_relaxed);
    return true;
}

bool TakeSelfTest(float* level) {
    *level = g_selfTest.exchange(-1.0f, std::memory_order_relaxed);
    return *level >= 0.0f;
}

void NoteJin(uintptr_t jin) {
    // Jin and his model: his blood level keeps blood.txt's (bout 231). Logged when it changes.
    if (jin) {
        uintptr_t model = 0;
        if (!ReadValue(jin + 0x2E8, &model) || model < 0x10000) model = 0;
        const uintptr_t jinWas = g_jin.exchange(jin, std::memory_order_relaxed);
        const uintptr_t modelWas = g_jinModel.exchange(model, std::memory_order_relaxed);
        if (jinWas != jin || modelWas != model) {
            Log("%s: Jin %llX, his model %llX: his blood level x%.2f (SET_BLOOD_LEVEL) and his "
                "requests' limits by blood.txt; everyone else's level x%.2f and limits x%.2f (a "
                "level is the whole body's, his face's too)",
                kName, static_cast<unsigned long long>(jin), static_cast<unsigned long long>(model),
                g_level.load(std::memory_order_relaxed),
                g_levelOthers.load(std::memory_order_relaxed),
                g_limits.load(std::memory_order_relaxed));
        }
    }
}

void NoteBlade(const float hilt[3], const float tip[3], uintptr_t weapon, uintptr_t jin) {
    NoteJin(jin);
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
    const uint32_t levelJin = g_levelJin.exchange(0), levelOthers = g_levelOthersSeen.exchange(0);
    const uint32_t limitsKept = g_limitsKept.exchange(0);
    const uint32_t hand = g_handOnKatana.exchange(0), handWhole = g_handWhole.exchange(0);
    if (hand) {
        const float share = g_handShare.load(std::memory_order_relaxed);
        Log("%s: in the last 5 s: %u request(s) on a body passed on to the katana (its hilt: "
            "+0x5874D0), %u of them its whole model, x%.2f (katana_hand); the last at %s%.0f%% "
            "of its blade points from the hilt",
            kName, hand, handWhole, g_katanaHand.load(std::memory_order_relaxed),
            share >= 0.0f ? "" : "(on a joint or whole: not known) ",
            share >= 0.0f ? share * 100.0f : 0.0f);
    }
    if (kept + spots + katana + katanaSpots + levelJin + levelOthers + limitsKept == 0) return;
    Log("%s: in the last 5 s: %u request(s) at a head or face kept the game's own amount (%u "
        "spot(s) their size); %u on the katana scaled x%.2f (the last %.3f -> %.3f), %u katana "
        "spot(s) x%.2f (the last radius %.2f -> %.2f cm); levels (a whole body's, the face's "
        "too): %u request(s) on others raised it only by the game's own limits (x%.2f), "
        "SET_BLOOD_LEVEL %u on Jin x%.2f, %u on others x%.2f (the last %.3f)",
        kName, kept, spots, katana, g_katana.load(std::memory_order_relaxed),
        g_katanaLast[0].load(std::memory_order_relaxed), g_katanaLast[1].load(std::memory_order_relaxed),
        katanaSpots, g_katanaSize.load(std::memory_order_relaxed),
        g_katanaLast[2].load(std::memory_order_relaxed), g_katanaLast[3].load(std::memory_order_relaxed),
        limitsKept, g_limits.load(std::memory_order_relaxed), levelJin,
        g_level.load(std::memory_order_relaxed), levelOthers,
        g_levelOthers.load(std::memory_order_relaxed),
        g_levelOthersLast.load(std::memory_order_relaxed));
}

float BladeAmount() {
    return g_blade.load(std::memory_order_relaxed);
}

float OthersLimitScale() {
    return LimitScale(g_limits.load(std::memory_order_relaxed));
}

float SpotRadiusFactor() {
    if (!g_radiusHooked.load(std::memory_order_relaxed)) return 1.0f;
    const float k = g_size.load(std::memory_order_relaxed);
    // ScaleRadius leaves the radius alone for a factor of 0 or less (or not a number).
    return k > 0.0f && std::isfinite(k) ? k : 1.0f;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "blood"; }
    // blood.txt: more blood, through the game's blood scale's readers.
    bool Install(const feature::InstallCtx& c) override {
        blood::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // blood.txt: Normal without it (x1.25, only with the game's Blood option on); `max`,
        // `none` (bloodless), `off` or `blood <x>` in it (Blood.h). Read every 500 ms: live.
        {
            switches::Stream file(v.Dir(), L"blood.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            blood::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::blood
