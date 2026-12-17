// Offline checks for the perfect dodge's window, widened (src/game/DodgeWindow.h,
// dodge_counter.txt `dodge_window`, docs/DODGE-WINDOW.md).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/DodgeCounter.h"
#include "game/BladeBlock.h"
#include "game/DodgeWindow.h"
#include "game/ParryWindow.h"
#include "game/PoleParry.h"

using namespace tsv::dodgewindow;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

void TestWiden() {
    // Normal difficulty: 0.0833 s = 120 ticks before an impact at 100000.
    const int impact = 100000, start = impact - 120;
    Check("widen: x1.15 makes 120 ticks 138", Widen(start, impact, 1.15f) == impact - 138);
    Check("widen: x1 leaves it", Widen(start, impact, 1.0f) == start);
    Check("widen: the start moves earlier only", Widen(start, impact, 1.15f) < start);
    Check("widen: x0.5 halves it", Widen(start, impact, 0.5f) == impact - 60);
    Check("widen: above 3 is 3", Widen(start, impact, 10.0f) == impact - 360);
    Check("widen: NaN leaves it", Widen(start, impact, std::numeric_limits<float>::quiet_NaN()) == start);
    Check("widen: no start", Widen(kNone, impact, 1.15f) == kNone);
    Check("widen: no impact", Widen(start, kNone, 1.15f) == start);
    Check("widen: a start at or after the impact is left", Widen(impact, impact, 1.15f) == impact &&
                                                              Widen(impact + 5, impact, 1.15f) == impact + 5);
    Check("widen: an absurd length is left", Widen(impact - 61 * kTicksPerSecond, impact, 1.15f) ==
                                                 impact - 61 * kTicksPerSecond);
    Check("widen: near the int's bottom it does not wrap",
          Widen(-2147483000, -2147482000, 3.0f) == -2147483000);
    // Easy: 0.1833 s = 264 ticks -> 303.6 -> 304; with a 0.05 s charm (72) inside: 336 -> 386.4 -> 386.
    Check("widen: easy rounds", Widen(impact - 264, impact, 1.15f) == impact - 304);
    Check("widen: a skill's seconds grow too", Widen(impact - 336, impact, 1.15f) == impact - 386);
}

void TestGrade() {
    Grade g;
    g.perfect = true;
    g.impact = 100000;
    g.gameStart = 100000 - 120;
    g.widenedStart = 100000 - 138;
    g.start = g.widenedStart;
    g.time = 100000 - 130;  // inside the widened, outside the game's
    g.x = 1.15f;
    Check("grade: perfect by the widening", ByWidening(g));
    char text[200];
    Describe(g, text, sizeof(text));
    Check("grade: the line", std::strcmp(text, "perfect (0.090 s before the strike; window x1.15: 0.096 s, "
                                               "the game's 0.083; by the widening)") == 0);
    g.time = 100000 - 100;
    Check("grade: inside the game's own is not by the widening", !ByWidening(g));
    g.perfect = false;
    g.time = 100000 - 446;
    Describe(g, text, sizeof(text));
    Check("grade: not perfect", std::strcmp(text, "not perfect (0.310 s before the strike; window x1.15: 0.096 s, "
                                                  "the game's 0.083)") == 0);
    Check("grade: not perfect is never by the widening", !ByWidening(g));
    Grade none;
    none.perfect = true;
    none.impact = 100000;
    none.time = 100000 - 50;
    none.start = 100000 - 120;  // the game's only (no record of the widening)
    Describe(none, text, sizeof(text));
    Check("grade: without the record the window is the game's", std::strstr(text, "0.083 s, the game's 0.083") != nullptr);
    Check("grade: without the record never by the widening", !ByWidening(none));
    Grade unknown;
    unknown.time = kNone;
    Check("grade: an unknown time still says something", Describe(unknown, text, sizeof(text)) > 0 &&
                                                             std::strstr(text, "not known") != nullptr);
}

void TestSeen() {
    Seen s;
    Check("seen: first", s.First(1, 10, 0xB14EE0));
    Check("seen: again", !s.First(1, 10, 0xB14EE0));
    Check("seen: another caller", s.First(1, 10, 0x8EA7B2));
    Check("seen: another attacker", s.First(2, 10, 0xB14EE0));
    Check("seen: another time", s.First(1, 11, 0xB14EE0));
    for (int i = 0; i < 40; ++i) s.First(100 + i, i, 0);
    Check("seen: forgotten after 32 others", s.First(1, 10, 0xB14EE0));
}

