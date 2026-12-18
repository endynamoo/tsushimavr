#include "game/CutsceneSkipGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <audiopolicy.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "game/CutsceneSkip.h"
#include "game/Mushin.h"
#include "game/MushinGame.h"
#include "game/GameMenuGame.h"
#include "game/HudHideGame.h"
#include "game/HudStyleGame.h"
#include "game/PromptStopGame.h"
#include "game/SkipProbeGame.h"
#include "game/SkipSeekProbe.h"
#include "platform/PatternScan.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::cutsceneskip {
namespace {

// --- The game's clock (docs/CUTSCENE-SKIP.md, "What the game has") ----------------------------
//
// +0x149EDF0 is the game's clock object (+0x149EDF4, the 1440-a-second clock of RE-NOTES.md,
// is its field +4). +0x56F440 is SetTimeScaleSlot(clock, slot, scale): it stores the scale
// in the slot (+0x84 + 4 * slot, 28 slots), then makes each of the clock's five time scales
// (+0x30, +0x20, +0x50, +0x10, +0x40) the product of max(slot, 1) times the least slot under 1,
// over the slots up to 0, 9, 0x18, 0x1A and 0x1B. +0x10 is the scale the mod reads as the
// game's (SlowMotion.h: 0.1 after a perfect parry, 0 in a pause). Every slot over 1 multiplies:
// the engine's own fast-forward. The game itself uses slots 0, 2, 4, 6, 7, 8, 9 (the pause:
// 0), 0x10, 0x15 (a script's time scale), 0x16, 0x18, 0x19, 0x1A and 0x1B; 1, 3 and 5 are
// never written, and the slots up to 8 are in every scale but +0x30 (real time).
constexpr uintptr_t kSetTimeScaleSlot = 0x56F440;
constexpr uintptr_t kClock = 0x149EDF0;
constexpr uintptr_t kClockScale = 0x10;   // the game's scale (+0x149EE00)
constexpr uintptr_t kSlotScales = 0x84;   // float[28]
constexpr uintptr_t kSlotCalls = 0xF8;    // a callback per slot (null for an unused slot)
constexpr int kSlotCount = 28;
// Slot 22: the game's list of time dilations, rebuilt every frame (PromptStop.h).
constexpr int kListSlot = 0x16;
// SetTimeScaleSlot's first instructions on build v1053.9.1110.1020: movsxd r10, edx; mov r8,
// rcx; movss xmm5, [rcx + r10*4 + 0x84]. Another build that moved it is not called.
constexpr uint8_t kSetSlotBytes[] = {0x4C, 0x63, 0xD2, 0x4C, 0x8B, 0xC1, 0xF3, 0x42,
                                     0x0F, 0x10, 0xAC, 0x91, 0x84, 0x00, 0x00, 0x00};

using SetTimeScaleSlotFn = void(__fastcall*)(void* clock, int slot, float scale);

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// -1 not checked yet, 0 not this game's code, 1 ready.
std::atomic<int> g_available{-1};

bool CheckCode() {
    int state = g_available.load(std::memory_order_relaxed);
    if (state >= 0) return state == 1;
    const auto* code = reinterpret_cast<const uint8_t*>(Base() + kSetTimeScaleSlot);
    const bool same = std::memcmp(code, kSetSlotBytes, sizeof(kSetSlotBytes)) == 0;
    g_available.store(same ? 1 : 0, std::memory_order_relaxed);
    if (same) {
        Log("skip: the game's time-scale slots found (SetTimeScaleSlot +0x%X, clock +0x%X)",
            static_cast<unsigned>(kSetTimeScaleSlot), static_cast<unsigned>(kClock));
    } else {
        Log("skip: NOT available: the code at +0x%X is not SetTimeScaleSlot (another game "
            "build?); A is left alone in cutscenes",
            static_cast<unsigned>(kSetTimeScaleSlot));
    }
    return same;
}

float* SlotScales() { return reinterpret_cast<float*>(Base() + kClock + kSlotScales); }
void* const* SlotCalls() { return reinterpret_cast<void* const*>(Base() + kClock + kSlotCalls); }
float ClockScale() { return *reinterpret_cast<const float*>(Base() + kClock + kClockScale); }

// --- Shared state -------------------------------------------------------------------------

std::mutex g_settingsMutex;
Settings g_settings;

std::atomic<uint64_t> g_seenScripted{0};
std::atomic<uint64_t> g_seenGameplay{0};
std::atomic<uint64_t> g_seenMenu{0};

std::atomic<float> g_wantScale{1.0f};     // the slot as the XR thread wants it
std::atomic<bool> g_skipping{false};
std::atomic<uint64_t> g_lastGameApply{0};  // the game thread's last look at the slot

// --- The game's own skip of a registered candidate (skip_candidate.txt, a dev switch) --------
//
// docs/CUTSCENE-SKIP.md, "The game's own skip": a scene's script sends
// OnRegisterSkippableCutsceneCandidate by name (no native code reads that string, nor the
// field DISABLE_CAN_SKIP_CUTSCENE's descriptor at +0x18B7848: both are the scripts' own), and
// the offer is made in a menu. No native call that performs the skip was found, so the only
// safe trigger is the player's own: the pause menu. With the switch, a completed hold of A
// presses START once instead of the fast-forward, and the player picks the game's
// "skip cutscene" there if the scene offers it (a true jump: fade, warp, go on). A scene that
// offers none (the intro) leaves the player in the pause menu: close it and hold A again
// without the switch. The fast-forward is untouched without the file.
std::atomic<bool> g_candidateMenu{false};
uint64_t g_lastCandidatePress = 0;

bool TrySkipCandidate(uint64_t now) {
    if (!g_candidateMenu.load(std::memory_order_relaxed)) return false;
    if (now - g_lastCandidatePress < 3000) {
        Log("skip_candidate: START was pressed %.1f s ago: not again (fast-forward instead)",
            (now - g_lastCandidatePress) / 1000.0);
        return false;
    }
    g_lastCandidatePress = now;
    input::PressStart(input::PressWho::CutsceneSkip);
    Log("skip_candidate: A held: START pressed for the game's own skip (pause menu); the "
        "fast-forward is not started");
    return true;
}

// The slot in use and what was last put in it (the game thread's, or the fallback's).
std::mutex g_slotMutex;
int g_slot = -1;
float g_applied = 1.0f;
bool g_slotRefused = false;

std::atomic<float> g_ringFill{0.0f};
std::atomic<float> g_ringAlpha{0.0f};
std::atomic<bool> g_ringSkipping{false};

Settings CurrentSettings() {
    std::lock_guard lock(g_settingsMutex);
    return g_settings;
}

// The focus slot (clockslot::WantFocus): the standoff's kick and Mushin, one ability, one slot
// of its own, never the skip's (Mushin.h SlotOwner). In a standoff the standoff owns it.
std::atomic<float> g_standoffWant{1.0f};
std::atomic<float> g_mushinWant{1.0f};
// Kage-Kubi's slowdown (clockslot::WantKage): on Mushin's side of the slot (the least of the two),
// so Jin keeps his real speed in it as in Mushin's focus; never while Mushin runs (its gate).
std::atomic<float> g_kageWant{1.0f};
// The air dash's (clockslot::WantAirDash), while it is said.
std::atomic<float> g_airDashWant{1.0f};
std::atomic<uint64_t> g_airDashAt{0};
constexpr uint64_t kAirDashFreshMs = 250;
// The perfect's slow motion (clockslot::WantPerfect), while it is said.
std::atomic<float> g_perfectWant{1.0f};
std::atomic<uint64_t> g_perfectAt{0};
constexpr uint64_t kPerfectFreshMs = 400;
// The Iai Flash's (clockslot::WantIai), while it is said.
std::atomic<float> g_iaiWant{1.0f};
std::atomic<uint64_t> g_iaiAt{0};
constexpr uint64_t kIaiFreshMs = 400;
std::atomic<uint64_t> g_endSlowAt{0};  // clockslot::EndGameSlow
constexpr uint64_t kEndSlowMs = 500;
// The skip's and the focus's slots as picked, for GameLeast (any thread).
std::atomic<int> g_skipSlotSeen{-1};
std::atomic<int> g_focusSlotSeen{-1};
// The least of them: two at once are never slower than the slower one.
float MushinSideWant() {
    const uint64_t now = GetTickCount64();
    const auto said = [now](const std::atomic<float>& want, const std::atomic<uint64_t>& at, uint64_t fresh) {
        return now - at.load(std::memory_order_relaxed) <= fresh ? want.load(std::memory_order_relaxed) : 1.0f;
    };
    float least = g_mushinWant.load(std::memory_order_relaxed);
    for (const float w : {g_kageWant.load(std::memory_order_relaxed), said(g_airDashWant, g_airDashAt, kAirDashFreshMs),
                          said(g_perfectWant, g_perfectAt, kPerfectFreshMs), said(g_iaiWant, g_iaiAt, kIaiFreshMs)}) {
        if (w < least) least = w;
    }
    return least;
}
std::atomic<bool> g_menuPause{false};  // clockslot::WantMenuPause: the focus slot at 0
std::atomic<float> g_menuPauseScale{0.0f};  // clockslot::WantMenuPauseScale: or at this near stop
// The focus slot holds what the VR menu's pause put there (0 or its near stop), not yet the others'
// again. 2026-12-16 09:28:13: Back (the slot 0.01 -> 0.00, the camera stopped), then Resume 0.92 s
// later; the let-go waited for a second of the game's quiet, so it was never put back from the XR
// thread, and the stopped game thread never put it back either: the time stood at 0 and the view
// on the floating screen until the game's own menu was opened 14 s later.
std::atomic<bool> g_menuHolds{false};
std::atomic<float> g_focusApplied{1.0f};  // FocusScale, for any thread
int g_standoffSlot = -1;  // the focus slot
float g_standoffApplied = 1.0f;
bool g_standoffRefused = false;
mushin::Owner g_focusOwner = mushin::Owner::None;

// Picks a slot that the game does not use (exactly 1, with no callback) and that is not
// `other` (the other user's slot). Under g_slotMutex. `who`: "skip" or "focus".
bool PickFree(const int* candidates, int n, int other, int* slot, bool* refused, const char* who) {
    if (*slot >= 0) return true;
    if (*refused) return false;
    const int s = mushin::PickFree(SlotScales(), SlotCalls(), kSlotCount, candidates, n, other);
    if (s >= 0) {
        *slot = s;
        Log("%s: using the game's clock slot %d (scale %.2f now)", who, s, ClockScale());
        return true;
    }
    const float* scales = SlotScales();
    *refused = true;
    Log("%s: NOT available: no free clock slot (slots 5, 3, 1 = %.2f, %.2f, %.2f; %d is the "
        "other's)",
        who, scales[5], scales[3], scales[1], other);
    return false;
}

bool PickSlot() {
    return PickFree(mushin::kSkipSlots, static_cast<int>(std::size(mushin::kSkipSlots)),
                    g_standoffSlot, &g_slot, &g_slotRefused, "skip");
}

// Puts `scale` in the slot through the game's own function (it recomputes the clock's
// scales). Under g_slotMutex. `who` names the thread for the log.
void PutScale(float scale, const char* who) {
    if (!CheckCode() || !PickSlot()) return;
    g_skipSlotSeen.store(g_slot, std::memory_order_relaxed);
    float* scales = SlotScales();
    const float before = scales[g_slot];
    if (before == scale && g_applied == scale) return;
    const auto set = reinterpret_cast<SetTimeScaleSlotFn>(Base() + kSetTimeScaleSlot);
    set(reinterpret_cast<void*>(Base() + kClock), g_slot, scale);
    if (g_applied != scale || before != scale) {
        Log("skip: the game's clock slot %d %.2f -> %.2f (%s); the game's time scale now %.2f",
            g_slot, before, scale, who, ClockScale());
    }
    g_applied = scale;
}

// The same for the focus slot. Under g_slotMutex.
void PutStandoff(float scale, const char* who) {
    if (!CheckCode()) return;
    if (!PickFree(mushin::kFocusSlots, static_cast<int>(std::size(mushin::kFocusSlots)), g_slot,
                  &g_standoffSlot, &g_standoffRefused, "focus")) {
        return;
    }
    g_focusSlotSeen.store(g_standoffSlot, std::memory_order_relaxed);
    float* scales = SlotScales();
    const float before = scales[g_standoffSlot];
    if (before == scale && g_standoffApplied == scale) return;
    const auto set = reinterpret_cast<SetTimeScaleSlotFn>(Base() + kSetTimeScaleSlot);
    set(reinterpret_cast<void*>(Base() + kClock), g_standoffSlot, scale);
    Log("focus: the game's clock slot %d %.2f -> %.2f for %s (%s); the game's time scale now %.2f",
        g_standoffSlot, before, scale, mushin::OwnerName(g_focusOwner), who, ClockScale());
    g_standoffApplied = scale;
    g_focusApplied.store(scale, std::memory_order_relaxed);
}

// --- The game's sound while skipping (cutscene_skip.txt "mute 0" keeps it) -----------------------
//
// Windows keeps an app's mute across its starts, so a mute is marked in the game folder
// (kMuteMark) until it is undone: a start that finds the mark unmutes the game's sessions.

constexpr const wchar_t* kMuteMark = L"cutscene_skip_muted.txt";

std::wstring g_dir;
std::atomic<bool> g_wantMute{false};
std::atomic<bool> g_recoverMute{false};  // the mark was there at this start
std::mutex g_muteMutex;
std::vector<ISimpleAudioVolume*> g_muted;  // the sessions this mod muted (to unmute)

// Every audio session of this process on the default output, or none.
std::vector<ISimpleAudioVolume*> OwnSessions() {
    std::vector<ISimpleAudioVolume*> out;
    IMMDeviceEnumerator* devices = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&devices)))) {
        return out;
    }
    IMMDevice* device = nullptr;
    IAudioSessionManager2* manager = nullptr;
    IAudioSessionEnumerator* sessions = nullptr;
    int count = 0;
    const DWORD self = GetCurrentProcessId();
    if (SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void**>(&manager))) &&
        SUCCEEDED(manager->GetSessionEnumerator(&sessions)) &&
        SUCCEEDED(sessions->GetCount(&count))) {
        for (int i = 0; i < count; ++i) {
            IAudioSessionControl* control = nullptr;
            IAudioSessionControl2* control2 = nullptr;
            if (FAILED(sessions->GetSession(i, &control))) continue;
            DWORD pid = 0;
            ISimpleAudioVolume* volume = nullptr;
            if (SUCCEEDED(control->QueryInterface(IID_PPV_ARGS(&control2))) &&
                SUCCEEDED(control2->GetProcessId(&pid)) && pid == self &&
                SUCCEEDED(control->QueryInterface(IID_PPV_ARGS(&volume)))) {
                out.push_back(volume);
            }
            if (control2) control2->Release();
            control->Release();
        }
    }
    if (sessions) sessions->Release();
    if (manager) manager->Release();
    if (device) device->Release();
    devices->Release();
    return out;
}

