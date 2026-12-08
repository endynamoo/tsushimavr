// Offline checks for riding by the reins' motions (ReinGesture.h, bout 234): reins.txt's words,
// push to go, pull to slow and stop (and back up), turn left and right in proportion, the twist,
// one whip, three whips stepping up to the gallop and no further, the debounce, the decay (and
// decay 0 holding), one hand against two, either hand, noise that must not whip or go, taking
// the reins while moving, the L3 clicks for the gallop (GaitPress), and the wiring through
// Reins.h. Run: build\bin\rein_gesture_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "game/ReinGesture.h"
#include "game/Reins.h"

using namespace tsv;
using reingesture::Config;
using reingesture::Gait;
using reingesture::GaitPress;
using reingesture::Gesture;
using reingesture::Input;
using reingesture::Output;
using reingesture::Why;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

constexpr float kDt = 1.0f / 90.0f;

// The hands: which hold the reins, and where each is from its neutral (x forward, y left, z up).
struct Rider {
    Gesture g;
    Config c;
    Input in;
    Output last;
    int whips = 0;      // whips counted over the steps
    Why lastWhy = Why::None;

    Rider(bool left, bool right) {
        in.held[0] = left;
        in.held[1] = right;
        in.dt = kDt;
    }
    void Set(int h, float x, float y, float z) {
        in.off[h][0] = in.at[h][0] = x;
        in.off[h][1] = in.at[h][1] = y;
        in.off[h][2] = in.at[h][2] = z;
    }
    void Both(float x, float y, float z) {
        Set(0, x, y, z);
        Set(1, x, y, z);
    }
    Output Step() {
        last = g.Update(c, in);
        whips += last.whip ? 1 : 0;
        if (last.why != Why::None) {
            lastWhy = last.why;
        }
        return last;
    }
    void Hold(float seconds) {
        const int n = static_cast<int>(seconds / kDt + 0.5f);
        for (int i = 0; i < n; ++i) {
            Step();
        }
    }
    // Moves the held hands' offsets (both alike, or hand `only`) from where they are to (x, y, z)
    // over `seconds`.
    void Move(float x, float y, float z, float seconds, int only = -1) {
        const int n = std::max(1, static_cast<int>(seconds / kDt + 0.5f));
        float from[2][3];
        for (int h = 0; h < 2; ++h) {
            for (int k = 0; k < 3; ++k) {
                from[h][k] = in.off[h][k];
            }
        }
        for (int i = 1; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            for (int h = 0; h < 2; ++h) {
                if (only >= 0 && h != only) {
                    continue;
                }
                Set(h, from[h][0] + (x - from[h][0]) * t, from[h][1] + (y - from[h][1]) * t,
                    from[h][2] + (z - from[h][2]) * t);
            }
            Step();
        }
    }
    // One whip: up 4 cm in 0.15 s, then down 7 cm in 0.1 s, back to rest, and a pause.
    void Whip(int only = -1) {
        const float x = in.off[only >= 0 ? only : 0][0];
        const float y = in.off[only >= 0 ? only : 0][1];
        Move(x, y, 4.0f, 0.15f, only);
        Move(x, y, -3.0f, 0.1f, only);
        Move(x, y, 0.0f, 0.2f, only);
        Hold(0.3f);
    }
    void Go() {
        Move(10.0f, 0.0f, 0.0f, 0.2f);
        Move(0.0f, 0.0f, 0.0f, 0.3f);
    }
};

void TestParse() {
    int bad = -1;
    Config c = reingesture::Parse("", &bad);
    Check("parse: steer gesture is the default, with its numbers",
          c.on && bad == 0 && c.push == 8.0f && c.pull == 8.0f && c.stop == 20.0f &&
              c.turn == 13.0f && c.whip == 5.0f && c.decay == 8.0f && c.trot == 0.55f &&
              c.canter == 1.0f);
    c = reingesture::Parse("36 24 12\nrope fist on\nSteer Old\n", &bad);
    Check("parse: steer old (any case); the numbers and rope lines are not ours", !c.on && bad == 0);
    c = reingesture::Parse("steer gesture\nwhip 6\npush 10\npull 6\nturn 20\ndecay 0\n"
                           "twist 0\ntrot 0.6\ncanter 0.9\nstop 30\nreverse 0\n",
                           &bad);
    Check("parse: every tuning word", c.on && c.whip == 6.0f && c.push == 10.0f &&
                                          c.pull == 6.0f && c.turn == 20.0f && c.decay == 0.0f &&
                                          c.twist == 0.0f && Near(c.trot, 0.6f, 1e-6f) &&
                                          Near(c.canter, 0.9f, 1e-6f) && c.stop == 30.0f &&
                                          c.reverse == 0.0f && bad == 0);
    c = reingesture::Parse("whip 99\npush\nsteer sideways\ndecay -1\n", &bad);
    Check("parse: out of range, missing and wrong words keep the defaults, counted",
          c.on && c.whip == 5.0f && c.push == 8.0f && c.decay == 8.0f && bad == 4);
    c = reingesture::Parse("pull 20\nstop 10\n", &bad);
    Check("parse: a stop before the pull is put past it", c.stop >= c.pull + 2.0f);
    Check("parse: Same", reingesture::Same(Config{}, reingesture::Parse("")) &&
                             !reingesture::Same(Config{}, c));
}

