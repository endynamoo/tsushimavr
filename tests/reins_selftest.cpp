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

// These checks are the old rules (steer old in reins.txt); the gesture's are in
// rein_gesture_selftest.cpp.
Config ParseOld(bool exists, const float* n, int count) {
    Config c = Parse(exists, n, count);
    c.gesture.on = false;
    return c;
}

// The first defaults (bout 65), with no dead zone and no smoothing: the geometry checks.
Config Old() {
    const float n[11] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 8.0f, 20.0f, 1.0f, 0.0f, 0.0f};
    return ParseOld(true, n, 11);
}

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
    const Config d = ParseOld(true, nullptr, 0);
    Check("an empty file: on, with the defaults",
          d.on && d.forward == 36.0f && d.up == 24.0f && d.reach == 16.0f && d.pull == 25.0f &&
              d.side == 13.0f && d.dead == 2.0f && d.smooth == 0.1f && d.go == 1.0f &&
              d.recentre == 6.0f && d.push == 18.0f && d.reverse == 8.0f && d.flick == 12.0f);
    const float all[16] = {36, 24, 12, 16, 25, 15, 10, 22, 1, 4, 0.35f, 26, 6, 18, 0, 10};
    const Config a = ParseOld(true, all, 16);
    Check("the reverse and the flick read (reverse 0: never)", a.reverse == 0.0f &&
                                                                   a.flick == 10.0f);
    const float tail[14] = {36, 24, 12, 16, 25, 15, 10, 22, 1, 4, 0.35f, 26, 10.0f, 0.0f};
    const Config t = ParseOld(true, tail, 14);
    Check("the recentre and the push read (push 0: no gallop)", t.recentre == 10.0f &&
                                                                    t.push == 0.0f);
    const float narrow[10] = {36, 24, 12, 16, 25, 5, 10, 22, 1, 6};
    Check("a full turn inside the dead zone is moved past it",
          ParseOld(true, narrow, 10).side == 8.0f);
    const float more[11] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 8.0f, 20.0f, 1.0f, 5.0f, 0.5f};
    const Config m = ParseOld(true, more, 11);
    Check("the dead zone and smoothing read", m.dead == 5.0f && m.smooth == 0.5f);
    const float wild[11] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 8.0f, 20.0f, 1.0f, 40.0f, 3.0f};
    const Config w = ParseOld(true, wild, 11);
    Check("out of range: their defaults", w.dead == 2.0f && w.smooth == 0.1f);
    const float n[9] = {40.0f, 5.0f, 12.0f, 20.0f, 10.0f, 25.0f, 6.0f, 16.0f, 0.5f};
    const Config c = ParseOld(true, n, 9);
    Check("all nine read", c.forward == 40.0f && c.up == 5.0f && c.halfWidth == 12.0f &&
                               c.reach == 20.0f && c.pull == 10.0f && c.side == 25.0f &&
                               c.brakeStart == 6.0f && c.brakeFull == 16.0f && c.go == 0.5f);
    const float bad[9] = {500.0f, NAN, -1.0f, 1.0f, 0.0f, 100.0f, 50.0f, 1.0f, 3.0f};
    const Config b = ParseOld(true, bad, 9);
    Check("out of range keeps the defaults",
          b.forward == 36.0f && b.up == 24.0f && b.halfWidth == 12.0f && b.reach == 16.0f &&
              b.pull == 25.0f && b.side == 13.0f && b.brakeStart == 10.0f && b.go == 1.0f);
    const float close[8] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 20.0f, 10.0f};
    const Config k = ParseOld(true, close, 8);
    Check("a full brake before its start is moved past it", k.brakeFull == 22.0f);
}

