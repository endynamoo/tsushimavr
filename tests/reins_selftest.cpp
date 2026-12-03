// Offline checks for the reins (Reins.h): taking them, who wins a grip, and the hands to the
// steer, the brake and the stick. Run: build\bin\reins_selftest.exe
#include <cmath>
#include <cstdio>

#include "game/Reins.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float e = 0.01f) {
    return std::fabs(a - b) <= e;
}

using namespace tsv::reins;

// Riding, the hips at the origin, both hands on their rein points.
Input OnReins(const Config& c) {
    Input in;
    in.pose.known = true;
    in.pose.riding = true;
    float at[2][3];
    Points(c, in.pose.hips, at);
    for (int side = 0; side < 2; ++side) {
        in.pose.valid[side] = true;
        for (int i = 0; i < 3; ++i) {
            in.pose.hand[side][i] = at[side][i];
        }
    }
    return in;
}

void TestParse() {
    Check("no file: off", !Parse(false, nullptr, 0).on);
    const Config d = Parse(true, nullptr, 0);
    Check("an empty file: on, with the defaults",
          d.on && d.forward == 30.0f && d.reach == 18.0f && d.go == 1.0f);
    const float n[9] = {40.0f, 5.0f, 12.0f, 20.0f, 10.0f, 25.0f, 6.0f, 16.0f, 0.5f};
    const Config c = Parse(true, n, 9);
    Check("all nine read", c.forward == 40.0f && c.up == 5.0f && c.halfWidth == 12.0f &&
                               c.reach == 20.0f && c.pull == 10.0f && c.side == 25.0f &&
                               c.brakeStart == 6.0f && c.brakeFull == 16.0f && c.go == 0.5f);
    const float bad[9] = {500.0f, NAN, -1.0f, 1.0f, 0.0f, 100.0f, 50.0f, 1.0f, 3.0f};
    const Config b = Parse(true, bad, 9);
    Check("out of range keeps the defaults",
          b.forward == 30.0f && b.up == 10.0f && b.halfWidth == 10.0f && b.reach == 18.0f &&
              b.pull == 15.0f && b.side == 20.0f && b.brakeStart == 8.0f && b.go == 1.0f);
    const float close[8] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 20.0f, 10.0f};
    const Config k = Parse(true, close, 8);
    Check("a full brake before its start is moved past it", k.brakeFull == 22.0f);
}

void TestDistance() {
    const Config c = Parse(true, nullptr, 0);
    const float hips[3] = {0.0f, 0.0f, 0.0f};
    const float middle[3] = {30.0f, 0.0f, 10.0f};
    const float left[3] = {30.0f, 10.0f, 10.0f};
    const float beyond[3] = {30.0f, 25.0f, 10.0f};
    const float above[3] = {30.0f, 0.0f, 22.0f};
    Check("on the bar: 0", Near(Distance(c, hips, middle), 0.0f) &&
                               Near(Distance(c, hips, left), 0.0f));
    Check("past its end: from the end", Near(Distance(c, hips, beyond), 15.0f));
    Check("above it", Near(Distance(c, hips, above), 12.0f));
    float turned[3];
    const float forward[3] = {10.0f, 0.0f, 3.0f};
    ToHorse(forward, 1.57079633f, turned);
    Check("Jin a quarter turn left of the horse: his forward is the horse's left",
          Near(turned[0], 0.0f) && Near(turned[1], 10.0f) && Near(turned[2], 3.0f));
}

void TestTake() {
    const Config c = Parse(true, nullptr, 0);
    Reins r;
    Input in = OnReins(c);
    Output o = r.Update(c, in);
    Check("hands at the reins, no grip: near, not held",
          !o.any() && o.event[0] == Event::Near && o.event[1] == Event::Near);
    o = r.Update(c, in);
    Check("near only once", o.event[0] == Event::None);
    in.grip[0] = true;
    o = r.Update(c, in);
    Check("the left grip takes them", o.held[0] && !o.held[1] && o.event[0] == Event::Took);
    Check("straight on: go", o.mode == Mode::Go && Near(o.steer, 0.0f) && Near(o.brake, 0.0f));
    in.grip[0] = false;
    o = r.Update(c, in);
    Check("let go", !o.any() && o.event[0] == Event::LetGo);

    // A grip already held when the hand comes to the reins does not take them.
    Reins late;
    Input away = OnReins(c);
    away.pose.hand[1][0] = -40.0f;
    away.grip[1] = true;
    late.Update(c, away);
    away.pose.hand[1][0] = 30.0f;
    o = late.Update(c, away);
    Check("a grip held from elsewhere: not taken", !o.held[1]);

    // Too far.
    Reins far;
    Input off = OnReins(c);
    off.pose.hand[1][0] += c.reach + 1.0f;
    off.grip[1] = true;
    o = far.Update(c, off);
    Check("a press out of reach: nothing", !o.any() && o.event[1] == Event::None);

    // Busy hands (the sword, a gadget, the bow) keep what they hold.
    Reins busy;
    Input b = OnReins(c);
    b.busy[1] = true;
    b.grip[1] = true;
    o = busy.Update(c, b);
    Check("the sword's hand: refused", !o.held[1] && o.event[1] == Event::Busy);

    // Not riding, or off.
    Reins walking;
    Input w = OnReins(c);
    w.pose.riding = false;
    w.grip[0] = true;
    o = walking.Update(c, w);
    Check("not riding: nothing", !o.any() && o.event[0] == Event::None);
    Reins offReins;
    Input f = OnReins(c);
    f.grip[0] = true;
    o = offReins.Update(Parse(false, nullptr, 0), f);
    Check("without reins.txt: nothing", !o.any());

    // Dismounting lets go.
    Reins dismount;
    Input d = OnReins(c);
    d.grip[0] = d.grip[1] = true;
    dismount.Update(c, d);
    d.pose.riding = false;
    o = dismount.Update(c, d);
    Check("off the horse: let go", !o.any() && o.event[0] == Event::Dismounted &&
                                       o.event[1] == Event::Dismounted);
}

