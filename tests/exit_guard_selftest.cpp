// Offline checks for the close latch (src/platform/ExitGuard.h).

#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "platform/ExitGuard.h"

using namespace tsv::exitguard;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void TestLatch() {
    Latch latch;
    Check("a new latch is not closing", !latch.Now());
    Check("a new latch has no reason", latch.Why() == Reason::None);
    Check("None does not close", !latch.Begin(Reason::None) && !latch.Now());
    Check("the first reason is first", latch.Begin(Reason::PostQuit));
    Check("then it is closing", latch.Now());
    Check("a later reason is not first", !latch.Begin(Reason::ExitProcess));
    Check("the first reason stays", latch.Why() == Reason::PostQuit);
    Check("detach after that is not first", !latch.Begin(Reason::ProcessDetach));
    Check("still the first reason", latch.Why() == Reason::PostQuit);
}

void TestExitFirst() {
    Latch latch;
    Check("ExitProcess can be first", latch.Begin(Reason::ExitProcess));
    Check("its reason", latch.Why() == Reason::ExitProcess);
}

// Many threads: exactly one of them is first.
void TestRace() {
    for (int round = 0; round < 50; ++round) {
        Latch latch;
        std::vector<std::thread> threads;
        std::vector<int> first(8, 0);
        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&, i] {
                first[i] = latch.Begin(i % 2 ? Reason::ExitProcess : Reason::PostQuit) ? 1 : 0;
            });
        }
        for (std::thread& t : threads) t.join();
        int firsts = 0;
        for (int f : first) firsts += f;
        if (firsts != 1) {
            Check("exactly one thread is first", false);
            return;
        }
    }
    Check("exactly one thread is first (50 rounds)", true);
}

void TestDecide() {
    Check("in play: report and chain to the game's filter",
          Decide(false) == FilterStep::ReportAndChain);
    Check("closing: end quietly, the game's filter is not called",
          Decide(true) == FilterStep::EndQuietly);
}

void TestNames() {
    Check("names: none", std::strcmp(ReasonName(Reason::None), "none") == 0);
    Check("names: ExitProcess", std::strcmp(ReasonName(Reason::ExitProcess), "ExitProcess") == 0);
    Check("names: PostQuit", std::strstr(ReasonName(Reason::PostQuit), "PostQuitMessage"));
    Check("names: detach", std::strcmp(ReasonName(Reason::ProcessDetach), "process detach") == 0);
}

void TestEnding() {
    Latch window;
    window.Begin(Reason::PostQuit);
    Check("the window closing alone is not the process ending", !window.Ending());
    window.Begin(Reason::ExitProcess);
    Check("ExitProcess after the window: ending", window.Ending());
    Check("the first reason stays the window's", window.Why() == Reason::PostQuit);
    Latch exitFirst;
    exitFirst.Begin(Reason::ExitProcess);
    Check("ExitProcess first: ending", exitFirst.Ending());
    Latch detach;
    detach.Begin(Reason::ProcessDetach);
    Check("the detach: ending", detach.Ending());
}

// The fault of every close: +0x409227 reads [null holder]+0x18.
Fault CloseFault() {
    Fault f;
    f.code = 0xC0000005u;
    f.inGame = true;
    f.readAddress = 0x18;
    f.holderKnown = true;
    f.holderNull = true;
    f.gameRan = true;
    return f;
}

void TestEndOnFault() {
    Check("the close's fault ends the process, ending or not", EndOnFault(CloseFault(), false) &&
                                                                    EndOnFault(CloseFault(), true));
    Fault f = CloseFault();
    f.holderNull = false;
    Check("in play (the holder is there): not ended", !EndOnFault(f, false));
    f = CloseFault();
    f.gameRan = false;
    Check("before the first frame (a start crash): not ended", !EndOnFault(f, false));
    f = CloseFault();
    f.holderKnown = false;
    Check("no holder found: not ended in play", !EndOnFault(f, false));
    f = CloseFault();
    f.inGame = false;
    Check("not in the game's code: not ended in play", !EndOnFault(f, false));
    f = CloseFault();
    f.readAddress = 0x7FF612340000ull;
    Check("not near null: not ended in play", !EndOnFault(f, false));
    Fault any;
    any.code = 0xC0000005u;
    Check("any access violation while ending: ended", EndOnFault(any, true));
    Check("the same in play: not ended", !EndOnFault(any, false));
    any.code = 0x40010006u;  // OutputDebugString
    Check("a debug print while ending: not ended", !EndOnFault(any, true));
    any.code = 0xE06D7363u;  // a C++ throw
    Check("a C++ throw while ending: not ended", !EndOnFault(any, true));
    any.code = 0xC00000FDu;
    Check("a stack overflow while ending: ended", EndOnFault(any, true));
}

void TestGlobal() {
    Check("the global latch starts open", !Exiting());
    Check("the global latch closes", Global().Begin(Reason::PostQuit) && Exiting());
}

}  // namespace

int main() {
    TestLatch();
    TestExitFirst();
    TestRace();
    TestDecide();
    TestNames();
    TestEnding();
    TestEndOnFault();
    TestGlobal();
    std::printf("exit_guard_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