void TestDistance() {
    const Config c = Old();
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
    const Config c = Old();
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
    off.pose.hand[1][0] += c.guard + 1.0f;
    off.grip[1] = true;
    o = far.Update(c, off);
    Check("a press just past the guard: not held, kept from the sword (bout 137)",
          !o.any() && o.event[1] == Event::Shielded && o.shield[1]);
    off.grip[1] = false;
    o = far.Update(c, off);
    Check("and freed when the grip opens", !o.shield[1]);
    Reins further;
    Input out = OnReins(c);
    out.pose.hand[1][0] += c.guard + kShield + 2.0f;
    out.grip[1] = true;
    o = further.Update(c, out);
    Check("a press far from the reins: nothing taken, logged as too far (bout 239)",
          !o.any() && o.event[1] == Event::Far && !o.shield[1]);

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
    const Config c = Old();
    const float none[3] = {0.0f, 0.0f, 0.0f};
    const float back10[3] = {-10.0f, 0.0f, 0.0f};
    const float back15[3] = {-15.0f, 0.0f, 0.0f};
    Output o = Move(c, back15, none);
    Check("bout 131: one hand pulled back no longer steers (nor brakes alone)",
          Near(o.steer, 0.0f) && o.mode == Mode::Go && Near(o.brake, 0.0f));
    o = Move(c, none, back10);
    Check("nor the other", Near(o.steer, 0.0f) && o.mode == Mode::Go);
    const float left10[3] = {0.0f, 10.0f, 0.0f};
    o = Move(c, left10, left10);
    Check("both hands 10 cm left: half left", Near(o.steer, 0.5f) && o.mode == Mode::Left);
    o = Move(c, left10, none);
    Check("one of two hands 10 cm left: their middle, 5 cm", Near(o.sideways, 5.0f) &&
                                                               o.steer > 0.0f);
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
    const Config c = Old();
    float x = 9.0f, y = 9.0f;
    Output free;
    Check("not held: the stick is left alone", !Reins::Stick(c, free, 0.3f, 0.4f, &x, &y));
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Output o = Move(c, none, none);
    Check("held, straight: full forward",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.0f) && Near(y, 1.0f));
    Check("the stick pushed to a side always wins: left as it is",
          !Reins::Stick(c, o, 1.0f, 0.0f, &x, &y) && !Reins::Stick(c, o, -0.5f, 0.6f, &x, &y));
    Check("a stick a little off straight: the reins still steer",
          Reins::Stick(c, o, 0.2f, 0.9f, &x, &y) && Near(x, 0.0f) && Near(y, 1.0f));
    const float left20[3] = {0.0f, 20.0f, 0.0f};
    o = Move(c, left20, left20);
    Check("full left: the stick fully left",
          Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, -1.0f) && Near(y, 0.0f));
    const float right10[3] = {0.0f, -10.0f, 0.0f};
    o = Move(c, right10, right10);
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
    const float n[11] = {30.0f, 10.0f, 10.0f, 18.0f, 15.0f, 20.0f, 8.0f, 20.0f, 0.0f, 0.0f, 0.0f};
    const Config slow = ParseOld(true, n, 11);
    o = Move(slow, none, none);
    Check("go 0, no stick: nothing", Reins::Stick(slow, o, 0.0f, 0.0f, &x, &y) &&
                                         Near(x, 0.0f) && Near(y, 0.0f));
    Check("go 0, the stick half forward: half",
          Reins::Stick(slow, o, 0.0f, 0.5f, &x, &y) && Near(y, 0.5f));
    o = Move(slow, left20, left20);
    Check("go 0, the stick forward and the hands left: left at its size",
          Reins::Stick(slow, o, 0.0f, 0.8f, &x, &y) && Near(x, -0.8f) && Near(y, 0.0f));
    Check("no gallop without a push", !o.gallop);
}

// Bout 65: the hands on the reins, and the hilt in the saddle (cm from the hips).
void TestPlace() {
    const Config c = ParseOld(true, nullptr, 0);
    const float hips[3] = {0.0f, 0.0f, 0.0f};
    const float held[4][3] = {{29, 13, 22}, {30, -6, 24}, {37, 10, 20}, {37, 11, 25}};
    float most = 0.0f;
    for (const auto& h : held) {
        most = std::fmax(most, Distance(c, hips, h));
    }
    Check("bout 65's hands on the reins are within reach", most <= c.reach);
    const float hilt[3] = {13.0f, 11.0f, 38.0f};
    Check("the hilt in the saddle is well out of reach", Distance(c, hips, hilt) > c.reach + 8.0f);
}