void TestLeast() {
    // The game's 0.050 s (72 ticks) x1.5 is 0.075 s; at least 0.25 s is 360 ticks.
    Check("least: 0.25 s", WidenAtLeast(100000 - 72, 100000, 1.5f, 0.25f) == 100000 - 360);
    Check("least: a wider one stays", WidenAtLeast(100000 - 263, 100000, 1.5f, 0.25f) == Widen(100000 - 263, 100000, 1.5f));
    Check("least: 0 is none", WidenAtLeast(100000 - 72, 100000, 1.5f, 0.0f) == 100000 - 108);
    Check("least: no window stays none", WidenAtLeast(kNone, 100000, 1.5f, 0.25f) == kNone &&
                                             WidenAtLeast(100000 - 72, kNone, 1.5f, 0.25f) == 100000 - 72);
    Check("least: half a second at most", WidenAtLeast(100000 - 72, 100000, 1.0f, 9.0f) == 100000 - 720);
}

void TestFile() {
    using tsv::dodgecounter::Parse;
    using tsv::dodgecounter::Config;
    Check("file: default 1.15", Parse("").window == 1.15f && Config{}.window == kDefault);
    Check("file: dodge_window 1.3", Parse("dodge_window 1.3").window == 1.3f);
    Check("file: dodge_window=1", Parse("dodge_window=1").window == 1.0f);
    Check("file: clamped low", Parse("dodge_window 0.1").window == 0.5f);
    Check("file: clamped high", Parse("dodge_window 9").window == 3.0f);
    Check("file: junk keeps the default", Parse("dodge_window lots").window == 1.15f);
    Check("file: off keeps the window", !Parse("off dodge_window 1.2").on && Parse("off dodge_window 1.2").window == 1.2f);
    Check("file: the window changes the config", !(Parse("dodge_window 1.2") == Parse("")));
    char text[512];
    tsv::dodgecounter::Describe(Parse("dodge_window 1.25"), text, sizeof(text));
    Check("file: described", std::strstr(text, "perfect-dodge window x1.25") != nullptr);
    tsv::dodgecounter::Describe(Parse("off"), text, sizeof(text));
    Check("file: described when off", std::strstr(text, "perfect-dodge window x1.15") != nullptr);
    Check("clamp: limits", Clamp(0.0f) == kLeast && Clamp(5.0f) == kMost && Clamp(1.15f) == 1.15f &&
                               Clamp(std::numeric_limits<float>::infinity()) == kDefault);
}