// Makes the sessions what g_wantMute says now (whatever order the threads come in).
void ApplyMute() {
    std::lock_guard lock(g_muteMutex);
    const bool want = g_wantMute.load(std::memory_order_relaxed);
    if (want && g_muted.empty()) {
        for (ISimpleAudioVolume* volume : OwnSessions()) {
            BOOL already = FALSE;
            if (SUCCEEDED(volume->GetMute(&already)) && !already &&
                SUCCEEDED(volume->SetMute(TRUE, nullptr))) {
                g_muted.push_back(volume);
            } else {
                volume->Release();
            }
        }
        if (!g_muted.empty()) {
            std::ofstream(g_dir + kMuteMark) << "The mod muted the game while it skipped a "
                                                "cutscene; the next start unmutes it.\n";
        }
        Log("skip: the game's sound muted (%zu of its sessions)", g_muted.size());
    } else if (!want && !g_muted.empty()) {
        for (ISimpleAudioVolume* volume : g_muted) {
            volume->SetMute(FALSE, nullptr);
            volume->Release();
        }
        Log("skip: the game's sound back (%zu sessions)", g_muted.size());
        g_muted.clear();
        DeleteFileW((g_dir + kMuteMark).c_str());
    }
}

// After a start that found the mark (the game ended in a skip): unmute every session of the
// game once, and take the mark away.
void RecoverMute() {
    std::lock_guard lock(g_muteMutex);
    int unmuted = 0;
    for (ISimpleAudioVolume* volume : OwnSessions()) {
        BOOL muted = FALSE;
        if (SUCCEEDED(volume->GetMute(&muted)) && muted &&
            SUCCEEDED(volume->SetMute(FALSE, nullptr))) {
            ++unmuted;
        }
        volume->Release();
    }
    DeleteFileW((g_dir + kMuteMark).c_str());
    Log("skip: cutscene_skip_muted.txt found: the last start ended while a skip had the sound "
        "off; %d of the game's sessions unmuted",
        unmuted);
}