// A press nearer to the hilt or the scabbard than to the reins is theirs.
void TestNearer() {
    const Config c = ParseOld(true, nullptr, 0);
    Reins r;
    Input in = OnReins(c);
    in.pose.hand[1][2] += 8.0f;  // 8 cm from the bar
    in.pose.other[1] = 5.0f;     // 5 from the hilt
    in.grip[1] = true;
    Output o = r.Update(c, in);
    Check("nearer the hilt: not taken", !o.held[1] && o.event[1] == Event::Nearer);
    Reins q;
    in.pose.other[1] = 12.0f;
    o = q.Update(c, in);
    Check("nearer the reins: taken", o.held[1] && o.event[1] == Event::Took);
    Reins u;
    in.pose.other[1] = -1.0f;
    o = u.Update(c, in);
    Check("nothing else near: taken", o.held[1]);
    // The hand-off: the right lets go of the reins and takes the hilt; the left steers on.
    Reins h;
    Input both = OnReins(c);
    both.grip[0] = both.grip[1] = true;
    h.Update(c, both);
    both.grip[1] = false;
    o = h.Update(c, both);
    Check("hand-off: the left keeps the reins, straight", o.held[0] && !o.held[1] &&
                                                             o.mode == Mode::Go);
}

// The tuning after bout 65: drift steers nothing, the steer is smoothed, and a turn holds.
void TestTuning() {
    const Config c = ParseOld(true, nullptr, 0);
    {
        Reins r;  // one hand, drifting 2.5 cm each way: straight all along
        Input in = OnReins(c);
        in.grip[0] = true;
        in.dt = 1.0f / 90.0f;
        r.Update(c, in);
        bool straight = true;
        for (int i = 0; i < 300; ++i) {
            in.pose.hand[0][1] = c.halfWidth + 1.5f * std::sin(0.2f * i);
            in.pose.hand[0][0] = c.forward + 2.5f * std::cos(0.13f * i);
            const Output o = r.Update(c, in);
            straight = straight && o.mode == Mode::Go && o.steer == 0.0f;
        }
        Check("one hand drifting 1.5 cm sideways: straight", straight);
        bool slow = true;
        for (int i = 0; i < 300; ++i) {
            in.pose.hand[0][0] = c.forward - 5.0f + 2.5f * std::cos(0.13f * i);
            slow = slow && r.Update(c, in).brake == 0.0f;
        }
        Check("one hand drifting a few cm back: no brake", slow);
    }
    {
        Reins r;  // bout 65: 9 cm sideways was 41 degrees; bout 131: a smooth curve to 15
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        r.Update(c, in);
        in.pose.hand[0][1] -= 9.0f;
        in.pose.hand[1][1] -= 9.0f;
        Output o = r.Update(c, in);  // no dt: at once
        Check("9 cm to the right: 0.64, in proportion (bout 136)", Near(o.steer, -7.0f / 11.0f, 0.005f) &&
                                                         o.mode == Mode::Right);
        in.pose.hand[0][1] -= 6.0f;
        in.pose.hand[1][1] -= 6.0f;
        o = r.Update(c, in);
        Check("15 cm: a full turn", Near(o.steer, -1.0f));
        in.pose.hand[0][1] -= 15.0f;
        in.pose.hand[1][1] -= 15.0f;
        o = r.Update(c, in);
        Check("30 cm: still a full turn", Near(o.steer, -1.0f));
    }
    {
        Reins r;  // smoothing: a sudden move comes in over about 0.35 s
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        in.dt = 1.0f / 90.0f;
        r.Update(c, in);
        in.pose.hand[0][1] += 20.0f;  // both hands 20 cm left: a full left turn
        in.pose.hand[1][1] += 20.0f;
        Output o = r.Update(c, in);
        Check("smoothed: a little at first", o.steer > 0.0f && o.steer < 0.15f);
        for (int i = 0; i < 18; ++i) {
            o = r.Update(c, in);
        }
        Check("smoothed: most of it after 0.2 s (0.1 s)", o.steer > 0.8f && o.steer < 0.95f);
        for (int i = 0; i < 180; ++i) {
            o = r.Update(c, in);
        }
        Check("smoothed: all of it after 2 s", Near(o.steer, 1.0f, 0.01f) && o.mode == Mode::Left);
        // Back toward straight: the turn holds until nearly straight.
        in.pose.hand[0][1] -= 20.0f - 3.1f;  // 6.2 cm: 2.2 past the dead zone, 0.104
        in.pose.hand[1][1] -= 20.0f - 3.1f;
        for (int i = 0; i < 270; ++i) {
            o = r.Update(c, in);
        }
        Check("hysteresis: 0.1 is still a left turn", Near(o.steer, 0.1f, 0.01f) &&
                                                          o.mode == Mode::Left);
        in.pose.hand[0][1] -= 3.1f;
        in.pose.hand[1][1] -= 3.1f;
        for (int i = 0; i < 270; ++i) {
            o = r.Update(c, in);
        }
        Check("and straight again", o.mode == Mode::Go && Near(o.steer, 0.0f, 0.01f));
    }
}

