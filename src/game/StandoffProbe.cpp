#include "game/StandoffProbe.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/GameMove.h"
#include "game/StandoffWatch.h"

namespace tsv::standoff {
namespace {

struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
// SetState(helper, state): push rdi; sub rsp,30h; mov eax,[rcx+0A0h] (read from the exe of
// 2026-11-21). It returns at once when the state does not change.
constexpr Code kSetState{0x735C70, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0x81, 0xA0, 0x00, 0x00, 0x00}};
constexpr uint64_t kSampleMs = 50;  // 20 Hz
constexpr int kMostCallers = 32;

uintptr_t g_base = 0;
uintptr_t g_end = 0;
std::atomic<bool> g_on{false};
std::atomic<bool> g_installed{false};
std::atomic<bool> g_running{false};
std::thread g_thread;
safetyhook::MidHook g_setStateHook;
std::atomic<uint32_t> g_cameraSite{0};
std::atomic<bool> g_cameraScripted{false};

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Clock() {
    int now = 0;
    ReadValue(g_base + kGameClock, &now);
    return now;
}

bool ReadHelper(Helper* out) {
    const uintptr_t h = g_base + kHelper;
    return ReadValue(h + kPhase, &out->phase) && ReadValue(h + kPhaseStart, &out->phaseStart) &&
           ReadValue(h + kState, &out->state) && ReadValue(h + kNextA8, &out->a8) &&
           ReadValue(h + kNextAC, &out->ac);
}

// Jin's action, or -1.
int64_t JinAction() {
    uintptr_t jin = 0;
    uint32_t action = 0;
    return ReadValue(g_base + kLocalHero, &jin) && jin &&
                   ReadValue(jin + gamemove::kJinAction, &action)
               ? static_cast<int64_t>(action)
               : -1;
}

bool Matches(const Code& code) {
    return std::memcmp(reinterpret_cast<const void*>(g_base + code.offset), code.bytes,
                       sizeof(code.bytes)) == 0;
}

void OnSetState(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    const uintptr_t helper = static_cast<uintptr_t>(ctx.rcx);
    const int32_t state = static_cast<int32_t>(static_cast<uint32_t>(ctx.rdx));
    uintptr_t ret = 0;
    int32_t before = 0, phase = 0;
    const bool haveBefore = ReadValue(helper + kState, &before);
    ReadValue(helper + kPhase, &phase);
    ReadValue(ctx.rsp, &ret);
    const unsigned long long caller =
        ret >= g_base && ret < g_end ? static_cast<unsigned long long>(ret - g_base) : 0ULL;
    // Each new caller once, and every call that changes the state.
    static std::atomic<uint64_t> seen[kMostCallers];
    bool known = false;
    for (int i = 0; i < kMostCallers && !known; ++i) {
        uint64_t s = seen[i].load(std::memory_order_relaxed);
        if (s == caller) {
            known = true;
        } else if (s == 0 && seen[i].compare_exchange_strong(s, caller)) {
            break;
        }
    }
    if (known && haveBefore && before == state) {
        return;
    }
    Log("standoff: SetState(%s %p, %d) from state %d, caller +0x%llX, phase %d, clock %d, "
        "thread %lu",
        helper == g_base + kHelper ? "helper" : "OTHER", reinterpret_cast<void*>(helper), state,
        before, caller, phase, Clock(), GetCurrentThreadId());
}

void Sample() {
    Helper last;
    bool haveLast = false;
    int64_t lastAction = -2;
    uint32_t lastSite = 0;
    while (g_running.load(std::memory_order_relaxed)) {
        if (g_on.load(std::memory_order_relaxed)) {
            Helper now;
            const int clock = Clock();
            const uint32_t site = g_cameraSite.load(std::memory_order_relaxed);
            const bool scripted = g_cameraScripted.load(std::memory_order_relaxed);
            if (ReadHelper(&now) && (!haveLast || !Same(now, last))) {
                Log("standoff: phase %d->%d state %d->%d +A8 %X->%X +AC %X->%X, phase start "
                    "%d (%lld ms ago), clock %d, camera +0x%X (%s), Jin's action %lld",
                    haveLast ? last.phase : -99, now.phase, haveLast ? last.state : -99, now.state,
                    haveLast ? last.a8 : 0u, now.a8, haveLast ? last.ac : 0u, now.ac,
                    now.phaseStart, static_cast<long long>(TicksToMs(clock - now.phaseStart)),
                    clock, site, scripted ? "scripted" : "player", static_cast<long long>(JinAction()));
                last = now;
                haveLast = true;
                lastSite = site;
            }
            const int64_t action = JinAction();
            if (action != lastAction) {
                Log("standoff: Jin's action %lld->%lld, phase %d, clock %d",
                    static_cast<long long>(lastAction), static_cast<long long>(action),
                    haveLast ? last.phase : -99, clock);
                lastAction = action;
            }
            // While a standoff may run, every change of the camera's owner.
            if (haveLast && last.phase != -1 && site != lastSite) {
                Log("standoff: camera owner +0x%X->+0x%X (%s), phase %d, clock %d", lastSite, site,
                    scripted ? "scripted" : "player", last.phase, clock);
            }
            lastSite = site;
        }
        Sleep(static_cast<DWORD>(kSampleMs));
    }
}

}  // namespace