// On a thread of its own, so that COM is never started on the XR or the game's threads.
template <typename Work>
void OnComThread(Work work) {
    std::thread([work] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        work();
        if (SUCCEEDED(com)) CoUninitialize();
    }).detach();
}

void Mute(bool mute) {
    g_wantMute.store(mute, std::memory_order_relaxed);
    OnComThread(ApplyMute);
}

// --- The XR thread's state ----------------------------------------------------------------

Hold g_hold;
Run g_run;
std::atomic<bool> g_forceSkip{false};  // the story stamp's (ForceSkip)
LARGE_INTEGER g_lastInput{};
std::atomic<bool> g_keepTutorialFreeze{false};  // keep_tutorial_freeze.txt
bool g_mutedBySkip = false;
std::atomic<bool> g_flatOnly{false};  // SetFlat: NoteImage sets the skip's slot only
uint64_t g_lastSkipLog = 0;
float g_ringShown = 0.0f;  // the ring's alpha, eased

}  // namespace

void NoteImage(bool scripted, bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    if (scripted) g_seenScripted.store(now, std::memory_order_relaxed);
    if (gameplay) g_seenGameplay.store(now, std::memory_order_relaxed);
    if (menu) g_seenMenu.store(now, std::memory_order_relaxed);
    const bool flat = g_flatOnly.load(std::memory_order_relaxed);
    if (!flat) skipprobe::NoteImage(scripted, gameplay, menu);  // skip_probe.txt (dev): its windows
    gamemenu::OnGameThread(now);  // game_menu.txt `probe` (dev, read only): the game's menus
    if (!flat) hudhide::OnGameThread(now);  // hud_hide.txt: the game's HUD pop-ups hidden at their source
    // The slot, on the game's thread. Also put back if the game reset it (an area load).
    const float want = g_wantScale.load(std::memory_order_relaxed);
    g_lastGameApply.store(now, std::memory_order_relaxed);
    std::lock_guard lock(g_slotMutex);
    if (want != g_applied || (g_slot >= 0 && want != 1.0f && SlotScales()[g_slot] != want)) {
        PutScale(want, "the game's thread");
    }
    if (flat) return;  // flat_ff.txt: nothing else of the mod
    // The owner (bout 177): the tutorials that stop the game's time in play and wait for a
    // button ("Target the pulsing enemy and attack") are ripped out: the fight just goes on.
    // A slot other than the pause's (9) and the mod's own that holds 0 for 0.3 s while the
    // gameplay camera runs is put back to 1. keep_tutorial_freeze.txt turns it off.
    // Bout 249: slot 22 is rebuilt by the game's clock every frame from its list of time
    // dilations, so a write there lasts one frame (the time only flickered and the prompt hung).
    // prompt_stop.txt (PromptStop.h) takes the script's stop off that list instead; while it
    // answers for slot 22, the loop below leaves that slot alone.
    // Crash 2026-12-11 15:14 (GameMenu.h FailHold): Jin's final death (the fail screen) stops the
    // game's time too, and that stop is the game's own: neither the prompt stop nor the unfreeze
    // below touches it while the fail screen is up or just gone, so the fail and the reload's
    // unload run as in the unmodded game.
    const bool failHeld = gamemenu::FailScreenHeld(now);
    const bool play = gameplay && !scripted && !menu && !failHeld;
    const bool keepFreeze = g_keepTutorialFreeze.load(std::memory_order_relaxed);
    const bool listSlot = !keepFreeze && promptstop::OnGameThread(play, now);
    static uint64_t zeroSince[kSlotCount] = {};
    if (!play) std::fill(std::begin(zeroSince), std::end(zeroSince), uint64_t{0});
    if (play && !keepFreeze && CheckCode()) {
        static uint64_t lastLog = 0;
        float* scales = SlotScales();
        for (int s = 0; s < kSlotCount; ++s) {
            if (s == 9 || s == g_slot || s == g_standoffSlot || (listSlot && s == kListSlot) ||
                !(scales[s] < 0.01f)) {
                zeroSince[s] = 0;
                continue;
            }
            if (zeroSince[s] == 0) zeroSince[s] = now;
            if (now - zeroSince[s] < 300) continue;
            const auto set = reinterpret_cast<SetTimeScaleSlotFn>(Base() + kSetTimeScaleSlot);
            set(reinterpret_cast<void*>(Base() + kClock), s, 1.0f);
            zeroSince[s] = 0;
            if (now - lastLog >= 1000) {
                lastLog = now;
                Log("tutorial: the game stopped its time in play (slot %d = 0, a prompt waiting "
                    "for a button): put back to 1, the fight goes on; the game's time scale now "
                    "%.2f (keep_tutorial_freeze.txt keeps the game's)",
                    s, ClockScale());
            }
        }
    }
    // EndGameSlow: the game's own perfect slow motion ends with the counter. A slot the game writes
    // again each frame comes back: said, and put to 1 again while it lasts.
    if (const uint64_t at = g_endSlowAt.load(std::memory_order_relaxed); at != 0 && CheckCode()) {
        static uint64_t saidFor = 0;
        static int writes = 0;
        if (saidFor != at) writes = 0;
        if (now - at > kEndSlowMs || !play) {
            g_endSlowAt.store(0, std::memory_order_relaxed);
            Log("perfect slow: the game's own slow motion put to 1 in %d image(s); the game's time scale now %.2f",
                writes, ClockScale());
        } else {
            for (int s = 0; s <= 0x1A; ++s) {
                const float is = SlotScales()[s];
                if (s == 9 || s == g_slot || s == g_standoffSlot || !(is > 0.02f) || !(is < 0.6f)) continue;
                if (writes++ == 0) Log("perfect slow: the game's clock slot %d %.2f -> 1: the counter plays in real time", s, is);
                const auto set = reinterpret_cast<SetTimeScaleSlotFn>(Base() + kSetTimeScaleSlot);
                set(reinterpret_cast<void*>(Base() + kClock), s, 1.0f);
            }
        }
        saidFor = at;
    }
    // The focus slot (the standoff's kick or Mushin), also put back if the game reset it.
    const mushin::SlotWant focus = mushin::Arbitrate(g_standoffWant.load(std::memory_order_relaxed),
                                                     MushinSideWant());
    if (focus.owner != mushin::Owner::None) g_focusOwner = focus.owner;
    const bool menuPause = g_menuPause.load(std::memory_order_relaxed);
    const float menuScale = g_menuPauseScale.load(std::memory_order_relaxed);
    const float standoff = menuPause ? menuScale : focus.scale;
    if (standoff != g_standoffApplied ||
        (g_standoffSlot >= 0 && standoff != 1.0f && SlotScales()[g_standoffSlot] != standoff)) {
        PutStandoff(standoff, !menuPause        ? "the game's thread"
                              : menuScale > 0.0f ? "the game's thread, the VR menu's pause keeping the play view"
                                                 : "the game's thread, the VR menu's pause");
    }
    g_menuHolds.store(menuPause, std::memory_order_relaxed);
    // Jin keeps his real speed in Mushin's focus (the game's time dilation on him, the inverse
    // of what the slot holds now), on this thread with the slot; not in the standoff's.
    mushin::JinTime(!menuPause && focus.owner == mushin::Owner::Mushin && g_focusOwner == mushin::Owner::Mushin
                        ? g_standoffApplied
                        : 1.0f);
}