void TestParry() {
    namespace pw = tsv::parrywindow;
    namespace bl = tsv::blade;
    using tsv::dodgecounter::Parse;
    Check("parry: default 1.2", Parse("").parryWindow == 1.2f && pw::X() == 1.2f);
    Check("parry: parry_window 1.5", Parse("parry_window 1.5").parryWindow == 1.5f);
    Check("parry: clamped", Parse("parry_window 0").parryWindow == 0.5f && Parse("parry_window 7").parryWindow == 3.0f);
    Check("parry: both windows on one line", Parse("dodge_window 1.1 parry_window 1.3").window == 1.1f &&
                                                Parse("dodge_window 1.1 parry_window 1.3").parryWindow == 1.3f);
    Check("parry: changes the config", !(Parse("parry_window 1.3") == Parse("")));
    char text[512];
    tsv::dodgecounter::Describe(Parse("parry_window 1.3"), text, sizeof(text));
    Check("parry: described", std::strstr(text, "perfect parries x1.30 easier") != nullptr);
    // The game's window: Normal's 0.0833 s (120 ticks) x1.2 = 144.
    Check("parry: the game's window x1.2", Widen(100000 - 120, 100000, 1.2f) == 100000 - 144);
    // The mod's thresholds.
    Check("parry: speed /1.2", std::fabs(pw::Speed(1680.0f, 1.2f) - 1400.0f) < 0.01f);
    Check("parry: speed never below the soft one", pw::Speed(900.0f, 1.2f, 840.0f) == 840.0f);
    Check("parry: speed x1 unchanged", pw::Speed(1680.0f, 1.0f) == 1680.0f);
    Check("parry: turn /1.2", std::fabs(pw::Turn(31.5f, 1.2f) - 26.25f) < 0.01f);
    Check("parry: angle x1.2, at most the block's", std::fabs(pw::Angle(35.0f, 1.2f, 45.0f) - 42.0f) < 0.01f &&
                                                          pw::Angle(40.0f, 1.2f, 45.0f) == 45.0f);
    Check("parry: a NaN factor is the default", std::fabs(pw::Speed(1200.0f, NAN) - 1000.0f) < 0.01f);
    // The katana: a swing of 1500 cm/s is not perfect at 1680, perfect at 1680 / 1.2 = 1400.
    Check("parry: 1500 cm/s was soft", bl::ClassifySwing(5.0f, 1500.0f, false, bl::kSoftSwing, bl::kPerfectSwing, 90.0f) ==
                                         bl::Guard::Soft);
    Check("parry: 1500 cm/s is perfect now", bl::ClassifySwing(5.0f, 1500.0f, false, bl::kSoftSwing,
                                                               pw::Speed(bl::kPerfectSwing, 1.2f, bl::kSoftSwing),
                                                               90.0f, 1.2f) == bl::Guard::Perfect);
    // Its angle: 40 degrees off was past 35*1.3... kPerfectOff = 45.5 already caps at kBlock 45.
    Check("parry: the angle eased stays inside the block", bl::ClassifySwing(44.0f, 3000.0f, false, bl::kSoftSwing,
                                                                             bl::kPerfectSwing, 90.0f, 1.2f) ==
                                                           bl::Guard::Perfect);
    // Its turn: 28 degrees was short of 31.5, enough for 26.25.
    Check("parry: a 28 degree turn was not perfect", bl::ClassifySwing(5.0f, 3000.0f, false, bl::kSoftSwing,
                                                                       bl::kPerfectSwing, 28.0f) == bl::Guard::Soft);
    Check("parry: a 28 degree turn is perfect now", bl::ClassifySwing(5.0f, 3000.0f, false, bl::kSoftSwing,
                                                                      bl::kPerfectSwing, 28.0f, 1.2f) ==
                                                        bl::Guard::Perfect);
    Check("parry: a bad ease is 1", bl::ClassifySwing(5.0f, 3000.0f, false, bl::kSoftSwing, bl::kPerfectSwing,
                                                      28.0f, NAN) == bl::Guard::Soft);
    // A pole: perfect_speed 0 (each file's own): its flick /1.2; the default: 100 cm/s.
    bl::PoleParry p;
    pw::PerfectSpeedNow().store(0.0f);
    const bl::PoleParry e = pw::Pole(p, 1.2f);
    Check("parry: a pole's flick /1.2", std::fabs(e.perfectSwing - 375.0f) < 0.01f &&
                                            std::fabs(e.perfectTurn - 8.0f / 1.2f) < 0.01f);
    Check("parry: perfect_speed 0: the file's eased", std::fabs(pw::PerfectSpeedOr(1680.0f, 1.2f, 840.0f) - 1400.0f) < 0.01f);
    pw::PerfectSpeedNow().store(pw::kPerfectSpeed);
    Check("parry: perfect_speed 100 for a pole", pw::Pole(p, 1.2f).perfectSwing == 100.0f);
    Check("parry: perfect_speed 100 for the katana, below the soft one too", pw::PerfectSpeedOr(1680.0f, 2.0f, 840.0f) == 100.0f);
    Check("parry: a 150 cm/s swing with a turn is perfect", bl::ClassifySwing(5.0f, 150.0f, false, bl::kSoftSwing,
                                                                             pw::PerfectSpeedOr(bl::kPerfectSwing, 1.2f, bl::kSoftSwing),
                                                                             40.0f, 1.2f) == bl::Guard::Perfect);
    Check("parry: a 150 cm/s push with no turn is a block", bl::ClassifySwing(5.0f, 150.0f, false, bl::kSoftSwing,
                                                                             pw::PerfectSpeedOr(bl::kPerfectSwing, 1.2f, bl::kSoftSwing),
                                                                             2.0f, 1.2f) == bl::Guard::Block);
    Check("file: perfect_speed default 100", Parse("").perfectSpeed == 100.0f && Parse("perfect_speed 250").perfectSpeed == 250.0f &&
                                                 Parse("perfect_speed 0").perfectSpeed == 0.0f &&
                                                 Parse("perfect_speed 9000").perfectSpeed == 5000.0f);
    Check("file: perfect_speed changes the config", !(Parse("perfect_speed 200") == Parse("")));
    tsv::dodgecounter::Describe(Parse(""), text, sizeof(text));
    Check("file: perfect_speed described", std::strstr(text, "from 100 cm/s") != nullptr);
    // The mod's perfect made the game's.
    const int win[5] = {1000 - 700, 1000 - 120, 1000 - 1460, 1000 - 120, 1000};
    Check("force: a guard started too early goes to the perfect window's start", pw::ForcedStart(100, win, true) == 880);
    Check("force: one inside stays", pw::ForcedStart(950, win, true) == 950);
    Check("force: no intent, no change", pw::ForcedStart(100, win, false) == 100);
    Check("force: no guard time is put in too", pw::ForcedStart(pw::kNone, win, true) == 880);
    const int noPerfect[5] = {300, pw::kNone, 0, pw::kNone, 1000};
    // Live 20:15: Jin has no PerfectReversal, so win[1] is -14400 in every grade: granted.
    {
        const pw::Forced f = pw::ForceGrade(100, noPerfect, true);
        Check("force: no perfect window (no technique): one granted, the last 0.05 s",
              f.granted && f.perfectFrom == 1000 - pw::kGrantTicks && f.start == f.perfectFrom &&
                  f.how == pw::Force::Moved);
        // The game's own test after it (+0x86F2DA..+0x86F308): in [win0, win4], at or after win1.
        Check("force: granted, the game's test says perfect",
              f.start >= noPerfect[0] && f.start <= noPerfect[4] && f.start >= f.perfectFrom);
        Check("force: no technique and no judgment: the game's own (no perfect)",
              !pw::ForceGrade(100, noPerfect, false).granted && pw::ForcedStart(100, noPerfect, false) == 100);
        const int late[5] = {970, pw::kNone, 0, pw::kNone, 1000};  // win0 clamped to now, 30 ticks left
        const pw::Forced g = pw::ForceGrade(100, late, true);
        Check("force: granted never before the parry window's start", g.granted && g.perfectFrom == 970 && g.start == 970);
        const pw::Forced k = pw::ForceGrade(990, noPerfect, true);
        Check("force: granted, a start inside it is kept", k.granted && k.start == 990 && k.how == pw::Force::Kept);
        const int past[5] = {1100, pw::kNone, 0, pw::kNone, 1000};  // now past the strike
        Check("force: past the strike, left", pw::ForceGrade(100, past, true).how == pw::Force::NoWindow &&
                                                  pw::ForceGrade(100, past, true).start == 100);
        const pw::Forced own = pw::ForceGrade(100, win, true);
        Check("force: the game's own window is not granted", !own.granted && own.perfectFrom == 880);
        Check("force: a guard held 30 s (start long before win0) is moved", pw::ForcedStart(1000 - 30 * 1440, win, true) == 880);
    }
    const int noImpact[5] = {300, 880, 0, 880, pw::kNone};
    Check("force: no impact, no change", pw::ForcedStart(100, noImpact, true) == 100);
    pw::Intents in;
    in.Note(0xA000, 1000);
    Check("intent: fresh", in.Take(0xA000, 1500));
    // The game grades one attack several times: the judgment stands for all of that strike.
    Check("intent: not taken by the first grade", in.Claim(0xA000, 1500, 5000, 4900) && in.Claim(0xA000, 1510, 5000, 4950));
    Check("intent: the same strike, its time settling", in.Claim(0xA000, 1520, 5000 + 100, 4960));
    Check("intent: another strike is not", !in.Claim(0xA000, 1530, 5000 + pw::kSameAttackTicks + 1, 4970));
    Check("intent: past its strike, no more", !in.Claim(0xA000, 1540, pw::kNone, 5000 + pw::kAfterStrikeTicks + 1));
    Check("intent: a new judgment, a new strike", (in.Note(0xA000, 1600), in.Claim(0xA000, 1610, 9000, 8900)));
    {
        pw::Intents a;
        pw::Intents::Answer ans;
        Check("answer: none before a judgment", !a.NextAnswer(1000, &ans));
        a.Note(0xD000, 1000);
        Check("answer: none while it waits", !a.NextAnswer(1100, &ans));
        a.Mark(0xD000, 1100, pw::Outcome::Graded);
        a.Mark(0xD000, 1110, pw::Outcome::Forced, true);
        a.Mark(0xD000, 1120, pw::Outcome::Perfect);
        Check("answer: yes at the game's perfect, granted", a.NextAnswer(1120, &ans) && ans.yes && ans.granted &&
                                                               ans.weapon == 0xD000);
        Check("answer: once", !a.NextAnswer(1130, &ans) && !a.NextAnswer(5000, &ans));
        a.Note(0xE000, 2000, true);
        Check("answer: the mod's meeting, none until it runs out", !a.NextAnswer(2000 + pw::kIntentMs, &ans));
        Check("answer: no, never graded (the mod met it)",
              a.NextAnswer(2001 + pw::kIntentMs, &ans) && !ans.yes && ans.byMod && ans.outcome == pw::Outcome::Waiting &&
                  std::strstr(pw::WhyNot(ans.outcome, ans.byMod), "the mod met the hit") != nullptr);
        a.Note(0xF000, 3000);
        a.Mark(0xF000, 3100, pw::Outcome::NoWindow);
        a.Mark(0xF000, 3110, pw::Outcome::Graded);  // a lesser step does not undo it
        Check("answer: no, no parry window", a.NextAnswer(3001 + pw::kIntentMs, &ans) && !ans.yes &&
                                                 ans.outcome == pw::Outcome::NoWindow);
        a.Note(0x1000, 4000);
        a.Mark(0x1000, 4010, pw::Outcome::Plain);
        Check("answer: no at once on the plain parry", a.NextAnswer(4010, &ans) && !ans.yes &&
                                                           ans.outcome == pw::Outcome::Plain);
        Check("answer: a mark for a weapon not judged does nothing", (a.Mark(0x2000, 4020, pw::Outcome::Perfect),
                                                                     !a.NextAnswer(4020, &ans)));
    }
    {
        // Live 2026-12-10 20:39: the reasons, and a judgment again keeping the grades so far.
        pw::Intents a;
        pw::Intents::Answer ans;
        a.NoteAgain(0x3000, 1000);
        Check("again: a first judgment is a new one", a.Seen(0x3000, 1000) == pw::Outcome::Waiting);
        a.Claim(0x3000, 1010, 5000, 4800);
        a.Mark(0x3000, 1020, pw::Outcome::Graded);
        a.Mark(0x3000, 1030, pw::Outcome::Blockable);
        Check("seen: the guard seen", pw::GuardSeen(a.Seen(0x3000, 1030)) && pw::AttackComing(a.Seen(0x3000, 1030)));
        a.NoteAgain(0x3000, 1200, true, true);  // the mod at the hit
        Check("again: the grades so far kept", a.Seen(0x3000, 1200) == pw::Outcome::Blockable);
        Check("again: the strike bound anew", a.Claim(0x3000, 1210, 9000, 8800));
        Check("again: no answer yet", !a.NextAnswer(1300, &ans));
        Check("again: the answer when it runs out, by the mod", a.NextAnswer(1001 + pw::kIntentMs, &ans) && ans.byMod &&
                                                                  ans.outcome == pw::Outcome::Blockable);
        a.NoteAgain(0x3000, 5000);  // answered: a new judgment
        Check("again: after its answer, a new one", a.Seen(0x3000, 5000) == pw::Outcome::Waiting);
        Check("seen: none for a weapon not judged", a.Seen(0x9999, 5000) == pw::Outcome::Waiting &&
                                                        !pw::AttackComing(a.Seen(0x9999, 5000)));
        a.Mark(0x3000, 5010, pw::Outcome::Graded);
        Check("seen: graded, guard down: coming, not seen", pw::AttackComing(a.Seen(0x3000, 5010)) &&
                                                               !pw::GuardSeen(a.Seen(0x3000, 5010)));
        a.Mark(0x3000, 5020, pw::Outcome::GuardUp);
        Check("seen: unblockable is not the guard seen", !pw::GuardSeen(a.Seen(0x3000, 5020)));
        Check("why: unblockable", std::strstr(pw::WhyNot(pw::Outcome::GuardUp, false), "unblockable") != nullptr);
        pw::Intents b4;
        b4.Note(0x4000, 6000, false, false);
        b4.NoteHit(0x4000, 6100);
        Check("why: its hit came, no grade", b4.NextAnswer(6001 + pw::kIntentMs, &ans) && ans.hit && !ans.late &&
                                                 std::strstr(pw::WhyNot(ans.outcome, ans.byMod, ans.hit, ans.late),
                                                             "hit reached Jin") != nullptr);
        pw::Intents b5;
        b5.Note(0x5000, 7000, false, true);
        Check("why: judged in the hit window", b5.NextAnswer(7001 + pw::kIntentMs, &ans) && ans.late &&
                                                   std::strstr(pw::WhyNot(ans.outcome, ans.byMod, ans.hit, ans.late),
                                                               "too late") != nullptr);
        pw::Intents b6;
        b6.Note(0x6000, 8000);
        Check("why: no attack came", b6.NextAnswer(8001 + pw::kIntentMs, &ans) && !ans.hit &&
                                         std::strstr(pw::WhyNot(ans.outcome, ans.byMod, ans.hit, ans.late),
                                                     "no attack") != nullptr);
        Check("why: the mod met it first", std::strstr(pw::WhyNot(pw::Outcome::Waiting, true, true, true),
                                                       "the mod met the hit") != nullptr);
        Check("why: guard down", std::strstr(pw::WhyNot(pw::Outcome::Graded, false), "guard down") != nullptr);
        Check("why: every outcome but perfect has one",
              *pw::WhyNot(pw::Outcome::Blockable, false) && *pw::WhyNot(pw::Outcome::NoWindow, false) &&
                  *pw::WhyNot(pw::Outcome::Forced, false) && *pw::WhyNot(pw::Outcome::Plain, false));
        Check("order: furthest steps", pw::Outcome::Graded < pw::Outcome::GuardUp &&
                                           pw::Outcome::GuardUp < pw::Outcome::Blockable &&
                                           pw::Outcome::Blockable < pw::Outcome::NoWindow);
    }
    // A perfect's guard held until its strike (bout 20:39:28: the window opened 669 ms after LB).
    Check("hold: kept while it is graded and its window shut", pw::PerfectGuardMoreMs(0.5, -1.0, true) == pw::kPerfectKeepMs);
    Check("hold: not for an attack the game is not grading", pw::PerfectGuardMoreMs(0.5, -1.0, false) == 0);
    Check("hold: not past the most", pw::PerfectGuardMoreMs(pw::kPerfectWaitMost, -1.0, true) == 0);
    Check("hold: past the window's opening, a little", pw::PerfectGuardMoreMs(0.7, 0.05, true) >= 100 &&
                                                          pw::PerfectGuardMoreMs(0.7, 0.05, true) <= 101);
    Check("hold: then let go", pw::PerfectGuardMoreMs(0.8, pw::kPerfectAfterOpen, true) == 0);
    Check("hold: past the window's opening, even late", pw::PerfectGuardMoreMs(1.2, 0.0, false) > 0);
    Check("hold: nonsense", pw::PerfectGuardMoreMs(-1.0, -1.0, true) == 0 &&
                                pw::PerfectGuardMoreMs(std::nan(""), -1.0, true) == 0);
    // A parry's guard let go before its strike: again, for a perfect only (20:39:40.227).
    Check("again: a soft parry let go, before the window", pw::MayPressAgainForPerfect(true, false, false, false, 0.8));
    Check("again: not a block", !pw::MayPressAgainForPerfect(true, true, false, false, 0.8));
    Check("again: not while the guard is up", !pw::MayPressAgainForPerfect(true, false, true, false, 0.8));
    Check("again: not in the window", !pw::MayPressAgainForPerfect(true, false, false, true, 0.8));
    Check("again: not just after the press", !pw::MayPressAgainForPerfect(true, false, false, false, 0.2));
    Check("again: not without a press", !pw::MayPressAgainForPerfect(false, false, false, false, 0.8));
    in.Note(0xB000, 1000);
    Check("intent: stale after 1.5 s", !in.Take(0xB000, 1000 + pw::kIntentMs + 1));
    Check("intent: another weapon", !in.Take(0xC000, 1000));
    for (uintptr_t k = 1; k <= 20; ++k) in.Note(0x10000 * k, 2000);
    Check("intent: the newest kept", in.Take(0x10000 * 20, 2100));
    Check("intent: no weapon", !in.Take(0, 2100));
    Check("parry: a pole's angle stays inside its widest guard", e.perfectOff == p.blockOff);
    Check("parry: a pole's leads are left", e.perfectLead == p.perfectLead && e.softLead == p.softLead &&
                                                e.softSwing == p.softSwing);
    // The log: a perfect by the attack's tag, before even the widened start, is not "by the widening".
    Grade g;
    g.perfect = true;
    g.impact = 1000;
    g.gameStart = 880;
    g.widenedStart = 856;
    g.time = 800;
    Check("parry: a tag's perfect is not by the widening", !ByWidening(g));
    g.time = 860;
    Check("parry: inside the widening is", ByWidening(g));
}

}  // namespace

int main() {
    TestWiden();
    TestGrade();
    TestSeen();
    TestLeast();
    TestFile();
    TestParry();
    std::printf("dodge_window_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
