// The sun's shadow mask probe (game/ShadowMaskProbe.h, docs/UPSCALE.md "The sun's shadow mask per
// eye"): game_fg.txt `mask_probe=1`. Read-only: nothing here writes the game's memory or calls a
// D3D12 object; the resource is a number for the log and the draw trace (platform/DrawTrace.h Note).
#include "game/ShadowMaskProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/ShadowMaskProbe.h"
#include "game/SyncStereo.h"
#include "game/SyncStereoGame.h"
#include "platform/DrawTrace.h"

namespace tsv::maskprobe {
namespace {

std::atomic<bool> g_on{false};
std::mutex g_installLock;
bool g_tried = false;  // under g_installLock: the hook is tried once
bool g_found = false;
safetyhook::MidHook g_hook;
uintptr_t g_base = 0;

std::mutex g_statsLock;
EyeStats g_eyes[3];  // left, right, not a pair's render (alternate eyes, a menu)
PairStats g_pair;
uint64_t g_since = 0;

bool ReadBytes(uint64_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// +0x64FCFC (the pass's thread): the mask's UAV was just made; rsp is the pass's.
void OnMask(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    uint32_t flags = 0;
    uint64_t record = 0;
    if (!ReadBytes(ctx.rsp + kFlagsAt, &flags, sizeof(flags))) flags = 0;
    if (!ReadBytes(ctx.rsp + kRecordAt, &record, sizeof(record))) record = 0;
    const Found f = Walk(g_base, flags, record, [](uint64_t a, void* o, size_t n) { return ReadBytes(a, o, n); });
    const bool pairs = syncstereo::PairsPerTick();
    const int eye = !pairs ? 2 : syncstereo::InSecondRender() ? 1 : 0;
    uint32_t counter = 0;
    ReadBytes(g_base + syncstereo::kFrameCounter, &counter, sizeof(counter));
    {
        std::lock_guard lock(g_statsLock);
        Note(&g_eyes[eye], f);
        if (eye < 2 && f.step == Step::Ok) NotePair(&g_pair, eye, counter, f.resource);
    }
    // The draw trace (draw_trace.txt): which resource is the mask, in which eye, in its sequence.
    if (drawtrace::Enabled()) drawtrace::Note(1, static_cast<uint64_t>(eye), f.resource, f.k, counter);
}

void Install() {
    std::lock_guard lock(g_installLock);
    if (g_tried) return;
    g_tried = true;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto fetch = [](uint32_t rva, size_t size) -> const uint8_t* {
        static uint8_t buffer[128];
        if (size > sizeof(buffer) || !ReadBytes(g_base + rva, buffer, size)) return nullptr;
        return buffer;
    };
    g_found = g_base && CheckPlaces(fetch);
    if (g_found) g_hook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kSite), &OnMask);
    Log("mask probe: the sun's shadow mask pass (+0x%X, its UAV +0x%X at +0x%X, the lookup +0x%X) %s", kPass,
        kUavMake, kUavCall, kLookup,
        g_hook    ? "found and hooked (read-only): `mask probe 10 s:` names the mask's resource per eye"
        : g_found ? "found but NOT hooked: nothing is probed"
                  : "NOT found (other bytes): nothing is probed");
}

}  // namespace

void SetWanted(bool on) {
    if (on) Install();
    if (g_on.exchange(on) == on) return;
    {
        std::lock_guard lock(g_statsLock);
        for (EyeStats& e : g_eyes) e = EyeStats{};
        g_pair = PairStats{};
        g_since = GetTickCount64();
    }
    Log("game fg: mask_probe=%d (%s)", on ? 1 : 0,
        on ? "the sun's shadow mask's D3D12 resource named per eye every 10 s (`mask probe 10 s:`), and "
             "noted in a draw trace (NOTE shadow mask); read-only"
           : "not probed");
}

void Log10s() {
    if (!g_on.load(std::memory_order_relaxed) || !g_hook) return;
    EyeStats e[3];
    PairStats p;
    {
        std::lock_guard lock(g_statsLock);
        const uint64_t now = GetTickCount64();
        if (!g_since) g_since = now;
        if (now - g_since < 10000) return;
        g_since = now;
        for (int i = 0; i < 3; ++i) {
            e[i] = g_eyes[i];
            g_eyes[i] = EyeStats{};
        }
        p = g_pair;
        g_pair.same = g_pair.different = 0;
    }
    static const char* const kNames[3] = {"left", "right", "not a pair's"};
    for (int i = 0; i < 3; ++i) {
        if (!e[i].calls) continue;
        Log("mask probe 10 s: %s renders: %u mask passes; resources %s; format %u, %ux%u, dimension %u; per-frame "
            "copies %s (k 0: %u, k 1: %u; the other copy 0x%llX); failed: %s",
            kNames[i], e[i].calls, ResourceList(e[i]).c_str(), e[i].format, e[i].width, e[i].height, e[i].dimension,
            e[i].perFrame ? "yes" : "no", e[i].k[0], e[i].k[1], static_cast<unsigned long long>(e[i].other),
            FailList(e[i]).c_str());
    }
    if (p.same || p.different) {
        Log("mask probe 10 s: pair ticks: the right render's mask the SAME resource as the left's in %u, a "
            "DIFFERENT one in %u",
            p.same, p.different);
    }
}

}  // namespace tsv::maskprobe
