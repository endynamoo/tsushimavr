// Offline checks for the cutscene skip (src/game/CutsceneSkip.h): the settings, the held A
// (hold, cancel, fire once, no fire again until A is let go), the skip's run and where the
// ring goes. docs/CUTSCENE-SKIP.md.
//
//   build\bin\cutscene_skip_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/CutscenePov.h"
#include "game/CutsceneSkip.h"

using namespace tsv::cutsceneskip;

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

void Near(const char* name, float actual, float expected, float tolerance) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.4f expected=%.4f\n", name, actual, expected);
    }
}

constexpr float kDt = 1.0f / 90.0f;  // the XR thread's input frames

// Runs `seconds` of input frames with A as given; counts what came out.
struct Tally {
    int fires = 0;
    int taps = 0;
    int cancels = 0;
    bool keptAll = true;
    bool keptAny = false;
    HoldOutput last;
};

Tally Feed(Hold& hold, bool a, bool cutscene, float seconds, const Settings& settings) {
    Tally t;
    const int frames = static_cast<int>(std::lround(seconds / kDt));
    for (int i = 0; i < frames; ++i) {
        t.last = hold.Update(a, cutscene, kDt, settings);
        t.fires += t.last.fire ? 1 : 0;
        t.taps += t.last.tapA ? 1 : 0;
        t.cancels += t.last.cancelled ? 1 : 0;
        t.keptAll = t.keptAll && t.last.keepA;
        t.keptAny = t.keptAny || t.last.keepA;
    }
    return t;
}

void TestSettings() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("settings: no file is on", s.on && bad == 0);
    Near("settings: hold 2 s by default", s.holdSeconds, 2.0f, 1e-6f);
    Near("settings: x50 by default", s.speed, 50.0f, 1e-6f);
    Check("settings: muted by default", s.mute);
    s = Parse("off\n", &bad);
    Check("settings: off", !s.on && bad == 0);
    s = Parse("OFF\r\n", &bad);
    Check("settings: Off in any case, Windows line ends", !s.on && bad == 0);
    s = Parse("# my settings\nhold 1.5\nspeed 10\nmax 60\nchain 0\nmute 0\ntap 0.2\n", &bad);
    Check("settings: numbers understood", s.on && bad == 0);
    Near("settings: hold", s.holdSeconds, 1.5f, 1e-6f);
    Near("settings: speed", s.speed, 10.0f, 1e-6f);
    Near("settings: max", s.maxSeconds, 60.0f, 1e-6f);
    Near("settings: chain", s.chainSeconds, 0.0f, 1e-6f);
    Near("settings: tap", s.tapSeconds, 0.2f, 1e-6f);
    Check("settings: mute 0 keeps the sound", !s.mute);
    s = Parse("speed 100\nhold 0.1\nfoo 3\nspeed\nhold 2 3\n", &bad);
    Check("settings: out of range and unknown lines are counted", bad == 5);
    Near("settings: and change nothing (speed)", s.speed, 50.0f, 1e-6f);
    Near("settings: and change nothing (hold)", s.holdSeconds, 2.0f, 1e-6f);
    s = Parse("hold 0.6\ntap 0.9\n", &bad);
    Check("settings: a tap never as long as the hold", s.tapSeconds < s.holdSeconds);
}

