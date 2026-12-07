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

bool Probing() {
    return g_probe.load(std::memory_order_relaxed) &&
           g_probeLines.fetch_add(1, std::memory_order_relaxed) < kMostProbeLines;
}

// In +0x9D6B30, mode 1, after the amount and the first limit were scaled by the game.
void OnAmount(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    const float k = g_body.load(std::memory_order_relaxed);
    float amount = ctx.xmm7.f32[0], limit = ctx.xmm9.f32[0], read = ctx.xmm0.f32[0];
    const float before = amount;
    if (!ScaleRequest(k, &amount, &limit, &read)) return;
    ctx.xmm7.f32[0] = amount;
    ctx.xmm9.f32[0] = limit;
    ctx.xmm0.f32[0] = read;
    if (Probing()) {
        Log("%s: request on model %llX: amount %.3f -> %.3f, limit %.3f (x%.2f)", kName,
            static_cast<unsigned long long>(ctx.rdi), before, amount, limit, k);
    }
}

// In +0x9D6B30, the spot stored: xmm1 the radius, xmm7 the amount, rsi the mode.
void OnRadius(SafetyHookContext& ctx) {
    if (Option() == 0) return;
    const float k = g_size.load(std::memory_order_relaxed);
    const float radius = ctx.xmm1.f32[0];
    const float scaled = ScaleRadius(radius, ctx.rsi, ctx.xmm7.f32[0], k);
    if (scaled == radius) return;
    ctx.xmm1.f32[0] = scaled;
    if (Probing()) {
        Log("%s: spot on model %llX: radius %.2f -> %.2f, amount %.3f", kName,
            static_cast<unsigned long long>(ctx.rdi), radius, scaled, ctx.xmm7.f32[0]);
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
    char words[600];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (blood.txt)" : " (no blood.txt: the defaults)");
}

float BodyAmount() {
    return g_body.load(std::memory_order_relaxed);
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
