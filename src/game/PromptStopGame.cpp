#include "game/PromptStopGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/ItemBanner.h"
#include "game/HudNoticesGame.h"
#include "game/ItemBannerGame.h"
#include "game/PromptStop.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::promptstop {
namespace {

// [static, build v1053.9.1110.1020; PromptStop.h, docs/ITEMS-AND-INVENTORY.md 1.3]
constexpr uintptr_t kDilationList = 0x34ED968;  // +0: the world's chain
constexpr uintptr_t kRemoveDilation = 0x9A9580; // (list, id)
constexpr uintptr_t kClockReadsList = 0x56EFD0; // the clock's update: the chain into slot 22
constexpr uintptr_t kEntryEntity = 0x00, kEntryId = 0x0C, kEntryParams = 0x10, kEntryNext = 0x20;
// lea rcx, [+0x34ED968]; call +0x9A9210 (the chain's product); movaps xmm2, xmm0;
// mov edx, 0x16; mov rcx, rbx; call +0x56F440 (SetTimeScaleSlot).
constexpr uint8_t kClockBytes[] = {0x48, 0x8D, 0x0D, 0x91, 0xE9, 0xF7, 0x02, 0xE8, 0x34, 0xA2,
                                   0x43, 0x00, 0x0F, 0x28, 0xD0, 0xBA, 0x16, 0x00, 0x00, 0x00,
                                   0x48, 0x8B, 0xCB, 0xE8, 0x54, 0x04, 0x00, 0x00};
// The remove's first bytes (as Mushin.cpp checks them).
constexpr uint8_t kRemoveBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B,
                                    0x05, 0x73, 0x44, 0xB4, 0x02, 0x4C, 0x8D, 0x41};

using RemoveDilationFn = void(__fastcall*)(void* list, int id);

std::atomic<int> g_mode{static_cast<int>(Mode::Confirm)};
std::atomic<int> g_closedCount{0};
std::atomic<int> g_standing{0};   // script stops standing in play at the last image
std::atomic<uint64_t> g_closedTick{0};
std::atomic<int> g_code{-1};  // -1 not checked, 0 not this build's, 1 ready

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(address), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CodeReady() {
    int state = g_code.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    const uintptr_t base = Base();
    const bool same = Same(base + kClockReadsList, kClockBytes, sizeof(kClockBytes)) &&
                      Same(base + kRemoveDilation, kRemoveBytes, sizeof(kRemoveBytes));
    g_code.store(same ? 1 : 0, std::memory_order_relaxed);
    Log(same ? "prompt stop: the game's list of time dilations found (+0x%X, read into slot 22 at "
               "+0x%X, taken away by +0x%X)"
             : "prompt stop: NOT this build's list of time dilations (+0x%X / +0x%X / +0x%X): the "
               "old slot-22 write as before",
        static_cast<unsigned>(kDilationList), static_cast<unsigned>(kClockReadsList),
        static_cast<unsigned>(kRemoveDilation));
    return same;
}