void Install(uintptr_t base, bool wanted) {
    g_base = base;
    if (!wanted) {
        Log("standoff probe: not installed (standoff_probe.txt at start installs it)");
        return;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    g_end = base + nt->OptionalHeader.SizeOfImage;
    if (Matches(kSetState)) {
        g_setStateHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetState.offset),
                                                &OnSetState);
    } else {
        Log("standoff probe: +0x%llX is not as expected",
            static_cast<unsigned long long>(kSetState.offset));
    }
    g_running.store(true);
    g_thread = std::thread(Sample);
    g_installed.store(true);
    Log("standoff probe: installed, helper +0x%llX read at 20 Hz, SetState hook %s",
        static_cast<unsigned long long>(kHelper), g_setStateHook ? "installed" : "NOT installed");
}

void Remove() {
    g_installed.store(false);
    g_on.store(false);
    g_setStateHook = {};
    g_running.store(false);
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

void SetOn(bool on) {
    on = on && g_installed.load(std::memory_order_relaxed);
    if (g_on.exchange(on) != on) {
        Log("standoff probe: standoff_probe.txt: log the standoff helper, SetState and Y: %s",
            on ? "ON" : "off");
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void NoteCamera(uint32_t site, bool scripted) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    g_cameraSite.store(site, std::memory_order_relaxed);
    g_cameraScripted.store(scripted, std::memory_order_relaxed);
}

void NoteY(bool asked, bool passed, bool stored, bool moving) {
    if (!g_on.load(std::memory_order_relaxed)) {
        return;
    }
    static YWatch watch;
    const YEdges e = watch.Update(asked, passed);
    if (e.pressed || e.released || e.dropStart || e.dropEnd) {
        int32_t phase = -99;
        ReadValue(g_base + kHelper + kPhase, &phase);
        if (e.pressed) {
            Log("standoff: the player's Y down (%s), phase %d, clock %d",
                passed ? "passed to the game" : "DROPPED by SwordButtons", phase, Clock());
        }
        if (e.released) {
            Log("standoff: the player's Y up, phase %d, clock %d", phase, Clock());
        }
        if (e.dropStart && !e.pressed) {
            Log("standoff: SwordButtons now DROPS the held Y (stored %d, moving %d), phase %d, "
                "clock %d",
                stored ? 1 : 0, moving ? 1 : 0, phase, Clock());
        } else if (e.dropStart) {
            Log("standoff: Y dropped because the sword is stored %d, moving %d", stored ? 1 : 0,
                moving ? 1 : 0);
        }
        if (e.dropEnd && !e.released) {
            Log("standoff: SwordButtons passes the held Y again, phase %d, clock %d", phase,
                Clock());
        }
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "standoff"; }
    // Logging only: the standoff probe (docs/STANDOFF-PLAN.md step 1).
    bool Install(const feature::InstallCtx& c) override {
        standoff::Install(c.base, switches::SwitchOn(c.dir, L"standoff_probe.txt"));
        return true;
    }
    void Remove() override {
        standoff::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        standoff::SetOn(switches::SwitchOn(v.Dir(), L"standoff_probe.txt"));
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::standoff