// Bouts 106 to 108: the left grip at the reins takes them, not the scabbard; a gadget near
// the reins does not take a press there; the grip that got him on holds them.
void TestPriority() {
    const Config c = ParseOld(true, nullptr, 0);
    {
        const float n[12] = {30, 10, 10, 18, 15, 20, 8, 20, 1, 0, 0, 40};
        Check("the guard read (bout 239: 30 by default)",
              c.guard == 30.0f && ParseOld(true, n, 12).guard == 40.0f);
    }
    {
        const float n[12] = {36, 24, 12, 20, 25, 30, 10, 22, 1, 3, 0.2f, 10};
        Check("a guard under the reach is the reach", ParseOld(true, n, 12).guard == 20.0f);
    }
    {
        Reins r;  // the left hand 8 cm from the bar and 3 from the scabbard's anchor
        Input in = OnReins(c);
        in.pose.hand[0][2] += 8.0f;
        in.pose.other[0] = 3.0f;
        in.grip[0] = true;
        const Output o = r.Update(c, in);
        Check("the left grip at the reins takes them, not the scabbard",
              o.held[0] && o.event[0] == Event::Took);
    }
    {
        Reins r;  // within reach, a kunai nearer: the reins all the same
        Input in = OnReins(c);
        in.pose.hand[1][2] += 12.0f;
        in.pose.gadget[1] = 4.0f;
        in.grip[1] = true;
        const Output o = r.Update(c, in);
        Check("within reach: the reins, though a gadget is nearer",
              o.held[1] && o.event[1] == Event::Took);
    }
    {
        Reins r;  // past the reach, within the guard, nothing nearer: the reins
        Input in = OnReins(c);
        in.pose.hand[1][2] += 22.0f;
        in.pose.gadget[1] = 30.0f;
        in.grip[1] = true;
        Output o = r.Update(c, in);
        Check("in the guard, the reins nearest: taken", o.held[1] && o.event[1] == Event::Took);
        Reins g;
        in.pose.gadget[1] = 6.0f;
        o = g.Update(c, in);
        Check("in the guard, a gadget nearer: the gadget's", !o.held[1] &&
                                                               o.event[1] == Event::Gadget);
        Reins h;
        in.pose.gadget[1] = -1.0f;
        in.pose.other[1] = 10.0f;
        o = h.Update(c, in);
        Check("in the guard, the hilt nearer: the hilt's", !o.held[1] &&
                                                             o.event[1] == Event::Nearer);
        Reins f;
        in.pose.other[1] = -1.0f;
        in.pose.hand[1][2] += 10.0f;  // 32 cm: past the guard
        o = f.Update(c, in);
        Check("past the guard: kept from the sword", !o.held[1] && o.event[1] == Event::Shielded);
        Reins s;
        in.pose.other[1] = 8.0f;  // right at the hilt
        o = s.Update(c, in);
        Check("past the guard, right at the hilt: the hilt's (logged as nearer)",
              !o.shield[1] && o.event[1] == Event::Nearer);
        Reins t;  // in the guard, the hilt nearer but 15 cm away: the reins (bout 137)
        Input gi = OnReins(c);
        gi.pose.hand[1][2] += 22.0f;
        gi.pose.other[1] = 15.0f;
        gi.grip[1] = true;
        o = t.Update(c, gi);
        Check("the hilt nearer but not within 12 cm: the reins", o.held[1]);
    }
    {
        Reins r;  // the grip that got him on, held, the hand far from the bar
        Input in = OnReins(c);
        in.pose.hand[1][2] += 60.0f;
        in.grip[1] = true;
        in.carry[1] = true;
        Output o = r.Update(c, in);
        Check("carried from getting on: held without a press",
              o.held[1] && o.event[1] == Event::Carried);
        Check("carried: it steers from where it is", Near(o.steer, 0.0f) && o.mode == Mode::Go);
        Reins b;
        in.busy[1] = true;
        o = b.Update(c, in);
        Check("carried, but the hand holds something: not held", !o.held[1]);
        Reins u;
        in.busy[1] = false;
        in.pose.valid[1] = false;
        o = u.Update(c, in);
        Check("carried, the hand not tracked: not yet", !o.held[1]);
        in.pose.valid[1] = true;
        o = u.Update(c, in);
        Check("and once it is", o.held[1] && o.event[1] == Event::Carried);
        Reins w;
        Input foot = OnReins(c);
        foot.pose.riding = false;
        foot.grip[0] = foot.carry[0] = true;
        o = w.Update(c, foot);
        Check("carried on foot: nothing", !o.any());
    }
    {
        Reins r;  // either hand alone holds and steers them (one grip, either or)
        Input in = OnReins(c);
        in.grip[1] = true;
        r.Update(c, in);
        in.pose.hand[1][1] += 18.0f;  // the right hand 18 cm left: a full left turn
        const Output o = r.Update(c, in);
        Check("the right hand alone steers", o.held[1] && !o.held[0] && Near(o.steer, 1.0f));
    }
}