// The world's chain, up to `most` entries. No C++ objects here (__try).
int ReadChain(uintptr_t base, Entry* out, int most) {
    int n = 0;
    __try {
        uintptr_t entry = *reinterpret_cast<const uintptr_t*>(base + kDilationList);
        while (entry >= 0x10000 && n < most) {
            Entry& e = out[n++];
            e.entity = *reinterpret_cast<const uint64_t*>(entry + kEntryEntity);
            e.id = *reinterpret_cast<const int32_t*>(entry + kEntryId);
            const float* p = reinterpret_cast<const float*>(entry + kEntryParams);
            e.factor = p[0];
            e.rampIn = p[1];
            e.hold = p[2];
            e.rampOut = p[3];
            entry = *reinterpret_cast<const uintptr_t*>(entry + kEntryNext);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

bool Remove(uintptr_t base, int id) {
    __try {
        const auto remove = reinterpret_cast<RemoveDilationFn>(base + kRemoveDilation);
        remove(reinterpret_cast<void*>(base + kDilationList), id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

Watch g_watch;          // the game's thread only
int g_taken = 0;        // taken away since the start
uint64_t g_lastLog = 0;
int g_quiet = 0;        // taken away and not logged since the last line

}  // namespace

bool OnGameThread(bool play, uint64_t now) {
    const Mode fileMode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    if (fileMode == Mode::Off || !CodeReady()) {
        g_standing.store(0, std::memory_order_relaxed);
        return false;
    }
    // item_banner.txt on: a stop goes at once, no A (the game never stops for the player). The
    // same for a stop that comes with a notice stamped out at the source (items.txt, HudNotices.h):
    // its card never shows, so no A is pressed for it.
    const bool banner = itembanner::On();
    const bool stamped = hudnotice::Near(now, hudnotice::LastStampTick(), hudnotice::kStopPairMs);
    const bool quick = fileMode != Mode::Probe && (banner || stamped);
    const Mode mode = quick ? Mode::Release : fileMode;
    const uintptr_t base = Base();
    Entry entries[kMostEntries];
    const int count = ReadChain(base, entries, kMostEntries);
    if (count < 0) {
        g_standing.store(0, std::memory_order_relaxed);
        return true;  // not read this image: the game's stop stands
    }
    const Decision d =
        g_watch.Update(entries, count, play, now, mode, quick ? itembanner::kStopReleaseMs : kSettleMs);
    g_standing.store(play ? d.stops : 0, std::memory_order_relaxed);
    if (d.ended > 0 && mode != Mode::Probe) {
        g_closedTick.store(now, std::memory_order_relaxed);
        const int total = g_closedCount.fetch_add(d.ended, std::memory_order_relaxed) + d.ended;
        Log("prompt stop: %d prompt stop(s) over (the card confirmed or taken away); %d so far",
            d.ended, total);
    }
    if (d.tapA) {
        input::PressA(input::PressWho::PromptStop);
        Log("prompt stop: the game's time stopped for a prompt in play (dilation %d): A pressed "
            "for the card's confirm (%d of %d; then it is taken away)",
            d.tapFor, d.tapNumber, kMostTaps);
    }
    for (int i = 0; i < d.removeCount; ++i) {
        const int id = d.remove[i];
        const Entry* e = nullptr;
        for (int k = 0; k < count; ++k) {
            if (entries[k].id == id) e = &entries[k];
        }
        if (mode == Mode::Probe) {
            Log("prompt stop: probe: a script stopped the game's time in play (dilation %d: "
                "factor %.2f, ramp in %.2f s, hold %.1f s, ramp out %.2f s): left to the game "
                "(prompt_stop.txt probe)",
                id, e ? e->factor : -1.0f, e ? e->rampIn : -1.0f, e ? e->hold : -1.0f,
                e ? e->rampOut : -1.0f);
            continue;
        }
        if (!Remove(base, id)) {
            Log("prompt stop: taking dilation %d away failed (an exception): the game's stop "
                "stands",
                id);
            continue;
        }
        ++g_taken;
        if (quick && banner) {
            itembanner::NoteStop(id);  // logs it; a banner if a HUD card comes with it
            continue;
        }
        if (quick) {
            Log("prompt stop: a script's time stop (dilation %d) taken away at once, no A: it came "
                "with a notice stamped out at the source (items.txt notices)",
                id);
            continue;
        }
        if (now - g_lastLog >= 1000) {
            g_lastLog = now;
            Log("prompt stop: a script stopped the game's time in play (dilation %d: factor %.2f, "
                "ramp in %.2f s, hold %.1f s, ramp out %.2f s; a prompt waiting for a button, "
                "e.g. a new item's trainer): taken away, the game goes on and its card stays on "
                "the HUD (%d so far%s; prompt_stop.txt probe or off keeps it)",
                id, e ? e->factor : -1.0f, e ? e->rampIn : -1.0f, e ? e->hold : -1.0f,
                e ? e->rampOut : -1.0f, g_taken,
                g_quiet > 0 ? ", some not logged" : "");
            g_quiet = 0;
        } else {
            ++g_quiet;
        }
    }
    return true;
}

int Standing() { return g_standing.load(std::memory_order_relaxed); }

Closed ClosedSoFar() {
    Closed c;
    c.count = g_closedCount.load(std::memory_order_relaxed);
    c.lastTick = g_closedTick.load(std::memory_order_relaxed);
    return c;
}

void ReadSettings(const std::wstring& dir) {
    static const wchar_t* kFile = L"prompt_stop.txt";
    Config config;
    if (switches::Override(dir, kFile) == runoverride::Say::Off) {
        config.mode = Mode::Off;
    } else {
        config = Parse(switches::SwitchText(dir, kFile));
    }
    const int before = g_mode.exchange(static_cast<int>(config.mode), std::memory_order_relaxed);
    static bool logged = false;
    if (!logged || before != static_cast<int>(config.mode)) {
        logged = true;
        Log("prompt stop: %s (prompt_stop.txt%s)%s", ModeName(config.mode),
            config.mode == Mode::Confirm   ? ": a prompt's time stop in play gets A (its confirm), "
                                             "then is taken away if it stands"
            : config.mode == Mode::Release ? ": a prompt's time stop in play is taken away"
                                           : "",
            config.unknown ? "; words not understood in it" : "");
    }
}

}  // namespace tsv::promptstop
