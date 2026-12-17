#include "game/SplashSkipGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/SplashSkip.h"

namespace tsv::splashskip {
namespace {

// --- The boot state machine (docs/MAIN-MENU.md, "Straight to the title") ---------------------
//
// +0x5A2230 is SetState(boot, state): it returns at once when the state is the same
// ([boot + 0x30]), else stores it and runs the new state's entry through a jump table at
// +0x5A2424. State 3 (SplashMovie) tail-calls +0x5A1FD0, which makes the movie named in
// [boot + 0x38] ("splash_pc", picked in Start) and plays it. The only call that enters it is
// BeginSound's update (+0x5A257C: mov edx, 3; mov rcx, rbx; call SetState). The hook sits on
// SetState's first instruction (push rbx; sub rsp, 0x20): rcx is the boot object, edx the
// state asked for.
constexpr uintptr_t kSetState = 0x5A2230;
constexpr uint8_t kSetStateCode[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x3B, 0x51, 0x30, 0x0F, 0x84, 0xDC,
    0x01, 0x00, 0x00, 0x48, 0x89, 0x7C, 0x24, 0x48, 0x48, 0x8D, 0x3D, 0xB2, 0xDD, 0xA5, 0xFF,
    0x66, 0x90, 0x89, 0x53, 0x30, 0x8B, 0x05, 0xBB, 0xCB, 0xEF, 0x00, 0x89, 0x43, 0x34, 0x83,
    0xFA, 0x08, 0x0F, 0x87, 0xB4, 0x01, 0x00, 0x00, 0x48, 0x63, 0xC2, 0x8B, 0x8C, 0x87, 0x24,
    0x24, 0x5A, 0x00, 0x48, 0x03, 0xCF, 0xFF, 0xE1};
// The entries' jump table: state 3 goes to +0x5A23BB (the movie), state 4 to +0x5A2274.
constexpr uintptr_t kEntryTable = 0x5A2424;
constexpr uint8_t kEntryTableCode[] = {
    0x19, 0x24, 0x5A, 0x00, 0xC9, 0x22, 0x5A, 0x00, 0x9D, 0x23, 0x5A, 0x00, 0xBB, 0x23, 0x5A,
    0x00, 0x74, 0x22, 0x5A, 0x00, 0x97, 0x22, 0x5A, 0x00, 0xA8, 0x22, 0x5A, 0x00, 0xCD, 0x23,
    0x5A, 0x00, 0x19, 0x24, 0x5A, 0x00};
// State 3's entry: mov rcx, rbx; ...; jmp +0x5A1FD0 (makes and plays the movie).
constexpr uintptr_t kMovieEntry = 0x5A23BB;
constexpr uint8_t kMovieEntryCode[] = {0x48, 0x8B, 0xCB, 0x48, 0x8B, 0x7C, 0x24, 0x48, 0x48,
                                       0x83, 0xC4, 0x20, 0x5B, 0xE9, 0x03, 0xFC, 0xFF, 0xFF};
// BeginSound's update: once the sound banks are in, mov edx, 3; call SetState.
constexpr uintptr_t kBeginSoundAt = 0x5A256F;
constexpr uint8_t kBeginSoundBytes[] = {0x83, 0x3D, 0xB6, 0x46, 0xB1, 0x01, 0x03, 0x0F, 0x85,
                                       0xBE, 0x01, 0x00, 0x00, 0xBA, 0x03, 0x00, 0x00, 0x00,
                                       0x48, 0x8B, 0xCB, 0xE8, 0xA7, 0xFC, 0xFF, 0xFF};
// The states' names: a table of pointers at +0x14A2810 ("Pending", "Start", ...); the fourth
// (+0x14A2828) is "SplashMovie" at +0x1137AC0.
constexpr uintptr_t kNameSlot = 0x14A2828;
constexpr uintptr_t kNameText = 0x1137AC0;
// +0x5A24F0 is the update (every frame while the boot runs): it reads [boot + 0x30] and runs
// the state's wait through a jump table at +0x5A275C. The logging hook sits on its first
// instruction (mov [rsp + 0x10], rbx); rcx is the boot object.
constexpr uintptr_t kUpdate = 0x5A24F0;
constexpr uint8_t kUpdateCode[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x48, 0x83, 0xEC, 0x30,
    0x8B, 0x41, 0x30, 0x48, 0x8D, 0x2D, 0xF7, 0xDA, 0xA5, 0xFF, 0x48, 0x8B, 0xD9, 0x48, 0x89,
    0x7C, 0x24, 0x40, 0x8B, 0xF0, 0x83, 0xF8, 0x08, 0x0F, 0x87, 0x1E, 0x02, 0x00, 0x00, 0x48,
    0x98, 0x8B, 0x8C, 0x85, 0x5C, 0x27, 0x5A, 0x00, 0x48, 0x03, 0xCD, 0xFF, 0xE1};
constexpr uintptr_t kStateField = 0x30;  // [boot + 0x30]: the state

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[128] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

bool NamesThere() {
    uint64_t slot = 0;
    char text[12] = {};
    return Copy(Base() + kNameSlot, &slot, sizeof(slot)) && slot == Base() + kNameText &&
           Copy(Base() + kNameText, text, sizeof(text)) &&
           std::memcmp(text, "SplashMovie", sizeof(text)) == 0;
}

// Seconds since the game's process was made (the launch).
double SinceLaunch() {
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return -1.0;
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return static_cast<double>(ticks(now) - ticks(created)) / 1.0e7;
}

std::atomic<bool> g_on{false};
std::atomic<int> g_lastState{-1};  // the state last logged by the update's hook
std::atomic<bool> g_done{false};   // Done logged: the update's hook stays quiet
safetyhook::MidHook g_setStateHook;
safetyhook::MidHook g_updateHook;

void OnSetState(SafetyHookContext& ctx) {
    const int asked = static_cast<int>(static_cast<uint32_t>(ctx.rdx));
    const int to = Redirect(asked, g_on.load(std::memory_order_relaxed));
    if (to == asked) return;
    int from = -1;
    Copy(ctx.rcx + kStateField, &from, sizeof(from));
    ctx.rdx = static_cast<uint32_t>(to);
    Log("splash: the boot asked for %s after %s: sent to %s instead at %.1f s since the launch "
        "(the boot movie splash_pc is never made: Sony presents, the PlayStation Studios intro, "
        "Sucker Punch, Nixxes; \"off\" in skip_splash.txt plays it)",
        StateName(asked), StateName(from), StateName(to), SinceLaunch());
}

void OnUpdate(SafetyHookContext& ctx) {
    if (g_done.load(std::memory_order_relaxed)) return;
    int state = -1;
    if (!Copy(ctx.rcx + kStateField, &state, sizeof(state))) return;
    if (state == g_lastState.exchange(state, std::memory_order_relaxed)) return;
    if (state == kDone) g_done.store(true, std::memory_order_relaxed);
    Log("splash: boot state %s at %.1f s since the launch%s", StateName(state), SinceLaunch(),
        state == kFinalize ? " (the title world loads next)"
        : state == kDone   ? " (the boot is over: the title menu follows)"
        : state == kSplashMovie ? " (the boot movie plays: 24 s)"
                                : "");
}

// The movie player (2026-12-17, static): Play(player, movie), +0x7A2880, starts a movie that was
// made by +0x7A24B0; its name is the string object at movie + 0x48, the text 4 bytes into it.
// Stop(movie), +0xABE710, is the game's own end of one: it marks it (movie + 0xC0 = 2), and every
// script and step that waits for it (+0xABCD60 "is over") goes on, as after the last frame.
constexpr uintptr_t kPlay = 0x7A2880;
constexpr uint8_t kPlayCode[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24,
                                 0x18, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x80, 0x3D};
constexpr uintptr_t kStop = 0xABE710;
constexpr uint8_t kStopCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D};
constexpr uintptr_t kMovieName = 0x48;
using PlayFn = void (*)(uintptr_t player, uintptr_t movie);
using StopFn = void (*)(uintptr_t movie);
safetyhook::InlineHook g_playHook;

void OnPlay(uintptr_t player, uintptr_t movie) {
    g_playHook.call<void>(player, movie);
    uintptr_t text = 0;
    char name[64] = {};
    if (!movie || !Copy(movie + kMovieName, &text, sizeof(text)) || text < 0x10000 ||
        !Copy(text + 4, name, sizeof(name) - 1)) {
        return;
    }
    for (char& ch : name) {
        if (ch != 0 && (ch < 0x20 || ch > 0x7E)) ch = '?';
    }
    const bool flashback = IsFlashback(name);
    if (flashback) {
        reinterpret_cast<StopFn>(Base() + kStop)(movie);
    }
    Log("movie: %s: %s", name, flashback ? "a flashback: stopped at once the game's own way, the game goes on"
                                         : "plays");
}

}  // namespace