void TestTakeAndPush() {
    Rider r(true, true);
    r.Hold(0.5f);
    Check("take: a standing horse stands (no stick)",
          r.last.any && r.last.gait == Gait::Stand && r.last.stick == 0.0f);
    r.Move(10.0f, 0.0f, 0.0f, 0.2f);
    Check("push: the reins 10 cm forward: a trot", r.last.gait == Gait::Trot &&
                                                      r.lastWhy == Why::Push &&
                                                      Near(r.last.stick, 0.55f, 1e-6f));
    r.Move(0.0f, 0.0f, 0.0f, 0.3f);
    r.Hold(2.0f);
    Check("push: back at rest, it goes on at the trot", r.last.gait == Gait::Trot &&
                                                           Near(r.last.stick, 0.55f, 1e-6f));
    float x = 0.0f, y = 0.0f;
    reingesture::Stick(r.last, &x, &y);
    Check("push: the stick straight forward at the trot's length", Near(x, 0.0f, 1e-4f) &&
                                                                      Near(y, 0.55f, 1e-4f));
    Rider small(true, true);
    small.Move(6.0f, 0.0f, 0.0f, 0.2f);
    small.Hold(1.0f);
    Check("push: 6 cm (under 8) does not go", small.last.gait == Gait::Stand);
}

void TestPull() {
    Rider r(true, true);
    r.Go();
    r.Move(-14.0f, 0.0f, 0.0f, 0.3f);
    float x = 0.0f, y = 0.0f;
    reingesture::Stick(r.last, &x, &y);
    Check("pull: 14 cm back slows (half the brake), still going",
          r.last.gait == Gait::Trot && Near(r.last.brake, 0.5f, 0.01f) &&
              Near(y, 0.55f * 0.5f, 0.01f));
    r.Move(-21.0f, 0.0f, 0.0f, 0.1f);
    Check("pull: 20 cm back stops", r.last.gait == Gait::Stand && r.lastWhy == Why::Stop &&
                                        r.last.brake >= 1.0f);
    r.Move(0.0f, 0.0f, 0.0f, 0.3f);
    r.Hold(1.0f);
    reingesture::Stick(r.last, &x, &y);
    Check("pull: back at rest it stands (no stick)", r.last.gait == Gait::Stand &&
                                                        Near(x, 0.0f, 1e-6f) && Near(y, 0.0f, 1e-6f));
    r.Move(-21.0f, 0.0f, 0.0f, 0.1f);
    r.Hold(0.6f);
    reingesture::Stick(r.last, &x, &y);
    Check("pull: held at the stop 0.5 s it backs up (the stick straight back)",
          r.last.gait == Gait::Back && r.last.reverse && Near(y, -1.0f, 1e-6f));
    r.Move(0.0f, 0.0f, 0.0f, 0.3f);
    Check("pull: the hands back, no more backing up", r.last.gait == Gait::Stand);
    r.Go();
    Check("pull: and a push goes again", r.last.gait == Gait::Trot);
}

