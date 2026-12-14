#include "game/GameSound.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "common/Log.h"
#include "game/GameSoundLogic.h"
#include "game/MushinGame.h"
#include "game/VoicePitchLogic.h"
#include "safetyhook.hpp"

namespace tsv::gamesound {
namespace {

// --- What the game has (docs/GAME-SOUND.md) ---------------------------------------------------
//
// Wwise is linked into the exe and exports its API. The game reaches it through an audio
// interface (+0xAC8C70...); its own audio manager is the object at +0x20B6AD0, and the qword
// at +0x20B6810 is non-zero once the sound engine is up (every game sender checks it first).

constexpr uintptr_t kAudioReady = 0x20B6810;   // non-zero: Wwise is up
constexpr uintptr_t kAudioManager = 0x20B6AD0; // the game's audio manager
constexpr uintptr_t kTimeScale = 0x149EE00;    // the game's time scale (SlowMotion.h)

// The game's state stack (an array of {group, state, priority, handle} at manager +0x4320,
// its count at +0x4328, sorted by group): PushState adds an entry and sets the group's state
// through AK::SoundEngine::SetState; PopState removes it by its handle and sets the group back
// (another entry's state, or None).
constexpr uintptr_t kPushState = 0x5B8DB0;  // uint32 (mgr, group, state, priority) -> handle
constexpr uintptr_t kPopState = 0x5B1B10;   // bool (mgr, handle)
// The game's own "post an event on the global object (4)": void (unused, event).
constexpr uintptr_t kPostGlobal = 0x5B6040;

// Wwise's exports (AK::SoundEngine).
constexpr uintptr_t kPostEventId = 0xF20830;
constexpr uintptr_t kPostEventName = 0xF20A70;
constexpr uintptr_t kPostEventNameW = 0xF20B40;
constexpr uintptr_t kSetRtpcValue = 0xF25C50;
constexpr uintptr_t kResetRtpcValue = 0xF23710;
constexpr uintptr_t kSetState = 0xF26140;
constexpr uintptr_t kSetSwitch = 0xF262C0;
constexpr uintptr_t kExecuteActionOnEvent = 0xF1E1A0;

// Return addresses that are the game's thin wrappers around the exports (the probe then also
// looks one call further up). PostEvent's wrapper (+0xAC8CB0) keeps 0x48 bytes: its caller's
// return sits at [rsp + 0x50] at PostEvent's entry. SetRTPCValue's (+0xAC8DC0) keeps 0x38:
// [rsp + 0x40]. The global sender +0x5B6040 keeps 0x48 more: [rsp + 0xA0].
constexpr uintptr_t kPostEventWrapperRet = 0xAC8CF8;
constexpr uintptr_t kPostGlobalRet = 0x5B6076;
constexpr uintptr_t kRtpcWrapperRet = 0xAC8DE1;

constexpr uint64_t kInvalidObject = ~0ull;   // AK_INVALID_GAME_OBJECT: global
constexpr int kCurveLinear = 4;              // AkCurveInterpolation_Linear

struct Code {
    const char* name;
    uintptr_t rva;
    uint8_t bytes[16];
};

// The first 16 bytes of each function on build v1053.9.1110.1020.
constexpr Code kPushStateCode{"PushState", kPushState,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x44, 0x8B, 0x15, 0x3F, 0xDA, 0xAF}};
constexpr Code kPopStateCode{"PopState", kPopState,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x83, 0xFA, 0xFF}};
constexpr Code kPostGlobalCode{"PostGlobalEvent", kPostGlobal,
    {0x48, 0x83, 0xEC, 0x48, 0x48, 0x83, 0x3D, 0xC4, 0x07, 0xB0, 0x01, 0x00, 0x74, 0x28, 0x33, 0xC0}};
constexpr Code kPostEventIdCode{"AK::PostEvent(id)", kPostEventId,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x4C}};
constexpr Code kPostEventNameCode{"AK::PostEvent(name)", kPostEventName,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x41}};
constexpr Code kPostEventNameWCode{"AK::PostEvent(wide name)", kPostEventNameW,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x41}};
constexpr Code kSetRtpcCode{"AK::SetRTPCValue", kSetRtpcValue,
    {0x48, 0x83, 0xEC, 0x48, 0x0F, 0xB6, 0x44, 0x24, 0x78, 0x88, 0x44, 0x24, 0x30, 0x8B, 0x44, 0x24}};
constexpr Code kResetRtpcCode{"AK::ResetRTPCValue", kResetRtpcValue,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48}};
constexpr Code kSetStateCode{"AK::SetState", kSetState,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xFA, 0x8B, 0xD9, 0xE8, 0xED}};
constexpr Code kSetSwitchCode{"AK::SetSwitch", kSetSwitch,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49}};
constexpr Code kActionCode{"AK::ExecuteActionOnEvent", kExecuteActionOnEvent,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57}};

using PushStateFn = uint32_t(__fastcall*)(void* mgr, uint32_t group, uint32_t state,
                                          uint32_t priority);
using PopStateFn = bool(__fastcall*)(void* mgr, uint32_t handle);
using PostGlobalFn = void(__fastcall*)(void* unused, uint32_t event);
using PostEventFn = uint32_t(__fastcall*)(uint32_t event, uint64_t object, uint32_t flags,
                                          void* callback, void* cookie, uint32_t externals,
                                          void* externalInfo, uint32_t playingId);
using SetRtpcFn = int(__fastcall*)(uint32_t id, float value, uint64_t object, int32_t ms,
                                   int curve, bool bypass);
using ResetRtpcFn = int(__fastcall*)(uint32_t id, uint64_t object, int32_t ms, int curve,
                                     bool bypass);

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Same(const Code& code) {
    return std::memcmp(reinterpret_cast<const void*>(Base() + code.rva), code.bytes,
                       sizeof(code.bytes)) == 0;
}

// Checks every function in `codes`; logs the first that differs. `who` for the log.
bool CheckAll(const Code* const* codes, size_t n, const char* who) {
    for (size_t i = 0; i < n; ++i) {
        if (!Same(*codes[i])) {
            Log("%s: NOT available: the code at +0x%X is not %s (another game build?); "
                "silent",
                who, static_cast<unsigned>(codes[i]->rva), codes[i]->name);
            return false;
        }
    }
    return true;
}