// Both hands take the reins, then move by these offsets (cm, horse frame).
Output Move(const Config& c, const float left[3], const float right[3]) {
    Reins r;
    Input in = OnReins(c);
    in.grip[0] = in.grip[1] = true;
    r.Update(c, in);
    for (int i = 0; i < 3; ++i) {
        in.pose.hand[0][i] += left[i];
        in.pose.hand[1][i] += right[i];
    }
    return r.Update(c, in);
}

void TestSteer() {
    const Config c = Parse(true, nullptr, 0);
    const float none[3] = {0.0f, 0.0f, 0.0f};
    const float back10[3] = {-10.0f, 0.0f, 0.0f};
    const float back15[3] = {-15.0f, 0.0f, 0.0f};
    Output o = Move(c, back15, none);
    Check("the left pulled back 15 cm: a full left turn", Near(o.steer, 1.0f) &&
                                                         o.mode == Mode::Left &&
                                                         Near(o.brake, 0.0f));
    o = Move(c, none, back10);
    Check("the right pulled back 10: two thirds right", Near(o.steer, -2.0f / 3.0f) &&
                                                       o.mode == Mode::Right);
    const float left10[3] = {0.0f, 10.0f, 0.0f};
    o = Move(c, left10, left10);
    Check("both hands 10 cm left: half left (neck rein)", Near(o.steer, 0.5f));
    const float up[3] = {0.0f, 0.0f, 12.0f};
    o = Move(c, up, up);
    Check("raised: still straight", Near(o.steer, 0.0f) && o.mode == Mode::Go);
    const float back14[3] = {-14.0f, 0.0f, 0.0f};
    o = Move(c, back14, back14);
    Check("both back 14 cm: half the brake", Near(o.brake, 0.5f) && Near(o.steer, 0.0f) &&
                                                 o.mode == Mode::Slow);
    const float back25[3] = {-25.0f, 0.0f, 0.0f};
    o = Move(c, back25, back25);
    Check("both back 25: stop", Near(o.brake, 1.0f) && o.mode == Mode::Stop);
    const float back5[3] = {-5.0f, 0.0f, 0.0f};
    o = Move(c, back5, back5);
    Check("a little back: no brake (slack)", Near(o.brake, 0.0f));

    // One hand: sideways steers, back brakes.
    Reins one;
    Input in = OnReins(c);
    in.grip[1] = true;
    one.Update(c, in);
    in.pose.hand[1][1] -= 10.0f;  // right
    in.pose.hand[1][0] -= 14.0f;
    o = one.Update(c, in);
    Check("one hand 10 cm right and 14 back: half right, half the brake",
          Near(o.steer, -0.5f) && Near(o.brake, 0.5f));

    // A hand that stops being tracked keeps where it was.
    in.pose.valid[1] = false;
    o = one.Update(c, in);
    Check("tracking lost: the last place", Near(o.steer, -0.5f) && o.held[1]);
}

void TestStick() {
    const Config c = Parse(true, nullptr, 0);
    float x = 9.0f, y = 9.0f;
    Output free;
    Check("not held: the stick is left alone", !Reins::Stick(c, free, 0.3f, 0.4f, &x, &y));
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Output o = Move(c, none, none);
    Check("held, straight: full forward",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.0f) && Near(y, 1.0f));
    Check("the stick's sideways push is ignored",
          Reins::Stick(c, o, 1.0f, 0.0f, &x, &y) && Near(x, 0.0f) && Near(y, 1.0f));
    const float back15[3] = {-15.0f, 0.0f, 0.0f};
    o = Move(c, back15, none);
    Check("full left: the stick fully left",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, -1.0f) && Near(y, 0.0f));
    const float back7[3] = {-7.5f, 0.0f, 0.0f};
    o = Move(c, none, back7);
    Check("half right: 45 degrees right",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.7071f) && Near(y, 0.7071f));
    const float back14[3] = {-14.0f, 0.0f, 0.0f};
    o = Move(c, back14, back14);
    Check("half the brake: half the push",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.0f) && Near(y, 0.5f));
    const float back25[3] = {-25.0f, 0.0f, 0.0f};
    o = Move(c, back25, back25);
    Check("stop: no push", Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.0f) &&
                               Near(y, 0.0f));
    o = Move(c, none, none);
    Check("the stick pulled back: left for backing up",
          !Reins::Stick(c, o, 0.1f, -0.9f, &x, &y));

    // go 0: the stick gives the speed, the reins the way.
    const float n[9] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 8.0f, 20.0f, 0.0f};
    const Config slow = Parse(true, n, 9);
    o = Move(slow, none, none);
    Check("go 0, no stick: nothing", Reins::Stick(slow, o, 0.0f, 0.0f, &x, &y) &&
                                         Near(x, 0.0f) && Near(y, 0.0f));
    Check("go 0, the stick half forward: half",
          Reins::Stick(slow, o, 0.0f, 0.5f, &x, &y) && Near(y, 0.5f));
    o = Move(slow, back15, none);
    Check("go 0, the stick forward and the left pulled: left at its size",
          Reins::Stick(slow, o, 0.0f, 0.8f, &x, &y) && Near(x, -0.8f) && Near(y, 0.0f));
    Check("the gallop waits for the flick (later)", !o.gallop);
}

}  // namespace

int main() {
    TestParse();
    TestDistance();
    TestTake();
    TestSteer();
    TestStick();
    std::printf("reins_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
