// Offline checks for standoffs in VR, the pure part (src/game/StandoffInput.h): which phases
// count, the hold on a still hilt or blade, and the release by a real draw-cut or swing.
//
//   build\bin\standoff_input_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/StandoffChain.h"
#include "game/StandoffInput.h"

using namespace tsv::standoff;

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

void TestConfig() {
    Config c = ParseConfig(false, "");
    Check("config: no file is off", !c.on && c.phases == kAllPhases);
    c = ParseConfig(true, "");
    Check("config: an empty file is on, every phase", c.on && c.phases == kAllPhases);
    c = ParseConfig(true, "phases 2 3\n");
    Check("config: phases 2 3", c.on && c.phases == ((1u << 2) | (1u << 3)));
    c = ParseConfig(true, "phases 4,1");
    Check("config: commas, any order", c.phases == ((1u << 1) | (1u << 4)));
    c = ParseConfig(true, "phases 7");
    Check("config: no phase 7: the default", c.phases == kAllPhases);
    c = ParseConfig(true, "phases 12");
    Check("config: 12 is not a phase: the default", c.phases == kAllPhases);
    c = ParseConfig(true, "phases two");
    Check("config: words: the default", c.phases == kAllPhases);
    c = ParseConfig(true, "phases 3\nsomething else 1");
    Check("config: only the first line", c.phases == (1u << 3));
    c = ParseConfig(true, "hello");
    Check("config: other text: the default", c.on && c.phases == kAllPhases);
    Check("config: by default in Jin's eyes, and only facing enemies", c.firstPerson && !c.anyStart);
    c = ParseConfig(true, "screen\nany\nphases 2, 3");
    Check("config: screen, any and phases on lines of their own",
          !c.firstPerson && c.anyStart && c.phases == ((1u << 2) | (1u << 3)));
    c = ParseConfig(true, "phases 1 screen");
    Check("config: a word ends the list", c.phases == (1u << 1) && !c.firstPerson);
    char text[32];
    PhaseList(kAllPhases, text, sizeof(text));
    Check("config: the list for the log", std::strcmp(text, "0 1 2 3 4 5") == 0);
    PhaseList(1u << 3, text, sizeof(text));
    Check("config: one phase", std::strcmp(text, "3") == 0);
}

void TestWatch() {
    Watch w;
    Watch::State s = w.Update(0, 1000, kAllPhases);
    Check("watch: not before -1 was seen", !s.running && !w.armed());
    s = w.Update(kUnread, 1050, kAllPhases);
    Check("watch: an unread phase arms nothing", !s.running && !w.armed());
    s = w.Update(-1, 1100, kAllPhases);
    Check("watch: -1 arms it", !s.running && w.armed() && s.phaseChanged);
    s = w.Update(2, 1200, kAllPhases);
    Check("watch: a phase starts it", s.running && s.waiting && s.started && s.phaseChanged);
    s = w.Update(2, 1700, kAllPhases);
    Check("watch: runs on", s.running && !s.started && s.sincePhase == 500);
    s = w.Update(4, 1800, 1u << 2);
    Check("watch: a phase outside the wait runs, not waiting", s.running && !s.waiting);
    s = w.Update(2, 1900, 1u << 2);
    Check("watch: back in the wait", s.running && s.waiting);
    s = w.Update(-1, 2000, kAllPhases);
    Check("watch: -1 ends it", !s.running && s.ended);
    s = w.Update(kUnread, 2050, kAllPhases);
    Check("watch: unread is no standoff", !s.running && !s.ended);
    s = w.Update(3, 2100, kAllPhases);
    Check("watch: armed still after an unread image", s.running && s.started);
    s = w.Update(3, 2100 + kLongestMs + 1, kAllPhases);
    Check("watch: too long is stuck", !s.running && s.stuck && s.ended);
    s = w.Update(3, 2100 + kLongestMs + 100, kAllPhases);
    Check("watch: stuck stays off", !s.running && !s.stuck);
    s = w.Update(-1, 2100 + kLongestMs + 200, kAllPhases);
    s = w.Update(1, 2100 + kLongestMs + 300, kAllPhases);
    Check("watch: -1 again clears it", s.running && s.started);
    s = w.Update(6, 2100 + kLongestMs + 400, kAllPhases);
    Check("watch: a phase out of range is none", !s.running);
}