bool OnInput(bool a, bool* tapA, bool cancel) {
    *tapA = false;
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = g_lastInput.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart -
                                                                  g_lastInput.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    g_lastInput = time;
    const uint64_t now = GetTickCount64();

    Settings settings = CurrentSettings();
    if (g_available.load(std::memory_order_relaxed) == 0) settings.on = false;

    Seen seen;
    seen.scripted = g_seenScripted.load(std::memory_order_relaxed);
    seen.gameplay = g_seenGameplay.load(std::memory_order_relaxed);
    seen.menu = g_seenMenu.load(std::memory_order_relaxed);
    seen.movie = patterns::MovieTick();
    const bool cutscene = CutsceneNow(seen, now);

    const Phase before = g_hold.phase();
    const float heldBefore = g_hold.held();
    const HoldOutput hold = g_hold.Update(a, cutscene, dt, settings);
    if (before != Phase::Holding && g_hold.phase() == Phase::Holding) {
        Log("skip: A held in a cutscene (%s): hold %.1f s to skip",
            seen.movie != 0 && now - seen.movie <= kFreshMs ? "a pre-rendered movie"
                                                            : "a scripted camera",
            settings.holdSeconds);
    }
    if (hold.tapA) {
        Log("skip: a quick A (%.2f s) in a cutscene: sent to the game", heldBefore);
    }
    if (hold.cancelled) {
        Log("skip: let go after %.1f s of %.1f: no skip%s", heldBefore, settings.holdSeconds,
            cutscene ? "" : " (the cutscene ended)");
    }
    if (hold.fire) {
        Log("skip: A held %.1f s: skipping the cutscene (the game's clock x%.1f until the "
            "gameplay camera is back)",
            settings.holdSeconds, settings.speed);
        // A true skip first, if one is known (skip_seek.txt, SkipSeekProbe.h); else the
        // fast-forward below.
        skipseek::TrySeekToEnd();
        skipprobe::NoteHoldA();
    }

    const bool viaMenu = hold.fire && TrySkipCandidate(now);
    // The story stamp's: every cutscene while it runs, without A.
    const bool forced = g_forceSkip.load(std::memory_order_relaxed) && cutscene && !cancel &&
                        !g_run.active() && !hold.fire;
    if (forced && settings.on) Log("skip: the story stamp runs: fast-forwarding this cutscene");
    const RunOutput run = g_run.Update((hold.fire && !viaMenu) || forced, seen, now, settings, cancel);
    if (run.resumed) {
        Log("skip: the next scene began within %.1f s: skipping it too", settings.chainSeconds);
    }
    if (run.ended != End::None) {
        Log("skip: ended after %.1f s (%s); skip %d of this start", g_run.lastSeconds(),
            EndText(run.ended), g_run.skips());
    }
    g_wantScale.store(run.scale, std::memory_order_relaxed);
    g_skipping.store(g_run.active(), std::memory_order_relaxed);
    if (g_run.active() && now - g_lastSkipLog >= 1000) {
        g_lastSkipLog = now;
        std::lock_guard lock(g_slotMutex);
        Log("skip: %.1f s in, the game's time scale %.2f (slot %d = %.2f)", g_run.seconds(now),
            CheckCode() ? ClockScale() : -1.0f, g_slot,
            g_slot >= 0 ? SlotScales()[g_slot] : -1.0f);
    }
    // If the game's thread has not looked for a second (a loading screen, a movie without the
    // camera), the end of a skip is put back from here.
    if (run.scale == 1.0f && now - g_lastGameApply.load(std::memory_order_relaxed) > 1000) {
        std::lock_guard lock(g_slotMutex);
        if (g_applied != 1.0f) PutScale(1.0f, "the XR thread, the game's thread was quiet");
    }

    // The sound.
    const bool wantMute = g_run.active() && settings.mute;
    if (wantMute != g_mutedBySkip) {
        g_mutedBySkip = wantMute;
        Mute(wantMute);
    }
    // A mark from a start that ended in a skip: unmute once the game has its sound up (20 s
    // after this start's first input frame), unless a skip runs.
    static uint64_t firstInput = 0;
    if (!firstInput) firstInput = now;
    RecoverMuteOnce(now, firstInput, g_run.active());

    // The ring: the hold (or its drain), then full while the skip runs; eased in and out.
    const bool skipping = g_run.active();
    const float target = skipping || hold.ring > 0.0f ? 1.0f : 0.0f;
    const float step = dt / 0.15f;
    g_ringShown = target > g_ringShown ? std::min(target, g_ringShown + step)
                                       : std::max(target, g_ringShown - step);
    g_ringFill.store(skipping ? 1.0f : hold.ring, std::memory_order_relaxed);
    g_ringAlpha.store(g_ringShown, std::memory_order_relaxed);
    g_ringSkipping.store(skipping, std::memory_order_relaxed);
    return hold.keepA;
}

