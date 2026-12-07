// Offline checks for standoffs in VR, the pure part (src/game/StandoffInput.h): which phases
// count, the hold on a still hilt or blade, and the release by a real draw-cut or swing.
//
//   build\bin\standoff_input_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/StandoffChain.h"
#include "game/StandoffDash.h"
#include "game/StandoffGhost.h"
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
    Check("config: by default the thumb rest, a dash chain of 5, any time",
          !c.stickStart && c.chainTap && c.chainMost == 5 && !c.slowOnly && c.chainDash);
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
    in.most = 3;  // the game's chain (gamechain), as first written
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

// --- The kick (StandoffKick.h) -------------------------------------------------------------

void TestKickConfig() {
    Config c = ParseConfig(true, "");
    Check("kick config: defaults", c.kickWindowMs == 600 && c.slow == 0.2f && c.cutWaitMs == 6000);
    c = ParseConfig(true, "kick window 450\nslow 0.3\ncut wait 2.5\nany");
    Check("kick config: kick window, slow, cut wait",
          c.kickWindowMs == 450 && c.slow == 0.3f && c.cutWaitMs == 2500 && c.anyStart);
    c = ParseConfig(true, "kick window 50 slow 2 cut wait 30");
    Check("kick config: out of range: the defaults",
          c.kickWindowMs == 600 && c.slow == 0.2f && c.cutWaitMs == 6000);
    c = ParseConfig(true, "slow fast cut wait x kick window");
    Check("kick config: not numbers: the defaults",
          c.kickWindowMs == 600 && c.slow == 0.2f && c.cutWaitMs == 6000);
    c = ParseConfig(true, "slowonly slow 0.1");
    Check("kick config: slowonly is not slow", c.slowOnly && c.slow == 0.1f);
}

// A standoff's wait at 90 images a second, for the kick.
struct KickBout {
    Kick kick;
    KickInput in;
    KickOutput out;
    int kicks = 0, slows = 0, cuts = 0, restores = 0, letGo = 0;
    Restore lastRestore = Restore::None;
    KickGrade lastGrade = KickGrade::None;

    KickBout() {
        in.now = 50000;
        in.running = in.waiting = in.scabbard = true;
        in.graded = true;  // these checks are of the graded kick; ungraded below
    }
    void Once() {
        in.now += 11;
        out = kick.Update(in);
        kicks += out.kicked;
        slows += out.slowOn;
        cuts += out.cut;
        letGo += out.letGoY;
        if (out.restored != Restore::None) {
            ++restores;
            lastRestore = out.restored;
        }
        if (out.kicked) {
            lastGrade = out.grade;
        }
        in.attack = in.released = in.strikeOver = false;  // one image each
    }
    void Run(int ms) {
        for (int t = 0; t < ms; t += 11) {
            Once();
        }
    }
    void Attack() {
        in.attack = true;
        in.attackers = 1;
        Once();
    }
    void Click() {
        in.click = true;
        Once();
        in.click = false;
        Once();
    }
};

void TestKickGrades() {
    {
        KickBout b;
        b.Run(1000);
        Check("kick: nothing without a kick, Y not let go, time not slowed",
              b.kicks == 0 && b.letGo == 0 && b.out.scale == 1.0f);
        b.Click();
        Check("kick: before any attack is early, Y up at once",
              b.kicks == 1 && b.lastGrade == KickGrade::Early && b.letGo == 1 && b.slows == 0);
        Check("kick: early, time not slowed", b.out.scale == 1.0f && !b.kick.perfect());
        b.Attack();
        b.Click();
        Check("kick: once a standoff", b.kicks == 1);
    }
    {
        KickBout b;
        b.Run(500);
        b.Attack();
        b.Run(300);
        b.Click();
        Check("kick: 300 ms after the attack is perfect", b.lastGrade == KickGrade::Perfect &&
                                                           b.slows == 1 && b.letGo == 0);
        Check("kick: perfect slows time to the slow scale, Y stays held",
              b.out.scale == 0.2f && b.kick.slowed() && b.kick.perfect());
    }
    {
        KickBout b;
        b.Attack();
        b.Run(800);
        b.Click();
        Check("kick: 800 ms after the attack is late, Y up", b.lastGrade == KickGrade::Late &&
                                                              b.letGo == 1 && b.slows == 0);
    }
    {
        KickBout b;
        b.in.windowMs = 1000;
        b.Attack();
        b.Run(800);
        b.Click();
        Check("kick: the window is tunable (1000 ms)", b.lastGrade == KickGrade::Perfect);
    }
    {
        KickBout b;
        b.Attack();
        b.in.attackers = 0;  // he pulled back: a feint
        b.Run(100);
        b.Click();
        Check("kick: an attack seen but nobody in the ring is a feint, Y up",
              b.lastGrade == KickGrade::Feint && b.letGo == 1 && b.slows == 0);
    }
    {
        KickBout b;
        b.in.stickUp = 0.9f;  // pushed (walking) from before the standoff
        b.Attack();
        b.Run(100);
        Check("kick: a stick already pushed when it starts is no kick", b.kicks == 0);
        b.in.stickUp = 0.0f;
        b.Once();
        b.in.stickUp = 0.8f;
        b.Once();
        Check("kick: a firm push up is a kick (only with kStickKick; the kick is L3)", (b.kicks == 1 && b.out.byStick &&
                                                    b.lastGrade == KickGrade::Perfect) == tsv::mushin::kStickKick);
    }
    {
        KickBout b;
        b.Attack();
        b.in.stickUp = 0.0f;
        b.Once();
        b.in.stickUp = 0.5f;
        b.Run(100);
        Check("kick: a soft push is no kick", b.kicks == 0);
    }
    {
        KickBout b;
        b.in.scabbard = false;
        b.Attack();
        b.Click();
        Check("kick: not without the scabbard held", b.kicks == 0);
        b.in.scabbard = true;
        b.in.waiting = false;
        b.Click();
        Check("kick: not out of the wait", b.kicks == 0);
        b.in.waiting = true;
        b.in.running = false;
        b.Click();
        Check("kick: not out of a standoff", b.kicks == 0);
        b.in.running = true;
        Check("kick: armed in the wait with the scabbard", b.kick.armed(b.in));
        b.in.click = true;  // L3 held down since before: no new press
        b.Once();
        b.Once();
        b.in.click = false;
        b.Once();
        b.Click();
        Check("kick: then it counts", b.kicks == 1 && !b.kick.armed(b.in));
    }
}