void TestTurn() {
    Rider r(true, true);
    r.Go();
    r.Move(0.0f, 13.0f, 0.0f, 0.2f);
    r.Hold(0.5f);
    float x = 0.0f, y = 0.0f;
    reingesture::Stick(r.last, &x, &y);
    Check("turn left: 13 cm to the left, a full left turn (the stick to the left)",
          Near(r.last.steer, 1.0f, 0.01f) && x < -0.5f);
    r.Move(0.0f, -7.5f, 0.0f, 0.2f);
    r.Hold(0.5f);
    reingesture::Stick(r.last, &x, &y);
    Check("turn right: 7.5 cm to the right, half a turn (in proportion)",
          Near(r.last.steer, -0.5f, 0.02f) && x > 0.2f && y > 0.2f);
    r.Move(0.0f, 1.5f, 0.0f, 0.2f);
    r.Hold(0.5f);
    Check("turn: within the dead zone, straight", Near(r.last.steer, 0.0f, 0.01f));
    // The twist: the left hand back 6, the right forward 6, as pulling the left rein.
    r.Set(0, -6.0f, 0.0f, 0.0f);
    r.Set(1, 6.0f, 0.0f, 0.0f);
    r.Hold(0.5f);
    Check("turn: the twist (left back, right forward) turns left a little, and is no push or pull",
          r.last.steer > 0.05f && r.last.steer < 0.3f && r.last.gait == Gait::Trot &&
              r.last.brake == 0.0f);
    Config none = r.c;
    none.twist = 0.0f;
    r.c = none;
    r.Hold(0.5f);
    Check("turn: twist 0 turns it off", Near(r.last.steer, 0.0f, 0.01f));
}

void TestWhips() {
    Rider r(true, true);
    r.Go();
    r.Whip();
    Check("one whip: trot to canter (the canter's stick)", r.whips == 1 &&
                                                              r.last.gait == Gait::Canter &&
                                                              r.lastWhy == Why::Whip &&
                                                              Near(r.last.stick, 1.0f, 1e-6f));
    r.Whip();
    Check("two whips: the gallop", r.whips == 2 && r.last.gait == Gait::Gallop);
    r.Whip();
    Check("three whips: the gallop still (no jump past it, nothing toggled)",
          r.whips == 3 && r.last.gait == Gait::Gallop && r.lastWhy == Why::Top);
    // From standing, the first whip goes (a trot), the next steps up.
    Rider s(true, true);
    s.Hold(0.3f);
    s.Whip();
    Check("whip from standing: go at a trot", s.last.gait == Gait::Trot &&
                                                 s.lastWhy == Why::WhipGo);
    s.Whip();
    s.Whip();
    Check("whips step up one at a time: trot, canter, gallop", s.last.gait == Gait::Gallop &&
                                                                  s.whips == 3);
    // A pull drops the gallop to the trot.
    s.Move(-12.0f, 0.0f, 0.0f, 0.2f);
    Check("pull at the gallop: down to the trot", s.last.gait == Gait::Trot &&
                                                     s.lastWhy == Why::Pull);
}

void TestDebounce() {
    // Two quick down strokes 0.15 s apart: one whip.
    Rider r(true, true);
    r.Go();
    r.Move(0.0f, 0.0f, 4.0f, 0.1f);
    r.Move(0.0f, 0.0f, -3.0f, 0.06f);
    r.Move(0.0f, 0.0f, 4.0f, 0.05f);
    r.Move(0.0f, 0.0f, -3.0f, 0.06f);
    r.Move(0.0f, 0.0f, 0.0f, 0.1f);
    r.Hold(0.3f);
    Check("debounce: two strokes within 0.3 s are one whip", r.whips == 1 &&
                                                               r.last.gait == Gait::Canter);
    // Both hands whip together: one whip.
    Rider b(true, true);
    b.Go();
    b.Whip();
    Check("debounce: both hands' whip of one shake counts once", b.whips == 1);
}

void TestDecay() {
    Rider r(true, true);
    r.Go();
    r.Whip();
    r.Whip();
    Check("decay: galloping", r.last.gait == Gait::Gallop);
    r.Hold(7.0f);
    Check("decay: 7.5 s with no whip, still galloping", r.last.gait == Gait::Gallop);
    r.Hold(0.6f);
    Check("decay: 8 s with no whip, a canter", r.last.gait == Gait::Canter &&
                                                  r.lastWhy == Why::Decay);
    r.Hold(8.1f);
    Check("decay: 8 s more, a trot", r.last.gait == Gait::Trot);
    r.Hold(30.0f);
    Check("decay: never below the trot while going", r.last.gait == Gait::Trot);
    r.Whip();
    r.Hold(5.0f);
    r.Whip();
    r.Hold(5.0f);
    Check("decay: a whip every 5 s keeps it up (the clock starts again)",
          r.last.gait == Gait::Gallop);
    Rider hold(true, true);
    hold.c.decay = 0.0f;
    hold.Go();
    hold.Whip();
    hold.Whip();
    hold.Hold(40.0f);
    Check("decay 0: the gallop holds until a pull", hold.last.gait == Gait::Gallop);
    hold.Move(-12.0f, 0.0f, 0.0f, 0.2f);
    Check("decay 0: a pull brings it to the trot", hold.last.gait == Gait::Trot);
}