bool SafeRead(const void* from, void* to, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A name the game passes (narrow or wide), read one character at a time up to its end or
// `n - 1` characters, so a short string at the end of a page is read whole. False on a fault.
template <typename Char>
bool SafeReadName(const Char* from, Char* to, size_t n) {
    __try {
        size_t i = 0;
        for (; i + 1 < n && from[i]; ++i) to[i] = from[i];
        to[i] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool AudioReady() {
    uint64_t ready = 0;
    return SafeRead(reinterpret_cast<const void*>(Base() + kAudioReady), &ready, sizeof(ready)) &&
           ready != 0;
}

float TimeScale() {
    float scale = 1.0f;
    if (!SafeRead(reinterpret_cast<const void*>(Base() + kTimeScale), &scale, sizeof(scale))) {
        return NAN;
    }
    return scale;
}

std::wstring g_dir;
std::atomic<bool> g_started{false};
// The voice probe (sound_probe.txt with "voices"): a focus start asks for a report of the
// voices' pitch (GetTickCount64 of the ask; 0 none). Read by TickVoices.
std::atomic<uint64_t> g_voiceMarkAsk{0};

// --- The focus --------------------------------------------------------------------------------

// -1 not checked yet, 0 not this game's code, 1 ready.
std::atomic<int> g_focusCode{-1};

std::mutex g_focusMutex;  // g_focus and g_settings
Focus g_focus;
Settings g_settings;
uint64_t g_settingsChecked = 0;
FILETIME g_settingsTime{};
bool g_settingsFile = false;

// What the game thread applied at the start, undone at the end (the game thread's own).
struct Applied {
    Settings settings;
    uint32_t handles[kMaxStates]{};
    int handleCount = 0;
};
Applied g_applied;
std::atomic<bool> g_active{false};

thread_local bool t_ours = false;  // the probe tags our own calls

bool FocusCode() {
    int state = g_focusCode.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    // Not PostEvent(id): sound_block.txt hooks it, so its first bytes are the hook's (bout 163:
    // the focus went silent). A call to it reaches the game through the hook all the same.
    static const Code* const kCodes[] = {&kPushStateCode, &kPopStateCode, &kPostGlobalCode,
                                         &kSetRtpcCode, &kResetRtpcCode};
    const bool ok = CheckAll(kCodes, std::size(kCodes), "gamesound");
    g_focusCode.store(ok ? 1 : 0, std::memory_order_relaxed);
    if (ok) {
        Log("gamesound: the game's audio found (state stack +0x%X/+0x%X, Wwise exports)",
            static_cast<unsigned>(kPushState), static_cast<unsigned>(kPopState));
    }
    return ok;
}

std::string ReadFileText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void LogSettings(const Settings& s, bool file) {
    Log("gamesound: mushin_sound.txt %s: %s, start event %u (0x%08X), end event %u (0x%08X), "
        "object %llu, %d state(s), %d rtpc(s), max %u ms, %d line(s) not understood",
        file ? "read" : "absent (defaults)", s.enabled ? "on" : "OFF", s.startEvent,
        s.startEvent, s.endEvent, s.endEvent, static_cast<unsigned long long>(s.object),
        s.stateCount, s.rtpcCount, s.maxMs, s.errors);
    for (int i = 0; i < s.stateCount; ++i) {
        Log("gamesound:   state group 0x%08X = 0x%08X, priority %u", s.states[i].group,
            s.states[i].state, s.states[i].priority);
    }
    for (int i = 0; i < s.rtpcCount; ++i) {
        Log("gamesound:   rtpc 0x%08X = %.3f (global)", s.rtpcs[i].id, s.rtpcs[i].value);
    }
}

// Reads mushin_sound.txt when it changed (at most twice a second). Under g_focusMutex.
void RefreshSettings(uint64_t now, bool force) {
    if (!force && now - g_settingsChecked < 500) return;
    g_settingsChecked = now;
    const std::wstring path = g_dir + L"mushin_sound.txt";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool exists = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    if (!force && exists == g_settingsFile &&
        (!exists || CompareFileTime(&data.ftLastWriteTime, &g_settingsTime) == 0)) {
        return;
    }
    g_settingsFile = exists;
    g_settingsTime = exists ? data.ftLastWriteTime : FILETIME{};
    g_settings = exists ? ParseSettings(ReadFileText(path)) : Settings{};
    LogSettings(g_settings, exists);
}

void PostEvent(uint32_t event, uint64_t object) {
    if (!event) return;
    if (object == kGlobalObject) {
        reinterpret_cast<PostGlobalFn>(Base() + kPostGlobal)(nullptr, event);
        return;
    }
    const uint32_t playing = reinterpret_cast<PostEventFn>(Base() + kPostEventId)(
        event, object, 0, nullptr, nullptr, 0, nullptr, 0);
    if (!playing) {
        Log("gamesound: event 0x%08X on object %llu did not play (unknown event or object?)",
            event, static_cast<unsigned long long>(object));
    }
}

void DoStart(const Settings& s, uint64_t now) {
    g_applied = Applied{};
    g_applied.settings = s;
    void* mgr = reinterpret_cast<void*>(Base() + kAudioManager);
    const auto push = reinterpret_cast<PushStateFn>(Base() + kPushState);
    for (int i = 0; i < s.stateCount; ++i) {
        g_applied.handles[g_applied.handleCount++] =
            push(mgr, s.states[i].group, s.states[i].state, s.states[i].priority);
    }
    const auto set = reinterpret_cast<SetRtpcFn>(Base() + kSetRtpcValue);
    for (int i = 0; i < s.rtpcCount; ++i) {
        set(s.rtpcs[i].id, s.rtpcs[i].value, kInvalidObject, 0, kCurveLinear, false);
    }
    PostEvent(s.startEvent, s.object);
    g_voiceMarkAsk.store(now, std::memory_order_relaxed);
    Log("gamesound: focus start: %d state(s) pushed, %d rtpc(s) set, start event 0x%08X "
        "(%llu ms after the ask)",
        g_applied.handleCount, s.rtpcCount, s.startEvent,
        static_cast<unsigned long long>(now - g_focus.askedMs()));
}

void DoEnd(bool timedOut) {
    const Settings& s = g_applied.settings;
    PostEvent(s.endEvent, s.object);
    const auto reset = reinterpret_cast<ResetRtpcFn>(Base() + kResetRtpcValue);
    for (int i = 0; i < s.rtpcCount; ++i) {
        reset(s.rtpcs[i].id, kInvalidObject, 0, kCurveLinear, false);
    }
    void* mgr = reinterpret_cast<void*>(Base() + kAudioManager);
    const auto pop = reinterpret_cast<PopStateFn>(Base() + kPopState);
    int popped = 0;
    for (int i = g_applied.handleCount - 1; i >= 0; --i) {
        popped += pop(mgr, g_applied.handles[i]) ? 1 : 0;
    }
    Log("gamesound: focus end%s: end event 0x%08X, %d rtpc(s) reset, %d of %d state(s) popped",
        timedOut               ? " (timed out: no end was asked)"
        : g_focus.ownerGone()  ? " (Mushin had stopped without asking: popped)"
                               : "",
        s.endEvent, s.rtpcCount, popped,
        g_applied.handleCount);
    g_applied = Applied{};
}

void TickFocus(uint64_t now) {
    std::lock_guard lock(g_focusMutex);
    RefreshSettings(now, false);
    // Only while Mushin runs (GameSoundLogic.h Focus::Next): never pushed outside it.
    const Step step = g_focus.Next(now, g_settings.maxMs, mushin::Active());
    if (step == Step::None) return;
    if (step == Step::Start) {
        if (!g_settings.enabled || !FocusCode() || !AudioReady()) {
            // Not started: undo the step so the end does nothing either.
            g_focus.AskEnd();
            g_focus.Next(now, g_settings.maxMs);
            Log("gamesound: focus start asked: silent (%s)",
                !g_settings.enabled ? "mushin_sound.txt says off"
                : g_focusCode.load() != 1 ? "not this game's code"
                                          : "the sound engine is not up");
            return;
        }
        t_ours = true;
        DoStart(g_settings, now);
        t_ours = false;
        g_active.store(true, std::memory_order_relaxed);
    } else {
        t_ours = true;
        if (AudioReady()) {
            DoEnd(g_focus.timedOut());
        } else {
            Log("gamesound: focus end: the sound engine is down; nothing to undo");
            g_applied = Applied{};
        }
        t_ours = false;
        g_active.store(false, std::memory_order_relaxed);
    }
}

// --- The block list (sound_block.txt) ---------------------------------------------------------
//
// The game's events the mod mutes (GameSoundLogic.h ParseBlockList): the PostEvent hooks drop
// a listed event at the export's entry (it returns 0, "not played"). The hooks are in when the
// file is there at start (or the defaults list something); the file is then read again live.

// The list the hooks read, from any of the game's threads. A new list is published whole; the
// old ones are kept (a reload is rare and small), so a hook never reads a freed list.
std::atomic<const BlockList*> g_block{nullptr};
std::vector<std::unique_ptr<BlockList>> g_blockLists;  // every list made (the game thread's)
bool g_blockHooks = false;                              // the hooks read g_block
uint64_t g_blockChecked = 0;
FILETIME g_blockTime{};
bool g_blockFile = false;

std::mutex g_blockMutex;                       // the counts below
std::map<uint32_t, uint32_t> g_blockedCounts;  // dropped in the last 10 s, by event
std::map<uint32_t, uint64_t> g_blockedTotal;   // since start, by event
uint64_t g_blockPeriodStart = 0;

void PublishBlock(BlockList list) {
    g_blockLists.push_back(std::make_unique<BlockList>(std::move(list)));
    g_block.store(g_blockLists.back().get(), std::memory_order_release);
}

void LogBlock(const BlockList& b, bool file) {
    std::string ids;
    char buf[16];
    for (size_t i = 0; i < b.ids.size() && i < 16; ++i) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X", i ? ", " : "", b.ids[i]);
        ids += buf;
    }
    if (b.ids.size() > 16) ids += ", ...";
    Log("soundblock: sound_block.txt %s: %s, %zu event(s) muted (%s)%s, %d word(s) not "
        "understood",
        file ? "read" : "absent (the mod's defaults)", b.enabled ? "on" : "OFF", b.ids.size(),
        ids.empty() ? "none" : ids.c_str(), b.defaults ? "" : ", no defaults", b.errors);
}

// Reads sound_block.txt when it changed (at most twice a second). The game thread.
void RefreshBlock(uint64_t now, bool force) {
    if (!force && now - g_blockChecked < 500) return;
    g_blockChecked = now;
    const std::wstring path = g_dir + L"sound_block.txt";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool exists = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    if (!force && exists == g_blockFile &&
        (!exists || CompareFileTime(&data.ftLastWriteTime, &g_blockTime) == 0)) {
        return;
    }
    g_blockFile = exists;
    g_blockTime = exists ? data.ftLastWriteTime : FILETIME{};
    BlockList list = exists ? ParseBlockList(ReadFileText(path)) : DefaultBlockList();
    LogBlock(list, exists);
    PublishBlock(std::move(list));
}

// The hooks: whether the game's post of `event` is dropped. Any thread; counts it.
std::atomic<uint64_t> g_quietUntil{0};  // QuietFor: every event dropped until then (the menu skip)
std::atomic<uint32_t> g_quietDropped{0};

bool DropEvent(uint32_t event, const char* how, uint32_t caller) {
    if (GetTickCount64() < g_quietUntil.load(std::memory_order_relaxed)) {
        g_quietDropped.fetch_add(1, std::memory_order_relaxed);
        return true;  // the mod's own menu presses make no sound (the owner, bout 197)
    }
    const BlockList* list = g_block.load(std::memory_order_acquire);
    if (!list || !Blocked(*list, event)) return false;
    bool first = false;
    {
        std::lock_guard lock(g_blockMutex);
        ++g_blockedCounts[event];
        first = g_blockedTotal[event]++ == 0;
    }
    if (first) {
        Log("soundblock: muted event 0x%08X (%s, caller +0x%X): the first time this session",
            event, how, caller);
    }
    return true;
}

void TickBlock(uint64_t now) {
    if (!g_blockHooks) return;
    RefreshBlock(now, false);
    std::lock_guard lock(g_blockMutex);
    if (!g_blockPeriodStart) g_blockPeriodStart = now;
    if (now - g_blockPeriodStart < 10000) return;
    g_blockPeriodStart = now;
    if (g_blockedCounts.empty()) return;
    std::string list;
    char buf[40];
    for (const auto& [event, count] : g_blockedCounts) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X x%u", list.empty() ? "" : ", ", event, count);
        list += buf;
    }
    Log("soundblock: last 10 s muted %s", list.c_str());
    g_blockedCounts.clear();
}

// --- The probe (sound_probe.txt) --------------------------------------------------------------

std::atomic<bool> g_probeOn{false};
bool g_probeAll = false;  // "all" in the file: every call logged as it comes
std::mutex g_probeMutex;
CallLog g_calls;
DropDetector g_drop;
PendingDrops g_pending;
PendingDrops g_marks;  // MarkGlint's (a glint at Jin): reported as the drops are
FirstSeen g_firstSeen;                        // the "first time" lines
std::map<uint32_t, uint32_t> g_eventCounts;  // the last 10 s
uint32_t g_rtpcCount = 0, g_stateCount = 0, g_switchCount = 0, g_actionCount = 0;
uint64_t g_periodStart = 0;

SafetyHookMid g_hookEvent, g_hookEventName, g_hookEventNameW, g_hookRtpc, g_hookState,
    g_hookSwitch, g_hookAction, g_hookPush, g_hookPop;

// --- The voice probe (sound_probe.txt with the word "voices") ---------------------------------
//
// docs/VOICE-SLOWDOWN-RESEARCH.md. Read-only: a mid hook in Wwise's pitch node (+0xFC5C30,
// CAkVPLPitchNode's buffer step) right after it has asked for the voice's pitch in cents (xmm0)
// and before it hands it to the resampler (+0xFB7630). rdi is the node, [node + 0xE8] the
// voice's playing instance (PBI). The hook only notes (node, PBI, cents) in a lock-free table
// on Wwise's audio thread; the game thread reads the PBIs (under SEH), learns where the playing
// ID and the game object sit, and reports which voices the game's slow motion lowered and which
// it did not (the enemies' shouts, by the owner's ear).

constexpr uintptr_t kPitchNodeStep = 0xFC5C30;     // the function (byte-checked)
constexpr uintptr_t kPitchNodeHook = 0xFC5C79;     // lea rcx,[rdi+0x10]; movzx r8d,bl; movaps xmm1,xmm0
constexpr uintptr_t kPitchNodePbi = 0xE8;          // node + 0xE8: the CAkPBI
constexpr uintptr_t kPlayingIdCounter = 0x353EFE8; // AK::SoundEngine::g_PlayingID (exported)
constexpr size_t kPbiBytes = 0x400;                // how much of a PBI the scan reads
constexpr size_t kPbiPointerBytes = 0x200;         // its pointers followed one level, 0x40 each

constexpr Code kPitchNodeStepCode{"CAkVPLPitchNode step", kPitchNodeStep,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x0F}};
constexpr Code kPitchNodeHookCode{"CAkVPLPitchNode pitch", kPitchNodeHook,
    {0x48, 0x8D, 0x4F, 0x10, 0x44, 0x0F, 0xB6, 0xC3, 0x0F, 0x28, 0xC8, 0xE8, 0xA7, 0x19, 0xFF, 0xFF}};