bool Skipping() { return g_skipping.load(std::memory_order_relaxed); }

void ForceSkip(bool on) { g_forceSkip.store(on, std::memory_order_relaxed); }

bool Ring(float* fill, float* alpha, bool* skipping) {
    *fill = g_ringFill.load(std::memory_order_relaxed);
    *alpha = g_ringAlpha.load(std::memory_order_relaxed);
    *skipping = g_ringSkipping.load(std::memory_order_relaxed);
    return *alpha > 0.0f;
}

void ReadSettings(const std::wstring& dir) {
    g_keepTutorialFreeze.store(switches::SwitchOn(dir, L"keep_tutorial_freeze.txt"),
                               std::memory_order_relaxed);
    promptstop::ReadSettings(dir);
    gamemenu::ReadSettings(dir);
    hudhide::ReadSettings(dir);   // hud_hide.txt (game/HudHide.h)
    hudstyle::ReadSettings(dir);  // hud_style.txt (game/HudStyle.h)
    static std::string lastText = "?";
    const bool candidate =
        switches::SwitchOn(dir, L"skip_candidate.txt");
    if (candidate != g_candidateMenu.exchange(candidate, std::memory_order_relaxed)) {
        Log("skip_candidate: %s", candidate ? "ON (skip_candidate.txt): a completed hold of A "
                                              "opens the pause menu for the game's own skip"
                                            : "off: a completed hold of A fast-forwards");
    }
    switches::Stream file(dir, L"cutscene_skip.txt");
    const std::string text = file ? std::string(std::istreambuf_iterator<char>(file),
                                                std::istreambuf_iterator<char>())
                                  : std::string();
    static bool first = true;
    if (first) {
        first = false;
        g_dir = dir;
        if (GetFileAttributesW((dir + kMuteMark).c_str()) != INVALID_FILE_ATTRIBUTES) {
            g_recoverMute.store(true, std::memory_order_relaxed);
        }
    }
    if (text == lastText) return;
    lastText = text;
    int bad = 0;
    const Settings settings = Parse(text, &bad);
    {
        std::lock_guard lock(g_settingsMutex);
        g_settings = settings;
    }
    const bool code = CheckCode();
    Log("skip: settings%s: %s; hold A %.1f s in a cutscene (a press under %.2f s still reaches "
        "the game), then the game's clock x%.1f until the gameplay camera is back (at most %.0f "
        "s; a next scene within %.1f s too), sound %s; %d lines not understood%s",
        text.empty() ? " (the defaults)" : " (cutscene_skip.txt)",
        settings.on ? "ON (\"off\" in cutscene_skip.txt turns it off)" : "off",
        settings.holdSeconds, settings.tapSeconds, settings.speed, settings.maxSeconds,
        settings.chainSeconds, settings.mute ? "muted" : "kept", bad,
        code ? "" : "; NOT available on this game build");
}