void TestKickSlow() {
    {
        KickBout b;
        b.Attack();
        b.Click();
        b.Run(1000);
        b.in.released = true;  // the draw-cut
        b.Once();
        Check("slow: the draw-cut in the slow motion", b.cuts == 1 && b.out.scale == 0.2f);
        b.Run(500);
        b.in.strikeOver = true;
        b.Once();
        Check("slow: time back when the strike is over",
              b.restores == 1 && b.lastRestore == Restore::StrikeOver && b.out.scale == 1.0f);
        b.Run(500);
        Check("slow: and stays back", b.restores == 1 && b.out.scale == 1.0f);
        Check("slow: the chain may follow a perfect kick", b.kick.perfect());
    }
    {
        KickBout b;
        b.Attack();
        b.Click();
        b.in.released = true;
        b.Once();
        b.Run(int(kSlowAfterCutMs) + 50);
        Check("slow: at most kSlowAfterCutMs after the cut",
              b.restores == 1 && b.lastRestore == Restore::AfterCut && b.out.scale == 1.0f);
    }
    {
        KickBout b;
        b.Attack();
        b.Click();
        b.Run(5900);
        Check("slow: still slowed before the cut wait", b.out.scale == 0.2f && b.restores == 0);
        b.Run(200);
        Check("slow: no draw-cut in the cut wait: time back, Y not let go by the kick",
              b.restores == 1 && b.lastRestore == Restore::NoCut && b.out.scale == 1.0f &&
                  b.letGo == 0);
        b.in.released = true;
        b.Once();
        Check("slow: a late cut does not slow it again", b.cuts == 0 && b.out.scale == 1.0f);
    }
    {
        KickBout b;
        b.in.cutWaitMs = 1000;
        b.in.slow = 0.35f;
        b.Attack();
        b.Click();
        Check("slow: the slow scale is tunable", b.out.scale == 0.35f);
        b.Run(1100);
        Check("slow: the cut wait is tunable", b.lastRestore == Restore::NoCut);
    }
    {
        KickBout b;
        b.Attack();
        b.Click();
        b.Run(200);
        b.in.running = false;
        b.Once();
        Check("slow: the standoff ending restores time",
              b.restores == 1 && b.lastRestore == Restore::Ended && b.out.scale == 1.0f);
        Check("slow: and a new standoff starts clean", !b.kick.perfect() && !b.kick.kicked());
    }
    {
        // The cap: a cut wait as long as it goes, and the strike never over.
        KickBout b;
        b.in.cutWaitMs = kCutWaitMostMs;
        b.Attack();
        b.Click();
        b.Run(int(kSlowCapMs) + 50);
        Check("slow: never longer than the cap", b.restores == 1 && b.lastRestore == Restore::Cap &&
                                                     b.out.scale == 1.0f);
    }
}

// No automatic push: with the hold from the start, Y is held at once in the wait, whatever
// the right hand does, and nothing lets it go but a draw-cut.
void TestHoldFromStart() {
    Bout b;
    b.in.fromStart = true;
    b.in.handle = false;
    b.in.handSpeed = 900.0f;  // the right hand moving, not on the hilt
    b.Once();
    Check("from start: Y held at once, the right hand anywhere",
          b.holds == 1 && b.out.holdY && b.hold.step() == Step::Hold);
    b.Run(7000);
    Check("from start: still held 7 s later, no release, no push", b.out.holdY && b.releases == 0);
    b.in.waiting = false;
    b.Once();
    Check("from start: the wait ending lets Y go", b.left == 1 && !b.out.holdY);
    Bout c;
    c.in.fromStart = true;
    c.Once();
    c.Run(400);
    Check("from start: LetGo strikes", c.hold.LetGo(c.in.now) >= 400 && c.hold.step() == Step::Strike);
    c.Once();
    Check("from start: Y not held after LetGo", !c.out.holdY && c.out.gameBody);
    Check("from start: LetGo twice is nothing", c.hold.LetGo(c.in.now) == 0);
    Bout d;
    d.in.fromStart = true;
    d.Run(400);
    d.TakeHilt();
    d.Run(100);
    d.Pull(900.0f, 300);
    Check("from start: the draw-cut still lets Y go", d.releases == 1 && !d.out.holdY);
}

}  // namespace

// Bout 227: the right hand at the hilt with no grip, then a draw, is the release; the view turns
// in the walk-up only and holds once settled; the opponent's tell buzzes once.
void TestTouchRelease() {
    TouchDraw t;
    uint64_t now = 1000;
    const auto step = [&](float reach, float speed, bool tracked = true) {
        now += 11;
        return t.Update(now, reach, speed, tracked);
    };
    bool drew = false;
    for (int i = 0; i < 15; ++i) drew |= step(6.0f, 20.0f);  // resting at the hilt, 165 ms
    Check("touch: resting at the hilt is ready, no draw yet", t.ready() && !drew);
    drew = step(10.0f, 500.0f) || step(20.0f, 600.0f) || step(30.0f, 650.0f);
    Check("touch: drawn away fast is the draw", drew && t.rate() >= kDrawRate && t.travel() >= kTouchTravel);
    TouchDraw pass;
    now = 5000;
    bool passed = false;
    for (int i = 0; i < 3; ++i) {
        now += 11;
        passed |= pass.Update(now, 8.0f, 700.0f, true);  // passing by: 33 ms
    }
    for (int i = 0; i < 5; ++i) {
        now += 11;
        passed |= pass.Update(now, 30.0f + i * 10.0f, 700.0f, true);
    }
    Check("touch: a hand that only passes the hilt does not draw", !passed);
    TouchDraw slow;
    now = 9000;
    for (int i = 0; i < 15; ++i) {
        now += 11;
        slow.Update(now, 5.0f, 10.0f, true);
    }
    bool slowDrew = false;
    for (int i = 0; i < 10; ++i) {
        now += 11;
        slowDrew |= slow.Update(now, 5.0f + i * 3.0f, 150.0f, true);
    }
    Check("touch: a slow draw never releases", !slowDrew);
    TouchDraw far;
    now = 12000;
    for (int i = 0; i < 15; ++i) {
        now += 11;
        far.Update(now, 4.0f, 0.0f, true);
    }
    now += 11;
    Check("touch: out of reach at once after the rest counts as far", far.Update(now, -1.0f, 800.0f, true));
    // In the Hold: the touch draw releases with the sword stored and no grip.
    Bout b;
    b.in.fromStart = true;
    b.Once();
    b.Run(400);
    b.in.touchDraw = true;
    b.in.touchSpeed = 700.0f;
    b.in.touchTravel = 20.0f;
    b.Once();
    Check("touch: the Hold releases on it", b.releases == 1 && b.out.way == Way::DrawCut &&
                                               b.out.speed == 700.0f);
    Bout e;
    e.in.fromStart = true;
    e.Once();
    e.in.touchDraw = true;
    e.Once();
    Check("touch: too early is still too early", e.releases == 0 && e.early == 1);
}