std::atomic<bool> g_voicesOn{false};
VoiceTable<1024> g_voices;
SafetyHookMid g_hookVoice;

struct Play {
    uint32_t event = 0;
    uint64_t object = 0;
    uint64_t ms = 0;
};
std::map<uint32_t, Play> g_plays;  // playing ID -> its event (the last 60 s); g_probeMutex
std::map<uint32_t, int> g_pidOffsetHits;     // PBI offset -> voices whose playing ID sat there
std::map<uint32_t, int> g_objOffsetHits;     // PBI offset (or ptr offset << 16 | inner) -> hits
int g_voicesInspected = 0;
int g_voiceLines = 0;           // per-voice lines this session (the first 30)
uint64_t g_voiceBurstUntil = 0; // per-voice lines also for 3 s after a drop or a focus start
int g_voiceBurstLines = 0;
uint64_t g_lastInspectMs = 0;
uint64_t g_voiceTickMs = 0;
uint64_t g_voicePeriodMs = 0;
std::vector<VoiceView> g_voicesBefore;  // the last snapshot at normal speed
std::vector<std::pair<uint64_t, std::string>> g_voiceReports;  // (due ms, what)

void OnVoicePitch(SafetyHookContext& ctx) {
    const uintptr_t node = ctx.rdi;
    const uintptr_t pbi = *reinterpret_cast<const uintptr_t*>(node + kPitchNodePbi);
    g_voices.Touch(node, pbi, ctx.xmm0.f32[0], GetTickCount64());
}