void SetFlat(const std::wstring& dir) {
    g_flatOnly.store(true, std::memory_order_relaxed);
    g_dir = dir;
    if (GetFileAttributesW((dir + kMuteMark).c_str()) != INVALID_FILE_ATTRIBUTES) {
        g_recoverMute.store(true, std::memory_order_relaxed);
    }
}

Seen SeenNow() {
    Seen seen;
    seen.scripted = g_seenScripted.load(std::memory_order_relaxed);
    seen.gameplay = g_seenGameplay.load(std::memory_order_relaxed);
    seen.menu = g_seenMenu.load(std::memory_order_relaxed);
    return seen;
}

void WantScale(float scale) {
    g_wantScale.store(scale, std::memory_order_relaxed);
    g_skipping.store(scale != 1.0f, std::memory_order_relaxed);
    if (scale == 1.0f &&
        GetTickCount64() - g_lastGameApply.load(std::memory_order_relaxed) > 1000) {
        std::lock_guard lock(g_slotMutex);
        if (g_applied != 1.0f) PutScale(1.0f, "the flat thread, the game's thread was quiet");
    }
}

bool Available() { return CheckCode(); }

float GameScale() { return CheckCode() ? ClockScale() : -1.0f; }

void MuteForSkip(bool mute) { Mute(mute); }