void TestStandoffView() {
    Check("view: a turn to an enemy 90 deg left", std::fabs(TurnToward(0.0f, 0.0f, 500.0f) - 1.5707963f) < 1e-3f);
    Check("view: one straight ahead needs none", TurnToward(0.0f, 500.0f, 10.0f) == 0.0f);
    Check("view: one behind is capped", std::fabs(TurnToward(0.0f, -500.0f, -1.0f)) <= kTurnMost + 1e-4f);
    Check("view: wraps the short way", TurnToward(3.0f, std::cos(-3.0f) * 400.0f, std::sin(-3.0f) * 400.0f) > 0.0f);
    Check("view: the step is rate limited", std::fabs(TurnStep(1.0f, 0.05f) - kTurnRate * 0.05f) < 1e-4f &&
                                                TurnStep(0.01f, 0.05f) == 0.01f &&
                                                TurnStep(-1.0f, 0.05f) < 0.0f && TurnStep(1.0f, 0.0f) == 0.0f);
    Check("view: settled in the wait", Settled(true, 3, 100) && Settled(true, 4, 0));
    Check("view: settled after the walk-up's time", Settled(true, 2, kWalkUpMs) && !Settled(true, 2, 1000));
    Check("view: never out of a standoff", !Settled(false, 3, 99999));
    Foe foes[3];
    foes[0].dx = 3000.0f;  // 30 m ahead: past the start's 15 m, within the wider 40 m
    foes[1].dx = -800.0f;  // behind
    foes[2].dx = 100.0f;
    foes[2].dy = 900.0f;   // 84 deg off
    Check("opponent: the far one ahead", Opponent(foes, 3, true, 0.0f, kFindFar, kFindCone) == 0);
    Check("opponent: none ahead within reach", Opponent(foes + 1, 2, true, 0.0f, kFindFar, kFindCone) == -1);
    Check("opponent: no gaze, the nearest", Opponent(foes, 3, false, 0.0f, kFindFar, kFindCone) == 1);
    TellWatch tell;
    Check("tell: nothing while idle", !tell.Update(100, -1) && !tell.Update(120, -1));
    Check("tell: his move starting buzzes once", tell.Update(140, 0) && !tell.Update(160, 1));
    Check("tell: the census within the quiet time does not buzz again", !tell.Fire(500));
    Check("tell: a new move after the quiet time does", !tell.Update(1700, -1) && tell.Update(1800, 0));
    tell.Reset();
    Check("tell: the census alone buzzes", tell.Fire(5000));
}

// Bout 150: by default every kick slows time; the draw-cut is the timing.
void TestKickUngraded() {
    KickBout b;
    b.in.graded = false;
    b.in.cutWaitMs = kCutWaitDefaultMs;
    b.Run(300);
    b.Click();
    Check("ungraded: a kick before any attack slows time", b.slows == 1 && b.letGo == 0 &&
                                                              b.lastGrade == KickGrade::Perfect);
}

// The dash chain (StandoffDash.h), after bout 153.
void TestDashConfig() {
    Config c = ParseConfig(true, "");
    Check("dash config: the dash chain, 5, dismember 0.35",
          c.chainDash && c.chainMost == 5 && c.dismember > 0.349f && c.dismember < 0.351f);
    c = ParseConfig(true, "gamechain\nchain 3 dismember 0.8");
    Check("dash config: gamechain, chain 3, dismember 0.8",
          !c.chainDash && c.chainMost == 3 && c.dismember > 0.79f && c.dismember < 0.81f);
    c = ParseConfig(true, "dismember 0");
    Check("dash config: dismember 0", c.dismember == 0.0f);
    c = ParseConfig(true, "dismember 1.5 screen");
    Check("dash config: dismember 1.5 is out of range: the default, the next word still read",
          c.dismember > 0.349f && c.dismember < 0.351f && !c.firstPerson);
    c = ParseConfig(true, "dismember");
    Check("dash config: dismember with no number: the default", c.dismember > 0.349f && c.dismember < 0.351f);
}

void TestDashPick() {
    const uintptr_t none[1] = {0};
    // Jin looks along +x (heading 0).
    DashFoe f[6];
    f[0] = {0xA, 500.0f, 0.0f};     // 5 m ahead
    f[1] = {0xB, 300.0f, 100.0f};   // 3.2 m ahead, a little left
    f[2] = {0xC, -200.0f, 0.0f};    // 2 m behind: out of the cone
    f[3] = {0xD, 0.0f, 250.0f};     // 2.5 m to the side, exactly 90 degrees: in
    f[4] = {0xE, 900.0f, 0.0f};     // 9 m: out of reach
    f[5] = {0, 100.0f, 0.0f};       // nobody
    float apart = 0.0f;
    int i = PickNext(f, 6, true, 0.0f, kDashReach, none, 0, &apart);
    Check("dash pick: the nearest in front (90 degrees to the side counts)", i == 3 && apart > 249.0f && apart < 251.0f);
    const uintptr_t struck1[1] = {0xD};
    i = PickNext(f, 6, true, 0.0f, kDashReach, struck1, 1);
    Check("dash pick: no repeat: the next nearest", i == 1);
    const uintptr_t struck2[2] = {0xD, 0xB};
    i = PickNext(f, 6, true, 0.0f, kDashReach, struck2, 2);
    Check("dash pick: then the one 5 m ahead", i == 0);
    const uintptr_t struck3[3] = {0xD, 0xB, 0xA};
    i = PickNext(f, 6, true, 0.0f, kDashReach, struck3, 3);
    Check("dash pick: behind and out of reach are never picked: none", i == -1);
    i = PickNext(f, 6, false, 0.0f, kDashReach, struck3, 3);
    Check("dash pick: with no heading, the one behind is the nearest", i == 2);
    i = PickNext(f, 6, true, 3.14159265f, kDashReach, none, 0);
    Check("dash pick: turned around: the one behind is in front now", i == 2);
    i = PickNext(f, 6, true, 0.0f, 1000.0f, struck3, 3);
    Check("dash pick: a longer reach finds the one 9 m away", i == 4);
    i = PickNext(f, 0, true, 0.0f, kDashReach, none, 0);
    Check("dash pick: nobody", i == -1);
}