// Bout 131: loose and forgiving. The neutral recentres in the dead zone, a second hand does
// not make the steer jump, and both hands pushed forward gallop.
void TestLoose() {
    const Config c = ParseOld(true, nullptr, 0);
    {
        Reins r;  // one hand held 3 cm left (in the dead zone) for 20 s: that is the neutral
        Input in = OnReins(c);
        in.grip[0] = true;
        in.dt = 1.0f / 90.0f;
        r.Update(c, in);
        in.pose.hand[0][1] += 1.5f;
        Output o{};
        for (int i = 0; i < 1800; ++i) {
            o = r.Update(c, in);
        }
        Check("drift in the dead zone: the neutral follows it", std::fabs(o.sideways) < 0.5f &&
                                                                    o.mode == Mode::Go);
        in.pose.hand[0][1] += 5.0f;  // 8 from the grab, 5 from the neutral
        for (int i = 0; i < 180; ++i) {
            o = r.Update(c, in);
        }
        Check("and a turn is measured from there", Near(o.sideways, 5.0f, 0.6f) &&
                                                     o.steer > 0.2f && o.steer < 0.35f);
        in.pose.hand[0][1] += 7.0f;  // 12 from the neutral, held 10 s
        for (int i = 0; i < 900; ++i) {
            o = r.Update(c, in);
        }
        Check("a turn held outside the dead zone is not recentred", Near(o.sideways, 12.0f, 0.6f) &&
                                                                     o.mode == Mode::Left);
    }
    {
        Reins r;  // the left hand 10 cm right; then the right takes them too
        Input in = OnReins(c);
        in.grip[0] = true;
        r.Update(c, in);
        in.pose.hand[0][1] -= 10.0f;
        Output o = r.Update(c, in);
        const float before = o.steer;
        in.grip[1] = true;
        o = r.Update(c, in);
        Check("a second hand takes them: the steer does not jump",
              o.held[0] && o.held[1] && Near(o.sideways, -10.0f) && Near(o.steer, before));
    }
    {
        Reins r;  // both hands forward: a spur, with a little hysteresis
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        r.Update(c, in);
        in.pose.hand[0][0] += 19.0f;
        Output o = r.Update(c, in);
        Check("one hand forward: no gallop", !o.gallop && !o.spur);
        in.pose.hand[1][0] += 19.0f;
        o = r.Update(c, in);
        Check("both forward 19 cm: a spur and the click (speed not known)",
              o.gallop && o.spur && o.click && !o.flicked && Near(o.forward, 19.0f));
        o = r.Update(c, in);
        Check("held there: one spur only", o.gallop && !o.spur && !o.click);
        in.pose.hand[0][0] -= 6.0f;
        in.pose.hand[1][0] -= 6.0f;
        o = r.Update(c, in);
        Check("13 cm: still (hysteresis)", o.gallop);
        in.pose.hand[0][0] -= 6.0f;
        in.pose.hand[1][0] -= 6.0f;
        o = r.Update(c, in);
        Check("7 cm: no longer", !o.gallop);
        const float n[14] = {36, 24, 12, 16, 25, 15, 10, 22, 1, 4, 0.35f, 26, 6, 0};
        const Config off = ParseOld(true, n, 14);
        Reins q;
        Input f = OnReins(off);
        f.grip[0] = f.grip[1] = true;
        q.Update(off, f);
        f.pose.hand[0][0] += 20.0f;
        f.pose.hand[1][0] += 20.0f;
        Check("push 0: no gallop", !q.Update(off, f).gallop);
    }
}

