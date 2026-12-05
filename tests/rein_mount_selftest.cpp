// Offline checks for getting on and off the horse with the reins (ReinMount.h): the mount
// press on foot, who wins the grip there, the grip carried into the saddle, and the dismount
// after letting go. Run: build\bin\rein_mount_selftest.exe
#include <cmath>
#include <cstdio>

#include "game/ReinMount.h"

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

using namespace tsv::reinmount;

void TestParse() {
    const Config d = Parse(true, nullptr);
    Check("defaults: on, RT and Y, 1 s, 35 cm, 3 s, no dismount by letting go (bout 134)",
          d.on && d.mount == Button::RT && d.dismount == Button::Y && d.letGo == 1.0f &&
              d.reach == 35.0f && d.afterWeapon == 3.0f && !d.letGoDismount);
    Check("RT: the mount button (bout 167)", Parse(true, "RT Y").mount == Button::RT && Parse(true, "RT Y").dismount == Button::Y);
    Check("letgo: letting go gets him off", Parse(true, "Y LetGo 2").letGoDismount &&
                                                Near(Parse(true, "Y letgo 2").letGo, 2.0f));
    Check("off", !Parse(false, "Y B 2").on);
    const Config b = Parse(true, "y b 1.5 30 4");
    Check("two buttons and three numbers", b.mount == Button::Y && b.dismount == Button::B &&
                                               Near(b.letGo, 1.5f) && Near(b.reach, 30.0f) &&
                                               Near(b.afterWeapon, 4.0f));
    const Config one = Parse(true, "A\r\n");
    Check("one button: both", one.mount == Button::A && one.dismount == Button::A);
    const Config wild = Parse(true, "Q 99 2 -1 hello 7");
    Check("an unknown word and out-of-range numbers keep the defaults",
          wild.mount == Button::RT && wild.letGo == 1.0f && wild.reach == 35.0f &&
              wild.afterWeapon == 7.0f);
}

void TestFoot() {
    // Jin's root at (100, 200, 0) facing +Y in the world (forward +Y, left -X, up +Z).
    const float root[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 0, 1};
    // The reins 50 cm ahead of him, 150 up, 25.1 apart across.
    const float ends[2][3] = {{100 - 12.55f, 250, 150}, {100 + 12.55f, 250, 150}};
    const float onBar[3] = {50, 0, 150};  // model: 50 forward, the middle, 150 up
    Check("on the reins: 0", Near(FootDistance(ends, root, onBar), 0.0f));
    const float above[3] = {50, 5, 160};
    Check("10 above them: 10", Near(FootDistance(ends, root, above), 10.0f));
    const float past[3] = {50, 12.55f + 20.0f, 150};  // 20 past the left end
    Check("past the left end: from the end", Near(FootDistance(ends, root, past), 20.0f));
    const float wide[2][3] = {{0, 250, 150}, {200, 250, 150}};
    Check("not a pair of reins: -1", FootDistance(wide, root, onBar) == -1.0f);
    const float bad[2][3] = {{NAN, 250, 150}, {100, 250, 150}};
    Check("not finite: -1", FootDistance(bad, root, onBar) == -1.0f);
}

Input OnFoot(uint64_t now) {
    Input in;
    in.now = now;
    in.riding = 0;
    in.foot[0] = 40.0f;
    in.foot[1] = 10.0f;
    return in;
}

Config LetGo() {
    Config c;
    c.letGoDismount = true;
    return c;
}