void Start(const std::wstring& dir, bool safeMode) {
    switches::Stream file(dir, L"skip_splash.txt");
    const bool there = static_cast<bool>(file);
    const std::string text = there ? std::string(std::istreambuf_iterator<char>(file),
                                                 std::istreambuf_iterator<char>())
                                   : std::string();
    int bad = 0;
    const Settings settings = Parse(text, &bad);
    const bool on = settings.on && !safeMode;

    if (safeMode || settings.flashbacks) {
        Log("movie: the short flashbacks play (%s)", safeMode ? "safe mode" : "skip_splash.txt `flashbacks`");
    } else if (!Same(kPlay, kPlayCode, sizeof(kPlayCode)) || !Same(kStop, kStopCode, sizeof(kStopCode))) {
        Log("movie: the short flashbacks play: the game's movie code +0x%X, +0x%X is not as expected",
            static_cast<unsigned>(kPlay), static_cast<unsigned>(kStop));
    } else {
        g_playHook = safetyhook::create_inline(reinterpret_cast<void*>(Base() + kPlay), reinterpret_cast<void*>(&OnPlay));
        Log("movie: the short flashbacks (the first kill from above, the first poison) are skipped: %s",
            g_playHook ? "ready" : "the hook FAILED, they play");
    }

    const bool setState = Same(kSetState, kSetStateCode, sizeof(kSetStateCode));
    const bool table = Same(kEntryTable, kEntryTableCode, sizeof(kEntryTableCode));
    const bool movie = Same(kMovieEntry, kMovieEntryCode, sizeof(kMovieEntryCode));
    const bool begin = Same(kBeginSoundAt, kBeginSoundBytes, sizeof(kBeginSoundBytes));
    const bool names = NamesThere();
    const bool update = Same(kUpdate, kUpdateCode, sizeof(kUpdateCode));
    if (!setState || !table || !movie || !begin || !names) {
        Log("splash: NOT available: the boot's SetState +0x%X %s, its entries +0x%X %s, the "
            "movie's entry +0x%X %s, BeginSound +0x%X %s, the states' names %s (another game "
            "build?); the boot plays the splash as the game has it",
            static_cast<unsigned>(kSetState), setState ? "match" : "DIFFER",
            static_cast<unsigned>(kEntryTable), table ? "match" : "DIFFERS",
            static_cast<unsigned>(kMovieEntry), movie ? "matches" : "DIFFERS",
            static_cast<unsigned>(kBeginSoundAt), begin ? "matches" : "DIFFERS",
            names ? "match" : "DIFFER");
        return;
    }
    if (update) {
        g_updateHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kUpdate), TSV_PERF_MID(OnUpdate, "SplashSkipGame: OnUpdate"));
    }
    g_on.store(on, std::memory_order_relaxed);
    if (on) {
        g_setStateHook =
            safetyhook::create_mid(reinterpret_cast<void*>(Base() + kSetState), TSV_PERF_MID(OnSetState, "SplashSkipGame: OnSetState"));
    }
    const char* why = on ? (g_setStateHook ? "ON" : "ON but the hook FAILED: the splash plays")
                         : safeMode ? "off in safe mode: the splash plays"
                                    : "off (skip_splash.txt says off): the splash plays";
    Log("splash: straight to the title: %s%s (%d lines not understood); the boot's states "
        "logged: %s",
        why, there ? (text.empty() ? " (skip_splash.txt, empty: the default)" : " (skip_splash.txt)")
                   : " (no skip_splash.txt: the default)",
        bad, g_updateHook ? "yes" : (update ? "no (the hook failed)" : "no (its bytes differ)"));
}

}  // namespace tsv::splashskip
