// Offline checks for the perf meter (src/core/PerfMeter.h, perf/game-thread) and the throttles
// and caches it led to (src/game/PerfThrottle.h): slots, nested scopes (own time leaves out the
// children), the game thread's and other threads' counts, the switch's word, the 10 s line, the
// meter's own cost, and the once-a-tick gate.
//   build\bin\perf_meter_selftest.exe

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "core/PerfMeter.h"
#include "game/PerfThrottle.h"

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

using namespace tsv::perf;

void Spin(int us) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::microseconds(us);
    while (std::chrono::steady_clock::now() < end) {
    }
}

bool g_second = false;
bool Second() { return g_second; }

void TestSwitch() {
    Check("switch: no file measures", OnFromText(""));
    Check("switch: off stops", !OnFromText("off"));
    Check("switch: off with a newline", !OnFromText("off\r\n"));
    Check("switch: a word in a line", !OnFromText("meter off\n"));
    Check("switch: on measures", OnFromText("on\n"));
    Check("switch: a longer word is not off", OnFromText("offset 3\n") && OnFromText("takeoff"));
}

void TestSlots() {
    Meter& m = Global();
    m.ResetForTest();
    const int a = m.Register("a");
    const int b = m.Register("b");
    Check("slots: new names get new slots", a >= 0 && b >= 0 && a != b);
    std::string copy = "a";
    Check("slots: the same name the same slot (copied)", m.Register(copy.c_str()) == a);
    Check("slots: null is none", m.Register(nullptr) == -1);
}

void TestScopes() {
    Meter& m = Global();
    m.ResetForTest();
    Meter::MarkGameThread();
    const int outer = m.Register("outer");
    const int inner = m.Register("inner");
    {
        Scope o(outer);
        Spin(300);
        {
            Scope i(inner);
            Spin(600);
        }
    }
    const Slot& so = m.At(outer);
    const Slot& si = m.At(inner);
    Check("scopes: one call each", so.calls.load() == 1 && si.calls.load() == 1);
    Check("scopes: the outer total holds the inner", so.total.load() > si.total.load());
    Check("scopes: the outer's own time leaves the inner out",
          so.self.load() + si.self.load() <= so.total.load() + so.total.load() / 50 &&
              so.self.load() < si.self.load());
    // Stopped: nothing counted.
    m.SetOn(false);
    {
        Scope o(outer);
        Spin(50);
    }
    m.SetOn(true);
    Check("scopes: stopped counts nothing", so.calls.load() == 1);
    // A slot of -1 is nothing.
    {
        Scope none(-1);
    }
    Check("scopes: slot -1 is nothing", true);
}

void TestOtherThread() {
    Meter& m = Global();
    m.ResetForTest();
    const int s = m.Register("worker");
    std::thread t([&] {
        Scope w(s);
        Spin(200);
    });
    t.join();
    Check("threads: another thread counts apart", m.At(s).otherCalls.load() == 1 && m.At(s).calls.load() == 0);
}

void TestLine() {
    Meter& m = Global();
    m.ResetForTest();
    m.SetSecondProbe(&Second);
    Meter::MarkGameThread();
    std::string line;
    Check("line: the first tick starts the window", !m.Tick(0, &line) && line.empty());
    Check("line: the meter's own cost was measured", m.ScopeCost() > 0.0);
    const int big = m.Register("big");
    const int small = m.Register("small");
    for (int k = 0; k < 4; ++k) {
        {
            Scope b(big);
            Spin(400);
        }
        g_second = true;
        {
            Scope s(small);
            Spin(100);
        }
        g_second = false;
        Check("line: not before 10 s", !m.Tick(1000 + k, &line));
    }
    // The window's line, as Tick would write it, with the clock's rate measured over a spin.
    const uint64_t t0 = Now();
    const auto w0 = std::chrono::steady_clock::now();
    Spin(2000);
    const double perMs = static_cast<double>(Now() - t0) /
                         (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - w0).count());
    const std::string text = m.Format(perMs, 0.1);
    Check("line: names the ticks", text.find("10 s: 4 ticks") == 0);
    const size_t at = text.find(" big ");
    const size_t at2 = text.find(" small ");
    Check("line: the bigger slot first", at != std::string::npos && at2 != std::string::npos && at < at2);
    Check("line: the second render apart", text.find("second render 0.0") != std::string::npos ||
                                                text.find("second render 0.1") != std::string::npos);
    Check("line: the meter's cost", text.find("the meter itself ~") != std::string::npos);
    Check("line: under 700 characters", text.size() < 700);
    // 10 s later the line comes, and the window starts again.
    Check("line: at 10 s", m.Tick(10001, &line) && line.find("10 s:") == 0);
    Check("line: counts cleared", m.At(big).calls.load() == 0);
    m.SetSecondProbe(nullptr);
    std::printf("  e.g. perf: %s\n", text.c_str());
    std::printf("  one scope ~%.1f ticks\n", m.ScopeCost());
}

// The meter's own cost: 500 scopes (more than a tick's) must cost far under 0.05 ms.
void TestCost() {
    Meter& m = Global();
    m.ResetForTest();
    Meter::MarkGameThread();
    const int s = m.Register("cost");
    const auto w0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 500; ++k) {
        Scope x(s);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - w0).count();
    std::printf("  500 scopes: %.4f ms\n", ms);
    Check("cost: 500 scopes under 0.05 ms", ms < 0.05);
}

void TestRepeatGate() {
    using tsv::perfthrottle::RepeatGate;
    static const char kA[] = "a", kB[] = "b";
    RepeatGate g(250);
    Check("repeat: a new kind checks at once", g.Due(kA, 1000));
    Check("repeat: the same kind again waits", !g.Due(kA, 1001) && !g.Due(kA, 1249));
    Check("repeat: another kind checks at once", g.Due(kB, 1002));
    Check("repeat: the first again after the gap", g.Due(kA, 1250));
    Check("repeat: and waits again", !g.Due(kA, 1300));
    Check("repeat: a clock that went back checks", g.Due(kA, 10));
    // More kinds than it keeps: the oldest is forgotten (and so checks at once again).
    static const char kinds[RepeatGate::kKinds + 1][2] = {};
    RepeatGate h(250);
    for (int i = 0; i <= RepeatGate::kKinds; ++i) h.Due(kinds[i], 5000 + i);
    Check("repeat: the newest kinds are kept", !h.Due(kinds[RepeatGate::kKinds], 5100));
    Check("repeat: the oldest kind was let go", h.Due(kinds[0], 5100));
    RepeatGate z(0);
    Check("repeat: gap 0 always checks", z.Due(kA, 5) && z.Due(kA, 5));
}

}  // namespace

int main() {
    TestSwitch();
    TestSlots();
    TestScopes();
    TestOtherThread();
    TestLine();
    TestCost();
    TestRepeatGate();
    std::printf("perf_meter_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
