#include "game/FlatFastForwardGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/GameBuild.h"
#include "core/SwitchFiles.h"
#include "game/CutsceneSkipGame.h"
#include "game/FlatFastForward.h"

namespace tsv::flatff {
namespace {

constexpr const wchar_t* kFile = L"flat_ff.txt";

// View::SetPose and the main view's pointer (CameraProbe.cpp kSetPose, kMainView).
constexpr uint32_t kSetPose = 0x8072C0;
constexpr uint32_t kMainView = 0x1EF09D0;

uintptr_t g_base = 0;
SafetyHookMid g_setPoseHook;
std::atomic<uint32_t> g_lastScriptedSite{0};

// The game's thread, each SetPose: what the main view shows, and the clock slot set there
// (cutsceneskip::NoteImage, flat: the skip's slot only).
void OnSetPose(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    if (!view) return;
    const uintptr_t returnAddress = *reinterpret_cast<const uintptr_t*>(ctx.rsp);
    const uintptr_t mainView = *reinterpret_cast<const uintptr_t*>(g_base + kMainView);
    const uint32_t site = returnAddress > g_base && returnAddress - g_base < 0x80000000ull
                              ? static_cast<uint32_t>(returnAddress - g_base)
                              : 0;
    const Kind kind = Classify(view, mainView, site);
    if (kind == Kind::Other) return;
    if (kind == Kind::Scripted) g_lastScriptedSite.store(site, std::memory_order_relaxed);
    cutsceneskip::NoteImage(kind == Kind::Scripted, kind == Kind::Gameplay, kind == Kind::Menu);
}

// --- Input: the pad (XInput, read only) and the keyboard (the game's window in front) -------

struct PadState {
    DWORD packet;
    WORD buttons;
    BYTE lt, rt;
    SHORT lx, ly, rx, ry;
};
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, PadState*);
constexpr WORD kPadA = 0x1000;
constexpr WORD kPadB = 0x2000;

XInputGetStateFn LoadXInput() {
    for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
        if (HMODULE module = LoadLibraryW(name)) {
            if (auto fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(module, "XInputGetState"))) {
                return fn;
            }
        }
    }
    return nullptr;
}