void TestDashPull() {
    float jin[2] = {0.0f, 0.0f};
    const float foe[2] = {800.0f, 0.0f};
    float t = 0.0f;
    float out[2];
    int frames = 0;
    while (frames < 200) {
        DashPull(jin, foe, 1.0f / 90.0f, out);
        jin[0] += out[0];
        jin[1] += out[1];
        t += 1.0f / 90.0f;
        ++frames;
        if (foe[0] - jin[0] <= kDashArrive) {
            break;
        }
    }
    Check("dash pull: 8 m to arrival in 0.3 to 0.5 s real", t >= 0.3f && t <= 0.5f && out[1] == 0.0f);
    float near[2] = {foe[0] - 100.0f, 0.0f};
    DashPull(near, foe, 0.011f, out);
    Check("dash pull: no closer than contact", out[0] == 0.0f && out[1] == 0.0f);
    DashPull(jin, foe, 0.5f, out);
    Check("dash pull: a long frame (a hitch) moves nothing", out[0] == 0.0f);
}

SwingSeen Cut() {
    SwingSeen s;
    s.swing = true;
    s.cut = true;
    s.speed = 900.0f;
    return s;
}

void TestDashLife() {
    DashChain d;
    DashInput in;
    in.now = 5000;
    in.most = 3;
    in.swing = Cut();
    DashOutput o = d.Update(in);
    Check("dash life: off before the perfect kill: a swing does nothing", o.event == DashEvent::None && !o.slow && !d.active());
    in.swing = SwingSeen();
    in.released = true;
    in.gameBody = true;
    o = d.Update(in);
    Check("dash life: armed by the perfect kill, the time kept slowed", o.event == DashEvent::Armed && o.slow);
    in.released = false;
    in.now = 5000 + kDashGapMs;
    o = d.Update(in);
    Check("dash life: not open while the game's strike has his body", d.step() == DashStep::Armed);
    in.gameBody = false;
    in.now += 10;
    o = d.Update(in);
    Check("dash life: open after the gap and the body back", o.event == DashEvent::Opened && d.step() == DashStep::Open);
    // A swing with nobody to go to.
    in.now += 100;
    in.swing = Cut();
    Check("dash life: a cut wants a target", d.WantsTarget(in.now, in.swing, in.most));
    o = d.Update(in);
    Check("dash life: no target: no strike", o.event == DashEvent::NoTarget && o.count == 0);
    // A thrust.
    in.now += 100;
    in.swing.cut = false;
    Check("dash life: a thrust wants no target", !d.WantsTarget(in.now, in.swing, in.most));
    o = d.Update(in);
    Check("dash life: a thrust is no strike", o.event == DashEvent::Thrust && o.count == 0);
    // The first strike.
    in.now += 100;
    in.swing = Cut();
    in.target = 0xA;
    in.apart = 500.0f;
    o = d.Update(in);
    Check("dash life: strike 1", o.event == DashEvent::Strike && o.count == 1 && o.target == 0xA &&
                                 d.step() == DashStep::Strike && o.slow);
    const uint64_t s1 = in.now;
    in.swing = SwingSeen();
    in.target = 0;
    in.now = s1 + kDashNextMs - 1;
    o = d.Update(in);
    in.swing = Cut();
    Check("dash life: not the next before kDashNextMs", !d.WantsTarget(in.now, in.swing, in.most));
    in.now = s1 + kDashNextMs;
    Check("dash life: a quick next strike from kDashNextMs", d.WantsTarget(in.now, in.swing, in.most));
    in.target = 0xB;
    o = d.Update(in);
    Check("dash life: strike 2, quick", o.event == DashEvent::Strike && o.count == 2 && o.target == 0xB);
    Check("dash life: the struck are remembered", d.struckCount() == 2 && d.struck()[0] == 0xA && d.struck()[1] == 0xB);
    const uint64_t s2 = in.now;
    in.swing = SwingSeen();
    in.target = 0;
    in.now = s2 + kDashStrikeMs;
    o = d.Update(in);
    Check("dash life: the strike over: open again", d.step() == DashStep::Open && o.slow);
    in.now = s2 + kDashIdleMs - 1;
    o = d.Update(in);
    Check("dash life: still open just under 3 s", d.step() == DashStep::Open);
    // The idle counts from the last strike: a swing just under 3 s after it still strikes.
    in.swing = Cut();
    in.target = 0xC;
    o = d.Update(in);
    Check("dash life: strike 3 just in time", o.event == DashEvent::Strike && o.count == 3);
    const uint64_t s3 = in.now;
    in.now = s3 + kDashNextMs + 10;
    Check("dash life: all struck: no more targets wanted", !d.WantsTarget(in.now, in.swing, in.most));
    in.target = 0;
    o = d.Update(in);
    Check("dash life: all struck: the last strike plays", d.step() == DashStep::Strike && o.event == DashEvent::None);
    in.swing = SwingSeen();
    in.now = s3 + kDashStrikeMs;
    o = d.Update(in);
    Check("dash life: closed once all were struck, the time let go",
          o.event == DashEvent::Closed && o.end == DashEnd::AllStruck && !o.slow && !d.active());
    {
        DashChain e;  // idle: no strike for 3 s after the opening
        DashInput i;
        i.most = 5;
        i.now = 100;
        i.released = true;
        e.Update(i);
        i.released = false;
        i.now += kDashGapMs;
        e.Update(i);
        i.now += kDashIdleMs - 1;
        Check("dash idle: open just under 3 s", e.Update(i).event == DashEvent::None && e.active());
        i.now += 1;
        const DashOutput c = e.Update(i);
        Check("dash idle: closed 3 s after the opening", c.event == DashEvent::Closed && c.end == DashEnd::Idle && !c.slow);
    }
    {
        DashChain e;  // a swing with no target does not keep it alive
        DashInput i;
        i.most = 5;
        i.now = 100;
        i.released = true;
        e.Update(i);
        i.released = false;
        i.now += kDashGapMs;
        e.Update(i);
        const uint64_t open = i.now;
        i.now = open + 2000;
        i.swing = Cut();
        Check("dash idle: a swing at nobody", e.Update(i).event == DashEvent::NoTarget);
        i.swing = SwingSeen();
        i.now = open + kDashIdleMs;
        Check("dash idle: a swing at nobody does not keep it open", e.Update(i).end == DashEnd::Idle);
    }
    {
        DashChain e;  // aborted (Jin died, a menu, a cutscene)
        DashInput i;
        i.most = 5;
        i.now = 100;
        i.released = true;
        e.Update(i);
        i.released = false;
        i.abort = true;
        i.now += 10;
        const DashOutput c = e.Update(i);
        Check("dash abort: closed at once", c.end == DashEnd::Aborted && !e.active());
        i.released = true;
        i.now += 10;
        Check("dash abort: not armed while aborting", e.Update(i).event == DashEvent::None && !e.active());
    }
    {
        DashChain e;  // chain 0: never armed
        DashInput i;
        i.most = 0;
        i.released = true;
        i.now = 100;
        Check("dash: chain 0 never arms", e.Update(i).event == DashEvent::None && !e.active());
    }
    {
        DashChain e;  // the cap
        DashInput i;
        i.most = 5;
        i.now = 100;
        i.released = true;
        e.Update(i);
        i.released = false;
        i.gameBody = true;  // a body never given back
        i.now = 100 + kDashCapMs;
        Check("dash: the cap closes it", e.Update(i).end == DashEnd::Cap);
    }
}