// A standoff's wait at 90 images a second (11 ms), with the hand on the sheathed hilt.
struct Bout {
    Hold hold;
    Input in;
    Output out;
    int releases = 0, holds = 0, early = 0, left = 0, ends = 0;

    Bout() {
        in.now = 10000;
        in.running = in.waiting = true;
        in.stored = true;
    }
    void Once() {
        in.now += 11;
        out = hold.Update(in);
        releases += out.event == Event::Release;
        holds += out.event == Event::Holding;
        early += out.event == Event::TooEarly;
        left += out.event == Event::Left;
        ends += out.event == Event::StrikeEnd;
    }
    void Run(int ms) {
        for (int t = 0; t < ms; t += 11) {
            Once();
        }
    }
    // The hand pulls the hilt away at `rate` cm/s for `ms`, or until a release.
    void Pull(float rate, int ms, bool stopAtRelease = true) {
        in.handSpeed = rate;
        for (int t = 0; t < ms; t += 11) {
            in.pull += rate * 0.011f;
            Once();
            if (stopAtRelease && out.event == Event::Release) {
                break;
            }
        }
        in.handSpeed = 0.0f;
    }
    void TakeHilt() {
        in.handle = true;
        in.handSpeed = 0.0f;
        in.pull = 0.0f;
    }
};

void TestHold() {
    {
        Bout b;
        b.Run(500);
        Check("hold: no hand on the hilt, no Y", !b.out.holdY && b.holds == 0);
        Check("hold: the draw is frozen in a standoff", b.out.freezeDraw);
        b.TakeHilt();
        b.Run(100);
        Check("hold: not before it is still long enough", !b.out.holdY && b.hold.step() == Step::Settle);
        b.Run(150);
        Check("hold: still on the hilt holds Y", b.out.holdY && b.holds == 1);
        b.in.handle = false;
        b.Run(500);
        Check("hold: letting go of the hilt does not release", b.out.holdY && b.releases == 0);
        b.TakeHilt();
        b.Run(100);
        Check("hold: Y still held with the hand back", b.out.holdY && b.holds == 1);
    }
    {
        Bout b;
        b.in.handle = true;
        b.in.handSpeed = 400.0f;  // the hand comes in fast to grab
        b.Run(300);
        Check("hold: a hand moving fast on the hilt is not ready", !b.out.holdY);
        b.in.handSpeed = 50.0f;
        b.Run(250);
        Check("hold: once it is still, it is", b.out.holdY);
    }
    {
        Bout b;
        b.in.waiting = false;
        b.TakeHilt();
        b.Run(500);
        Check("hold: outside the wait, no Y", !b.out.holdY);
        b.in.running = false;
        b.Run(50);
        Check("hold: no standoff, no freeze", !b.out.freezeDraw && !b.out.gameBody);
    }
    {
        Bout b;
        b.in.stored = false;
        b.in.held = true;
        b.in.tipSpeed = 50.0f;
        b.Run(250);
        Check("hold: a drawn blade needs longer", !b.out.holdY);
        b.Run(100);
        Check("hold: a drawn blade held still holds Y", b.out.holdY);
    }
}