void TestMount() {
    const Config c;
    {
        const Config c = LetGo();
        Mount m;
        Input in = OnFoot(1000);
        Output o = m.Update(c, in);
        Check("near, no grip: nothing", o.event == Event::None && !o.press && !o.swallow[1]);
        in.grip[1] = true;
        in.now = 1010;
        o = m.Update(c, in);
        Check("RG at the reins: mount, RT pressed, the grip swallowed",
              o.event == Event::Mount && o.side == 1 && o.press && o.button == Button::RT &&
                  o.swallow[1] && !o.swallow[0]);
        in.now = 1010 + kPressMs + 1;
        o = m.Update(c, in);
        Check("one short press", !o.press && o.swallow[1] && o.event == Event::None);
        // In the saddle with the grip still held: carried.
        in.riding = 1;
        in.now = 2500;
        o = m.Update(c, in);
        Check("in the saddle, still held: carried", o.carry[1] && o.event == Event::Carried &&
                                                        !o.carry[0] && o.swallow[1]);
        in.reinsHeld = true;
        in.now = 2510;
        o = m.Update(c, in);
        Check("the reins held: armed, still carried", o.carry[1] && o.event == Event::Armed &&
                                                          m.armed());
        // Let go of the grip: the reins let go too (Reins.h); 1 s later, off.
        in.grip[1] = false;
        in.reinsHeld = false;
        in.now = 2600;
        o = m.Update(c, in);
        Check("let go: not carried, not yet off", !o.carry[1] && !o.swallow[1] && !o.press &&
                                                      o.event == Event::None);
        in.now = 3400;
        o = m.Update(c, in);
        Check("0.89 s: not yet", !o.press && Near(o.free, 0.89f));
        in.now = 3600;
        o = m.Update(c, in);
        Check("1 s with no hand on them: dismount", o.event == Event::Dismount && o.press);
        in.now = 6000;
        o = m.Update(c, in);
        Check("pressed once, not again", !o.press && o.event == Event::None);
        in.riding = 0;
        in.now = 6500;
        o = m.Update(c, in);
        Check("off the horse: nothing", o.event == Event::None && !m.armed());
    }
    {
        Mount m;  // the left grip, too far
        Input in = OnFoot(1000);
        in.grip[0] = true;
        const Output o = m.Update(c, in);
        Check("LG 40 cm from them: nothing", o.event == Event::None && !o.press && !o.swallow[0]);
    }
    {
        Mount m;  // a grip held from elsewhere does not take them
        Input in = OnFoot(1000);
        in.foot[1] = 60.0f;
        in.grip[1] = true;
        m.Update(c, in);
        in.foot[1] = 5.0f;
        in.now = 1100;
        const Output o = m.Update(c, in);
        Check("held from elsewhere: nothing", o.event == Event::None && !o.press);
    }
    {
        Mount m;  // the hand holds the sword
        Input in = OnFoot(1000);
        in.busy[1] = true;
        in.grip[1] = true;
        const Output o = m.Update(c, in);
        Check("a busy hand: refused, not swallowed", o.event == Event::Refused && !o.press &&
                                                         !o.swallow[1]);
        Mount w;  // the sword drawn in the other hand: Y would be the heavy attack
        Input drawn = OnFoot(1000);
        drawn.weaponOut = true;
        drawn.grip[0] = true;
        drawn.foot[0] = 8.0f;
        const Output d = w.Update(c, drawn);
        Check("the sword drawn: refused", d.event == Event::Refused && !d.press && !d.swallow[0]);
    }
    {
        Mount m;  // nearer the hilt, or a gadget
        Input in = OnFoot(1000);
        in.other[1] = 6.0f;
        in.grip[1] = true;
        Output o = m.Update(c, in);
        Check("nearer the hilt: the sword's", o.event == Event::Elsewhere && !o.press &&
                                                  !o.swallow[1]);
        Mount g;
        in.other[1] = -1.0f;
        in.gadget[1] = 4.0f;
        o = g.Update(c, in);
        Check("nearer a gadget: the gadget's", o.event == Event::Elsewhere && !o.swallow[1]);
    }
    {
        Mount m;  // riding unknown, or off
        Input in = OnFoot(1000);
        in.riding = -1;
        in.grip[1] = true;
        Output o = m.Update(c, in);
        Check("riding not known: nothing", o.event == Event::None && !o.press);
        Mount off;
        Config no = c;
        no.on = false;
        in.riding = 0;
        o = off.Update(no, in);
        Check("no_rein_mount.txt: nothing", o.event == Event::None && !o.press && !o.swallow[1]);
    }
    {
        Mount m;  // two presses close together: the second is not pressed
        Input in = OnFoot(1000);
        in.grip[1] = true;
        Output o = m.Update(c, in);
        in.grip[1] = false;
        in.now = 1200;
        m.Update(c, in);
        in.grip[1] = true;
        in.now = 1300;
        o = m.Update(c, in);
        Check("again within the cooldown: taken, not pressed", o.event == Event::Mount &&
                                                                   !o.press && o.swallow[1]);
    }
}