void TestDismemberRoll() {
    DismemberRoll a(12345u), b(12345u), c(54321u);
    bool same = true, differs = false;
    int under = 0;
    float lo = 1.0f, hi = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        float da = 0.0f, db = 0.0f, dc = 0.0f;
        const bool ra = a.Roll(0.35f, &da);
        const bool rb = b.Roll(0.35f, &db);
        c.Roll(0.35f, &dc);
        same = same && ra == rb && da == db;
        differs = differs || da != dc;
        under += ra ? 1 : 0;
        lo = da < lo ? da : lo;
        hi = da > hi ? da : hi;
    }
    Check("dismember: one seed, one sequence", same);
    Check("dismember: another seed, another", differs);
    Check("dismember: about 35% under 0.35", under > 600 && under < 800);
    Check("dismember: draws in [0, 1)", lo >= 0.0f && hi < 1.0f);
    DismemberRoll z(0u);
    float dz = -1.0f;
    z.Roll(0.5f, &dz);
    Check("dismember: seed 0 still rolls", dz >= 0.0f && dz < 1.0f);
    DismemberRoll never(7u), always(7u);
    bool n = false, al = true;
    for (int i = 0; i < 200; ++i) {
        n = n || never.Roll(0.0f);
        al = al && always.Roll(1.0f);
    }
    Check("dismember: chance 0 never, chance 1 always", !n && al);
    DismemberRoll r(99u);
    float first = 0.0f, again = 0.0f;
    r.Roll(0.35f, &first);
    r.Seed(99u);
    r.Roll(0.35f, &again);
    Check("dismember: reseeding repeats it", first == again);
}

// --- The ghost standoff (StandoffGhost.h) ------------------------------------------------

void TestGhostConfig() {
    Config c = ParseConfig(true, "");
    Check("ghost config: on by default", c.ghost);
    c = ParseConfig(true, "noghost");
    Check("ghost config: noghost turns it off", !c.ghost && c.on);
    c = ParseConfig(true, "any\nnoghost chain 3");
    Check("ghost config: with other words", !c.ghost && c.anyStart && c.chainMost == 3);
}

void TestGhostStart() {
    // D-pad up, and no standoff: after kGhostAfterMs the ghost's turn, not the 3 s refusal.
    Starter s;
    StartInput in;
    in.now = 1000;
    in.gesture = true;
    in.scabbard = true;
    in.stored = true;
    in.anyStart = true;
    in.ghostAfterMs = kGhostAfterMs;
    StartOutput o = s.Update(in);
    Check("ghost start: D-pad up first", o.pressUp && s.starting());
    in.gesture = false;
    in.now = 1000 + kGhostAfterMs - 1;
    o = s.Update(in);
    Check("ghost start: still waiting just under 1 s", !o.ghost && !o.refused && s.starting());
    in.now = 1000 + kGhostAfterMs;
    o = s.Update(in);
    Check("ghost start: no standoff in 1 s: the ghost", o.ghost && !o.refused && !s.starting());
    in.now += 5000;
    o = s.Update(in);
    Check("ghost start: once", !o.ghost && !o.refused);
    // The game's own begins within the second: no ghost.
    Starter s2;
    in.now = 1000;
    in.gesture = true;
    o = s2.Update(in);
    in.gesture = false;
    in.now = 1500;
    in.running = true;
    o = s2.Update(in);
    Check("ghost start: the game's standoff began: no ghost", o.started && !o.ghost);
    // noghost: the old 3 s refusal, only logged.
    Starter s3;
    in.running = false;
    in.ghostAfterMs = 0;
    in.now = 1000;
    in.gesture = true;
    o = s3.Update(in);
    in.gesture = false;
    in.now = 1000 + kGhostAfterMs;
    o = s3.Update(in);
    Check("ghost start: noghost: no ghost at 1 s", !o.ghost && !o.refused);
    in.now = 1000 + kStartWaitMs;
    o = s3.Update(in);
    Check("ghost start: noghost: refused at 3 s", o.refused && !o.ghost);
    // Refused at once: archers (no AllowStandOff) or a fight.
    Ahead a;
    a.refused = 2;
    Check("ghost start: enemies who do not allow it: the ghost at once",
          RefusedAtStart(true, StartWhy::NoFoe, a) == GhostWhy::NotAllowed);
    Check("ghost start: noghost: nothing", RefusedAtStart(false, StartWhy::NoFoe, a) == GhostWhy::None);
    Check("ghost start: a fight: the ghost", RefusedAtStart(true, StartWhy::Fight, Ahead()) == GhostWhy::Fight);
    Check("ghost start: nobody at all: no ghost", RefusedAtStart(true, StartWhy::NoFoe, Ahead()) == GhostWhy::None);
    Check("ghost start: D-pad up is not refused", RefusedAtStart(true, StartWhy::Pressed, a) == GhostWhy::None);
    Check("ghost start: no scabbard: no ghost", RefusedAtStart(true, StartWhy::NoScabbard, a) == GhostWhy::None);
    Check("ghost start: the sword out: no ghost", RefusedAtStart(true, StartWhy::Drawn, a) == GhostWhy::None);
    // FoesAhead counts an archer without AllowStandOff as refused.
    Foe archer;
    archer.dx = 600.0f;
    archer.flagsKnown = true;
    archer.flags = 0;
    const Ahead seen = FoesAhead(&archer, 1, 0.0f);
    Check("ghost start: an archer in front is refused, not counted", seen.count == 0 && seen.refused == 1);
}

GhostInput GhostIdle(uint64_t now) {
    GhostInput in;
    in.now = now;
    in.on = true;
    in.stored = true;
    in.scabbard = true;
    in.slow = 0.2f;
    in.cutWaitMs = 3000;
    in.opponentCm = 500.0f;
    return in;
}