void TestHands() {
    // The right hand alone: push, whip, turn.
    Rider right(false, true);
    right.Move(10.0f, 0.0f, 0.0f, 0.2f, 1);
    right.Move(0.0f, 0.0f, 0.0f, 0.2f, 1);
    right.Whip(1);
    right.Move(0.0f, 13.0f, 0.0f, 0.2f, 1);
    right.Hold(0.5f);
    Check("one hand (right): push goes, a whip steps up, a move to the left turns left",
          right.last.gait == Gait::Canter && right.whips == 1 && right.last.steer > 0.9f &&
              right.last.hands == 1);
    // The left hand alone, the same.
    Rider left(true, false);
    left.Move(10.0f, 0.0f, 0.0f, 0.2f, 0);
    left.Move(0.0f, 0.0f, 0.0f, 0.2f, 0);
    left.Whip(0);
    left.Move(0.0f, -13.0f, 0.0f, 0.2f, 0);
    left.Hold(0.5f);
    Check("one hand (left): the same, a move to the right turns right",
          left.last.gait == Gait::Canter && left.whips == 1 && left.last.steer < -0.9f);
    // Two hands: one of them whips, the other still: a whip.
    Rider two(true, true);
    two.Go();
    two.Whip(0);
    Check("two hands: one hand's whip counts", two.whips == 1 && two.last.gait == Gait::Canter);
    // Two hands: their middle counts, so one pushed 10 and one at rest is not a push.
    Rider mid(true, true);
    mid.Move(10.0f, 0.0f, 0.0f, 0.2f, 0);
    mid.Hold(0.5f);
    Check("two hands: their middle counts (one pushed 10 cm, the other still: 5, no go)",
          mid.last.gait == Gait::Stand);
    mid.Move(16.0f, 0.0f, 0.0f, 0.2f, 0);
    Check("two hands: one pushed 16 cm (the middle 8): go", mid.last.gait == Gait::Trot);
    // A second hand taking the reins is no whip (its place jumps).
    Rider take(true, false);
    take.Go();
    take.in.held[1] = true;
    take.Set(1, 0.0f, 0.0f, -9.0f);
    take.Hold(0.5f);
    Check("a second hand taking the reins is no whip", take.whips == 0 &&
                                                         take.last.gait == Gait::Trot);
}