void TestRelease() {
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.Pull(500.0f, 300);
        Check("release: a fast draw-cut lets Y go", b.releases == 1 && b.out.letGoY && !b.out.holdY);
        Check("release: the way and the numbers", b.out.way == Way::DrawCut && b.out.speed >= kDrawRate &&
                                                      b.out.travel >= kDrawTravel && b.out.heldMs >= kMinHoldMs);
        Check("release: the game has his body", b.out.gameBody && b.out.freezeDraw);
        Check("release: within the window", b.in.pull < 25.0f);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.Pull(200.0f, 600, false);
        Check("release: a slow draw never releases", b.releases == 0 && b.out.holdY);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.in.handSpeed = 700.0f;
        for (int i = 0; i < 4; ++i) {  // 4 images of 2 cm each: 8 cm, under kDrawTravel
            b.in.pull += 2.0f;
            b.Once();
        }
        b.in.handSpeed = 0.0f;
        b.Run(300);
        Check("release: 8 cm fast is not a draw-cut", b.releases == 0 && b.out.holdY);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.in.pull = 0.0f;
        b.Once();
        b.in.pull = 30.0f;  // one image's jump of the tracking
        b.Once();
        b.Run(100);
        Check("release: one image's jump is not a draw-cut", b.releases == 0);
        b.Pull(500.0f, 300);
        Check("release: a real draw-cut after the jump still is", b.releases == 1);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(200 + 11);  // Y has just gone down
        Check("release: held", b.out.holdY);
        b.Pull(600.0f, 100, false);
        Check("release: too soon after Y went down: ignored", b.releases == 0 && b.early == 1 && b.out.holdY);
        b.Pull(600.0f, 200, false);
        Check("release: told once only", b.early == 1);
    }
    {
        Bout b;
        b.in.stored = false;
        b.in.held = true;
        b.in.tipSpeed = 50.0f;
        b.Run(700);
        b.in.tipSpeed = 1000.0f;
        b.Run(50);
        Check("release: a drawn blade under kSoftSwing does not", b.releases == 0);
        b.in.tipSpeed = 1500.0f;
        b.Once();
        Check("release: a drawn swing at kSoftSwing does", b.releases == 1 && b.out.way == Way::DrawnSwing);
        Check("release: graded soft", std::strcmp(Grade(b.out.way, b.out.speed), "soft") == 0);
        Check("release: perfect is graded", std::strcmp(Grade(Way::DrawnSwing, 2500.0f), "perfect") == 0);
    }
    {
        Bout b;  // the tip not known: the hand's speed at half
        b.in.stored = false;
        b.in.held = true;
        b.Run(700);
        b.in.handSpeed = 650.0f;
        b.Once();
        Check("release: the hand stands in for an unknown tip", b.releases == 1);
    }
    {
        Bout b;  // the hand off the hilt, the sword in the scabbard: a fast hand is not a draw
        b.TakeHilt();
        b.Run(500);
        b.in.handle = false;
        b.Pull(800.0f, 200, false);
        Check("release: no hilt, no draw-cut", b.releases == 0 && b.out.holdY);
    }
}

void TestStrike() {
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.Pull(500.0f, 300);
        b.in.stored = false;
        b.in.handle = false;
        b.Run(static_cast<int>(kStrikeMinMs) - 100);
        Check("strike: the body stays the game's", b.out.gameBody && b.ends == 0);
        b.in.running = b.in.waiting = false;
        b.Run(200);
        Check("strike: ends after the least, once the standoff is over", !b.out.gameBody && b.ends == 1);
        Check("strike: no Y held after", !b.out.holdY);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        b.Pull(500.0f, 300);
        b.in.stored = false;
        b.in.handle = false;
        b.Run(static_cast<int>(kStrikeMaxMs) + 50);
        Check("strike: at most kStrikeMaxMs while the standoff runs on", !b.out.gameBody && b.ends == 1);
        // The chain: the next enemy, a drawn blade held still again.
        b.in.held = true;
        b.in.tipSpeed = 30.0f;
        b.Run(700);
        Check("chain: a still blade holds Y again", b.out.holdY && b.holds == 2);
        b.in.tipSpeed = 1800.0f;
        b.Once();
        Check("chain: a second fast swing releases", b.releases == 2);
    }
    {
        Bout b;
        b.TakeHilt();
        b.Run(500);
        Check("left: held", b.out.holdY);
        b.in.waiting = false;
        b.Once();
        Check("left: the wait ends with Y held: Y up, no strike", b.left == 1 && b.out.letGoY && !b.out.gameBody);
    }
}

Foe At(float dx, float dy, bool allow = true, bool known = true, bool attacking = false) {
    Foe f;
    f.dx = dx;
    f.dy = dy;
    f.flagsKnown = known;
    f.flags = allow ? kAllowStandOff : 0u;
    f.attacking = attacking;
    return f;
}