bool GameInFront() {
    DWORD pid = 0;
    const HWND window = GetForegroundWindow();
    if (!window) return false;
    GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

bool KeyDown(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void Run(std::wstring dir) {
    const XInputGetStateFn xinput = LoadXInput();
    Log("flat_ff: pad %s; keys: hold Enter or Space (or the pad's A) to fast-forward, Escape (or "
        "B) stops it",
        xinput ? "read through XInput" : "NOT readable (no XInput)");

    Settings settings;
    std::string lastText = "?";
    bool lastOn = false;
    cutsceneskip::Hold hold;
    cutsceneskip::Run run;
    Auto autoRun;
    Saving saving;
    cutsceneskip::End lastEnded = cutsceneskip::End::None;
    bool muted = false;
    const char* why = "";
    uint32_t site = 0;
    int count = 0;
    double totalSaved = 0.0;
    uint64_t lastRead = 0;
    uint64_t lastProgress = 0;
    const uint64_t start = GetTickCount64();
    LARGE_INTEGER frequency{}, last{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&last);

    for (;;) {
        Sleep(10);
        const uint64_t now = GetTickCount64();
        LARGE_INTEGER time{};
        QueryPerformanceCounter(&time);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        last = time;

        if (now - lastRead >= 500) {
            lastRead = now;
            bool on = false;
            const std::string text = switches::SwitchText(dir, kFile, &on);
            if (text != lastText || on != lastOn) {
                lastText = text;
                lastOn = on;
                int bad = 0;
                settings = Parse(text, &bad);
                if (!on) {
                    settings.mode = Mode::Off;
                    settings.skip.on = false;
                }
                Log("flat_ff: %s; %s (arm %.1f s, hold %.1f s), the game's clock x%.1f (at most "
                    "%.0f s), sound %s; %d lines not understood",
                    on ? "flat_ff.txt" : "flat_ff.txt gone: off", ModeName(settings.mode),
                    settings.armSeconds, settings.skip.holdSeconds, settings.skip.speed, settings.skip.maxSeconds,
                    settings.skip.mute ? "muted" : "kept", bad);
                Log("flat_ff: %s",
                    settings.mode == Mode::Auto
                        ? "auto: every cutscene fast-forwarded once it has run the arm time "
                          "(Escape or B stops it for that cutscene; holding Enter, Space or A "
                          "starts it again)"
                    : settings.mode == Mode::Hold
                        ? "hold: hold Enter, Space or the pad's A in a cutscene to fast-forward; "
                          "Escape or B stops it"
                        : "off: cutscenes play at their speed");
            }
        }

        PadState pad{};
        bool padA = false, padB = false;
        if (xinput) {
            for (DWORD user = 0; user < 4; ++user) {
                if (xinput(user, &pad) == ERROR_SUCCESS) {
                    padA = padA || (pad.buttons & kPadA) != 0;
                    padB = padB || (pad.buttons & kPadB) != 0;
                }
            }
        }
        const bool front = GameInFront();
        const bool a = padA || (front && (KeyDown(VK_RETURN) || KeyDown(VK_SPACE)));
        const bool cancel = padB || (front && KeyDown(VK_ESCAPE));

        const cutsceneskip::Seen seen = cutsceneskip::SeenNow();
        const bool cutscene = cutsceneskip::CutsceneNow(seen, now);
        const cutsceneskip::HoldOutput held =
            hold.Update(a && settings.mode != Mode::Off, cutscene, dt, settings.skip);
        if (held.fire) {
            Log("flat_ff: held %.1f s in a cutscene: fast-forward", settings.skip.holdSeconds);
        }
        const bool autoFire = autoRun.Update(seen, now, run.active(), lastEnded, cancel, settings);
        const cutsceneskip::RunOutput out =
            run.Update(held.fire || autoFire, seen, now, settings.skip, cancel);
        lastEnded = out.ended;
        if (out.started || out.resumed) {
            if (out.started) {
                saving = Saving{};
                why = held.fire ? "held" : "auto";
            }
            site = g_lastScriptedSite.load(std::memory_order_relaxed);
            Log("flat_ff: cutscene %s (%s, camera +0x%X): the game's clock x%.1f until the "
                "gameplay camera is back",
                out.started ? "fast-forwarded" : "goes on, the next scene too", why,
                static_cast<unsigned>(site), settings.skip.speed);
        }
        if (run.active() || out.ended != cutsceneskip::End::None) {
            saving.Add(dt, cutsceneskip::GameScale());
        }
        if (run.active() && now - lastProgress >= 5000) {
            lastProgress = now;
            Log("flat_ff: %.1f s in, the game's time scale %.2f, ~%.0f s of the cutscene passed",
                saving.real, cutsceneskip::GameScale(), saving.game);
        }
        if (out.ended != cutsceneskip::End::None) {
            ++count;
            totalSaved += saving.saved();
            Log("flat_ff: cutscene %d done (%s, camera +0x%X): %.1f s real for ~%.0f s of the "
                "game's time, ~%.0f s saved (%s); ~%.0f s saved this start",
                count, why, static_cast<unsigned>(site), saving.real, saving.game, saving.saved(),
                cutsceneskip::EndText(out.ended), totalSaved);
        }
        cutsceneskip::WantScale(out.scale);

        const bool wantMute = run.active() && settings.skip.mute;
        if (wantMute != muted) {
            muted = wantMute;
            cutsceneskip::MuteForSkip(wantMute);
        }
        cutsceneskip::RecoverMuteOnce(now, start, run.active());
    }
}

}  // namespace

bool Start(const std::wstring& dir, bool safeMode) {
    if (safeMode || !switches::SwitchOn(dir, kFile)) return false;
    // The exact build: SetPose, the main view and the clock are this build's offsets. Here, as
    // the VR start does, so that the hook goes in before the game's first frame.
    if (!build::Check()) {
        Log("flat_ff: NOT started: not the supported game build (%s)", build::PinnedLabel());
        return false;
    }
    if (!cutsceneskip::Available()) {
        Log("flat_ff: NOT started: the game's time-scale slots are not where this build has them");
        return false;
    }
    cutsceneskip::SetFlat(dir);
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    g_setPoseHook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + kSetPose), TSV_PERF_MID(OnSetPose, "FlatFastForwardGame: OnSetPose"));
    if (!g_setPoseHook) {
        Log("flat_ff: NOT started: View::SetPose +0x%X could not be hooked",
            static_cast<unsigned>(kSetPose));
        return false;
    }
    Log("flat_ff: flat_ff.txt is there: View::SetPose +0x%X hooked (the only hook), the cutscene "
        "fast-forward runs on a thread of its own",
        static_cast<unsigned>(kSetPose));
    std::thread([dir] { Run(dir); }).detach();
    return true;
}

}  // namespace tsv::flatff