void TestNoise() {
    Rider r(true, true);
    r.Go();
    // Jitter: +-0.8 cm in every direction at 90 Hz for 10 s.
    std::srand(234);
    for (int i = 0; i < 900; ++i) {
        for (int h = 0; h < 2; ++h) {
            r.Set(h, 0.8f * (std::rand() / static_cast<float>(RAND_MAX) * 2.0f - 1.0f),
                  0.8f * (std::rand() / static_cast<float>(RAND_MAX) * 2.0f - 1.0f),
                  0.8f * (std::rand() / static_cast<float>(RAND_MAX) * 2.0f - 1.0f));
        }
        r.Step();
    }
    Check("noise: jitter of 0.8 cm is no whip, no turn, no stop", r.whips == 0 &&
                                                                    r.last.gait == Gait::Trot &&
                                                                    Near(r.last.steer, 0.0f, 0.01f));
    // The horse's own bounce in the hands, 2 cm at 3 Hz (a rider's hands going with the gait).
    for (int i = 0; i < 900; ++i) {
        const float z = 1.0f * std::sin(2.0f * 3.14159265f * 3.0f * i * kDt);
        r.Both(0.0f, 0.0f, z);
        r.Step();
    }
    Check("noise: a 2 cm bounce at 3 Hz is no whip", r.whips == 0);
    // Lowering the hands slowly, 10 cm over 1 s, after raising them slowly.
    r.Move(0.0f, 0.0f, 5.0f, 1.0f);
    r.Move(0.0f, 0.0f, -5.0f, 1.0f);
    r.Move(0.0f, 0.0f, 0.0f, 0.5f);
    Check("noise: raising and lowering the hands slowly is no whip", r.whips == 0);
    // A quick drop with no rise before it (letting the hands fall to the lap).
    r.Hold(1.0f);
    r.Move(0.0f, 0.0f, -8.0f, 0.1f);
    r.Move(0.0f, 0.0f, 0.0f, 0.5f);
    Check("noise: a drop with no rise before it is no whip", r.whips == 0);
    // A fast sweep to a side with a little up and down (reaching across): no whip.
    r.Move(0.0f, 4.0f, 3.0f, 0.15f);
    r.Move(0.0f, 25.0f, -3.0f, 0.1f);
    r.Move(0.0f, 0.0f, 0.0f, 0.4f);
    Check("noise: a fast sweep sideways with a dip is no whip", r.whips == 0);
    // A small shake (3 cm, under the 5 cm whip).
    r.Move(0.0f, 0.0f, 2.0f, 0.1f);
    r.Move(0.0f, 0.0f, -1.0f, 0.08f);
    r.Move(0.0f, 0.0f, 0.0f, 0.3f);
    Check("noise: a 3 cm shake (under the whip) is no whip", r.whips == 0 &&
                                                               r.last.gait == Gait::Trot);
    // NaN and a stall: no whip, no harm.
    r.in.off[0][2] = r.in.at[0][2] = NAN;
    r.Step();
    r.Set(0, 0.0f, 0.0f, 0.0f);
    r.in.dt = 2.0f;
    r.Step();
    r.in.dt = kDt;
    r.Hold(0.5f);
    Check("noise: a NaN hand and a 2 s stall are no whip and no NaN",
          r.whips == 0 && std::isfinite(r.last.steer) && std::isfinite(r.last.brake));
}

void TestTakeMovingAndLetGo() {
    Rider r(true, true);
    r.in.speed = 480.0f;
    r.Step();
    Check("taken at 480 cm/s: the canter (no sudden stop)", r.last.gait == Gait::Canter &&
                                                               r.lastWhy == Why::Moving);
    Rider g(true, true);
    g.in.speed = 800.0f;
    g.Step();
    Check("taken at 800 cm/s: the gallop", g.last.gait == Gait::Gallop);
    Rider t(true, true);
    t.in.speed = 200.0f;
    t.Step();
    Check("taken at 200 cm/s: the trot", t.last.gait == Gait::Trot);
    g.in.held[0] = g.in.held[1] = false;
    g.Step();
    Check("let go: not held, the gait no more (the stick is the player's)",
          !g.last.any && g.last.gait == Gait::Stand && g.last.changed);
    g.in.held[0] = true;
    g.in.speed = 0.0f;
    g.Step();
    Check("taken again standing: it stands", g.last.gait == Gait::Stand && g.last.whips == 0);
}