uint32_t Rva(uintptr_t address) {
    const uintptr_t base = Base();
    return address >= base && address - base < 0x10000000u
               ? static_cast<uint32_t>(address - base)
               : 0;
}

uint32_t StackRva(uintptr_t rsp, size_t offset) {
    uintptr_t value = 0;
    if (!SafeRead(reinterpret_cast<const void*>(rsp + offset), &value, sizeof(value))) return 0;
    return Rva(value);
}

void LogCall(const Call& c, const char* mark, uint64_t dropMs) {
    const long long rel = static_cast<long long>(c.ms) - static_cast<long long>(dropMs);
    const char* ours = c.up == 0xFFFFFFFFu ? " (the mod's own)" : "";
    const uint32_t up = c.up == 0xFFFFFFFFu ? 0 : c.up;
    switch (c.kind) {
        case CallKind::Event:
        case CallKind::EventName:
            Log("soundprobe:%s %+5lld ms %s 0x%08X (%u) object %llu ret +0x%X up +0x%X%s", mark,
                rel, KindName(c.kind), c.id, c.id, static_cast<unsigned long long>(c.object),
                c.ret, up, ours);
            break;
        case CallKind::Rtpc:
            Log("soundprobe:%s %+5lld ms rtpc 0x%08X = %.3f object %llu ret +0x%X up +0x%X%s",
                mark, rel, c.id, c.number, static_cast<unsigned long long>(c.object), c.ret, up,
                ours);
            break;
        case CallKind::State:
            Log("soundprobe:%s %+5lld ms state group 0x%08X = 0x%08X ret +0x%X%s", mark, rel,
                c.id, c.value, c.ret, ours);
            break;
        case CallKind::Switch:
            Log("soundprobe:%s %+5lld ms switch group 0x%08X = 0x%08X object %llu ret +0x%X",
                mark, rel, c.id, c.value, static_cast<unsigned long long>(c.object), c.ret);
            break;
        case CallKind::Action:
            Log("soundprobe:%s %+5lld ms action %u on event 0x%08X object %llu ret +0x%X", mark,
                rel, c.value, c.id, static_cast<unsigned long long>(c.object), c.ret);
            break;
        case CallKind::Push:
            Log("soundprobe:%s %+5lld ms push-state group 0x%08X = 0x%08X priority %u ret +0x%X%s",
                mark, rel, c.id, c.value, c.extra, c.ret, ours);
            break;
        case CallKind::Pop:
            Log("soundprobe:%s %+5lld ms pop-state handle %u ret +0x%X%s", mark, rel, c.id, c.ret,
                ours);
            break;
    }
}

void Record(Call c) {
    c.ms = GetTickCount64();
    if (t_ours) c.up = 0xFFFFFFFFu;
    std::lock_guard lock(g_probeMutex);
    g_calls.Add(c);
    bool first = false;
    switch (c.kind) {
        case CallKind::Event:
        case CallKind::EventName:
            ++g_eventCounts[c.id];
            first = g_firstSeen.Add(c.id);
            if (c.kind == CallKind::Event && c.extra) g_plays[c.extra] = Play{c.id, c.object, c.ms};
            break;
        case CallKind::Rtpc: ++g_rtpcCount; break;
        case CallKind::State: ++g_stateCount; break;
        case CallKind::Switch: ++g_switchCount; break;
        case CallKind::Action: ++g_actionCount; break;
        default: break;
    }
    // Rare and telling: logged as they come. Everything with "all".
    if (g_probeAll || c.kind == CallKind::State || c.kind == CallKind::Push ||
        c.kind == CallKind::Pop) {
        LogCall(c, "", c.ms);
    } else if (first) {
        // Each event the first time the session posts it: a rare cue (the red attack's
        // warning) stands out among the ambient sounds (docs/GAME-SOUND.md, the probe bout).
        LogCall(c, " first time:", c.ms);
    }
}

// PostEvent by ID: the probe's record (with sound_probe.txt) and the block list (with
// sound_block.txt). A listed event returns 0 (AK_INVALID_PLAYING_ID: not played) at once.
void OnPostEvent(SafetyHookContext& ctx) {
    Call c;
    c.kind = CallKind::Event;
    c.id = static_cast<uint32_t>(ctx.rcx);
    c.object = ctx.rdx;
    c.ret = StackRva(ctx.rsp, 0);
    if (c.ret == kPostEventWrapperRet) {
        c.up = StackRva(ctx.rsp, 0x50);
        if (c.up == kPostGlobalRet) c.up = StackRva(ctx.rsp, 0xA0);
    }
    if (g_voicesOn.load(std::memory_order_relaxed)) {
        // The playing ID this post will get: Wwise takes g_PlayingID + 1 (lock xadd, +0xF209EA).
        // Racy with another thread's post; the scan's counts outvote a stray one.
        c.extra = *reinterpret_cast<const volatile uint32_t*>(Base() + kPlayingIdCounter) + 1;
    }
    if (g_probeOn.load(std::memory_order_relaxed)) Record(c);
    if (g_blockHooks && DropEvent(c.id, "by ID", c.up ? c.up : c.ret)) ReturnAtEntry(ctx, 0);
}