// Bout 229 (17:31:05): a ghost standoff began on an opponent 21.2 m away, banned LB for the
// game, and the enemy walked up and hit Jin; it lasted 41.6 s.
void TestGhostRangeAndRules() {
    Config c = ParseConfig(true, "");
    Check("ghost range: 10 m by default", c.ghostRangeCm == kGhostRangeDefault && c.ghostRangeCm == 1000.0f);
    c = ParseConfig(true, "ghost range 6 chain 2");
    Check("ghost range: set in metres", c.ghostRangeCm == 600.0f && c.chainMost == 2 && c.ghost);
    c = ParseConfig(true, "ghost range 99");
    Check("ghost range: out of range ignored", c.ghostRangeCm == kGhostRangeDefault);
    c = ParseConfig(true, "ghost range 1");
    Check("ghost range: too short ignored", c.ghostRangeCm == kGhostRangeDefault);
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        in.opponentCm = 2120.0f;  // bout 229
        GhostOutput o = g.Update(in);
        Check("ghost range: 21.2 m is refused", o.event == GhostEvent::Refused &&
                                                     o.refused == GhostRefuse::TooFar && !g.active() &&
                                                     o.scale == 1.0f);
        in.opponentCm = -1.0f;
        o = g.Update(in);
        Check("ghost range: no opponent is refused", o.event == GhostEvent::Refused &&
                                                          o.refused == GhostRefuse::NoOpponent && !g.active());
        in.opponentCm = 1000.0f;
        o = g.Update(in);
        Check("ghost range: at the range it begins", o.event == GhostEvent::Began && g.active());
        in.rangeCm = 600.0f;
        Ghost g2;
        in.opponentCm = 700.0f;
        o = g2.Update(in);
        Check("ghost range: the setting narrows it", o.event == GhostEvent::Refused && !g2.active());
    }
    {
        // Before the kick: not struck (the game's LB is Jin's); the kick: struck.
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        Check("ghost rules: waiting is not struck", g.active() && !g.struck());
        Check("ghost rules: LB for the game while it waits", !OwnRulesHold(true, false, false, g.struck()));
        in.now = 1500;
        in.click = true;
        g.Update(in);
        Check("ghost rules: the kick is struck", g.struck() && OwnRulesHold(true, false, false, g.struck()));
    }
    {
        // A draw-cut before the kick is struck too.
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1200;
        in.stored = false;
        in.held = true;
        in.handSpeed = 450.0f;
        g.Update(in);
        Check("ghost rules: the draw-cut is struck", g.struck());
    }
    {
        // The opponent attacks before the kick: over.
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 3000;
        in.opponentAttacks = true;
        const GhostOutput o = g.Update(in);
        Check("ghost ends: the opponent attacks first", o.event == GhostEvent::Ended &&
                                                           o.end == GhostEnd::Attacked && !g.active());
    }
    {
        // Began for a fight: attacks were coming already, it stays.
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::Fight;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1100;
        in.opponentAttacks = true;
        const GhostOutput o = g.Update(in);
        Check("ghost ends: a fight's attack does not end it", o.event == GhostEvent::None && g.active());
    }
    {
        // After the kick an attack does not end it (the draw-cut answers it).
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1500;
        in.click = true;
        g.Update(in);
        in.now = 1600;
        in.opponentAttacks = true;
        const GhostOutput o = g.Update(in);
        Check("ghost ends: an attack after the kick keeps it", o.event == GhostEvent::None && g.active());
    }
    Check("ghost ends: the wait is 8 s", kGhostWaitMs == 8000);
}

void TestGhostLife() {
    Ghost g;
    GhostInput in = GhostIdle(1000);
    GhostOutput o = g.Update(in);
    Check("ghost life: off without a reason", o.event == GhostEvent::None && !g.active() && o.scale == 1.0f);
    in.begin = GhostWhy::NoStart;
    in.on = false;
    o = g.Update(in);
    Check("ghost life: noghost: never begins", !g.active());
    in.on = true;
    in.gameStandoff = true;
    o = g.Update(in);
    Check("ghost life: not while the game's runs", !g.active());
    in.gameStandoff = false;
    o = g.Update(in);
    Check("ghost life: begins", o.event == GhostEvent::Began && o.why == GhostWhy::NoStart && g.active() &&
                                     g.kickArmed() && o.scale == 1.0f);
    in.begin = GhostWhy::None;
    // The kick: L3 down, once.
    in.now = 1500;
    in.click = true;
    o = g.Update(in);
    Check("ghost life: the kick slows", o.event == GhostEvent::Kicked && o.kickPush && o.scale == 0.2f &&
                                            g.step() == GhostStep::Slow && !g.kickArmed());
    in.now = 1520;
    o = g.Update(in);
    Check("ghost life: a held L3 is one kick", o.event == GhostEvent::None && o.scale == 0.2f);
    in.click = false;
    // A slow draw is no cut.
    in.now = 2000;
    in.stored = false;
    in.held = true;
    in.handSpeed = 100.0f;
    o = g.Update(in);
    Check("ghost life: a slow draw is no strike", o.event == GhostEvent::None && !o.strike);
    // An untracked hand is no cut.
    in.handSpeed = 1.0e9f;
    o = g.Update(in);
    Check("ghost life: an untracked hand is no strike", !o.strike);
    // The draw-cut.
    in.now = 2100;
    in.handSpeed = 450.0f;
    o = g.Update(in);
    Check("ghost life: the draw-cut strikes", o.event == GhostEvent::DrawCut && o.strike && !o.kickByDrawCut &&
                                                  g.step() == GhostStep::Chain && o.scale == 0.2f);
    // The chain opens on that image and lives; the ghost stays.
    in.now = 2120;
    in.chainActive = true;
    o = g.Update(in);
    Check("ghost life: no second strike of its own", !o.strike && g.active());
    in.now = 5000;
    in.chainActive = false;
    o = g.Update(in);
    Check("ghost life: over with the chain", o.event == GhostEvent::Ended && o.end == GhostEnd::ChainOver &&
                                                  !g.active() && o.scale == 1.0f);
}