void TestAhead() {
    const float east = 0.0f;  // looking along +x
    Foe foes[4] = {At(800, 0), At(-800, 0), At(800, 2000), At(500, 100, false)};
    Ahead a = FoesAhead(foes, 4, east);
    Check("ahead: one in front, near and allowed", a.count == 1 && a.nearest == 800.0f);
    Check("ahead: one in front without AllowStandOff is refused", a.refused == 1);
    Check("ahead: no fight", !a.fight);
    a = FoesAhead(foes, 4, 3.14159265f);
    Check("ahead: turned around, the one behind counts", a.count == 1);
    Foe far[1] = {At(2000, 0)};
    Check("ahead: too far", FoesAhead(far, 1, east).count == 0);
    Foe unknown[1] = {At(600, 200, false, false)};
    Check("ahead: flags not readable: counted", FoesAhead(unknown, 1, east).count == 1);
    Foe wide[1] = {At(500, 600)};
    Check("ahead: 50 degrees off is outside the cone", FoesAhead(wide, 1, east).count == 0);
    Foe fight[2] = {At(800, 0), At(-300, 0, true, true, true)};
    Check("ahead: an attacker near is a fight", FoesAhead(fight, 2, east).fight);
    Foe distant[1] = {At(-1500, 0, true, true, true)};
    Check("ahead: an attacker far off is not", !FoesAhead(distant, 1, east).fight);
}

void TestStart() {
    Starter s;
    StartInput in;
    in.now = 1000;
    in.scabbard = true;
    in.stored = true;
    in.ahead.count = 2;
    StartOutput o = s.Update(in);
    Check("start: nothing without the gesture", o.why == StartWhy::None && !o.pressUp && !o.ours);
    in.gesture = true;
    o = s.Update(in);
    Check("start: the thumb beat facing enemies presses D-pad up",
          o.why == StartWhy::Pressed && o.pressUp && o.ours && o.starting);
    in.now += 100;
    o = s.Update(in);
    Check("start: a second beat while starting is the standoff's, no new press",
          o.why == StartWhy::InStandoff && !o.pressUp && o.ours);
    in.gesture = false;
    in.now += 500;
    in.running = true;
    o = s.Update(in);
    Check("start: the game started it", o.started && !o.starting);
    in.gesture = true;
    o = s.Update(in);
    Check("start: a beat in a standoff is its own, no draw", o.why == StartWhy::InStandoff && o.ours && !o.pressUp);
    in.running = false;
    in.gesture = true;
    in.now += 5000;
    o = s.Update(in);
    Check("start: pressed again after it", o.pressUp);
    in.gesture = false;
    in.now += kStartWaitMs + 1;
    o = s.Update(in);
    Check("start: the game said no in time", o.refused && !o.starting);
    in.gesture = true;
    in.ahead.count = 0;
    o = s.Update(in);
    Check("start: nobody in front: nothing", o.why == StartWhy::NoFoe && !o.ours && !o.pressUp);
    in.anyStart = true;
    o = s.Update(in);
    Check("start: 'any' lets the game decide", o.pressUp);
    in.anyStart = false;
    in.now += kStartWaitMs + 1;
    s.Update(StartInput{in.now});
    in.ahead.count = 1;
    in.stored = false;
    o = s.Update(in);
    Check("start: the sword out: not a standoff", o.why == StartWhy::Drawn && !o.ours);
    in.stored = true;
    in.ahead.fight = true;
    o = s.Update(in);
    Check("start: in a fight: not a standoff", o.why == StartWhy::Fight && !o.ours);
    in.ahead.fight = false;
    in.scabbard = false;
    o = s.Update(in);
    Check("start: no scabbard in the hand", o.why == StartWhy::NoScabbard && !o.pressUp);
}