// The name overloads (nothing in the game is known to call them; covered all the same): the
// name's Wwise ID, as Wwise's own GetIDFromString makes it.
void OnPostEventName(SafetyHookContext& ctx) {
    char name[96]{};
    if (!SafeReadName(reinterpret_cast<const char*>(ctx.rcx), name, std::size(name))) return;
    Call c;
    c.kind = CallKind::EventName;
    c.id = WwiseId(name);
    c.object = ctx.rdx;
    c.ret = StackRva(ctx.rsp, 0);
    if (g_probeOn.load(std::memory_order_relaxed)) {
        Record(c);
        Log("soundprobe: event by name \"%s\" = 0x%08X object %llu ret +0x%X", name, c.id,
            static_cast<unsigned long long>(c.object), c.ret);
    }
    if (g_blockHooks && DropEvent(c.id, "by name", c.ret)) ReturnAtEntry(ctx, 0);
}

void OnPostEventNameW(SafetyHookContext& ctx) {
    wchar_t name[96]{};
    if (!SafeReadName(reinterpret_cast<const wchar_t*>(ctx.rcx), name, std::size(name))) return;
    Call c;
    c.kind = CallKind::EventName;
    c.id = WwiseIdWide(name);
    c.object = ctx.rdx;
    c.ret = StackRva(ctx.rsp, 0);
    if (g_probeOn.load(std::memory_order_relaxed)) {
        Record(c);
        Log("soundprobe: event by wide name \"%ls\" = 0x%08X object %llu ret +0x%X", name, c.id,
            static_cast<unsigned long long>(c.object), c.ret);
    }
    if (g_blockHooks && DropEvent(c.id, "by wide name", c.ret)) ReturnAtEntry(ctx, 0);
}

void OnSetRtpc(SafetyHookContext& ctx) {
    Call c;
    c.kind = CallKind::Rtpc;
    c.id = static_cast<uint32_t>(ctx.rcx);
    c.number = ctx.xmm1.f32[0];
    c.object = ctx.r8;
    c.ret = StackRva(ctx.rsp, 0);
    if (c.ret == kRtpcWrapperRet) c.up = StackRva(ctx.rsp, 0x40);
    Record(c);
}

void OnSetState(SafetyHookContext& ctx) {
    Call c;
    c.kind = CallKind::State;
    c.id = static_cast<uint32_t>(ctx.rcx);
    c.value = static_cast<uint32_t>(ctx.rdx);
    c.ret = StackRva(ctx.rsp, 0);
    Record(c);
}

// ForceSwitch's group and value (0: none), and what the game last asked for it.
std::atomic<uint32_t> g_forceGroup{0};
std::atomic<uint32_t> g_forceState{0};
std::atomic<uint64_t> g_forceObject{0};
std::atomic<uint32_t> g_forceGameState{0};
std::atomic<bool> g_forceSeen{false};
std::atomic<uint32_t> g_forceReplaced{0};
std::mutex g_switchHookMutex;  // the SetSwitch hook's making (the probe's or ForceSwitch's)

