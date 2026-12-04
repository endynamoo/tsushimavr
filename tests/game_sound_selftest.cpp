// Offline checks for the game's own sounds (src/game/GameSoundLogic.h): the settings in
// mushin_sound.txt, the sound probe's window around the game's slow motion, and the focus's
// start and end steps. docs/GAME-SOUND.md.
//
//   build\bin\game_sound_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/GameSoundLogic.h"

using namespace tsv::gamesound;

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

void TestIds() {
    Check("id: Wwise's None is FNV-1 of none", WwiseId("none") == kStateNone);
    Check("id: lower case", WwiseId("None") == kStateNone);
    Check("id: the empty name", WwiseId("") == 2166136261u);
}

void TestSettings() {
    const Settings none = ParseSettings("");
    Check("settings: on by default", none.enabled);
    Check("settings: no events by default", none.startEvent == 0 && none.endEvent == 0);
    Check("settings: the parry's state by default",
          none.stateCount == 1 && none.states[0].group == kParryStateGroup &&
              none.states[0].state == kParryState && none.states[0].priority == 0x50);
    Check("settings: the global object by default", none.object == 4);
    Check("settings: no rtpc by default", none.rtpcCount == 0);
    Check("settings: 15 s at most by default", none.maxMs == 15000);

    const Settings s = ParseSettings(
        "# the probe bout's IDs\r\n"
        "start 0x1A2B3C4D\r\n"
        "end 305419896   # decimal\r\n"
        "rtpc 0xDEADBEEF 1.5\r\n"
        "rtpc @Slowmo_Amount -2\r\n"
        "object 0\r\n"
        "max_ms 8000\r\n");
    Check("settings: start in hex", s.startEvent == 0x1A2B3C4Du);
    Check("settings: end in decimal", s.endEvent == 305419896u);
    Check("settings: two rtpcs", s.rtpcCount == 2);
    Check("settings: the first rtpc", s.rtpcs[0].id == 0xDEADBEEFu && s.rtpcs[0].value == 1.5f);
    Check("settings: an rtpc by name",
          s.rtpcs[1].id == WwiseId("slowmo_amount") && s.rtpcs[1].value == -2.0f);
    Check("settings: object", s.object == 0);
    Check("settings: max_ms", s.maxMs == 8000);
    Check("settings: the default state kept", s.stateCount == 1 &&
                                                   s.states[0].group == kParryStateGroup);
    Check("settings: every line understood", s.errors == 0);

    const Settings st = ParseSettings("state 0x11 0x22\nstate 0x33 0x44 7\n");
    Check("settings: a state line replaces the default",
          st.stateCount == 2 && st.states[0].group == 0x11 && st.states[0].state == 0x22 &&
              st.states[0].priority == 0x50);
    Check("settings: a state's priority", st.states[1].group == 0x33 && st.states[1].priority == 7);

    const Settings ns = ParseSettings("nostate\nstart 9");
    Check("settings: nostate", ns.stateCount == 0 && ns.startEvent == 9 && ns.errors == 0);

    const Settings off = ParseSettings("off\n");
    Check("settings: off", !off.enabled);

    const Settings bad = ParseSettings(
        "start\nstart xyz\nend 0x100000000\nrtpc 5\nrtpc 0 1\nstate 0 1\nmax_ms 5\nfoo 1\n"
        "start 0x10\n");
    Check("settings: bad lines counted", bad.errors == 8);
    Check("settings: a good line after bad ones", bad.startEvent == 0x10);
    Check("settings: a bad state keeps the default", bad.stateCount == 1);

    const Settings many = ParseSettings("rtpc 1 1\nrtpc 2 1\nrtpc 3 1\nrtpc 4 1\nrtpc 5 1\n");
    Check("settings: four rtpcs at most", many.rtpcCount == kMaxRtpcs && many.errors == 1);
}

void TestDrop() {
    DropDetector d;
    Check("drop: normal speed", !d.Update(1.0f));
    Check("drop: a pause is not a drop", !d.Update(0.0f));
    Check("drop: unreadable", !d.Update(NAN));
    Check("drop: still above", !d.Update(0.6f));
    Check("drop: below 0.5", d.Update(0.1f));
    Check("drop: once", !d.Update(0.1f));
    Check("drop: a pause in the slow motion", !d.Update(0.0f));
    Check("drop: still slow after the pause", !d.Update(0.2f));
    Check("drop: climbing back", !d.Update(0.45f));
    Check("drop: back to normal", !d.Update(1.0f));
    Check("drop: a second one", d.Update(0.1f));

    DropDetector fromPause;
    Check("drop: a pause first", !fromPause.Update(0.0f));
    Check("drop: slow right after the start counts", fromPause.Update(0.1f));
}