void TestHold() {
    const Settings settings;

    {
        Hold hold;
        Tally t = Feed(hold, true, false, 3.0f, settings);
        Check("outside a cutscene: A goes to the game", !t.keptAny && t.fires == 0);
        t = Feed(hold, false, false, 0.1f, settings);
        Check("outside a cutscene: nothing on letting go", t.taps == 0 && t.cancels == 0);
    }
    {
        // Hold, fire once, then no fire again while it is still held.
        Hold hold;
        Tally t = Feed(hold, true, true, 1.0f, settings);
        Check("hold: A kept from the game while held", t.keptAll);
        Check("hold: no fire at 1 s", t.fires == 0);
        Near("hold: the ring half full at 1 s", t.last.ring, 0.5f, 0.02f);
        Check("hold: holding", hold.phase() == Phase::Holding);
        t = Feed(hold, true, true, 1.05f, settings);
        Check("hold: fires at 2 s", t.fires == 1);
        Check("hold: fired", hold.phase() == Phase::Fired);
        Near("hold: the ring full", t.last.ring, 1.0f, 1e-6f);
        t = Feed(hold, true, true, 5.0f, settings);
        Check("hold: no fire again while A stays down", t.fires == 0);
        Check("hold: A still kept from the game", t.keptAll);
        t = Feed(hold, true, false, 1.0f, settings);
        Check("hold: kept after the cutscene too, until let go", t.keptAll && t.fires == 0);
        t = Feed(hold, false, false, 0.1f, settings);
        Check("hold: letting go after a fire is no tap and no cancel",
              t.taps == 0 && t.cancels == 0 && !t.keptAny);
        Check("hold: idle again", hold.phase() == Phase::Idle);
        // A new press in the next cutscene starts over.
        t = Feed(hold, true, true, 2.1f, settings);
        Check("hold: a new press fires again", t.fires == 1);
    }
    {
        // Let go early: cancelled, the ring drains.
        Hold hold;
        Feed(hold, true, true, 1.2f, settings);
        Tally t = Feed(hold, false, true, kDt, settings);
        Check("cancel: let go at 1.2 s is a cancel", t.cancels == 1 && t.fires == 0);
        Check("cancel: not a tap", t.taps == 0);
        Check("cancel: A kept that frame (no late press)", t.keptAll);
        const float startRing = t.last.ring;
        Check("cancel: the ring starts to drain", startRing > 0.4f && startRing < 0.6f);
        t = Feed(hold, false, true, 0.2f, settings);
        Check("cancel: the ring drains", t.last.ring < startRing && t.last.ring > 0.0f);
        t = Feed(hold, false, true, 0.3f, settings);
        Near("cancel: and is empty", t.last.ring, 0.0f, 1e-6f);
        Check("cancel: no fire ever", t.fires == 0);
        // The progress itself is 0 at once (the ring is only the picture).
        Near("cancel: progress 0", t.last.progress, 0.0f, 1e-6f);
    }
    {
        // A quick press in a cutscene still reaches the game, as a tap.
        Hold hold;
        Tally t = Feed(hold, true, true, 0.1f, settings);
        Check("tap: kept while down", t.keptAll);
        t = Feed(hold, false, true, kDt, settings);
        Check("tap: sent on letting go", t.taps == 1 && t.cancels == 0 && t.fires == 0);
    }
    {
        // A down from before the cutscene: never a hold, never kept.
        Hold hold;
        Feed(hold, true, false, 0.5f, settings);
        Tally t = Feed(hold, true, true, 3.0f, settings);
        Check("before: A held from play is left to the game", !t.keptAny && t.fires == 0);
        Check("before: passing", hold.phase() == Phase::Passing);
        Feed(hold, false, true, 0.1f, settings);
        t = Feed(hold, true, true, 2.1f, settings);
        Check("before: a new press in the cutscene fires", t.fires == 1);
    }
    {
        // The cutscene ends during the hold: cancelled, and A stays from the game until let go.
        Hold hold;
        Feed(hold, true, true, 1.0f, settings);
        Tally t = Feed(hold, true, false, 2.0f, settings);
        Check("ended: cancelled once", t.cancels == 1 && t.fires == 0);
        Check("ended: A kept until let go (no held A in play)", t.keptAll);
        Check("ended: blocked", hold.phase() == Phase::Blocked);
        t = Feed(hold, true, true, 3.0f, settings);
        Check("ended: no fire from the same press in a new cutscene", t.fires == 0);
        Feed(hold, false, true, 0.1f, settings);
        Check("ended: idle after letting go", hold.phase() == Phase::Idle);
    }
    {
        // Off: A is the game's.
        Settings off;
        off.on = false;
        Hold hold;
        Tally t = Feed(hold, true, true, 3.0f, off);
        Check("off: A goes to the game", !t.keptAny && t.fires == 0);
    }
    {
        // A hitch is no time held.
        Hold hold;
        hold.Update(true, true, kDt, settings);
        const HoldOutput out = hold.Update(true, true, 1.9f, settings);
        Check("hitch: a 1.9 s frame does not fire", !out.fire && out.progress < 0.1f);
    }
    {
        // A custom hold time.
        Settings quick;
        quick.holdSeconds = 1.0f;
        Hold hold;
        Tally t = Feed(hold, true, true, 0.95f, quick);
        Check("hold 1 s: not at 0.95 s", t.fires == 0);
        t = Feed(hold, true, true, 0.1f, quick);
        Check("hold 1 s: at 1 s", t.fires == 1);
    }
}