void TestCue() {
    Cue c;
    CueOut o = c.Update(false, true, 1);
    Check("cue: nothing out of a standoff", o.strength == 0.0f);
    o = c.Update(true, true, 0);
    Check("cue: a phase change ticks", o.strength == kPhaseTick && !o.attack);
    o = c.Update(true, false, 0);
    Check("cue: quiet in between", o.strength == 0.0f);
    o = c.Update(true, false, 1);
    Check("cue: an attacker in the ring pulses hard", o.attack && o.strength == kAttackPulse);
    o = c.Update(true, false, 1);
    Check("cue: once per attacker", o.strength == 0.0f);
    o = c.Update(true, true, 2);
    Check("cue: the attack wins over the tick", o.attack);
    c.Update(false, false, 0);
    o = c.Update(true, false, 1);
    Check("cue: a new standoff starts again", o.attack);
}

void TestView() {
    Config c = ParseConfig(true, "");
    Check("view: in a standoff, Jin's eyes", KeepView(c, true, false, false));
    Check("view: while it starts too", KeepView(c, false, true, false));
    Check("view: in the strike", KeepView(c, false, false, true));
    Check("view: not otherwise", !KeepView(c, false, false, false));
    c = ParseConfig(true, "screen");
    Check("view: 'screen' keeps the old screen", !KeepView(c, true, true, true));
    c = ParseConfig(false, "");
    Check("view: off without standoffs.txt", !KeepView(c, true, true, true));
}

// The words of 2026-12-04: the start's sensor and the chain.
void TestChainConfig() {
    Config c = ParseConfig(true, "");
    Check("config: by default the thumb rest, a chain of 3 by taps, any time",
          !c.stickStart && c.chainTap && c.chainMost == 3 && !c.slowOnly);
    c = ParseConfig(true, "stick\nhold chain 2, slowonly");
    Check("config: stick, hold, chain 2, slowonly",
          c.stickStart && !c.chainTap && c.chainMost == 2 && c.slowOnly);
    c = ParseConfig(true, "chain 0");
    Check("config: chain 0: no chain", c.chainMost == 0);
    c = ParseConfig(true, "chain 9");
    Check("config: chain 9 is too many: the default", c.chainMost == kChainMostDefault);
    c = ParseConfig(true, "chain");
    Check("config: chain with no number: the default", c.chainMost == kChainMostDefault);
    c = ParseConfig(true, "chain 5 screen");
    Check("config: chain 5, and the next word still read", c.chainMost == 5 && !c.firstPerson);
}

RestInput Resting(uint64_t now, int rest, int stickTouch = 0) {
    RestInput in;
    in.now = now;
    in.scabbard = true;
    in.stored = true;
    in.rest = rest;
    in.stickTouch = stickTouch;
    return in;
}

