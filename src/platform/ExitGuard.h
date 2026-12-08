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
//
// The first fix (64d9a49) still crashed (17:20:15): the hook logged the close and then nothing
// more ran on that thread. Another thread faulted at +0x409227 at the same moment, in the
// game's filter, which was reached without ours writing a line, and WER froze the process.
// So: the hook ends the process at once (one lock-free line, then TerminateProcess), and a
// vectored handler, which runs before any filter, ends the process on a fault once the
// process is ending, or on the game's own teardown fault (EndOnFault).

#include <atomic>
#include <cstdint>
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
    std::atomic<bool> ending{false};  // ExitProcess or the detach, whatever came first

    bool Begin(Reason why) {
        if (why == Reason::None) return false;
        if (why == Reason::ExitProcess || why == Reason::ProcessDetach) {
            ending.store(true, std::memory_order_release);
        }
        int expected = 0;
        return reason.compare_exchange_strong(expected, static_cast<int>(why),
                                              std::memory_order_acq_rel);
    }
    bool Now() const { return reason.load(std::memory_order_acquire) != 0; }
    Reason Why() const { return static_cast<Reason>(reason.load(std::memory_order_acquire)); }
    // The process itself is ending (not only the window).
    bool Ending() const { return ending.load(std::memory_order_acquire); }
};

// A fault, as the guard's vectored handler (the first) sees it.
struct Fault {
    uint32_t code = 0;
    bool inGame = false;          // at an address in GhostOfTsushima.exe
    uint64_t readAddress = ~0ull;  // an access violation's address (else ~0)
    bool holderKnown = false;      // the game's system holder (+0x19AD000) was found
    bool holderNull = false;       // ... and holds nothing now
    bool gameRan = false;          // the game presented frames (its systems were up)
};

inline bool Fatal(uint32_t code) {
    switch (code) {
        case 0xC0000005u:  // access violation
        case 0xC000001Du:  // illegal instruction
        case 0xC0000096u:  // privileged instruction
        case 0xC0000094u:  // integer divide by zero
        case 0xC00000FDu:  // stack overflow
        case 0xC0000374u:  // heap corruption
            return true;
        default:
            return false;
    }
}

// Whether the vectored handler ends the process quietly, before any filter or WER sees it:
// - the process is ending (ExitProcess began) and the fault is fatal, or
// - the game's code read near null while its system holder is empty after the game ran: its
//   systems are gone, the game is closing. That is the crash of every close (2026-12-08):
//   +0x409227 reads [holder]+0x18 with the holder null, in the game's own filter, on another
//   thread than the one in ExitProcess, at the same moment.
inline bool EndOnFault(const Fault& f, bool ending) {
    if (ending && Fatal(f.code)) return true;
    return f.code == 0xC0000005u && f.inGame && f.readAddress < 0x10000 && f.holderKnown &&
           f.holderNull && f.gameRan;
}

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

// The game's system holder (PadInjectGame finds it), for the vectored handler.
void WatchHolder(uintptr_t address);

// The game presented a frame (Probe's present hook): its systems are up.
void NoteGameRan();

inline constexpr const wchar_t* kNoFastExitFile = L"no_fast_exit.txt";

// Hooks PostQuitMessage and RtlExitUserProcess, and adds the vectored handler (EndOnFault).
// Once, early (AsiMain). `dir` is the game
// folder (with its slash).
void Install(const std::wstring& dir);

}  // namespace tsv::exitguard