void TestCutsceneNow() {
    Seen seen;
    Check("now: nothing seen", !CutsceneNow(seen, 10000));
    seen.scripted = 9900;
    Check("now: a scripted image 100 ms ago", CutsceneNow(seen, 10000));
    Check("now: not 400 ms later", !CutsceneNow(seen, 10300));
    seen.gameplay = 9950;
    Check("now: not with a gameplay image after it", !CutsceneNow(seen, 10000));
    seen.gameplay = 0;
    seen.menu = 9950;
    Check("now: not with a menu image after it", !CutsceneNow(seen, 10000));
    Seen movie;
    movie.movie = 9990;
    movie.gameplay = 9995;
    Check("now: a movie playing", CutsceneNow(movie, 10000));
}

void TestRun() {
    const Settings settings;
    {
        // B or the menu button stops a running skip (the owner, bout 156).
        Run run;
        Seen seen;
        seen.scripted = 1000;
        run.Update(true, seen, 1000, settings);
        seen.scripted = 2000;
        RunOutput out = run.Update(false, seen, 2000, settings, true);
        Check("run: B cancels it", out.ended == End::Cancelled && !run.active() && out.scale == 1.0f);
        out = run.Update(false, seen, 2100, settings, false);
        Check("run: and it does not come back by itself", !run.active());
    }
    {
        Run run;
        Seen seen;
        seen.scripted = 1000;
        RunOutput out = run.Update(false, seen, 1000, settings);
        Check("run: nothing without a fire", !run.active() && out.scale == 1.0f);
        out = run.Update(true, seen, 1010, settings);
        Check("run: a fire starts it", out.started && run.active());
        Near("run: the clock sped up", out.scale, 50.0f, 1e-6f);
        seen.scripted = 5000;
        out = run.Update(false, seen, 5000, settings);
        Check("run: goes on through the cutscene", run.active() && out.ended == End::None);
        seen.gameplay = 5100;
        out = run.Update(false, seen, 5100, settings);
        Check("run: ends when the gameplay camera is back", out.ended == End::Gameplay);
        Near("run: the clock back to 1", out.scale, 1.0f, 1e-6f);
        Near("run: its length", run.lastSeconds(), 4.09f, 0.01f);
        // The next scene of the same sequence, within 3 s: skipped too.
        seen.scripted = 6000;
        out = run.Update(false, seen, 6000, settings);
        Check("run: a next scene within 3 s goes on skipping", out.resumed && run.active());
        Near("run: sped up again", out.scale, 50.0f, 1e-6f);
        seen.gameplay = 7000;
        out = run.Update(false, seen, 7000, settings);
        Check("run: and ends with it", out.ended == End::Gameplay);
        seen.scripted = 11000;
        out = run.Update(false, seen, 11000, settings);
        Check("run: a cutscene 4 s later is not skipped by itself", !out.resumed && !run.active());
        Check("run: one fire, one skip", run.skips() == 1);
    }
    {
        Run run;
        Seen seen;
        seen.scripted = 1000;
        run.Update(true, seen, 1000, settings);
        seen.menu = 2000;
        const RunOutput out = run.Update(false, seen, 2000, settings);
        Check("run: the pause menu ends it", out.ended == End::Menu && out.scale == 1.0f);
        seen.scripted = 2500;
        const RunOutput again = run.Update(false, seen, 2500, settings);
        Check("run: no chain after a menu", !again.resumed && !run.active());
    }
    {
        Run run;
        Seen seen;
        seen.scripted = 1000;
        run.Update(true, seen, 1000, settings);
        seen.scripted = 181000;
        RunOutput out = run.Update(false, seen, 181000, settings);
        Check("run: on at 180 s", run.active());
        seen.scripted = 181100;
        out = run.Update(false, seen, 181100, settings);
        Check("run: too long past max", out.ended == End::TooLong && !run.active());
    }
    {
        Run run;
        Seen seen;
        seen.movie = 1000;
        run.Update(true, seen, 1000, settings);
        seen.movie = 1500;
        seen.gameplay = 1500;
        RunOutput out = run.Update(false, seen, 1500, settings);
        Check("run: a movie still playing keeps it on", run.active() && out.ended == End::None);
        seen.gameplay = 2000;
        out = run.Update(false, seen, 2000, settings);
        Check("run: the movie over and play back ends it", out.ended == End::Gameplay);
    }
    {
        Run run;
        Seen seen;
        seen.scripted = 1000;
        run.Update(true, seen, 1000, settings);
        Settings off;
        off.on = false;
        const RunOutput out = run.Update(false, seen, 1100, off);
        Check("run: off ends it at once", out.ended == End::Off && out.scale == 1.0f);
        const RunOutput none = run.Update(true, seen, 1200, off);
        Check("run: off, a fire does nothing", !none.started && !run.active());
    }
    {
        // A gameplay image from before the fire does not end it.
        Run run;
        Seen seen;
        seen.gameplay = 900;
        seen.scripted = 1000;
        run.Update(true, seen, 1000, settings);
        const RunOutput out = run.Update(false, seen, 1050, settings);
        Check("run: an older gameplay image does not end it", run.active() && out.ended == End::None);
    }
}