void TestWindow() {
    Check("window: the drop itself", InWindow(10000, 10000));
    Check("window: 0.5 s before", InWindow(9500, 10000));
    Check("window: 0.5 s after", InWindow(10500, 10000));
    Check("window: too early", !InWindow(9499, 10000));
    Check("window: too late", !InWindow(10501, 10000));
    Check("window: near the clock's start", InWindow(100, 300));

    std::vector<Call> calls;
    auto add = [&](uint64_t ms, CallKind kind, uint32_t id, uint32_t value = 0,
                   float number = 0.0f, uint32_t extra = 0) {
        Call c;
        c.ms = ms;
        c.kind = kind;
        c.id = id;
        c.value = value;
        c.number = number;
        c.extra = extra;
        calls.push_back(c);
    };
    add(9000, CallKind::Event, 0xAAA);                // too early
    add(9600, CallKind::Event, 0xBBB);
    add(9700, CallKind::Rtpc, 0x77, 0, 0.0f);
    add(9800, CallKind::Event, 0xBBB);                // the same event again
    add(10000, CallKind::Push, kParryStateGroup, kParryState, 0.0f, 0x50);
    add(10001, CallKind::State, kParryStateGroup, kParryState);
    add(10050, CallKind::Rtpc, 0x77, 0, 1.0f);        // the RTPC's last value
    add(10100, CallKind::EventName, 0xCCC);
    add(10400, CallKind::Switch, 0x5, 0x6);
    add(11000, CallKind::Event, 0xDDD);               // too late
    const Summary s = Summarize(calls, 10000);
    Check("summary: the calls in the window", s.calls == 8);
    Check("summary: distinct events in order",
          s.events.size() == 2 && s.events[0] == 0xBBB && s.events[1] == 0xCCC);
    Check("summary: an RTPC's last value",
          s.rtpcs.size() == 1 && s.rtpcs[0].id == 0x77 && s.rtpcs[0].value == 1.0f);
    Check("summary: the state", s.states.size() == 1 && s.states[0].group == kParryStateGroup &&
                                    s.states[0].state == kParryState);
    Check("summary: the game's push",
          s.pushes.size() == 1 && s.pushes[0].state == kParryState && s.pushes[0].priority == 0x50);

    CallLog log(4, 2000);
    for (uint64_t t = 1000; t <= 1600; t += 100) {
        Call c;
        c.ms = t;
        log.Add(c);
    }
    Check("log: at most cap calls", log.calls().size() == 4 && log.calls().front().ms == 1300);
    CallLog timed(100, 2000);
    for (uint64_t t = 0; t <= 5000; t += 500) {
        Call c;
        c.ms = t;
        timed.Add(c);
    }
    Check("log: the last two seconds", timed.calls().front().ms == 3000 &&
                                           timed.calls().back().ms == 5000);

    PendingDrops pending;
    pending.Add(10000);
    pending.Add(10300);
    Check("pending: not before the window closes", pending.Ready(10500).empty());
    const auto first = pending.Ready(10501);
    Check("pending: the first once closed", first.size() == 1 && first[0] == 10000);
    Check("pending: the second waits", pending.size() == 1);
    const auto second = pending.Ready(20000);
    Check("pending: the second later", second.size() == 1 && second[0] == 10300);
    Check("pending: none left", pending.size() == 0);
}

void TestFocus() {
    Focus f;
    Check("focus: nothing asked", f.Next(0, 15000) == Step::None);
    f.AskEnd();
    Check("focus: an end without a start does nothing", f.Next(10, 15000) == Step::None);
    f.AskStart(100);
    Check("focus: started", f.Next(110, 15000) == Step::Start && f.active());
    f.AskStart(120);
    Check("focus: a second start does nothing", f.Next(130, 15000) == Step::None);
    Check("focus: still on", f.Next(5000, 15000) == Step::None && f.active());
    f.AskEnd();
    Check("focus: ended", f.Next(5010, 15000) == Step::End && !f.active() && !f.timedOut());
    Check("focus: ended once", f.Next(5020, 15000) == Step::None);

    f.AskStart(6000);
    Check("focus: again", f.Next(6000, 1000) == Step::Start);
    Check("focus: not timed out yet", f.Next(7000, 1000) == Step::None);
    Check("focus: timed out", f.Next(7001, 1000) == Step::End && f.timedOut());
    Check("focus: no restart after a timeout", f.Next(8000, 1000) == Step::None);
    f.AskEnd();
    Check("focus: the late end does nothing", f.Next(8100, 1000) == Step::None);
    f.AskStart(9000);
    Check("focus: a new start after a timeout", f.Next(9000, 1000) == Step::Start &&
                                                    !f.timedOut());

    Focus quick;
    quick.AskStart(0);
    quick.AskEnd();
    Check("focus: a start and end between two images play nothing",
          quick.Next(10, 15000) == Step::None);
}

}  // namespace

int main() {
    TestIds();
    TestSettings();
    TestDrop();
    TestWindow();
    TestFocus();
    std::printf("game_sound_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
