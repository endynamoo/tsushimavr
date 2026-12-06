#include "game/CrunchSaveGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "crunch/CrunchSave.h"
#include "crunch/SlotTracker.h"

namespace tsv::crunchgame {
namespace {

namespace save = crunch::save;

SafetyHookInline g_writeHook;
SafetyHookInline g_readHook;
uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
std::atomic<bool> g_stop{false};
std::thread g_thread;
std::mutex g_trackerMutex;
save::SlotTracker g_tracker;

void LogLine(const char* line) { Log("%s", line); }

// The game's file name, copied without trusting it (no C++ objects here, for __try).
bool CopyName(const char* name, char* out, size_t size) {
    if (!name) {
        return false;
    }
    __try {
        size_t n = 0;
        for (; n + 1 < size && name[n]; ++n) {
            out[n] = name[n];
        }
        out[n] = '\0';
        return n > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int32_t OnSaveWrite(void* self, const char* name, const void* data, uint64_t size) {
    const int32_t result = g_writeHook.call<int32_t>(self, name, data, size);
    char file[264];
    if (!g_on.load(std::memory_order_relaxed) || !CopyName(name, file, sizeof(file))) {
        return result;
    }
    const std::string slot = save::SlotFromGameFile(file);
    Log("crunch save: the game wrote %s (%llu bytes, result %d)%s%s", file,
        static_cast<unsigned long long>(size), result, slot.empty() ? "" : ": slot ",
        slot.c_str());
    if (result == 0 && !slot.empty()) {
        save::OnGameSaved(slot);
    }
    return result;
}

int32_t OnSaveRead(void* self, const char* name, void* buffer, uint64_t size, void* outRead) {
    const int32_t result = g_readHook.call<int32_t>(self, name, buffer, size, outRead);
    char file[264];
    if (!g_on.load(std::memory_order_relaxed) || !CopyName(name, file, sizeof(file))) {
        return result;
    }
    const std::string slot = save::SlotFromGameFile(file);
    Log("crunch save: the game read %s (result %d)%s%s", file, result,
        slot.empty() ? "" : ": a load candidate, slot ", slot.c_str());
    if (result == 0 && !slot.empty()) {
        std::lock_guard lock(g_trackerMutex);
        g_tracker.OnRead(slot, GetTickCount64());
    }
    return result;
}

bool Hooked() { return static_cast<bool>(g_writeHook) && static_cast<bool>(g_readHook); }

void Watch() {
    uint64_t lastFallbackSave = GetTickCount64();
    while (!g_stop.load()) {
        Sleep(250);
        int32_t clock = 0;
        std::memcpy(&clock, reinterpret_cast<const void*>(g_base + kClock), sizeof(clock));
        const uint64_t now = GetTickCount64();
        save::SlotTracker::Tick tick;
        {
            std::lock_guard lock(g_trackerMutex);
            tick = g_tracker.OnClock(clock, now);
        }
        save::AdvancePlayClock(tick.played);
        if (tick.restarted) {
            if (!tick.loaded.empty()) {
                const save::LoadResult r = save::OnGameLoaded(tick.loaded);
                Log("crunch save: the game loaded slot %s: %s", tick.loaded.c_str(),
                    r.note.c_str());
            } else {
                Log("crunch save: an area loaded with no save read before it (a death, fast "
                    "travel or a load from memory): slot %s kept",
                    save::CurrentSlot().c_str());
            }
        }
        // No hooks: the one fallback save, written now and then.
        if (!Hooked() && save::Dirty() && now - lastFallbackSave > 60000) {
            lastFallbackSave = now;
            save::OnGameSaved(save::kFallbackSlot);
        }
    }
}

}  // namespace

void Start(const std::wstring& gameDir) {
    if (GetFileAttributesW((gameDir + kSwitchFile).c_str()) == INVALID_FILE_ATTRIBUTES) {
        Log("crunch save: off (no %ls)", kSwitchFile);
        return;
    }
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return;
    }
    g_base = reinterpret_cast<uintptr_t>(module);
    auto* base = reinterpret_cast<uint8_t*>(module);
    save::SetLogSink(&LogLine);
    save::Init(gameDir + save::kSaveFolder);
    if (std::memcmp(base + kSaveWrite, kSaveWriteBytes, sizeof(kSaveWriteBytes)) == 0 &&
        std::memcmp(base + kSaveRead, kSaveReadBytes, sizeof(kSaveReadBytes)) == 0) {
        g_writeHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSaveWrite),
                                                reinterpret_cast<void*>(&OnSaveWrite));
        g_readHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSaveRead),
                                               reinterpret_cast<void*>(&OnSaveRead));
    }
    if (!Hooked()) {
        g_writeHook = {};
        g_readHook = {};
        const save::LoadResult r = save::OnGameLoaded(save::kFallbackSlot);
        Log("crunch save: ON, but the game's save files are NOT hooked (other bytes at +0x%X, "
            "+0x%X): one save, slot %s (%s), written every minute when changed",
            kSaveWrite, kSaveRead, save::kFallbackSlot, r.note.c_str());
    } else {
        Log("crunch save: ON (%ls): the game's save write +0x%X and read +0x%X hooked; "
            "tsushimavr_saves\\slot_<slot>.json follows the game's slots",
            kSwitchFile, kSaveWrite, kSaveRead);
    }
    g_on.store(true);
    g_stop.store(false);
    g_thread = std::thread(Watch);
}

void Stop() {
    // From the DLL's detach, under the loader lock, where the thread may already be gone
    // (perhaps holding a lock): no join and no write. The fallback slot is written every
    // minute while the game runs.
    if (!g_on.exchange(false)) {
        return;
    }
    g_stop.store(true);
    if (g_thread.joinable()) {
        g_thread.detach();
    }
}

}  // namespace tsv::crunchgame