void TestGhostEnds() {
    // No kick and no draw-cut.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NotAllowed;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1000 + kGhostWaitMs - 1;
        GhostOutput o = g.Update(in);
        Check("ghost ends: waiting just under 10 s", g.active());
        in.now = 1000 + kGhostWaitMs;
        o = g.Update(in);
        Check("ghost ends: no kick in 10 s", o.event == GhostEvent::Ended && o.end == GhostEnd::NoKick);
    }
    // A kick and no draw-cut.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::Fight;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1100;
        in.click = true;
        g.Update(in);
        in.click = false;
        in.now = 1100 + 2999;
        GhostOutput o = g.Update(in);
        Check("ghost ends: slowed until the cut wait", g.step() == GhostStep::Slow && o.scale == 0.2f);
        in.now = 1100 + 3000;
        o = g.Update(in);
        Check("ghost ends: no draw-cut in the cut wait", o.event == GhostEvent::Ended && o.end == GhostEnd::NoCut &&
                                                             o.scale == 1.0f);
    }
    // A kick without the scabbard held is none.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.scabbard = false;
        in.now = 1100;
        in.click = true;
        GhostOutput o = g.Update(in);
        Check("ghost ends: no kick without the scabbard", o.event == GhostEvent::None && g.step() == GhostStep::Wait);
    }
    // A draw-cut before any kick strikes too.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1200;
        in.stored = false;
        in.held = true;
        in.handSpeed = 900.0f;
        GhostOutput o = g.Update(in);
        Check("ghost ends: a draw-cut before the kick strikes", o.strike && o.kickByDrawCut && o.scale == 0.2f);
        // The chain never opened (no target): over after the grace.
        in.now = 1500;
        o = g.Update(in);
        Check("ghost ends: no chain seen: over", o.event == GhostEvent::Ended && o.end == GhostEnd::ChainOver);
    }
    // The game's own begins late: it takes over.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.now = 1300;
        in.gameStandoff = true;
        GhostOutput o = g.Update(in);
        Check("ghost ends: the game's standoff takes over", o.event == GhostEvent::Ended &&
                                                               o.end == GhostEnd::GameStandoff);
    }
    // Death, a menu, a cutscene; standoffs.txt removed.
    {
        Ghost g;
        GhostInput in = GhostIdle(1000);
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.abort = true;
        GhostOutput o = g.Update(in);
        Check("ghost ends: aborted", o.event == GhostEvent::Ended && o.end == GhostEnd::Aborted);
        in.abort = false;
        in.begin = GhostWhy::NoStart;
        g.Update(in);
        in.begin = GhostWhy::None;
        in.on = false;
        o = g.Update(in);
        Check("ghost ends: off", o.event == GhostEvent::Ended && o.end == GhostEnd::Off);
    }
}

void TestGhostDash() {
    // The ghost's draw-cut opens the dash chain and is its first strike, on one image.
    DashChain d;
    DashInput in;
    in.now = 9000;
    in.most = 5;
    in.open = true;
    in.force = true;
    Check("ghost dash: the forced strike wants a target while off", d.WantsTarget(in.now, SwingSeen(), in.most, true));
    Check("ghost dash: no force, no swing: no target", !d.WantsTarget(in.now, SwingSeen(), in.most, false));
    in.target = 0xA1;
    in.apart = 600.0f;
    DashOutput o = d.Update(in);
    Check("ghost dash: opened and struck at once", o.event == DashEvent::Strike && o.count == 1 &&
                                                       o.target == 0xA1 && o.slow &&
                                                       d.step() == DashStep::Strike);
    // A hard swing after it strikes the next, not the same one.
    in.open = in.force = false;
    in.target = 0;
    in.now += kDashNextMs;
    SwingSeen cut;
    cut.swing = true;
    cut.cut = true;
    cut.speed = 700.0f;
    Check("ghost dash: the next swing wants a target", d.WantsTarget(in.now, cut, in.most, false));
    DashFoe foes[2];
    foes[0].who = 0xA1;
    foes[0].dx = 100.0f;
    foes[1].who = 0xA2;
    foes[1].dx = 400.0f;
    const int pick = PickNext(foes, 2, true, 0.0f, kDashReach, d.struck(), d.struckCount());
    Check("ghost dash: the next is not the one struck", pick == 1);
    in.swing = cut;
    in.target = 0xA2;
    o = d.Update(in);
    Check("ghost dash: strike 2", o.event == DashEvent::Strike && o.count == 2 && o.target == 0xA2);
    // A forced strike with nobody: no target, the chain stays open for swings.
    DashChain e;
    in = DashInput();
    in.now = 100;
    in.most = 5;
    in.open = in.force = true;
    o = e.Update(in);
    Check("ghost dash: no target: open, no strike", o.event == DashEvent::NoTarget && e.step() == DashStep::Open &&
                                                        o.count == 0);
    // Opened without a strike (force off): Opened.
    DashChain f;
    in = DashInput();
    in.now = 100;
    in.most = 5;
    in.open = true;
    o = f.Update(in);
    Check("ghost dash: opened alone", o.event == DashEvent::Opened && f.step() == DashStep::Open);
    // Never on an abort, never with chain 0.
    DashChain g;
    in.abort = true;
    o = g.Update(in);
    Check("ghost dash: not on an abort", !g.active());
    in.abort = false;
    in.most = 0;
    o = g.Update(in);
    Check("ghost dash: not with most 0", !g.active());
    // An old chain's count does not stop a new forced one.
    DashChain h;
    in = DashInput();
    in.now = 100;
    in.most = 1;
    in.open = in.force = true;
    in.target = 0xB1;
    h.Update(in);
    in.open = in.force = false;
    in.target = 0;
    in.now += kDashStrikeMs;
    o = h.Update(in);
    Check("ghost dash: all struck: closed", o.event == DashEvent::Closed && !h.active());
    Check("ghost dash: a new forced strike after it wants a target", h.WantsTarget(in.now, SwingSeen(), 1, true));
    in.open = in.force = true;
    in.target = 0xB2;
    in.now += 10;
    o = h.Update(in);
    Check("ghost dash: a new chain strikes again", o.event == DashEvent::Strike && o.count == 1 && o.target == 0xB2);
}

// `strike own` (the owner, 2026-12-06: "The standoff can be fixed if we follow the same rules as
// Mushin where we don't use animations, we just dash at and slice, but without Mushin").
void TestStrikeOwnConfig() {
    Check("strike own: the default", ParseConfig(true, "").strikeOwn);
    Check("strike own: strike game brings the game's strike back",
          !ParseConfig(true, "strike game").strikeOwn);
    Check("strike own: strike own", ParseConfig(true, "strike game strike own").strikeOwn);
    const Config c = ParseConfig(true, "strike dive chain 3");
    Check("strike own: an unknown strike word is ignored, the next word still read",
          c.strikeOwn && c.chainMost == 3);
    Check("strike own: with gamechain still own", ParseConfig(true, "gamechain").strikeOwn);
}