// Bout 134: the flick of the reins, the click only when not galloping, and backing up.
void TestFlickAndBack() {
    const Config c = ParseOld(true, nullptr, 0);
    const auto flick = [&](float speed, float perFrame, int frames, bool* clicked) {
        Reins r;
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        in.dt = 1.0f / 90.0f;
        in.speed = speed;
        r.Update(c, in);
        int spurs = 0;
        *clicked = false;
        for (int i = 0; i < frames; ++i) {
            in.pose.hand[0][0] += perFrame;
            in.pose.hand[1][0] += perFrame;
            in.pose.hand[0][2] -= 0.3f * perFrame;
            in.pose.hand[1][2] -= 0.3f * perFrame;
            const Output o = r.Update(c, in);
            spurs += o.spur && o.flicked ? 1 : 0;
            *clicked = *clicked || o.click;
        }
        return spurs;
    };
    bool clicked = false;
    Check("a flick (1 cm a frame for 10 frames, forward and down): one spur, the click",
          flick(300.0f, 1.5f, 10, &clicked) == 1 && clicked);
    Check("a flick while galloping: a spur, no click (it would stop the gallop)",
          flick(800.0f, 1.5f, 10, &clicked) == 1 && !clicked);
    Check("a slow push forward (0.05 cm a frame): no flick", flick(300.0f, 0.05f, 150, &clicked) == 0);
    {
        Reins r;  // two flicks: each counts, not within 0.4 s of the last
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        in.dt = 1.0f / 90.0f;
        r.Update(c, in);
        int spurs = 0;
        for (int i = 0; i < 180; ++i) {  // 2 s: forward 1 cm a frame for 9, back for 9
            const float step = (i / 9) % 2 == 0 ? 1.5f : -1.5f;
            in.pose.hand[0][0] += step;
            in.pose.hand[1][0] += step;
            spurs += r.Update(c, in).flicked ? 1 : 0;
        }
        Check("shaking the reins for 2 s: a spur at most every 0.4 s", spurs >= 3 && spurs <= 5);
    }
    {
        Reins r;  // pulled past the stop and held there: back up after 0.5 s
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        in.dt = 1.0f / 90.0f;
        r.Update(c, in);
        in.pose.hand[0][0] -= 23.0f;
        in.pose.hand[1][0] -= 23.0f;
        Output o = r.Update(c, in);
        Check("pulled 23 cm: stop, not yet back", o.mode == Mode::Stop && !o.reverse);
        for (int i = 0; i < 40; ++i) {
            o = r.Update(c, in);
        }
        Check("0.45 s: still stopped", o.mode == Mode::Stop);
        for (int i = 0; i < 10; ++i) {
            o = r.Update(c, in);
        }
        Check("0.56 s: backing up", o.mode == Mode::Back && o.reverse);
        float x = 9.0f, y = 9.0f;
        Check("backing up: the stick straight back",
              Reins::Stick(c, o, 0.0f, 0.0f, &x, &y) && Near(x, 0.0f) && Near(y, -1.0f));
        Check("the stick to a side still wins", !Reins::Stick(c, o, 0.8f, 0.0f, &x, &y));
        in.pose.hand[0][0] += 4.0f;
        in.pose.hand[1][0] += 4.0f;  // 19 cm: near the stop, still backing
        o = r.Update(c, in);
        Check("eased to 19 cm: still backing up", o.reverse);
        in.pose.hand[0][0] += 6.0f;
        in.pose.hand[1][0] += 6.0f;  // 13 cm
        o = r.Update(c, in);
        Check("eased to 13 cm: no longer", !o.reverse && o.mode == Mode::Slow);
    }
    {
        Reins r;  // pulled far past the stop: back up at once
        Input in = OnReins(c);
        in.grip[0] = in.grip[1] = true;
        r.Update(c, in);
        in.pose.hand[0][0] -= 31.0f;
        in.pose.hand[1][0] -= 31.0f;
        const Output o = r.Update(c, in);
        Check("pulled 31 cm (8 past the stop): backing up at once", o.reverse && o.mode == Mode::Back);
        const float n[15] = {36, 24, 12, 16, 25, 15, 10, 22, 1, 4, 0.35f, 26, 6, 18, 0};
        const Config never = ParseOld(true, n, 15);
        Reins q;
        Input f = OnReins(never);
        f.grip[0] = f.grip[1] = true;
        f.dt = 1.0f / 90.0f;
        q.Update(never, f);
        f.pose.hand[0][0] -= 40.0f;
        f.pose.hand[1][0] -= 40.0f;
        Output g{};
        for (int i = 0; i < 90; ++i) {
            g = q.Update(never, f);
        }
        Check("reverse 0: never backs up", !g.reverse && g.mode == Mode::Stop);
    }
    {
        Reins r;  // letting go: nothing held, no stick from the reins (the horse stands)
        Input in = OnReins(c);
        in.grip[0] = true;
        r.Update(c, in);
        in.grip[0] = false;
        const Output o = r.Update(c, in);
        float x = 0.0f, y = 0.0f;
        Check("let go: the reins give no stick", !o.any() && !Reins::Stick(c, o, 0.0f, 0.0f, &x, &y));
    }
}