void OnSetSwitch(SafetyHookContext& ctx) {
    const uint32_t group = static_cast<uint32_t>(ctx.rcx);
    const uint32_t forced = g_forceGroup.load(std::memory_order_relaxed);
    if (forced != 0 && group == forced && !t_ours) {
        g_forceObject.store(ctx.r8, std::memory_order_relaxed);
        g_forceGameState.store(static_cast<uint32_t>(ctx.rdx), std::memory_order_relaxed);
        g_forceSeen.store(true, std::memory_order_release);
        const uint32_t state = g_forceState.load(std::memory_order_relaxed);
        if (state != 0 && static_cast<uint32_t>(ctx.rdx) != state) {
            ctx.rdx = (ctx.rdx & ~0xFFFFFFFFull) | state;
            g_forceReplaced.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (!g_probeOn.load(std::memory_order_relaxed)) return;
    Call c;
    c.kind = CallKind::Switch;
    c.id = static_cast<uint32_t>(ctx.rcx);
    c.value = static_cast<uint32_t>(ctx.rdx);
    c.object = ctx.r8;
    c.ret = StackRva(ctx.rsp, 0);
    Record(c);
}

void OnAction(SafetyHookContext& ctx) {
    Call c;
    c.kind = CallKind::Action;
    c.id = static_cast<uint32_t>(ctx.rcx);
    c.value = static_cast<uint32_t>(ctx.rdx);
    c.object = ctx.r8;
    c.ret = StackRva(ctx.rsp, 0);
    Record(c);
}

void OnPush(SafetyHookContext& ctx) {
    Call c;
    c.kind = CallKind::Push;
    c.id = static_cast<uint32_t>(ctx.rdx);
    c.value = static_cast<uint32_t>(ctx.r8);
    c.extra = static_cast<uint32_t>(ctx.r9);
    c.ret = StackRva(ctx.rsp, 0);
    Record(c);
}

void OnPop(SafetyHookContext& ctx) {
    if (static_cast<uint32_t>(ctx.rdx) == 0xFFFFFFFFu) return;  // nothing to pop: not logged
    Call c;
    c.kind = CallKind::Pop;
    c.id = static_cast<uint32_t>(ctx.rdx);
    c.ret = StackRva(ctx.rsp, 0);
    Record(c);
}

std::string IdList(const std::vector<uint32_t>& ids) {
    std::string out;
    char buf[32];
    for (size_t i = 0; i < ids.size(); ++i) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X", i ? ", " : "", ids[i]);
        out += buf;
    }
    return out.empty() ? "none" : out;
}

// --- The voice probe: the game thread's side (under g_probeMutex) -----------------------------

// The offset most voices agree on (-1 when fewer than 3 do). `hits` -> its count.
long long BestOffset(const std::map<uint32_t, int>& table, int* hits) {
    long long best = -1;
    int most = 0;
    for (const auto& [off, n] : table) {
        if (n > most) {
            most = n;
            best = off;
        }
    }
    if (hits) *hits = most;
    return most >= 3 ? best : -1;
}

std::string OffsetName(long long key) {
    if (key < 0) return "not found yet";
    char buf[48];
    if (key & 0x80000000ll) {
        std::snprintf(buf, sizeof(buf), "[pbi+0x%X]+0x%X",
                      static_cast<unsigned>((key >> 8) & 0xFFFF), static_cast<unsigned>(key & 0xFF));
    } else {
        std::snprintf(buf, sizeof(buf), "pbi+0x%X", static_cast<unsigned>(key));
    }
    return buf;
}

// The voice's event and object, through the learned playing-ID offset ("" when not known).
std::string VoiceLabel(const VoiceView& v) {
    const long long off = BestOffset(g_pidOffsetHits, nullptr);
    if (off < 0 || !v.pbi) return "";
    uint32_t pid = 0;
    if (!SafeRead(reinterpret_cast<const void*>(v.pbi + static_cast<uintptr_t>(off)), &pid,
                  sizeof(pid))) {
        return "";
    }
    auto it = g_plays.find(pid);
    char buf[128];
    if (it == g_plays.end()) {
        std::snprintf(buf, sizeof(buf), "playing ID %u (its event not seen)", pid);
    } else {
        std::snprintf(buf, sizeof(buf), "playing ID %u: event 0x%08X object %llu", pid,
                      it->second.event, static_cast<unsigned long long>(it->second.object));
    }
    return buf;
}

// Reads the voice's PBI and counts where a recent playing ID, and its game object, sit in it.
void InspectVoice(const VoiceView& v, bool logIt) {
    uint8_t buf[kPbiBytes];
    if (!v.pbi || !SafeRead(reinterpret_cast<const void*>(v.pbi), buf, sizeof(buf))) return;
    ++g_voicesInspected;
    const auto recent = [&](const Play& p) {
        return p.ms <= v.firstMs + 200 && p.ms + 20000 >= v.firstMs;
    };
    std::string pidText, objText;
    char line[160];
    std::vector<uint64_t> objects;
    for (size_t off = 0; off + 4 <= sizeof(buf); off += 4) {
        uint32_t d = 0;
        std::memcpy(&d, buf + off, 4);
        if (d < 16) continue;
        auto it = g_plays.find(d);
        if (it == g_plays.end() || !recent(it->second)) continue;
        ++g_pidOffsetHits[static_cast<uint32_t>(off)];
        objects.push_back(it->second.object);
        std::snprintf(line, sizeof(line), "%spbi+0x%X = play %u (event 0x%08X object %llu)",
                      pidText.empty() ? "" : ", ", static_cast<unsigned>(off), d, it->second.event,
                      static_cast<unsigned long long>(it->second.object));
        if (pidText.size() < 600) pidText += line;
    }
    if (objects.empty()) {  // no playing ID: any object posted on in the 20 s before
        for (const auto& [pid, p] : g_plays) {
            if (recent(p) && objects.size() < 256) objects.push_back(p.object);
        }
    }
    std::sort(objects.begin(), objects.end());
    objects.erase(std::unique(objects.begin(), objects.end()), objects.end());
    objects.erase(std::remove_if(objects.begin(), objects.end(),
                                 [](uint64_t o) { return o < 16 || o == kInvalidObject; }),
                  objects.end());
    const auto known = [&](uint64_t q) {
        return std::binary_search(objects.begin(), objects.end(), q);
    };
    for (size_t off = 0; off + 8 <= sizeof(buf) && !objects.empty(); off += 8) {
        uint64_t q = 0;
        std::memcpy(&q, buf + off, 8);
        if (known(q)) {
            ++g_objOffsetHits[static_cast<uint32_t>(off)];
            std::snprintf(line, sizeof(line), "%spbi+0x%X = object %llu", objText.empty() ? "" : ", ",
                          static_cast<unsigned>(off), static_cast<unsigned long long>(q));
            if (objText.size() < 600) objText += line;
        }
        if (off >= kPbiPointerBytes || !LooksLikePointer(q)) continue;
        uint8_t inner[0x40];
        if (!SafeRead(reinterpret_cast<const void*>(q), inner, sizeof(inner))) continue;
        for (size_t in = 0; in + 8 <= sizeof(inner); in += 8) {
            uint64_t o = 0;
            std::memcpy(&o, inner + in, 8);
            if (!known(o)) continue;
            ++g_objOffsetHits[0x80000000u | static_cast<uint32_t>(off << 8) |
                              static_cast<uint32_t>(in)];
            std::snprintf(line, sizeof(line), "%s[pbi+0x%X]+0x%X = object %llu",
                          objText.empty() ? "" : ", ", static_cast<unsigned>(off),
                          static_cast<unsigned>(in), static_cast<unsigned long long>(o));
            if (objText.size() < 600) objText += line;
        }
    }
    if (logIt) {
        Log("soundprobe: voice node +%llX pbi %llX: pitch %.0f cents; playing IDs: %s; objects: "
            "%s",
            static_cast<unsigned long long>(v.node), static_cast<unsigned long long>(v.pbi),
            v.cents, pidText.empty() ? "none" : pidText.c_str(),
            objText.empty() ? "none" : objText.c_str());
    }
}

// Which voices the slow motion lowered, and which it did not.
void VoiceReport(const char* what, const std::vector<VoiceView>& now) {
    const DropSplit split = SplitByDrop(g_voicesBefore, now);
    const PitchStats lowered = StatsOf(split.lowered);
    const PitchStats other = StatsOf(split.unchanged);
    Log("soundprobe: ===== VOICES at %s: %zu playing (%zu just before); %d lowered by the game "
        "(median %.0f cents = x%.3f speed; %.0f to %.0f); %d NOT lowered (pitch median %.0f); "
        "%d started since =====",
        what, now.size(), g_voicesBefore.size(), lowered.count, lowered.median,
        std::pow(2.0, lowered.median / 1200.0), lowered.min, lowered.max, other.count,
        other.median, split.startedDuring);
    int lines = 0;
    for (const VoiceView& v : now) {
        if (lines++ >= 48) break;
        const VoiceView* before = nullptr;
        for (const VoiceView& b : g_voicesBefore) {
            if (b.node == v.node && b.pbi == v.pbi) before = &b;
        }
        const float delta = before ? v.cents - before->cents : v.cents;
        const std::string label = VoiceLabel(v);
        char was[32];
        if (before) {
            std::snprintf(was, sizeof(was), "%.0f", before->cents);
        } else {
            std::snprintf(was, sizeof(was), "new");
        }
        Log("soundprobe:   voice pbi %llX: pitch %.0f cents (before: %s) -> %s; %s",
            static_cast<unsigned long long>(v.pbi), v.cents, was,
            delta <= kLoweredCents ? "LOWERED" : "not lowered",
            label.empty() ? "its event: not known yet" : label.c_str());
    }
}

void TickVoices(uint64_t now, float scale, bool dropped) {
    if (!g_voicesOn.load(std::memory_order_relaxed)) return;
    if (dropped) {
        g_voiceReports.emplace_back(now + kHalfWindowMs, "the SLOW-MO (+500 ms)");
        g_voiceBurstUntil = now + 3000;
        g_voiceBurstLines = 0;
    }
    if (g_voiceMarkAsk.exchange(0, std::memory_order_relaxed)) {
        g_voiceReports.emplace_back(now + kHalfWindowMs, "MUSHIN's start (+500 ms)");
        g_voiceBurstUntil = now + 3000;
        g_voiceBurstLines = 0;
    }
    if (now - g_voiceTickMs < 100) return;
    g_voiceTickMs = now;
    std::vector<VoiceView> snap = g_voices.Snapshot(now);
    const bool normal = std::isfinite(scale) && scale >= kDropBelow &&
                        !g_active.load(std::memory_order_relaxed);
    if (normal) g_voicesBefore = snap;

    // The voices new since the last pass, oldest first, up to 24 a pass.
    std::vector<VoiceView> fresh;
    for (const VoiceView& v : snap) {
        if (v.firstMs > g_lastInspectMs) fresh.push_back(v);
    }
    std::sort(fresh.begin(), fresh.end(),
              [](const VoiceView& a, const VoiceView& b) { return a.firstMs < b.firstMs; });
    if (fresh.size() > 24) fresh.resize(24);
    for (const VoiceView& v : fresh) {
        bool logIt = g_voiceLines < 30;
        if (!logIt && now < g_voiceBurstUntil && g_voiceBurstLines < 40) {
            logIt = true;
            ++g_voiceBurstLines;
        }
        if (logIt) ++g_voiceLines;
        InspectVoice(v, logIt);
        g_lastInspectMs = v.firstMs;
    }

    for (auto it = g_voiceReports.begin(); it != g_voiceReports.end();) {
        if (it->first <= now) {
            VoiceReport(it->second.c_str(), snap);
            it = g_voiceReports.erase(it);
        } else {
            ++it;
        }
    }

    while (!g_plays.empty() &&
           (g_plays.begin()->second.ms + 60000 < now || g_plays.size() > 16384)) {
        g_plays.erase(g_plays.begin());
    }

    if (!g_voicePeriodMs) g_voicePeriodMs = now;
    if (now - g_voicePeriodMs >= 10000) {
        g_voicePeriodMs = now;
        std::vector<float> cents;
        for (const VoiceView& v : snap) cents.push_back(v.cents);
        const PitchStats st = StatsOf(cents);
        int pidHits = 0, objHits = 0;
        const long long pidOff = BestOffset(g_pidOffsetHits, &pidHits);
        const long long objOff = BestOffset(g_objOffsetHits, &objHits);
        Log("soundprobe: voices: %d playing (pitch median %.0f, %.0f to %.0f cents); %d "
            "inspected; playing ID at %s (%d voices); game object at %s (%d voices); %u not "
            "tracked",
            st.count, st.median, st.min, st.max, g_voicesInspected, OffsetName(pidOff).c_str(),
            pidHits, OffsetName(objOff).c_str(), objHits, g_voices.missed());
    }
}

// Under g_probeMutex: the calls around one drop, then the summary line.
void ReportDrop(uint64_t dropMs, const char* mark = nullptr) {
    const auto& calls = g_calls.calls();
    if (mark) {
        Log("soundprobe: ===== %s: the calls within %llu ms (*) =====", mark,
            static_cast<unsigned long long>(kHalfWindowMs));
    } else {
        Log("soundprobe: ===== SLOW-MO: the game's time scale dropped below %.1f; the calls "
            "within %llu ms (*) =====",
            kDropBelow, static_cast<unsigned long long>(kHalfWindowMs));
    }
    // Each RTPC only when its value (on its object) changes, so a per-frame RTPC is one line.
    std::map<std::pair<uint32_t, uint64_t>, float> lastRtpc;
    int lines = 0, quiet = 0;
    for (const Call& c : calls) {
        if (!InWindow(c.ms, dropMs)) continue;
        if (c.kind == CallKind::Rtpc) {
            const auto key = std::make_pair(c.id, c.object);
            auto it = lastRtpc.find(key);
            if (it != lastRtpc.end() && it->second == c.number) {
                ++quiet;
                continue;
            }
            lastRtpc[key] = c.number;
        }
        if (lines >= 300) {
            ++quiet;
            continue;
        }
        LogCall(c, " *", dropMs);
        ++lines;
    }
    const Summary s = Summarize(calls, dropMs);
    std::string rtpcs, states, pushes;
    char buf[96];
    for (const Rtpc& r : s.rtpcs) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X -> %.3f", rtpcs.empty() ? "" : ", ", r.id,
                      r.value);
        rtpcs += buf;
    }
    for (const State& st : s.states) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X=0x%08X", states.empty() ? "" : ", ", st.group,
                      st.state);
        states += buf;
    }
    for (const State& st : s.pushes) {
        std::snprintf(buf, sizeof(buf), "%s0x%08X=0x%08X prio %u", pushes.empty() ? "" : ", ",
                      st.group, st.state, st.priority);
        pushes += buf;
    }
    Log("soundprobe: around the %s: events %s; rtpc %s; states %s; game state pushes %s "
        "(%d calls, %d repeats not shown)",
        mark ? "mark" : "slow-mo", IdList(s.events).c_str(), rtpcs.empty() ? "none" : rtpcs.c_str(),
        states.empty() ? "none" : states.c_str(), pushes.empty() ? "none" : pushes.c_str(),
        s.calls, quiet);
}