void RecoverMuteOnce(uint64_t now, uint64_t start, bool skipping) {
    if (!skipping && now - start > 20000 &&
        g_recoverMute.exchange(false, std::memory_order_relaxed)) {
        OnComThread(RecoverMute);
    }
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "cutsceneskip"; }
    std::wstring_view Switch() const override { return L"cutscene_skip.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        cutsceneskip::ReadSettings(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        cutsceneskip::NoteImage(c.cutscene, c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::cutsceneskip

namespace tsv::clockslot {

void WantFocus(mushin::Owner who, float scale) {
    using namespace cutsceneskip;
    (who == mushin::Owner::Mushin ? g_mushinWant : g_standoffWant)
        .store(scale, std::memory_order_relaxed);
    // If the game's thread has not looked for a second (a loading screen), the end of the slow
    // motion is put back from here.
    const mushin::SlotWant want = mushin::Arbitrate(g_standoffWant.load(std::memory_order_relaxed),
                                                    MushinSideWant());
    if (want.scale == 1.0f &&
        GetTickCount64() - g_lastGameApply.load(std::memory_order_relaxed) > 1000) {
        std::lock_guard lock(g_slotMutex);
        if (g_standoffApplied != 1.0f) {
            PutStandoff(1.0f, "the pose job, the game's thread was quiet");
        }
    }
}

void WantStandoff(float scale) { WantFocus(mushin::Owner::Standoff, scale); }

void WantKage(float scale) {
    using namespace cutsceneskip;
    if (g_kageWant.exchange(scale, std::memory_order_relaxed) == scale) return;
    const mushin::SlotWant want =
        mushin::Arbitrate(g_standoffWant.load(std::memory_order_relaxed), MushinSideWant());
    if (want.scale == 1.0f &&
        GetTickCount64() - g_lastGameApply.load(std::memory_order_relaxed) > 1000) {
        std::lock_guard lock(g_slotMutex);
        if (g_standoffApplied != 1.0f) {
            PutStandoff(1.0f, "the pose job, the game's thread was quiet");
        }
    }
}

void WantAirDash(float scale) {
    using namespace cutsceneskip;
    g_airDashWant.store(scale, std::memory_order_relaxed);
    g_airDashAt.store(GetTickCount64(), std::memory_order_relaxed);
}

void WantPerfect(float scale) {
    using namespace cutsceneskip;
    g_perfectWant.store(scale, std::memory_order_relaxed);
    g_perfectAt.store(GetTickCount64(), std::memory_order_relaxed);
}

void WantIai(float scale) {
    using namespace cutsceneskip;
    g_iaiWant.store(scale, std::memory_order_relaxed);
    g_iaiAt.store(GetTickCount64(), std::memory_order_relaxed);
}

void EndGameSlow() { cutsceneskip::g_endSlowAt.store(GetTickCount64(), std::memory_order_relaxed); }

float GameLeast() {
    using namespace cutsceneskip;
    if (g_available.load(std::memory_order_relaxed) != 1) return NAN;
    const int skip = g_skipSlotSeen.load(std::memory_order_relaxed);
    const int focus = g_focusSlotSeen.load(std::memory_order_relaxed);
    const float* scales = SlotScales();
    float least = 1.0f;
    for (int i = 0; i <= 0x1A; ++i) {  // the slots in the game's scale (+0x10)
        if (i != skip && i != focus && scales[i] < least) least = scales[i];
    }
    return least;
}

void WantMenuPause(bool on) {
    using namespace cutsceneskip;
    if (g_menuPause.exchange(on, std::memory_order_relaxed) == on) return;
    Log("focus: the VR menu's pause %s", on ? "wanted (the game's time to 0 at its next image)"
                                            : "let go (the game's time as before)");
    if (on) return;
    // Let go while the game's thread is quiet (its camera stopped at 0, or a load): the slot back
    // to what the others want from here. WantMenuPauseScale, each XR frame, does it again if the
    // game's thread went quiet only after this.
    if (GetTickCount64() - g_lastGameApply.load(std::memory_order_relaxed) >= mushin::kMenuQuietMs) {
        const mushin::SlotWant want = mushin::Arbitrate(g_standoffWant.load(std::memory_order_relaxed),
                                                        MushinSideWant());
        std::lock_guard lock(g_slotMutex);
        if (g_standoffApplied != want.scale) PutStandoff(want.scale, "the VR menu, the game's thread was quiet");
        g_menuHolds.store(false, std::memory_order_relaxed);
    }
}

void WantMenuPauseScale(float scale) {
    using namespace cutsceneskip;
    const float keep = mushin::MenuPauseScale(scale);
    if (g_menuPauseScale.exchange(keep, std::memory_order_relaxed) != keep) {
        if (keep > 0.0f) {
            Log("focus: the VR menu's pause at x%.3f, not 0, while a page keeps the play view (the game's "
                "camera keeps posing; a second of its time in %.0f s)",
                keep, 1.0 / keep);
        } else {
            Log("focus: no page keeps the play view now (the VR menu's pause, while on, is a full stop)");
        }
    }
    const bool pause = g_menuPause.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    const uint64_t last = g_lastGameApply.load(std::memory_order_relaxed);
    const uint64_t quiet = now >= last ? now - last : 0;
    if (mushin::MenuScaleFromHere(pause, keep, g_focusApplied.load(std::memory_order_relaxed), quiet)) {
        std::lock_guard lock(g_slotMutex);
        if (g_standoffSlot >= 0 && g_standoffApplied != keep) {
            PutStandoff(keep, keep > 0.0f ? "the VR menu keeps the play view, the game's thread was quiet"
                                          : "the VR menu, the game's thread was quiet");
            g_menuHolds.store(true, std::memory_order_relaxed);
        }
        return;
    }
    // The menu let go, but the slot still holds its stop and the game's thread (its camera stopped
    // by that stop) will never look again: the others' want from here (the stuck view of 09:28:13).
    if (mushin::MenuReleaseFromHere(pause, g_menuHolds.load(std::memory_order_relaxed), quiet)) {
        const mushin::SlotWant want = mushin::Arbitrate(g_standoffWant.load(std::memory_order_relaxed),
                                                        MushinSideWant());
        std::lock_guard lock(g_slotMutex);
        if (g_standoffSlot >= 0 && g_standoffApplied != want.scale) {
            PutStandoff(want.scale, "the VR menu let go, its stop still in the slot and the game's thread quiet");
        }
        g_menuHolds.store(false, std::memory_order_relaxed);
    }
}

float FocusScale() { return cutsceneskip::g_focusApplied.load(std::memory_order_relaxed); }

bool CutsceneNow(uint64_t now) {
    const uint64_t scripted = cutsceneskip::g_seenScripted.load(std::memory_order_relaxed);
    return scripted && now - scripted <= 300;
}

bool MenuNow(uint64_t now) {
    const uint64_t menu = cutsceneskip::g_seenMenu.load(std::memory_order_relaxed);
    return menu && now - menu <= 300;
}

}  // namespace tsv::clockslot