// Bout 139: the reins as they are seen count for a press too.
void TestSeen() {
    const Config c = ParseOld(true, nullptr, 0);
    Reins r;
    Input in = OnReins(c);
    in.pose.hand[0][0] += 60.0f;  // 60 cm ahead of the bar: on the neck
    in.grip[0] = true;
    Output o = r.Update(c, in);
    Check("on the neck, no rein known: not taken", !o.held[0]);
    Reins s;
    in.pose.rein = true;
    for (int side = 0; side < 2; ++side) {
        const float end[3] = {c.forward, side == 0 ? 12.0f : -12.0f, c.up};
        const float bit[3] = {c.forward + 110.0f, side == 0 ? 6.0f : -6.0f, c.up};
        for (int k = 0; k < 3; ++k) {
            in.pose.reinEnd[side][k] = end[k];
            in.pose.reinBit[side][k] = bit[k];
        }
    }
    in.grip[0] = false;
    s.Update(c, in);
    in.grip[0] = true;
    o = s.Update(c, in);
    Check("on the rein as it is seen, 60 cm along it: taken", o.held[0] &&
                                                              o.distance[0] < 5.0f);
    const float p[3] = {0, 0, 10}, a[3] = {0, 0, 0}, b[3] = {10, 0, 0};
    Check("segment: from the line", Near(SegmentDistance(p, a, b), 10.0f));
}
}  // namespace

int main() {
    TestParse();
    TestDistance();
    TestTake();
    TestSteer();
    TestStick();
    TestPlace();
    TestNearer();
    TestTuning();
    TestPriority();
    TestLoose();
    TestFlickAndBack();
    TestSeen();
    std::printf("reins_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