void TickProbe(uint64_t now) {
    if (!g_probeOn) return;
    const float scale = TimeScale();
    std::lock_guard lock(g_probeMutex);
    const bool dropped = g_drop.Update(scale);
    TickVoices(now, scale, dropped);
    if (dropped) {
        g_pending.Add(now);
        Log("soundprobe: the game's time scale is %.2f (below %.1f): the window's report in "
            "%llu ms",
            scale, kDropBelow, static_cast<unsigned long long>(kHalfWindowMs));
    }
    for (uint64_t drop : g_pending.Ready(now)) {
        ReportDrop(drop);
    }
    for (uint64_t mark : g_marks.Ready(now)) {
        ReportDrop(mark, "A GLINT AT JIN (an enemy's windup, NoGlints.h)");
    }
    g_calls.Trim(now);
    if (!g_periodStart) g_periodStart = now;
    if (now - g_periodStart >= 10000) {
        std::vector<std::pair<uint32_t, uint32_t>> top(g_eventCounts.begin(),
                                                       g_eventCounts.end());
        std::sort(top.begin(), top.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });
        uint32_t events = 0;
        for (const auto& e : top) events += e.second;
        std::string list;
        char buf[40];
        for (size_t i = 0; i < top.size() && i < 5; ++i) {
            std::snprintf(buf, sizeof(buf), "%s0x%08X x%u", i ? ", " : "", top[i].first,
                          top[i].second);
            list += buf;
        }
        Log("soundprobe: last 10 s: %u events (%zu distinct; most: %s), %u rtpc, %u states, "
            "%u switches, %u actions",
            events, top.size(), list.empty() ? "none" : list.c_str(), g_rtpcCount, g_stateCount,
            g_switchCount, g_actionCount);
        g_eventCounts.clear();
        g_rtpcCount = g_stateCount = g_switchCount = g_actionCount = 0;
        g_periodStart = now;
    }
}

template <typename Fn>
bool HookAt(SafetyHookMid* hook, const Code& code, Fn fn) {
    *hook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + code.rva), fn);
    if (!*hook) {
        Log("soundprobe: hook on %s (+0x%X) FAILED", code.name, static_cast<unsigned>(code.rva));
        return false;
    }
    return true;
}

// The voice probe: only with the word "voices" in sound_probe.txt (and the probe's hooks in).
void StartVoiceProbe(const std::wstring& probePath) {
    if (!g_probeOn.load(std::memory_order_relaxed)) return;
    if (switches::SwitchTextAt(probePath).find("voices") == std::string::npos) {
        Log("soundprobe: voices: not asked (add the word \"voices\" to sound_probe.txt)");
        return;
    }
    static const Code* const kVoiceCodes[] = {&kPitchNodeStepCode, &kPitchNodeHookCode};
    if (!CheckAll(kVoiceCodes, std::size(kVoiceCodes), "soundprobe: voices")) return;
    if (!HookAt(&g_hookVoice, kPitchNodeHookCode, &OnVoicePitch)) return;
    g_voicesOn.store(true, std::memory_order_relaxed);
    Log("soundprobe: voices: watching every voice's pitch at Wwise's pitch node (+0x%X, "
        "read-only); a report of which voices the slow motion lowered at each drop and at each "
        "focus start",
        static_cast<unsigned>(kPitchNodeHook));
}