void TestRide() {
    const Config c = LetGo();
    {
        Mount m;  // on with Y (never held the reins): never pressed off
        Input in;
        in.riding = 1;
        for (uint64_t t = 1000; t <= 20000; t += 100) {
            in.now = t;
            const Output o = m.Update(c, in);
            if (o.press) {
                Check("never held: never off", false);
                return;
            }
        }
        Check("never held: never off", true);
    }
    {
        Mount m;  // the sword drawn: the time waits, then 3 s to take them again
        Input in;
        in.riding = 1;
        in.now = 1000;
        in.reinsHeld = true;
        m.Update(c, in);
        in.reinsHeld = false;
        in.busy[1] = true;  // the right hand draws; the left let go too
        bool pressed = false;
        for (uint64_t t = 1100; t <= 10000; t += 100) {
            in.now = t;
            pressed = pressed || m.Update(c, in).press;
        }
        Check("with the sword in hand: never off", !pressed);
        in.busy[1] = false;  // put away at 10 s
        in.now = 12000;
        Output o = m.Update(c, in);
        Check("2 s after the sword: not yet", !o.press);
        in.now = 13100;
        o = m.Update(c, in);
        Check("3 s after the sword: off", o.press && o.event == Event::Dismount);
    }
    {
        Mount m;  // one hand to the other: no gap, no dismount
        Input in;
        in.riding = 1;
        bool pressed = false;
        for (uint64_t t = 1000; t <= 5000; t += 50) {
            in.now = t;
            in.reinsHeld = !(t >= 2000 && t < 2600);  // 0.6 s between the hands
            pressed = pressed || m.Update(c, in).press;
        }
        Check("0.6 s between hands: still on", !pressed);
    }
    {
        Mount m;  // taken again after a dismount press that did nothing: armed again
        Input in;
        in.riding = 1;
        in.now = 1000;
        in.reinsHeld = true;
        m.Update(c, in);
        in.reinsHeld = false;
        in.now = 2100;
        Output o = m.Update(c, in);
        Check("off pressed", o.press);
        in.reinsHeld = true;
        in.now = 5000;
        m.Update(c, in);
        in.reinsHeld = false;
        in.now = 6100;
        o = m.Update(c, in);
        Check("held again, let go again: pressed again", o.press && o.event == Event::Dismount);
    }
}

// Bout 134: the grab to get on is lit, tried again while held, and letting go in the saddle
// no longer gets him off.
void TestBout134() {
    Check("glow: bright within the reach", MountGlow(20.0f, 35.0f) == 1.0f &&
                                               MountGlow(35.0f, 35.0f) == 1.0f);
    Check("glow: faint within 1.5 m", MountGlow(80.0f, 35.0f) > 0.0f &&
                                          MountGlow(80.0f, 35.0f) < 1.0f);
    Check("glow: none further, or not known", MountGlow(200.0f, 35.0f) == 0.0f &&
                                                  MountGlow(-1.0f, 35.0f) == 0.0f &&
                                                  MountGlow(NAN, 35.0f) == 0.0f);
    const Config c;
    {
        Mount m;  // held on foot and the game missed it: pressed again, three times in all
        Input in = OnFoot(1000);
        in.grip[1] = true;
        Output o = m.Update(c, in);
        Check("the first press", o.event == Event::Mount && o.press && o.tries == 1);
        int presses = 1;
        int retries = 0;
        bool pressing = true;
        for (uint64_t t = 1050; t <= 8000; t += 50) {
            in.now = t;
            o = m.Update(c, in);
            if (o.press && !pressing) {
                ++presses;
            }
            retries += o.event == Event::Retry ? 1 : 0;
            pressing = o.press;
        }
        Check("still on foot: pressed again, 3 presses in all", presses == 3 && retries == 2 &&
                                                                    o.tries == 3);
        Mount r;  // in the saddle after the first: no more
        Input on = OnFoot(1000);
        on.grip[1] = true;
        r.Update(c, on);
        on.riding = 1;
        bool again = false;
        for (uint64_t t = 1500; t <= 6000; t += 50) {
            on.now = t;
            again = again || r.Update(c, on).event == Event::Retry;
        }
        Check("on the horse: no retry", !again);
        Mount w;  // walked away holding the grip: no retry
        Input away = OnFoot(1000);
        away.grip[1] = true;
        w.Update(c, away);
        away.foot[1] = 200.0f;
        bool far = false;
        for (uint64_t t = 1500; t <= 6000; t += 50) {
            away.now = t;
            far = far || w.Update(c, away).event == Event::Retry;
        }
        Check("walked away: no retry", !far);
    }
    {
        Mount m;  // the default: letting go of the reins in the saddle never gets him off
        Input in;
        in.riding = 1;
        in.now = 1000;
        in.reinsHeld = true;
        m.Update(c, in);
        in.reinsHeld = false;
        bool pressed = false;
        for (uint64_t t = 1100; t <= 20000; t += 100) {
            in.now = t;
            pressed = pressed || m.Update(c, in).press;
        }
        Check("let go in the saddle: he stays on (the horse stands)", !pressed && m.armed());
    }
}

}  // namespace

int main() {
    TestParse();
    TestFoot();
    TestMount();
    TestRide();
    TestBout134();
    std::printf("rein_mount_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