void TestRestBeat() {
    {
        RestBeat b;
        RestOutput o = b.Update(Resting(1000, 1));
        Check("rest: the thumb down starts the beat, no start yet", o.resting && !o.fire && o.by == ThumbBy::Rest);
        o = b.Update(Resting(1000 + kRestBeatMs - 1, 1));
        Check("rest: not before the beat", !o.fire);
        o = b.Update(Resting(1000 + kRestBeatMs, 1));
        Check("rest: the beat is complete: the start", o.fire && !o.retry);
        o = b.Update(Resting(1000 + kRestBeatMs + 100, 1));
        Check("rest: once", !o.fire);
        o = b.Update(Resting(1000 + kRestBeatMs + kRestRetryMs, 1));
        Check("rest: again a second later while it stays (no D-pad up went out)", o.fire && o.retry);
        b.Spend();
        o = b.Update(Resting(1000 + kRestBeatMs + 3 * kRestRetryMs, 1));
        Check("rest: spent: no more in this hold", !o.fire && o.resting);
        o = b.Update(Resting(6000, 0));
        Check("rest: the thumb lifted", !o.resting && !o.fire);
        b.Update(Resting(6100, 1));
        o = b.Update(Resting(6100 + kRestBeatMs, 1));
        Check("rest: a new hold starts again", o.fire && !o.retry);
    }
    {
        RestBeat b;
        RestInput in = Resting(1000, 0, 1);
        b.Update(in);
        in.now += 2000;
        Check("rest: with a thumb rest, a touch on the stick does not count", !b.Update(in).fire);
        in = Resting(1000, 1);
        in.scabbard = false;
        b.Update(in);
        in.now += 2000;
        Check("rest: no scabbard in the hand, no start", !b.Update(in).fire);
        in.scabbard = true;
        in.stored = false;
        in.now += 2000;
        b.Update(in);
        in.now += 2000;
        Check("rest: the sword out, no start", !b.Update(in).fire);
    }
    {
        RestBeat b;  // L3 is the owner's test marker: it never starts one, and blocks a moment
        b.Update(Resting(1000, 1));
        RestInput in = Resting(1200, 1);
        in.click = true;
        RestOutput o = b.Update(in);
        Check("rest: L3 while resting is told, and is no start", o.clicked && !o.fire && !o.resting);
        o = b.Update(Resting(1000 + kRestBeatMs, 1));
        Check("rest: blocked after L3, though the beat would be complete", !o.fire);
        o = b.Update(Resting(1200 + kClickBlockMs, 1));
        Check("rest: after the block the beat counts again from zero", o.resting && !o.fire);
        o = b.Update(Resting(1200 + kClickBlockMs + kRestBeatMs, 1));
        Check("rest: and starts after a full beat", o.fire);
    }
    {
        RestBeat b;  // no thumb-rest sensor: the thumb resting on the stick
        RestInput in = Resting(1000, -1, 1);
        in.stick = 0.1f;
        RestOutput o = b.Update(in);
        Check("rest: no sensor: the stick's touch is the thumb", o.resting && o.by == ThumbBy::Stick);
        in.now += kRestBeatMs;
        Check("rest: no sensor: it starts", b.Update(in).fire);
        RestBeat c;
        in = Resting(1000, -1, 1);
        in.stick = 0.6f;  // walking
        c.Update(in);
        in.now += 2000;
        Check("rest: no sensor: a pushed stick is walking, not resting", !c.Update(in).fire);
        RestBeat d;
        in = Resting(1000, -1, 1);
        in.click = true;
        d.Update(in);
        in.now += 2000;
        in.click = true;
        Check("rest: no sensor: a click is never the start", !d.Update(in).fire);
        RestBeat e;
        in = Resting(1000, 0, 1);
        in.stickOnly = true;
        Check("rest: 'stick' uses the stick even with a thumb rest", e.Update(in).by == ThumbBy::Stick);
        in.now += kRestBeatMs;
        Check("rest: 'stick' starts", e.Update(in).fire);
        RestBeat f;
        in = Resting(1000, -1, -1);
        f.Update(in);
        in.now += 2000;
        Check("rest: no sensor at all: never", !f.Update(in).fire);
    }
}

// The right hand at 72 images a second, Jin facing +x (his right is -y).
struct Hand {
    SwingWatch watch;
    uint64_t now = 1000;
    float at[3] = {0.0f, 0.0f, 120.0f};
    float forward[2] = {1.0f, 0.0f};
    bool tracked = true;
    SwingSeen last;
    int swings = 0;

    // Moves at `speed` cm/s along `dir` for `ms`; counts the swings seen.
    void Move(const float dir[3], float speed, uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 14) {
            now += 14;
            for (int i = 0; i < 3; ++i) {
                at[i] += dir[i] * speed * 0.014f;
            }
            const SwingSeen s = watch.Update(now, at, tracked, forward);
            if (s.swing) {
                last = s;
                ++swings;
            }
        }
    }
    void Still(uint64_t ms) {
        const float none[3] = {0, 0, 0};
        Move(none, 0.0f, ms);
    }
};

