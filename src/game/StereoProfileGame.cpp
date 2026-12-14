// The native stereo profile in the game (StereoProfile.h, docs/NATIVE-STEREO.md B13-profile).

#include "game/StereoProfileGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/StereoGeometryGame.h"
#include "game/SyncStereoGame.h"

namespace tsv::stereoprofile {
namespace {

uintptr_t g_base = 0;
SafetyHookMid g_splitHook;
std::mutex g_settingsMutex;
Settings g_settings;  // stereo_profile.txt as last read
std::atomic<bool> g_inForce{false};
std::atomic<float> g_near{kNearGame};  // in force now (kNearGame: the game's splits)

// Counted by the hook (any render thread), taken by Log10s.
std::atomic<uint64_t> g_fits{0}, g_changed{0}, g_otherViews{0}, g_badFactor{0};
std::atomic<float> g_fov{0.0f};
std::atomic<float> g_gameSplit[3] = {}, g_ourSplit[3] = {};

bool ReadFloat(uintptr_t address, float* out) {
    __try {
        *out = *reinterpret_cast<const float*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadInt(uintptr_t address, int32_t* out) {
    __try {
        *out = *reinterpret_cast<const int32_t*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// At +0x6541E2 (kSplitStore): xmm7, xmm6, xmm1 the splits (cm, times xmm0 = 0.9 / fov), xmm8 the
// fov as rounded, rsi the view. Only the sun's view (kind 0) is changed.
void OnSplits(SafetyHookContext& ctx) {
    int32_t kind = -1;
    if (!ReadInt(static_cast<uintptr_t>(ctx.rsi) + kViewKindAt, &kind) || kind != 0) {
        g_otherViews.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const float factor = ctx.xmm0.f32[0];
    const float fov = ctx.xmm8.f32[0];
    float split[3] = {ctx.xmm7.f32[0], ctx.xmm6.f32[0], ctx.xmm1.f32[0]};
    for (int i = 0; i < 3; ++i) g_gameSplit[i].store(split[i], std::memory_order_relaxed);
    g_fov.store(fov, std::memory_order_relaxed);
    g_fits.fetch_add(1, std::memory_order_relaxed);
    const float nearShadows = g_near.load(std::memory_order_relaxed);
    if (nearShadows != kNearGame &&
        (!(factor > 0.05f && factor <= 4.0f) || !(fov > 0.0f) ||
         std::fabs(factor * fov - kFlatFov) > 0.01f)) {
        g_badFactor.fetch_add(1, std::memory_order_relaxed);
        for (int i = 0; i < 3; ++i) g_ourSplit[i].store(split[i], std::memory_order_relaxed);
        return;
    }
    if (nearShadows != kNearGame) {
        float farCm = 0.0f;
        ReadFloat(g_base + kFarDistance, &farCm);
        NearSplits(split, factor, nearShadows, farCm);
        ctx.xmm7.f32[0] = split[0];
        ctx.xmm6.f32[0] = split[1];
        ctx.xmm1.f32[0] = split[2];
        g_changed.fetch_add(1, std::memory_order_relaxed);
    }
    for (int i = 0; i < 3; ++i) g_ourSplit[i].store(split[i], std::memory_order_relaxed);
}

}  // namespace

static void InstallSplits(uintptr_t base) {
    g_base = base;
    const auto* at = reinterpret_cast<const uint8_t*>(base + kSplitScale);
    if (std::memcmp(at, kSplitBytes, sizeof(kSplitBytes)) != 0) {
        Log("stereo profile: the sun cascades' splits (+0x%llX) NOT as known: `near` does "
            "nothing (the rest of the profile still works)",
            static_cast<unsigned long long>(kSplitScale));
        return;
    }
    g_splitHook = safetyhook::create_mid(base + kSplitStore, &OnSplits);
    Log("stereo profile: the sun cascades' splits (+0x%llX, times 0.9 / fov) %s",
        static_cast<unsigned long long>(kSplitStore),
        g_splitHook ? "hooked (`near`)" : "NOT hooked: `near` does nothing");
}

static void Update(const Settings& s, bool active) {
    static bool logged = false;
    static Settings last;
    static bool lastActive = false;
    const float nearShadows = active ? s.nearShadows : kNearGame;
    g_near.store(g_splitHook ? nearShadows : kNearGame, std::memory_order_relaxed);
    syncstereo::geometry::SetProfileLodScale(active ? s.lod : 1.0f);
    if (logged && lastActive == active && Same(last, s)) return;
    logged = true;
    last = s;
    lastActive = active;
    char nearText[48];
    if (s.nearShadows == kNearGame) {
        std::snprintf(nearText, sizeof(nearText), "game (as the game makes them)");
    } else {
        // The flat game's splits are 910 and 3000 cm (the sun view's own, +0x63EC60).
        std::snprintf(nearText, sizeof(nearText), "x%.2f (sharp to %.1f m, next to %.0f m)",
                      s.nearShadows, 9.1f * s.nearShadows, 30.0f * s.nearShadows);
    }
    Log("stereo profile: %s%s; grass %.2f, flowers %.2f, far %.2f, bushes %.2f, sun shadows "
        "x%.2f, near cascades %s, lod %.2f (when native_stereo.txt has no lod_scale=)",
        active ? "IN FORCE (native stereo's pairs run)"
               : !s.on ? "off (stereo_profile.txt says off): native stereo uses the same files "
                         "as alternate eyes"
                       : "waiting (no native stereo pairs): the alternate-eye files rule",
        s.file ? "" : " (no stereo_profile.txt: the defaults)", s.grass, s.flowers, s.farLayer,
        s.bushes, s.shadows, nearText, s.lod);
}

static void Log10s() {
    const uint64_t fits = g_fits.exchange(0);
    const uint64_t changed = g_changed.exchange(0);
    const uint64_t other = g_otherViews.exchange(0);
    const uint64_t bad = g_badFactor.exchange(0);
    if (!g_splitHook || fits == 0) return;
    const float nearShadows = g_near.load(std::memory_order_relaxed);
    char nearText[24];
    if (nearShadows == kNearGame) std::snprintf(nearText, sizeof(nearText), "game");
    else std::snprintf(nearText, sizeof(nearText), "x%.2f", nearShadows);
    Log("stereo profile: 10 s: near %s: %llu sun fits, %llu changed (fov %.3f rad, the game's "
        "factor %.3f: the game's splits %.1f, %.1f, %.1f m -> %.1f, %.1f, %.1f m), %llu other "
        "views left alone, %llu with a factor not 0.9 / fov (left alone)",
        nearText, static_cast<unsigned long long>(fits), static_cast<unsigned long long>(changed),
        g_fov.load(), g_fov.load() > 0.0f ? kFlatFov / g_fov.load() : 0.0f,
        g_gameSplit[0].load() / 100.0f, g_gameSplit[1].load() / 100.0f,
        g_gameSplit[2].load() / 100.0f, g_ourSplit[0].load() / 100.0f,
        g_ourSplit[1].load() / 100.0f, g_ourSplit[2].load() / 100.0f,
        static_cast<unsigned long long>(other), static_cast<unsigned long long>(bad));
}

bool InForce() { return g_inForce.load(std::memory_order_relaxed); }

Settings Current() {
    std::lock_guard lock(g_settingsMutex);
    return g_settings;
}

namespace {

// Each read (the control thread): the settings kept, whether the profile is in force, the near
// cascades and the LOD scale set, the change and 10 s lines.
void Poll(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsMutex);
        g_settings = s;
    }
    const bool active = Active(s, syncstereo::PairsPerTick());
    g_inForce.store(active, std::memory_order_relaxed);
    Update(s, active);
    static uint64_t lastLog = 0;
    const uint64_t tick = GetTickCount64();
    if (tick - lastLog >= 10000) {
        lastLog = tick;
        Log10s();
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "stereoprofile"; }
    // Optional: the sun cascades' split code, checked by its bytes.
    bool Install(const feature::InstallCtx& c) override {
        InstallSplits(c.base);
        return true;
    }
    // stereo_profile.txt (StereoProfile.h): native stereo's own profile; the hub's foliage and
    // shadow reads apply it (Current) while native stereo's pairs run.
    void ReadSwitch(const feature::SwitchView& v) override {
        switches::Stream file(v.Dir(), L"stereo_profile.txt");
        const bool exists = static_cast<bool>(file);
        std::string text;
        if (exists) {
            text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            if (text.size() > 4096) text.resize(4096);
        }
        Poll(exists, text);
    }
};

TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::stereoprofile
