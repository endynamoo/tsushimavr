#include "game/HudStyleGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/HudStyle.h"

namespace tsv::hudstyle {
namespace {

uintptr_t g_base = 0;
SafetyHookInline g_styleHook;
SafetyHookInline g_arrowHook;
bool g_tried = false;  // the hooks were tried (once a start)
std::atomic<int> g_style{kOwn};
std::atomic<int> g_arrow{kOwn};
std::atomic<uint32_t> g_styleAsked{0};  // the getters' calls since the last counts' line
std::atomic<uint32_t> g_arrowAsked{0};

uint32_t ReadOwn(uintptr_t address, size_t size) {
    uint32_t v = 0;
    __try {
        std::memcpy(&v, reinterpret_cast<const void*>(address), size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        v = 0;
    }
    return v;
}

// The getters, replaced: what the game's own would return, unless hud_style.txt says otherwise.
uint32_t __fastcall StyleDetour() {
    g_styleAsked.fetch_add(1, std::memory_order_relaxed);
    return Answer(g_style.load(std::memory_order_relaxed), ReadOwn(g_base + kStyleField, 4));
}

uint32_t __fastcall ArrowDetour() {
    g_arrowAsked.fetch_add(1, std::memory_order_relaxed);
    return Answer(g_arrow.load(std::memory_order_relaxed), ReadOwn(g_base + kArrowField, 1) & 0xFF);
}

bool Matches(uint32_t at, const uint8_t* bytes, size_t size) {
    uint8_t code[16] = {};
    if (size > sizeof(code)) return false;
    __try {
        std::memcpy(code, reinterpret_cast<const void*>(g_base + at), size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return std::memcmp(code, bytes, size) == 0;
}

void Install() {
    g_tried = true;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const bool style = Matches(kStyleGetter, kStyleGetterBytes, sizeof(kStyleGetterBytes));
    const bool arrow = Matches(kArrowGetter, kArrowGetterBytes, sizeof(kArrowGetterBytes));
    if (style) {
        g_styleHook = safetyhook::create_inline(reinterpret_cast<void*>(g_base + kStyleGetter),
                                                reinterpret_cast<void*>(&StyleDetour));
    }
    if (arrow) {
        g_arrowHook = safetyhook::create_inline(reinterpret_cast<void*>(g_base + kArrowGetter),
                                                reinterpret_cast<void*>(&ArrowDetour));
    }
    Log("%s: the game's HUD Style getter (+0x%X) %s; its Projectile Indicator getter (+0x%X) %s; the save "
        "is never written (the player's own options stay in it)",
        kName, kStyleGetter,
        g_styleHook ? "hooked" : style ? "NOT hooked (the hook failed)" : "NOT hooked (other bytes)",
        kArrowGetter,
        g_arrowHook ? "hooked" : arrow ? "NOT hooked (the hook failed)" : "NOT hooked (other bytes)");
}

}  // namespace

void ReadSettings(const std::wstring& dir) {
    static bool read = false;
    static Settings last;
    bool there = false;
    const std::string text = switches::SwitchText(dir, kFile, &there);
    const Settings s = Parse(there ? text : std::string());
    g_style.store(s.style, std::memory_order_relaxed);
    g_arrow.store(s.arrow, std::memory_order_relaxed);
    const bool changed = !read || s != last;
    read = true;
    last = s;
    if (s.Any() && !g_tried) Install();
    if (changed) {
        Log("%s: hud_style.txt %s: the game's scripts see the HUD Style %s and the Projectile Indicator %s%s%s%s",
            kName, there ? "there" : "not there", StyleName(s.style), ArrowName(s.arrow),
            s.Any() ? " (a change may wait for the HUD's next refresh: a load)" : " (no hook)",
            s.unknown.empty() ? "" : "; words not understood: ", s.unknown.c_str());
    }
    // Every 10 s while the mod answers: how often the scripts asked (0: the hook is not reached).
    static uint64_t countTick = 0;
    const uint64_t now = GetTickCount64();
    if (!g_tried || !s.Any() || now - countTick < 10000) return;
    countTick = now;
    const uint32_t styleAsked = g_styleAsked.exchange(0, std::memory_order_relaxed);
    const uint32_t arrowAsked = g_arrowAsked.exchange(0, std::memory_order_relaxed);
    Log("%s: in 10 s the scripts asked the HUD Style %u time(s) (given %s; the save's own %u) and the "
        "Projectile Indicator %u time(s) (given %s; the save's own %u)",
        kName, styleAsked, StyleName(s.style), ReadOwn(g_base + kStyleField, 4), arrowAsked, ArrowName(s.arrow),
        ReadOwn(g_base + kArrowField, 1) & 0xFF);
}

}  // namespace tsv::hudstyle
