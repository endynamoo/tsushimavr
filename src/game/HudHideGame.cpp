#include "game/HudHideGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/GameMenu.h"
#include "game/HudHide.h"
#include "platform/ExitGuard.h"

namespace tsv::hudhide {
namespace {

// [static, build v1053.9.1110.1020; docs/GAME-MENU.md 1, CameraProbe.cpp HideReticle]
constexpr uintptr_t kUiMaps = 0x348F7F8;      // 88 pointers, one per screen (REGISTER_UI)
constexpr uintptr_t kUiMapGetter = 0x99A600;  // cmp edx, 57h; ja; movsxd rax, edx; lea rcx, [maps]
constexpr uint8_t kUiMapGetterBytes[] = {0x83, 0xFA, 0x57, 0x77, 0x0F, 0x48,
                                         0x63, 0xC2, 0x48, 0x8D, 0x0D};
constexpr uintptr_t kHide = 0x6F9220;         // CUi Hide: clears +0x75E and fades the screen out
constexpr uint8_t kHideBytes[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x80,
                                  0xB9, 0x5E, 0x07, 0x00, 0x00, 0x00};
constexpr uintptr_t kScreenNameTable = 0x17BB800;  // 88 pointers to the screens' names
constexpr uintptr_t kShown = 0x75E;
using HideFn = void(__fastcall*)(uintptr_t ui);

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// The only places memory is touched; no C++ objects in them (__try).
bool Rd(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallHide(uintptr_t ui) {
    __try {
        reinterpret_cast<HideFn>(Base() + kHide)(ui);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    uint8_t buffer[32] = {};
    return size <= sizeof(buffer) && Rd(address, buffer, size) && std::memcmp(buffer, bytes, size) == 0;
}

bool NameIs(int id) {
    uintptr_t name = 0;
    char text[64] = {};
    if (!Rd(Base() + kScreenNameTable + static_cast<uintptr_t>(id) * 8, &name, sizeof(name)) || name < 0x10000 ||
        !Rd(name, text, sizeof(text) - 1)) {
        return false;
    }
    return std::strcmp(text, gamemenu::kScreenNames[id]) == 0;
}

std::mutex g_mutex;     // g_settings, between the control thread and the game's
Settings g_settings;    // hud_hide.txt as read (the defaults until then)
std::atomic<bool> g_read{false};
std::atomic<uint32_t> g_holdRt{kDefaultHoldMs};
std::atomic<uint32_t> g_holdRb{kDefaultHoldMs};

// What PadInjectGame.cpp last saw of the mod's pad (NotePad), for an opening's line.
std::atomic<uint64_t> g_rtSince{0}, g_rbSince{0};
std::atomic<bool> g_rtCut{false}, g_rbCut{false}, g_lt{false};
std::atomic<int> g_rtCuts{0}, g_rbCuts{0};  // since the last counts' line

// The game's thread.
int g_code = -1;  // -1 not checked, 0 not this build's, 1 ready
ScreenWatch g_watch[gamemenu::kScreenCount];
uint64_t g_countTick = 0;

bool CodeReady() {
    if (g_code >= 0) return g_code == 1;
    const uintptr_t b = Base();
    bool ok = Same(b + kUiMapGetter, kUiMapGetterBytes, sizeof(kUiMapGetterBytes)) &&
              Same(b + kHide, kHideBytes, sizeof(kHideBytes));
    if (ok) {
        int32_t disp = 0;
        ok = Rd(b + kUiMapGetter + sizeof(kUiMapGetterBytes), &disp, sizeof(disp)) &&
             kUiMapGetter + 8 + 7 + static_cast<intptr_t>(disp) == kUiMaps;  // the lea is 7 bytes, at +8
    }
    int named = 0;
    for (int id = 0; ok && id < gamemenu::kScreenCount; ++id) named += NameIs(id) ? 1 : 0;
    ok = ok && named == gamemenu::kScreenCount;
    g_code = ok ? 1 : 0;
    Log(ok ? "%s: the game's HUD screens (+0x%X, their names at +0x%X) and its Hide (+0x%X) found: the "
             "named screens are hidden at their source"
           : "%s: NOT this build's HUD screens (+0x%X, names at +0x%X) or Hide (+0x%X): nothing is hidden "
             "(the limits on the mod's RT and RB still hold)",
        kName, static_cast<unsigned>(kUiMaps), static_cast<unsigned>(kScreenNameTable),
        static_cast<unsigned>(kHide));
    return ok;
}

}  // namespace

void ReadSettings(const std::wstring& dir) {
    bool there = false;
    const std::string text = switches::SwitchText(dir, kFile, &there);
    const Settings s = Parse(there ? text : std::string());
    bool changed = false;
    {
        std::lock_guard lock(g_mutex);
        changed = !g_read.load(std::memory_order_relaxed) || s != g_settings;
        g_settings = s;
    }
    g_holdRt.store(s.holdRtMs, std::memory_order_relaxed);
    g_holdRb.store(s.holdRbMs, std::memory_order_relaxed);
    g_read.store(true, std::memory_order_relaxed);
    if (!changed) return;
    Log("%s: hud_hide.txt %s: hidden with the game's own Hide whenever the game shows them: %s; the "
        "mod's RT held for the game %s (not while LT aims or a menu is up: the game's stance wheel "
        "opens on a held RT), its RB %s (the tool wheel opens on a held RB)%s%s%s%s",
        kName, there ? "there" : "not there (the defaults)", ScreensText(s).c_str(),
        HoldText(s.holdRtMs).c_str(), HoldText(s.holdRbMs).c_str(),
        s.unknown.empty() ? "" : "; words not understood: ", s.unknown.c_str(),
        s.refused.empty() ? "" : "; not HUD screens, left alone: ", s.refused.c_str());
}

uint32_t HoldRtMs() { return g_holdRt.load(std::memory_order_relaxed); }
uint32_t HoldRbMs() { return g_holdRb.load(std::memory_order_relaxed); }

void NotePad(uint64_t now, uint64_t rtSince, bool rtCut, uint64_t rbSince, bool rbCut, bool lt,
             bool rtCutNow, bool rbCutNow) {
    g_rtSince.store(rtSince, std::memory_order_relaxed);
    g_rbSince.store(rbSince, std::memory_order_relaxed);
    g_rtCut.store(rtCut, std::memory_order_relaxed);
    g_rbCut.store(rbCut, std::memory_order_relaxed);
    g_lt.store(lt, std::memory_order_relaxed);
    if (!rtCutNow && !rbCutNow) return;
    if (rtCutNow) g_rtCuts.fetch_add(1, std::memory_order_relaxed);
    if (rbCutNow) g_rbCuts.fetch_add(1, std::memory_order_relaxed);
    // One line a second at most (the counts' line has the rest).
    static std::atomic<uint64_t> said{0};
    uint64_t last = said.load(std::memory_order_relaxed);
    if (now - last < 1000 || !said.compare_exchange_strong(last, now)) return;
    const uint32_t ms = rtCutNow ? HoldRtMs() : HoldRbMs();
    Log("%s: the mod's %s held %u ms: let up for the game until the mod lets it go (hud_hide.txt "
        "hold_%s %u: a held %s opens the game's %s wheel); the press itself reached the game",
        kName, rtCutNow ? "RT" : "RB", ms, rtCutNow ? "rt" : "rb", ms, rtCutNow ? "RT" : "RB",
        rtCutNow ? "stance" : "tool");
}

void OnGameThread(uint64_t now) {
    if (exitguard::Exiting() || !g_read.load(std::memory_order_relaxed)) return;
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    const bool any = s.Count() > 0;
    if (any && CodeReady()) {
        const uintptr_t b = Base();
        for (int id = 0; id < gamemenu::kScreenCount; ++id) {
            if (!s.hide[id]) continue;
            uintptr_t object = 0;
            uint8_t shown = 0;
            if (!Rd(b + kUiMaps + static_cast<uintptr_t>(id) * 8, &object, sizeof(object)) || object < 0x10000 ||
                (object & 7) != 0 || !Rd(object + kShown, &shown, 1)) {
                continue;  // not registered (yet)
            }
            const bool hid = shown != 0 && CallHide(object);
            if (g_watch[id].Update(shown != 0, hid, now)) {
                const uint64_t rtSince = g_rtSince.load(std::memory_order_relaxed);
                const uint64_t rbSince = g_rbSince.load(std::memory_order_relaxed);
                const std::string pad = PadText(rtSince && now >= rtSince ? now - rtSince : 0,
                                                g_rtCut.load(std::memory_order_relaxed),
                                                rbSince && now >= rbSince ? now - rbSince : 0,
                                                g_rbCut.load(std::memory_order_relaxed),
                                                g_lt.load(std::memory_order_relaxed), s.holdRtMs, s.holdRbMs);
                Log("%s: %s (%d) OPENED by the game: %s with its own Hide (hud_hide.txt; opening %d); the "
                    "mod's pad: %s",
                    kName, gamemenu::kScreenNames[id], id, hid ? "hidden" : "NOT hidden (the Hide faulted)",
                    g_watch[id].AllOpenings(), pad.c_str());
            }
        }
    }
    if (now - g_countTick < kCountEveryMs) return;
    g_countTick = now;
    std::string counts;
    for (int id = 0; id < gamemenu::kScreenCount; ++id) {
        int openings = 0, hides = 0;
        g_watch[id].Take(&openings, &hides);
        if (!openings && !hides) continue;
        counts += (counts.empty() ? "" : ", ") + std::string(gamemenu::kScreenNames[id]) + " " +
                  std::to_string(openings) + " opening(s), hidden on " + std::to_string(hides) + " image(s)";
    }
    const int rt = g_rtCuts.exchange(0, std::memory_order_relaxed);
    const int rb = g_rbCuts.exchange(0, std::memory_order_relaxed);
    if (counts.empty() && !rt && !rb) return;
    Log("%s: in 10 s: %s; the mod's RT let up early %d time(s), RB %d (more hidden images than "
        "openings means the game shows a screen again each image while its button is held)",
        kName, counts.empty() ? "no screen shown" : counts.c_str(), rt, rb);
}

}  // namespace tsv::hudhide
