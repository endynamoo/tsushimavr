#pragma once

// The game is closing: from that moment the mod stops calling into the game.
//
// Every close of the game crashed (2026-12-08, WER: c0000005 at GhostOfTsushima.exe+0x409227).
// +0x409227 is a getter of the game's system holder (+0x19AD000, the one NxInput's getter
// +0x409270 also reads), called by the game's own unhandled-exception filter (+0x4401B0, set at
// +0x43E6ED). By then the game had torn its systems down (the holder is null), so the filter
// itself faulted, on the way out of an exception during ExitProcess (the mod's crash report
// could not start its thread: the process was already terminating, and the log says nothing).
// The mod's filter chains to the game's (CrashGuard), so it was the mod that called it.
//
// The guard notes the close as early as the game says so:
// - user32!PostQuitMessage: the game's window procedure posts it on WM_DESTROY (+0x44666B),
//   after DestroyWindow (+0x4513D3); WM_CLOSE (taskkill, the game's own quit) comes to that.
// - ntdll!RtlExitUserProcess (kernel32!ExitProcess): any way out at all.
// - DLL_PROCESS_DETACH at process exit (AsiMain).
// Then: the crash filter no longer calls the game's filter and ends the process quietly (the
// game was closing anyway), the XR thread and the camera threads park, and the present
// callback and the pad injection stop.
// At ExitProcess itself the game is done (its own exit() ran, its saves and files are
// written): the mod marks the start as closed and ends the process there (TerminateProcess
// with the game's exit code), so no DLL detach runs any more: not the mod's teardown (joins,
// unhooks, XR and ViGEm calls with the loader lock held and the other threads gone), nor the
// one whose exception reached the game's filter. no_fast_exit.txt in the
// game folder turns that last step off (the filter still ends a faulting close quietly).

#include <atomic>
#include <cstring>
#include <string>

namespace tsv::exitguard {

enum class Reason : int {
    None = 0,
    PostQuit,       // the game's window was destroyed (WM_DESTROY -> PostQuitMessage)
    ExitProcess,    // ExitProcess / RtlExitUserProcess
    ProcessDetach,  // DLL_PROCESS_DETACH at process exit
};

inline const char* ReasonName(Reason reason) {
    switch (reason) {
        case Reason::PostQuit: return "the game's window closed (PostQuitMessage)";
        case Reason::ExitProcess: return "ExitProcess";
        case Reason::ProcessDetach: return "process detach";
        default: return "none";
    }
}

// The first reason wins; Begin says whether this call was the first.
struct Latch {
    std::atomic<int> reason{0};

    bool Begin(Reason why) {
        if (why == Reason::None) return false;
        int expected = 0;
        return reason.compare_exchange_strong(expected, static_cast<int>(why),
                                              std::memory_order_acq_rel);
    }
    bool Now() const { return reason.load(std::memory_order_acquire) != 0; }
    Reason Why() const { return static_cast<Reason>(reason.load(std::memory_order_acquire)); }
};

// What the crash filter does with an unhandled exception.
enum class FilterStep {
    ReportAndChain,  // in play: report it, then call the filter we replaced (the game's)
    EndQuietly,      // closing: the game's systems are gone; log one line and end the process
};

inline FilterStep Decide(bool exiting) {
    return exiting ? FilterStep::EndQuietly : FilterStep::ReportAndChain;
}

// The process-wide latch.
inline Latch& Global() {
    static Latch latch;
    return latch;
}

// True once the game began closing. Cheap: every path that calls the game checks it first.
inline bool Exiting() {
    return Global().Now();
}

// Notes the close (logs the first reason). Safe from any thread, also under the loader lock.
void Begin(Reason why);

inline constexpr const wchar_t* kNoFastExitFile = L"no_fast_exit.txt";

// Hooks PostQuitMessage and RtlExitUserProcess. Once, early (AsiMain). `dir` is the game
// folder (with its slash).
void Install(const std::wstring& dir);

}  // namespace tsv::exitguard