// The PostEvent hooks (by ID, name and wide name) serve both the probe and the block list; the
// other probe hooks only the probe. Each function is byte-checked first; on a mismatch nothing
// of that part is installed (one log line says so).
void StartHooks() {
    const std::wstring probePath = g_dir + L"sound_probe.txt";
    const std::wstring blockPath = g_dir + L"sound_block.txt";
    bool probe = switches::SwitchOnAt(probePath);
    const bool blockFile = switches::SwitchOnAt(blockPath);
    bool block = BlockHooksWanted(blockFile);
    if (!block) {
        Log("soundblock: off (no sound_block.txt, and the mod mutes nothing by default)");
    }
    if (!probe && !block) return;

    static const Code* const kEventCodes[] = {&kPostEventIdCode, &kPostEventNameCode,
                                              &kPostEventNameWCode};
    static const Code* const kProbeCodes[] = {&kSetRtpcCode, &kSetStateCode, &kSetSwitchCode,
                                              &kActionCode, &kPushStateCode, &kPopStateCode};
    if (!CheckAll(kEventCodes, std::size(kEventCodes), block ? "soundblock" : "soundprobe")) {
        return;
    }
    if (probe && !CheckAll(kProbeCodes, std::size(kProbeCodes), "soundprobe")) probe = false;
    if (!probe && !block) return;

    if (block) {
        g_blockFile = blockFile;
        RefreshBlock(GetTickCount64(), true);
        g_blockHooks = true;
    }
    if (probe) {
        g_probeAll = switches::SwitchTextAt(probePath).find("all") != std::string::npos;
        g_probeOn.store(true, std::memory_order_relaxed);
    }
    int events = 0;
    events += HookAt(&g_hookEvent, kPostEventIdCode, &OnPostEvent);
    events += HookAt(&g_hookEventName, kPostEventNameCode, &OnPostEventName);
    events += HookAt(&g_hookEventNameW, kPostEventNameWCode, &OnPostEventNameW);
    if (block) {
        Log("soundblock: %d of 3 PostEvent hooks installed (by ID, name, wide name): the listed "
            "events are dropped; sound_block.txt is read again when saved",
            events);
    }
    if (probe) {
        int ok = events;
        ok += HookAt(&g_hookRtpc, kSetRtpcCode, &OnSetRtpc);
        ok += HookAt(&g_hookState, kSetStateCode, &OnSetState);
        {
            std::lock_guard lock(g_switchHookMutex);  // ForceSwitch may have made it already
            ok += g_hookSwitch ? 1 : HookAt(&g_hookSwitch, kSetSwitchCode, &OnSetSwitch);
        }
        ok += HookAt(&g_hookAction, kActionCode, &OnAction);
        ok += HookAt(&g_hookPush, kPushStateCode, &OnPush);
        ok += HookAt(&g_hookPop, kPopStateCode, &OnPop);
        g_probeOn.store(ok > 0, std::memory_order_relaxed);
        StartVoiceProbe(probePath);
        Log("soundprobe: %d of 9 hooks installed (PostEvent by ID, name and wide name, "
            "SetRTPCValue, SetState, SetSwitch, ExecuteActionOnEvent, the game's state push and "
            "pop)%s; a report at each drop of the time scale below %.1f; each event logged the "
            "first time it is posted",
            ok, g_probeAll ? "; every call logged (all)" : "", kDropBelow);
    }
}

}  // namespace

void Start(const std::wstring& dir) {
    g_dir = dir;
    {
        std::lock_guard lock(g_focusMutex);
        RefreshSettings(GetTickCount64(), true);
    }
    StartHooks();
    g_started.store(true, std::memory_order_relaxed);
}

void Stop() {
    g_started.store(false, std::memory_order_relaxed);
    g_hookEvent = {};
    g_hookEventName = {};
    g_hookEventNameW = {};
    g_hookRtpc = {};
    g_hookState = {};
    g_hookSwitch = {};
    g_hookAction = {};
    g_hookPush = {};
    g_hookPop = {};
    g_voicesOn.store(false, std::memory_order_relaxed);
    g_hookVoice = {};
    g_probeOn.store(false, std::memory_order_relaxed);
    g_blockHooks = false;
}

bool ForceSwitch(uint32_t group, uint32_t state) {
    {
        std::lock_guard lock(g_switchHookMutex);
        if (!g_hookSwitch) {
            if (!Same(kSetSwitchCode)) {
                Log("gamesound: a forced switch 0x%08X NOT possible: the code at +0x%X is not %s (another game build?)",
                    group, static_cast<unsigned>(kSetSwitch), kSetSwitchCode.name);
                return false;
            }
            if (!HookAt(&g_hookSwitch, kSetSwitchCode, &OnSetSwitch)) return false;
            Log("gamesound: Wwise's SetSwitch hooked (+0x%X) for a forced switch", static_cast<unsigned>(kSetSwitch));
        }
    }
    if (g_forceGroup.exchange(group, std::memory_order_relaxed) != group) {
        g_forceSeen.store(false, std::memory_order_relaxed);
        g_forceObject.store(0, std::memory_order_relaxed);
    }
    g_forceState.store(state, std::memory_order_relaxed);
    return true;
}

bool LastSwitch(uint64_t* object, uint32_t* state) {
    if (!g_forceSeen.load(std::memory_order_acquire)) return false;
    if (object) *object = g_forceObject.load(std::memory_order_relaxed);
    if (state) *state = g_forceGameState.load(std::memory_order_relaxed);
    return true;
}

bool SetSwitchNow(uint32_t group, uint32_t state, uint64_t object) {
    using SetSwitchFn = int(__fastcall*)(uint32_t group, uint32_t state, uint64_t object);
    if (!Same(kSetSwitchCode)) return false;
    t_ours = true;  // not noted as the game's own call
    const int result = reinterpret_cast<SetSwitchFn>(Base() + kSetSwitch)(group, state, object);
    t_ours = false;
    return result == 1;  // AK_Success
}

void QuietFor(unsigned ms) {
    g_quietUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}

uint32_t QuietDropped() { return g_quietDropped.load(std::memory_order_relaxed); }

void MarkGlint() {
    if (!g_probeOn.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_probeMutex);
    g_marks.Add(now);
    Log("soundprobe: a glint at Jin: the calls within %llu ms of it are reported then",
        static_cast<unsigned long long>(kHalfWindowMs));
}

void Tick() {
    if (!g_started.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    TickFocus(now);
    TickProbe(now);
    TickBlock(now);
}

void PlayFocusStart() {
    std::lock_guard lock(g_focusMutex);
    if (!g_focus.active()) {
        Log("gamesound: focus start asked");
    }
    g_focus.AskStart(GetTickCount64());
}

void PlayFocusEnd() {
    std::lock_guard lock(g_focusMutex);
    if (g_focus.active()) {
        Log("gamesound: focus end asked");
    }
    g_focus.AskEnd();
}

bool FocusSoundActive() { return g_active.load(std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "gamesound"; }
    void OnImage(const feature::ImageCtx&) override {
        gamesound::Tick();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::gamesound