void TestPress() {
    GaitPress p;
    Check("L3: no gallop wanted, no click", p.Update(false, 450.0f, kDt) == GaitPress::Click::None);
    Check("L3: the gallop wanted at 450 cm/s: one click",
          p.Update(true, 450.0f, kDt) == GaitPress::Click::Gallop);
    int clicks = 0;
    for (int i = 0; i < 90; ++i) {
        clicks += p.Update(true, 450.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    Check("L3: no second click within 1.5 s", clicks == 0);
    GaitPress::Click retry = GaitPress::Click::None;
    for (int i = 0; i < 60 && retry == GaitPress::Click::None; ++i) {
        retry = p.Update(true, 450.0f, kDt);
    }
    Check("L3: still not galloping 1.5 s later: clicked again", retry == GaitPress::Click::Retry);
    clicks = 0;
    for (int i = 0; i < 900; ++i) {
        clicks += p.Update(true, 450.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    Check("L3: no more than two tries", clicks == 0);
    GaitPress q;
    q.Update(true, 450.0f, kDt);
    clicks = 0;
    for (int i = 0; i < 900; ++i) {
        clicks += q.Update(true, 700.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    Check("L3: galloping (700 cm/s): never clicked again (a click would end it)", clicks == 0);
    // Down to the canter while the horse still gallops: one click to end it, after 1 s.
    GaitPress::Click end = GaitPress::Click::None;
    int at = -1;
    for (int i = 0; i < 300; ++i) {
        const GaitPress::Click c = q.Update(false, 700.0f, kDt);
        if (c != GaitPress::Click::None && at < 0) {
            end = c;
            at = i;
        }
    }
    Check("L3: the gallop no more wanted, still galloping 1 s: one click ends it",
          end == GaitPress::Click::End && at >= 89 && at <= 92);
    GaitPress slow;
    clicks = 0;
    for (int i = 0; i < 900; ++i) {
        clicks += slow.Update(false, 450.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    Check("L3: not wanted and not galloping: never clicked", clicks == 0);
    GaitPress unknown;
    clicks = 0;
    for (int i = 0; i < 900; ++i) {
        clicks += unknown.Update(true, -1.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    for (int i = 0; i < 900; ++i) {
        clicks += unknown.Update(false, -1.0f, kDt) != GaitPress::Click::None ? 1 : 0;
    }
    Check("L3: the speed not known: one click for the gallop, none to end it", clicks == 1);
}

// Through Reins.h: the grip takes the reins, the hands in the player's frame push and whip.
void TestThroughReins() {
    reins::Config c = reins::Parse(true, nullptr, 0);
    c.gesture = reingesture::Parse("");
    reins::Reins reins;
    reins::Input in;
    in.pose.known = in.pose.riding = true;
    float at[2][3];
    reins::Points(c, in.pose.hips, at);
    for (int side = 0; side < 2; ++side) {
        in.pose.valid[side] = true;
        for (int i = 0; i < 3; ++i) {
            in.pose.hand[side][i] = at[side][i];
        }
        in.stageValid[side] = true;
        in.stage[side][0] = 30.0f;
        in.stage[side][1] = side == 0 ? 10.0f : -10.0f;
        in.stage[side][2] = 100.0f;
    }
    in.dt = kDt;
    in.speed = 0.0f;
    reins.Update(c, in);
    in.grip[0] = in.grip[1] = true;
    reins::Output out = reins.Update(c, in);
    Check("reins: steer gesture by default; taken by both hands, standing",
          out.held[0] && out.held[1] && out.gestureOn && out.gesture.gait == Gait::Stand);
    float x = 0.0f, y = 0.0f;
    Check("reins: standing, the stick sent is still", reins::Reins::Stick(c, out, 0.0f, 0.0f, &x, &y) &&
                                                         Near(x, 0.0f, 1e-6f) &&
                                                         Near(y, 0.0f, 1e-6f));
    for (int i = 0; i < 18; ++i) {
        in.stage[0][0] += 0.6f;
        in.stage[1][0] += 0.6f;
        out = reins.Update(c, in);
    }
    reins::Reins::Stick(c, out, 0.0f, 0.0f, &x, &y);
    Check("reins: pushed 10.8 cm forward: a trot, the stick at 0.55",
          out.gesture.gait == Gait::Trot && Near(y, 0.55f, 1e-3f));
    // A whip of the left hand: up 4, down 7.
    for (int i = 0; i < 14; ++i) {
        in.stage[0][2] += 4.0f / 14.0f;
        out = reins.Update(c, in);
    }
    bool spur = false;
    for (int i = 0; i < 9; ++i) {
        in.stage[0][2] -= 7.0f / 9.0f;
        out = reins.Update(c, in);
        spur = spur || out.spur;
    }
    reins::Reins::Stick(c, out, 0.0f, 0.0f, &x, &y);
    Check("reins: a whip: a spur (the buzz), the canter, the stick full",
          spur && out.gesture.gait == Gait::Canter && Near(y, 1.0f, 1e-3f));
    Check("reins: the player's stick pulled back still backs up (the stick's own)",
          !reins::Reins::Stick(c, out, 0.0f, -0.9f, &x, &y));
    reins::Config old = c;
    old.gesture.on = false;
    reins::Reins oldReins;
    oldReins.Update(old, in);
    in.grip[0] = in.grip[1] = false;
    oldReins.Update(old, in);
    in.grip[0] = in.grip[1] = true;
    out = oldReins.Update(old, in);
    reins::Reins::Stick(old, out, 0.0f, 0.0f, &x, &y);
    Check("reins: steer old: as before, held it goes at `go` at once", !out.gestureOn &&
                                                                         Near(y, 1.0f, 1e-3f));
}

}  // namespace

int main() {
    TestParse();
    TestTakeAndPush();
    TestPull();
    TestTurn();
    TestWhips();
    TestDebounce();
    TestDecay();
    TestHands();
    TestNoise();
    TestTakeMovingAndLetGo();
    TestPress();
    TestThroughReins();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