void TestHoldOwn() {
    // The draw-cut keeps Y held (no game strike), Jin's body stays the player's, and the hand
    // may draw again.
    Bout b;
    b.in.fromStart = true;
    b.in.own = true;
    b.Run(400);
    b.TakeHilt();
    b.Run(100);
    Check("hold own: Y held, the draw frozen in the wait", b.out.holdY && b.out.freezeDraw);
    b.Pull(900.0f, 300);
    Check("hold own: the draw-cut is a release of the mod's own",
          b.releases == 1 && b.out.own && b.out.way == Way::DrawCut);
    Check("hold own: Y stays held, no Y up", b.out.holdY && !b.out.letGoY);
    Check("hold own: the game has not his body", !b.out.gameBody);
    Check("hold own: the draw by hand is free again", !b.out.freezeDraw);
    Check("hold own: the step", b.hold.step() == Step::Own);
    Check("hold own: LetGo does nothing (no game strike)",
          b.hold.LetGo(b.in.now) == 0 && b.hold.step() == Step::Own);
    b.Run(1000);
    Check("hold own: still held while the game waits", b.out.holdY && !b.out.gameBody);
    b.in.waiting = false;
    b.Once();
    Check("hold own: the wait over: Y up, OwnEnd, not capped",
          b.out.event == Event::OwnEnd && b.out.letGoY && !b.out.holdY && !b.out.capped);
    Check("hold own: no StrikeEnd, no Left", b.ends == 0 && b.left == 0);
    Check("hold own: no game body after it", !b.out.gameBody);
    b.Once();
    Check("hold own: off after it", b.hold.step() == Step::Off && !b.out.holdY);
    // Still waiting kOwnHoldMs after the strike: Y goes up, capped.
    Bout c;
    c.in.fromStart = true;
    c.in.own = true;
    c.Run(400);
    c.TakeHilt();
    c.Pull(900.0f, 300);
    Check("hold own: released", c.releases == 1);
    bool capped = false;
    for (int t = 0; t < static_cast<int>(kOwnHoldMs) + 50 && !capped; t += 11) {
        c.Once();
        capped = c.out.event == Event::OwnEnd && c.out.capped && c.out.letGoY;
    }
    Check("hold own: at kOwnHoldMs Y goes up (capped)", capped);
    // The standoff ending clears the hand's freedom for the next one.
    c.in.running = c.in.waiting = false;
    c.Once();
    c.in.running = c.in.waiting = true;
    c.Once();
    Check("hold own: the next standoff freezes the draw again", c.out.freezeDraw);
    // Without own: unchanged, the game's strike.
    Bout d;
    d.in.fromStart = true;
    d.Run(400);
    d.TakeHilt();
    d.Pull(900.0f, 300);
    Check("hold own: strike game still lets Y go for the game",
          d.releases == 1 && !d.out.own && d.out.letGoY && d.out.gameBody);
}

void TestOwnRules() {
    Check("own rules: in the game's standoff", OwnRulesHold(true, true, false, false));
    Check("own rules: in the dash chain", OwnRulesHold(true, false, true, false));
    Check("own rules: in the ghost standoff", OwnRulesHold(true, false, false, true));
    Check("own rules: not outside a standoff", !OwnRulesHold(true, false, false, false));
    Check("own rules: not with strike game", !OwnRulesHold(false, true, true, true));
    Check("own rules: a perfect draw-cut opens itself and the chain", OwnStrikesMost(true, 5) == 6);
    Check("own rules: chain 0: the draw-cut alone", OwnStrikesMost(true, 0) == 1);
    Check("own rules: no perfect kick: the draw-cut alone, no chain", OwnStrikesMost(false, 5) == 1);
    Check("own rules: never past what is remembered", OwnStrikesMost(true, 99) == kDashMostStruck);
    // The damage: one hit kills on a perfect standoff, whatever his health.
    Check("own rules: one hit kills a brute", StandoffHitAmount(25.0f, 1000.0f, 6.0f, true) > 1000.0f);
    Check("own rules: one hit is at least the plan",
          StandoffHitAmount(25.0f, 10.0f, 6.0f, true) >= 150.0f);
    Check("own rules: a plain strike is damage times the weapon's",
          StandoffHitAmount(25.0f, 1000.0f, 6.0f, false) == 150.0f);
    Check("own rules: a plain strike kills when it suffices",
          StandoffHitAmount(25.0f, 100.0f, 6.0f, false) == 150.0f);
    Check("own rules: exactly his health is raised past it",
          StandoffHitAmount(25.0f, 150.0f, 6.0f, false) > 150.0f);
    // The dash is Mushin's, one path (OwnDash.h).
    Check("own rules: one dash: the arrival",
          kDashArrive == tsv::mushin::kOwnDashArrive && kDashArrive == tsv::owndash::kArrive);
    Check("own rules: one dash: the times",
          kDashHitMs == tsv::mushin::kOwnDashHitMs && kDashStrikeMs == tsv::mushin::kOwnDashMs);
    bool same = true;
    for (int apart = -100; apart <= 900; apart += 50) {
        for (uint64_t t = 0; t <= 800; t += 25) {
            same = same && tsv::owndash::StepAt(static_cast<float>(apart), t) ==
                               tsv::mushin::StepOwnDash(static_cast<float>(apart), t);
        }
    }
    Check("own rules: one dash: the steps are Mushin's", same);
    Check("own rules: the hit is due on arrival",
          tsv::owndash::HitDue(tsv::owndash::StepAt(kDashArrive, 10)));
    Check("own rules: no hit while pulled",
          !tsv::owndash::HitDue(tsv::owndash::StepAt(700.0f, 10)));
    Check("own rules: missed is no hit",
          !tsv::owndash::HitDue(tsv::owndash::StepAt(10.0f, kDashStrikeMs)));
}

void TestOwnDrawCutChain() {
    // The game's standoff's draw-cut (strike own) opens the dash chain and is its first strike;
    // after a perfect kick the chain follows (most = OwnStrikesMost), else it closes after it.
    DashChain d;
    DashInput in;
    in.now = 5000;
    in.most = OwnStrikesMost(true, 5);
    in.open = in.force = true;
    in.target = 0xC1;
    in.apart = 400.0f;
    DashOutput o = d.Update(in);
    Check("own draw-cut: struck at once", o.event == DashEvent::Strike && o.count == 1 && o.slow);
    in.open = in.force = false;
    in.target = 0;
    in.now += kDashStrikeMs;
    o = d.Update(in);
    Check("own draw-cut: perfect: the chain stays open for swings",
          d.step() == DashStep::Open && d.active());
    DashChain e;
    in = DashInput();
    in.now = 5000;
    in.most = OwnStrikesMost(false, 5);
    in.open = in.force = true;
    in.target = 0xC2;
    e.Update(in);
    in.open = in.force = false;
    in.target = 0;
    in.now += kDashStrikeMs;
    o = e.Update(in);
    Check("own draw-cut: no perfect kick: closed after the one strike",
          o.event == DashEvent::Closed && o.end == DashEnd::AllStruck && !e.active());
}

int main() {
    TestTouchRelease();
    TestStandoffView();
    TestStrikeOwnConfig();
    TestHoldOwn();
    TestOwnRules();
    TestOwnDrawCutChain();
    TestGhostConfig();
    TestGhostStart();
    TestGhostLife();
    TestGhostEnds();
    TestGhostRangeAndRules();
    TestGhostDash();
    TestDashConfig();
    TestDashPick();
    TestDashPull();
    TestDashLife();
    TestDismemberRoll();
    TestKickUngraded();
    TestKickConfig();
    TestKickGrades();
    TestKickSlow();
    TestHoldFromStart();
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