void TestPlace() {
    const float head[3] = {1.0f, 1.6f, 2.0f};
    const float level[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Quad q = Place(head, level);
    Near("place: ahead", q.centre[2], 2.0f - kDistance, 1e-5f);
    Near("place: below", q.centre[1], 1.6f - kBelow, 1e-5f);
    Near("place: centred", q.centre[0], 1.0f, 1e-5f);
    Near("place: width", q.right[0], kWidth * 0.5f, 1e-5f);
    Near("place: height", q.up[1], kHeight * 0.5f, 1e-5f);
    // Turned 90 degrees left (about +Y): ahead is -X.
    const float s = std::sqrt(0.5f);
    const float left[4] = {0.0f, s, 0.0f, s};
    q = Place(head, left);
    Near("place: head-locked, turned left", q.centre[0], 1.0f - kDistance, 1e-4f);
    Near("place: still ahead on z", q.centre[2], 2.0f, 1e-4f);
    Near("place: right turns too", q.right[2], -kWidth * 0.5f, 1e-4f);
    // Looking down 30 degrees (about +X, negative): the ring goes down with the head.
    const float half = -0.5f * 30.0f * 0.0174532925f;
    const float down[4] = {std::sin(half), 0.0f, 0.0f, std::cos(half)};
    q = Place(head, down);
    Check("place: lower when looking down", q.centre[1] < 1.6f - kBelow);
    // The screen's place is 4:1 on a 16:9 screen.
    Near("screen: 4:1 on 16:9", (kScreenHalfW * 16.0f) / (kScreenHalfH * 9.0f), 4.0f, 0.01f);
    Check("screen: inside the image", kScreenY - kScreenHalfH > -1.0f);
}

void TestPov() {
    namespace pov = tsv::cutscenepov;
    pov::Sample s;
    s.site = 0xA33664;
    s.cinematic = true;
    s.jinRead = true;
    s.headAge = 0.0f;
    s.camera[2] = 100.0f;
    const pov::Settings settings;
    Check("pov: in his eyes", pov::HardReason(s, settings) == pov::Reason::Pov);
    s.skipping = true;
    Check("pov: a skip sends it to the screen",
          pov::HardReason(s, settings) == pov::Reason::Skipping);
    Check("pov: its text",
          std::string(pov::ReasonText(pov::Reason::Skipping)).find("skipping") == 0);
}

}  // namespace

int main() {
    TestSettings();
    TestHold();
    TestCutsceneNow();
    TestRun();
    TestPlace();
    TestPov();
    std::printf("cutscene_skip_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