void TestSwing() {
    const float right[3] = {0.0f, -1.0f, 0.0f};
    const float ahead[3] = {1.0f, 0.0f, 0.0f};
    const float down[3] = {0.0f, 0.0f, -1.0f};
    {
        Hand h;
        h.Move(right, 800.0f, 200);
        Check("swing: a fast hand from the start is not a swing until it slowed", h.swings == 0);
        h.Still(200);
        Check("swing: still: armed", h.watch.armed());
        h.Move(right, 800.0f, 300);
        Check("swing: a fast cut to the right is one swing", h.swings == 1 && h.last.cut &&
                                                             h.last.way == tsv::swingaim::Way::ToRight);
        Check("swing: its speed and travel", h.last.speed >= kChainHand && h.last.travel >= 15.0f);
        h.Move(right, 800.0f, 300);
        Check("swing: one swing is one cut", h.swings == 1);
        h.Still(200);
        h.Move(down, 900.0f, 200);
        Check("swing: after slowing, an overhead cut", h.swings == 2 && h.last.cut &&
                                                       h.last.way == tsv::swingaim::Way::Down);
        h.Still(200);
        h.Move(ahead, 900.0f, 200);
        Check("swing: a thrust is a swing, not a cut", h.swings == 3 && !h.last.cut &&
                                                       h.last.way == tsv::swingaim::Way::Thrust);
        h.Still(200);
        h.Move(right, 300.0f, 400);
        Check("swing: a slow move is no swing", h.swings == 3);
    }
    {
        Hand h;
        h.Still(200);
        const float jump[3] = {0.0f, -40.0f, 0.0f};
        h.now += 14;
        for (int i = 0; i < 3; ++i) {
            h.at[i] += jump[i];
        }
        const SwingSeen s = h.watch.Update(h.now, h.at, true, h.forward);
        Check("swing: a jump of the tracking is no swing", !s.swing);
        h.Still(100);
        h.tracked = false;
        h.Move(right, 900.0f, 200);
        Check("swing: an untracked hand never swings", h.swings == 0);
    }
    {
        Hand h;
        h.forward[0] = h.forward[1] = 0.0f;
        h.Still(200);
        h.Move(ahead, 900.0f, 200);
        Check("swing: Jin's facing not known: any fast swing is a cut",
              h.swings == 1 && h.last.cut && h.last.way == tsv::swingaim::Way::None);
    }
    {
        Hand h;
        h.Still(200);
        h.watch.Disarm();
        h.Move(right, 900.0f, 100);
        Check("swing: disarmed (the draw-cut): not counted", h.swings == 0);
        h.Still(200);
        h.Move(right, 900.0f, 200);
        Check("swing: after slowing it counts", h.swings == 1);
    }
}

SwingSeen ACut() {
    SwingSeen s;
    s.swing = true;
    s.cut = true;
    s.way = tsv::swingaim::Way::ToRight;
    s.speed = 900.0f;
    return s;
}

void TestChain() {
    ChainInput in;
    in.now = 10000;
    in.running = true;
    Chain c;
    in.swing = ACut();
    ChainOutput o = c.Update(in);
    Check("chain: off before the first strike, a swing does nothing", o.event == ChainEvent::None && !o.tapY);
    in.swing = SwingSeen();
    in.released = true;
    o = c.Update(in);
    Check("chain: the first strike arms it", o.event == ChainEvent::Armed && c.step() == ChainStep::Armed && c.active());
    in.released = false;
    in.now += 300;
    in.swing = ACut();
    o = c.Update(in);
    Check("chain: the draw-cut's follow-through is not a cut", !o.tapY && c.step() == ChainStep::Armed);
    in.swing = SwingSeen();
    in.now = 10000 + kChainGapMs;
    o = c.Update(in);
    Check("chain: open after the gap", o.event == ChainEvent::Opened && c.step() == ChainStep::Open && !o.gameBody);
    in.now += 500;
    in.swing = ACut();
    o = c.Update(in);
    Check("chain: a cut taps Y, and the game has his body", o.tapY && o.event == ChainEvent::Cut &&
                                                             o.count == 1 && o.gameBody);
    const uint64_t cut1 = in.now;
    in.now = cut1 + kChainNextMs - 1;
    o = c.Update(in);
    Check("chain: no second cut in the same breath", !o.tapY && o.count == 1 && o.gameBody);
    in.now = cut1 + kChainNextMs;
    o = c.Update(in);
    Check("chain: a quick next cut while the last kill plays", o.tapY && o.count == 2 && o.gameBody);
    in.swing = SwingSeen();
    in.now += kStrikeMinMs;
    o = c.Update(in);
    Check("chain: his body back between kills", c.step() == ChainStep::Open && !o.gameBody);
    in.swing = ACut();
    in.swing.cut = false;
    in.swing.way = tsv::swingaim::Way::Thrust;
    in.now += 100;
    o = c.Update(in);
    Check("chain: a thrust is not a cut", o.event == ChainEvent::Thrust && !o.tapY && o.count == 2);
    in.swing = ACut();
    in.slowOnly = true;
    in.now += 100;
    o = c.Update(in);
    Check("chain: slowonly, the game not slowed: ignored", o.event == ChainEvent::NotSlow && !o.tapY);
    in.slow = true;
    o = c.Update(in);
    Check("chain: slowonly, slowed: the third cut", o.tapY && o.count == 3);
    const uint64_t cut3 = in.now;
    in.now = cut3 + kChainNextMs + 10;
    o = c.Update(in);
    Check("chain: all of it cut: no fourth", !o.tapY && o.count == 3);
    in.swing = SwingSeen();
    in.now = cut3 + kStrikeMinMs;
    o = c.Update(in);
    Check("chain: the last kill keeps his body past its least", o.gameBody && c.step() == ChainStep::Cut);
    in.now = cut3 + kStrikeMaxMs;
    o = c.Update(in);
    Check("chain: done after the last kill", o.event == ChainEvent::Closed && o.end == ChainEnd::AllCut &&
                                             c.step() == ChainStep::Done && !o.gameBody);
    in.swing = ACut();
    in.now += 100;
    o = c.Update(in);
    Check("chain: done: a swing does nothing", !o.tapY && c.active());
    in.running = false;
    o = c.Update(in);
    Check("chain: the standoff over: off", c.step() == ChainStep::Off && !c.active());
    {
        Chain d;  // no next enemy comes
        ChainInput i;
        i.now = 1000;
        i.running = true;
        i.released = true;
        d.Update(i);
        i.released = false;
        i.now += kChainGapMs;
        d.Update(i);
        i.now += kChainIdleMs;
        o = d.Update(i);
        Check("chain: idle: no next enemy came", o.event == ChainEvent::Closed && o.end == ChainEnd::Idle &&
                                                d.step() == ChainStep::Done);
    }
    {
        Chain d;  // no chain skill: the standoff ends after the first kill
        ChainInput i;
        i.now = 1000;
        i.running = true;
        i.released = true;
        d.Update(i);
        i.released = false;
        i.running = false;
        i.now += 200;
        o = d.Update(i);
        Check("chain: the standoff ended while armed", o.end == ChainEnd::StandoffOver && d.step() == ChainStep::Off);
    }
    {
        Chain d;  // the standoff ends during a cut: the kill keeps his body for its least
        ChainInput i;
        i.now = 1000;
        i.running = true;
        i.released = true;
        d.Update(i);
        i.released = false;
        i.now += kChainGapMs;
        d.Update(i);
        i.swing = ACut();
        i.now += 10;
        d.Update(i);
        const uint64_t at = i.now;
        i.swing = SwingSeen();
        i.running = false;
        i.now = at + 100;
        o = d.Update(i);
        Check("chain: ended in a cut: the body stays the game's", o.gameBody);
        i.now = at + kStrikeMinMs;
        o = d.Update(i);
        Check("chain: then given back", !o.gameBody && o.end == ChainEnd::StandoffOver && d.step() == ChainStep::Off);
    }
    {
        Chain d;
        ChainInput i;
        i.now = 1000;
        i.running = true;
        i.released = true;
        i.most = 0;
        d.Update(i);
        Check("chain: chain 0: never", d.step() == ChainStep::Off);
        i.most = 3;
        i.running = false;
        d.Update(i);
        Check("chain: a release after the standoff ended: never", d.step() == ChainStep::Off);
    }
}

}  // namespace

int main() {
    TestAhead();
    TestStart();
    TestCue();
    TestView();
    TestConfig();
    TestWatch();
    TestHold();
    TestRelease();
    TestStrike();
    TestChainConfig();
    TestRestBeat();
    TestSwing();
    TestChain();
    std::printf("standoff_input: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
