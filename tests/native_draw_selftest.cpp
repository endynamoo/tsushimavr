// Offline checks for drawing the sword by hand (src/game/NativeDraw.h), and for the
// buttons it uses (src/xr/SwordButtons.h).
//
//   build\bin\native_draw_selftest.exe

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <string>

#include "game/NativeDraw.h"
#include "game/Tanto.h"
#include "xr/StickShift.h"
#include "xr/SwordButtons.h"

using namespace tsv::nativedraw;
using tsv::xr::SwordButtons;
using tsv::xr::SwordState;
using Pad = tsv::input::GamepadState;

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

bool Near(float a, float b, float tolerance = 0.01f) {
    return std::fabs(a - b) <= tolerance;
}

// A joint turned by `yaw` and then `pitch`, at a place (rows are its axes).
void Joint(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

void TestLocal() {
    for (const float yaw : {-2.5f, -0.7f, 0.0f, 1.2f, 3.0f}) {
        for (const float pitch : {-1.0f, 0.0f, 0.5f}) {
            float joint[16], point[3], back[3];
            Joint(yaw, pitch, 12.0f, -30.0f, 95.0f, joint);
            const float local[3] = {4.0f, -7.0f, -23.7f};
            ToModel(local, joint, point);
            Check("local: reads", ToLocal(point, joint, back));
            for (int i = 0; i < 3; ++i) {
                Check("local: round trip", Near(back[i], local[i]));
            }
            float local16[16], whole[16];
            Joint(0.4f, -0.3f, 4.0f, -7.0f, -23.7f, local16);
            Compose(local16, joint, whole);
            Check("compose: rigid", tsv::nativesword::Rigid(whole));
            Check("compose: same place", Near(whole[12], point[0]) &&
                                             Near(whole[13], point[1]) &&
                                             Near(whole[14], point[2]));
        }
    }
    const float nan = std::numeric_limits<float>::quiet_NaN();
    float joint[16], out[3] = {5.0f, 6.0f, 7.0f};
    Joint(0.3f, 0.2f, 0.0f, 0.0f, 0.0f, joint);
    const float bad[3] = {0.0f, nan, 0.0f};
    Check("local: unreadable point refused", !ToLocal(bad, joint, out));
    joint[0] *= 2.0f;
    const float good[3] = {1.0f, 2.0f, 3.0f};
    Check("local: scaled joint refused", !ToLocal(good, joint, out));
    Check("local: refusals leave out alone", out[0] == 5.0f && out[1] == 6.0f && out[2] == 7.0f);
}

void TestBlend() {
    for (const float yaw : {-3.1f, -1.0f, 0.0f, 0.4f, 2.0f, 3.1f}) {
        for (const float pitch : {-1.4f, 0.0f, 0.9f, 3.0f}) {
            float a[16], b[16], out[16];
            Joint(0.2f, -0.5f, 1.0f, 2.0f, 3.0f, a);
            Joint(yaw, pitch, 11.0f, -8.0f, 43.0f, b);
            bool start = Blend(a, b, 0.0f, out);
            for (int i = 0; i < 16; ++i) {
                start = start && Near(out[i], a[i], 0.002f);
            }
            Check("blend: starts at a", start);
            bool end = Blend(a, b, 1.0f, out);
            for (int i = 0; i < 16; ++i) {
                end = end && Near(out[i], b[i], 0.002f);
            }
            Check("blend: ends at b", end);
            float last[16];
            Blend(a, b, 0.0f, last);
            float biggest = 0.0f;
            bool rigid = true;
            for (int step = 1; step <= 50; ++step) {
                rigid = rigid && Blend(a, b, step / 50.0f, out) && tsv::nativesword::Rigid(out);
                for (int i = 0; i < 12; ++i) {
                    biggest = std::fmax(biggest, std::fabs(out[i] - last[i]));
                    last[i] = out[i];
                }
            }
            Check("blend: rigid all the way", rigid);
            Check("blend: never jumps", biggest < 0.08f);
        }
    }
    float a[16], bad[16] = {}, out[16];
    Joint(0, 0, 0, 0, 0, a);
    Check("blend: collapsed joint refused", !Blend(a, bad, 0.5f, out) && !Blend(bad, a, 0.5f, out));
}

constexpr float kHomeJoint[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// Runs at 72 updates a second with a pretend game, which draws when LB is pressed.
struct Player {
    SwordDraw draw;
    SwordDraw::Input in;
    SwordDraw::Output out;
    bool gameWorks = true;
    int drawPresses = 0;
    float biggestStep = 0.0f;  // of the sword, while it stays in the scabbard

    Player() {
        in.now = 100000;
        in.dt = 1.0f / 72.0f;
        in.drawn = 0;
        in.valid[0] = in.valid[1] = true;
        Rest();
        Run(50);
    }

    void Rest() {
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 3; ++i) {
                in.at[side][i] = kGrab[side][i];
            }
        }
    }

    float yaw = 0.0f, pitch = 0.0f;  // of the left hand

    void Once() {
        in.now += 14;
        Joint(yaw, pitch, in.at[0][0], in.at[0][1], in.at[0][2], in.leftHand);
        const SwordDraw::Output before = out;
        out = draw.Update(in);
        if (before.state == State::Sliding && out.state == State::Sliding) {
            biggestStep = std::fmax(biggestStep, std::fabs(out.travel - before.travel));
        }
        drawPresses += out.pressDraw && !before.pressDraw ? 1 : 0;
        if (out.pressDraw && gameWorks) {
            in.drawn = 1;
        }
    }

    void Run(int ms) {
        for (int t = 0; t < ms; t += 14) {
            Once();
        }
    }

    // Moves a hand along the scabbard over `ms`.
    void Move(int side, float z, int ms) {
        const int steps = ms / 14;
        for (int i = 0; i < steps; ++i) {
            in.at[side][2] += z / steps;
            Once();
        }
    }
};

// The player's own draw with one hand. The grip stays held.
void DrawIt(Player* p) {
    p->in.grip[1] = true;
    p->Run(50);
    p->Move(1, -75.0f, 700);
    p->Run(300);
    Check("draw it: in his hand", p->out.state == State::Held && p->out.place == 0.0f);
}

void TestTwoHands() {
    Player p;
    Check("stored: both can be taken", p.out.state == State::Stored && p.out.inReach[0] && p.out.inReach[1]);
    p.in.grip[0] = p.in.grip[1] = true;
    p.Run(200);
    Check("two hands: both held", p.out.hold[0] && p.out.hold[1]);
    Check("two hands: the right wrist is anchored", p.out.weight == 1.0f);
    Check("two hands: nothing pressed yet", p.drawPresses == 0 && p.out.state == State::Stored);
    p.Move(1, -2.0f, 100);
    // The blade begins to come with the hand (Loose), but nothing is asked of the game.
    Check("two hands: 2 cm is not a draw",
          p.drawPresses == 0 && p.out.state == State::Stored && p.out.travel > 0.5f &&
              p.out.travel < 2.0f);
    p.Move(1, -3.0f, 100);
    Check("two hands: 5 cm starts it", p.drawPresses == 1 && p.out.state == State::Sliding);
    p.Run(300);
    Check("two hands: the sword follows exactly", Near(p.out.travel, 5.0f, 0.05f));
    Check("two hands: straight", Near(p.out.sword[10], 1.0f) && Near(p.out.sword[14], -5.0f, 0.05f));
    p.Move(1, -22.0f, 400);
    p.Move(0, 20.0f, 300);
    p.Run(300);
    Check("two hands: both follow", Near(p.out.travel, 47.0f, 0.05f) && Near(p.out.back, 20.0f, 0.05f));
    Check("two hands: they add up", Near(p.out.pull, 47.0f, 0.05f) && p.out.state == State::Sliding);
    float handle[3];
    ToModel(kGrab[1], p.out.sword, handle);
    Check("two hands: anchored on the handle",
          Near(p.out.anchor[0], handle[0], 0.05f) && Near(p.out.anchor[1], handle[1], 0.05f) &&
              Near(p.out.anchor[2], handle[2], 0.05f));
    Check("two hands: the scabbard went with the hand", Near(p.out.scabbard[14], 20.0f, 0.05f));
    Check("two hands: in the scabbard until clear", p.out.place == 1.0f);
    p.Move(1, -3.0f, 50);
    Check("two hands: 50 cm is not out", p.out.state == State::Sliding);
    p.Move(1, -4.0f, 50);
    Check("two hands: out at 60%", p.out.state == State::Held && !p.out.hold[1]);
    Check("two hands: the left hand keeps the scabbard", p.out.hold[0]);
    float lastPlace = p.out.place, change = 0.0f, biggest = 0.0f;
    Check("two hands: starts to leave from the scabbard", lastPlace > 0.99f);
    for (int i = 0; i < 20; ++i) {
        const float travel = p.out.travel;
        p.Once();
        change = std::fmax(change, std::fabs(p.out.place - lastPlace));
        biggest = std::fmax(biggest, std::fabs(p.out.travel - travel));
        Check("two hands: it is out before it turns",
              p.out.place >= 1.0f || p.out.travel > kClear);
        lastPlace = p.out.place;
    }
    Check("two hands: goes to the hand smoothly", change < 0.15f && biggest < 4.0f);
    p.Run(300);
    Check("two hands: in the hand", p.out.place == 0.0f && p.out.weight == 0.0f);
    Check("two hands: scabbard stays in the left hand", Near(p.out.back, 20.0f, 0.1f));
    Check("two hands: one press", p.drawPresses == 1);
    Check("two hands: never jumps", p.biggestStep < 3.0f);

    // Letting go of the scabbard only.
    p.in.grip[0] = false;
    p.Run(700);
    Check("held: the sword stays in his hand", p.out.state == State::Held);
    Check("held: the scabbard goes back to the holster", p.out.back < 0.1f && !p.out.moved);
    // Being near the scabbard does not put it away, and the right grip is never the game's.
    p.Rest();
    p.Run(300);
    Check("held: only sliding it in puts it away", p.out.state == State::Held);
    Check("held: both grips are the sword's there", p.out.inReach[0] && p.out.inReach[1]);
}

// "Like butter" (the owner, 2026-12-03): the blade follows the hand's pull, and comes to the
// hand without stopping or jumping. One hand on the hip, pulling straight out at `speed`.
struct Pull {
    Player p;
    float hand = 0.0f;  // cm the hand has pulled
    float step = 0.0f;  // cm the blade moved in the last image

    explicit Pull(int gameMs = 0) : game(gameMs) {
        p.gameWorks = gameMs == 0;
        p.in.grip[1] = true;
        p.Run(50);
    }
    void Once(float speed) {
        hand += speed / 72.0f;
        p.in.at[1][2] = kGrab[1][2] - hand;
        const float was = p.out.travel;
        p.Once();
        step = p.out.travel - was;
        if (p.out.pressDraw && pressed == 0) {
            pressed = p.in.now;
        }
        if (pressed != 0 && p.in.now - pressed >= static_cast<uint64_t>(game)) {
            p.in.drawn = 1;  // a game that takes this long to draw
        }
    }

    int game;
    uint64_t pressed = 0;
};

float Degrees(const float a[3], const float b[3]) {
    const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, dot))) * 57.2958f;
}

void TestButter() {
    // From the first centimetre a little, and once the draw has started, exactly: also while
    // the game is slow to draw (190 ms after a landing, 2026-12-03). It used to wait in the
    // scabbard and catch up, 9 to 12 cm behind (40 with that game).
    for (const float speed : {40.0f, 100.0f, 250.0f, 400.0f}) {
        for (const int gameMs : {0, 190}) {
            Pull d(gameMs);
            float early = 0.0f, behind = 0.0f;
            for (int i = 0; i < 300 && d.p.out.state != State::Held; ++i) {
                d.Once(speed);
                if (d.p.out.state == State::Stored || d.p.out.state == State::Sheathed) {
                    early = std::fmax(early, d.hand - d.p.out.travel);
                } else if (d.p.out.state != State::Held) {
                    behind = std::fmax(behind, std::fabs(d.hand - d.p.out.travel));
                }
            }
            Check("butter: drawn", d.p.out.state == State::Held && d.p.drawPresses == 1);
            Check("butter: before the draw starts, it comes a little", early < 2.5f);
            Check("butter: then it is never behind the hand", behind < 0.5f);
        }
    }

    // The hand-off. The hand stops when the blade comes free, or pulls on.
    for (const float speed : {50.0f, 120.0f, 250.0f, 400.0f}) {
        for (const bool on : {false, true}) {
            Pull d;
            float last = 0.0f;  // the blade's last step while the hand slid it
            float slowest = 1.0e9f;
            while (d.p.out.state != State::Held && d.hand < 120.0f) {
                d.Once(speed);
                if (d.p.out.state != State::Held) {
                    last = d.step;
                } else {
                    slowest = d.step / last;  // the image in which it came free
                }
            }
            Check("butter: free at 60%", d.p.out.state == State::Held && d.p.out.place == 1.0f);
            // His hand stays on the handle (anchor) until it turns, without anchors.txt too.
            float onSword[3];
            Check("butter: readable", ToLocal(d.p.out.anchor, d.p.out.sword, onSword));
            float fastest = d.step, ahead = d.p.out.travel - d.hand, onHandle = 0.0f;
            float lastSlide = d.step, coast = -1.0f, placeStep = 0.0f;
            float firstPlace = -1.0f, weight = 1.0f, jump = 0.0f, swing = 0.0f;
            int images = 0, clearAt = d.p.out.travel >= kOutside ? 0 : -1, inHandAt = -1;
            // The sword in the player's hand, 110 degrees from the scabbard's line.
            const float toHand[3] = {0.94f, 0.0f, -0.342f};
            float shownWas[16], hand[16];
            Tilted(toHand, d.p.in.at[1], hand);
            Blend(hand, d.p.out.sword, d.p.out.place, shownWas);
            for (int i = 0; i < 72 && d.p.out.place > 0.0f; ++i) {
                ++images;
                const float placeWas = d.p.out.place;
                const bool wasClear = d.p.out.travel >= kOutside;
                d.Once(on ? speed : 0.0f);
                if (!wasClear) {
                    if (images < 5) {
                        slowest = std::fmin(slowest, d.step / last);
                    }
                    fastest = std::fmax(fastest, d.step);
                    ahead = std::fmin(ahead, d.p.out.travel - d.hand);
                    lastSlide = d.step;
                    float now[3];
                    ToLocal(d.p.out.anchor, d.p.out.sword, now);
                    onHandle = std::fmax(onHandle, std::hypot(now[0] - onSword[0],
                                                              now[1] - onSword[1],
                                                              now[2] - onSword[2]));
                    weight = std::fmin(weight, d.p.out.weight);
                    if (d.p.out.travel >= kOutside) {
                        clearAt = images;
                    }
                } else if (coast < 0.0f) {
                    coast = d.step / lastSlide;
                }
                if (d.p.out.place < 1.0f && firstPlace < 0.0f) {
                    firstPlace = 1.0f - d.p.out.place;
                    Check("butter: it is out before it turns", wasClear);
                }
                placeStep = std::fmax(placeStep, placeWas - d.p.out.place);
                if (d.p.out.place == 0.0f && inHandAt < 0) {
                    inHandAt = images;
                }
                // What is shown, as the caller blends it.
                float shown[16];
                Tilted(toHand, d.p.in.at[1], hand);
                Blend(hand, d.p.out.sword, d.p.out.place, shown);
                jump = std::fmax(jump, std::hypot(shown[12] - shownWas[12],
                                                  shown[13] - shownWas[13],
                                                  shown[14] - shownWas[14]));
                swing = std::fmax(swing, Degrees(shown + 8, shownWas + 8));
                for (int k = 0; k < 16; ++k) {
                    shownWas[k] = shown[k];
                }
            }
            // At 72 images a second: the most it moves in one, and the most an eased turn
            // of 0.16 s through 110 degrees, and 50 cm or so, moves what is shown in one.
            const float top = std::fmax(speed, kExit) / 72.0f;
            const float turnStep = 1.5f / 72.0f / kTurn;
            Check("butter: no stop when it comes free", slowest >= 0.85f && slowest <= 2.0f);
            Check("butter: no jump ahead of the hand", fastest <= top + 0.1f);
            Check("butter: never behind a hand that pulls on", ahead >= -0.3f);
            Check("butter: out of the scabbard in time", clearAt >= 0 && clearAt <= 22);
            Check("butter: his hand stays on the handle", onHandle < 0.05f && weight >= 0.999f);
            Check("butter: no stop at the mouth", coast >= 0.5f && coast <= 1.0f);
            Check("butter: it turns gently",
                  firstPlace > 0.0f && firstPlace < 0.03f && placeStep < turnStep + 0.005f);
            Check("butter: in his hand soon",
                  inHandAt >= 0 && inHandAt <= clearAt + static_cast<int>(kTurn * 72.0f) + 2);
            Check("butter: what is shown never jumps",
                  jump < std::fmax(top, speed / 72.0f) + turnStep * 55.0f &&
                      swing < turnStep * 110.0f + 1.0f);
            std::printf("  butter: %3.0f cm/s, %s: free -> out of the mouth in %2d images, in his "
                        "hand in %2d; shown moved up to %.1f cm and %.1f degrees an image\n",
                        speed, on ? "pulling on" : "stopped   ", clearAt, inHandAt, jump, swing);
        }
    }

    // A jump of the game's while it slides (11 to 29 cm in one image, as the game drew it):
    // caught up over a few images, as before, and then followed exactly again.
    {
        Pull d;
        for (int i = 0; i < 25; ++i) {
            d.Once(60.0f);
        }
        Check("butter: sliding", d.p.out.state == State::Sliding);
        d.hand += 25.0f;
        d.Once(60.0f);
        Check("butter: a jump is not shown at once", d.step > 6.0f && d.step < 14.0f);
        for (int i = 0; i < 14; ++i) {
            d.Once(0.0f);
        }
        Check("butter: and caught up", std::fabs(d.p.out.travel - d.hand) < 0.5f);
    }
}

// The sword in his hand, on a line that passes the mouth. `out` cm are still outside it.
void Blade(Player* p, float out, float tilt, float off) {
    const float z[3] = {std::sin(tilt), 0.0f, std::cos(tilt)};
    const float at[3] = {-z[0] * out, off, -z[2] * out};
    const float hand[3] = {at[0] - 3.0f, at[1] - 6.0f, at[2] + 1.0f};
    float local[16];
    // From a held scabbard, wherever that is. On the hip, from the holster: a real hand
    // does not move with the scabbard when that turns.
    constexpr float kHome[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float* from = p->out.hold[0] ? p->out.scabbard : kHome;
    Tilted(z, at, local);
    Compose(local, from, p->in.blade);
    ToModel(hand, from, p->in.at[1]);
    p->in.bladeValid = true;
}

// Bout 227: "I just tried to sheathe the katana [...] I wasn't able to do it." It was held
// with the grip let go (draw: HELD hold=0/0), and the mouth refused it NO-GRIP. The weapon
// in the hand by its hold state goes in, without the grip: brought to the mouth in line, and
// pushed in deep enough, it is put away. Pulled back out, it stays in the hand. In a block or
// a parry it does not go in (SheatheGuard.h).
void StickyHeld(Player* p) {
    DrawIt(p);
    Blade(p, 130.0f, 0.0f, 0.0f);
    p->Run(200);
    // The grip let go while the hand was lost: it stays in the hand, held by its hold.
    p->in.valid[1] = false;
    p->Run(500);
    p->in.grip[1] = false;
    p->Run(50);
    p->in.valid[1] = true;
    p->Run(50);
    Check("sticky: held with the grip let go", p->out.state == State::Held && !p->out.hold[1]);
}

void TestStickyInsert() {
    {
        Player p;
        StickyHeld(&p);
        Blade(&p, 80.0f, 0.0f, 0.0f);
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("sticky: at the mouth in line, it goes in without the grip",
              p.out.state == State::Sliding && p.out.inserting && p.out.stickyInsert);
        Check("sticky: no NO-GRIP", (p.out.miss & kNoGrip) == 0);
        for (float out = 80.0f; out > 3.0f && p.out.state == State::Sliding; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        Check("sticky: pushed in deep enough, it is put away", p.out.state == State::Sheathed);
    }
    {
        // Pulled back out instead: in the hand again.
        Player p;
        StickyHeld(&p);
        Blade(&p, 80.0f, 0.0f, 0.0f);
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        for (float out = 80.0f; out < 140.0f && p.out.state == State::Sliding; out += 2.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        Check("sticky: pulled back out, it stays in the hand", p.out.state == State::Held);
    }
    {
        // In a block or a parry: refused, then in once the guard is over.
        Player p;
        StickyHeld(&p);
        p.in.guard = true;
        Blade(&p, 80.0f, 0.0f, 0.0f);
        bool refused = false;
        for (int i = 0; i < 40; ++i) {
            p.Once();
            refused = refused || p.out.guardRefused;
        }
        Check("guard: at the mouth in a block, it stays in the hand",
              p.out.state == State::Held && refused);
        p.in.guard = false;
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("guard: over, it goes in", p.out.state == State::Sliding && p.out.inserting);
    }
    {
        // Bout 240: pinched by the other hand to wipe it, held still in line at the mouth: it
        // stays in the hand (in two wipes it went in 0.1 to 0.4 s after the pinch), then goes
        // in once the pinch lets go.
        Player p;
        StickyHeld(&p);
        p.in.wiping = true;
        Blade(&p, 80.0f, 0.0f, 0.0f);
        p.Run(3000);  // and longer than the escape's wait
        Check("wipe: at the mouth while pinched, it stays in the hand", p.out.state == State::Held);
        p.in.wiping = false;
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("wipe: let go, it goes in", p.out.state == State::Sliding && p.out.inserting);
    }
    {
        // Gripped and pinched, the same.
        Player p;
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(200);
        p.in.wiping = true;
        Blade(&p, 80.0f, 0.0f, 0.0f);
        p.Run(1000);
        Check("wipe: gripped and pinched, it stays in the hand", p.out.state == State::Held);
    }
    {
        // With the grip held, as before: not put away while it is gripped.
        Player p;
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(200);
        Blade(&p, 80.0f, 0.0f, 0.0f);
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("gripped: goes in, not sticky", p.out.state == State::Sliding && !p.out.stickyInsert);
        for (float out = 80.0f; out > 3.0f && p.out.state == State::Sliding; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        Check("gripped: not put away while it is gripped", p.out.state == State::Sliding);
    }
}

void TestInsert() {
    for (const float tilt : {-0.8f, 0.0f, 0.5f, 0.9f}) {
        Player p;
        DrawIt(&p);
        Blade(&p, 130.0f, tilt, 0.0f);
        p.Run(200);
        Check("insert: not from far away", p.out.state == State::Held);
        Blade(&p, 80.0f, tilt, 0.0f);
        // Held still at the mouth until it goes in: only a slow blade does (bout 125).
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("insert: starts", p.out.state == State::Sliding && p.out.inserting);
        float start = 0.0f;
        for (int k = 0; k < 16; ++k) {
            start = std::fmax(start, std::fabs(p.out.sword[k] - p.in.blade[k]));
        }
        Check("insert: starts where it is, without a jump", start < 1.5f);
        Check("insert: starts as far out as it is",
              Near(p.out.pull, 80.0f * std::cos(tilt), 0.1f));
        Check("insert: lines up outside the mouth", p.out.travel >= kOutside - 0.1f);
        for (int i = 0; i < 60; ++i) {
            const float before = p.out.travel;
            p.Once();
            Check("insert: catches up smoothly", before - p.out.travel < 8.0f);
        }
        Check("insert: and follows the hand", Near(p.out.travel, p.out.pull, 0.2f));
        float most = 0.0f, last = p.out.travel;
        bool scabbardMoved = false;
        for (float out = 80.0f; out > 3.0f && p.out.state == State::Sliding; out -= 1.0f) {
            Blade(&p, out, tilt, 0.0f);
            p.Once();
            scabbardMoved = scabbardMoved || p.out.moved;
            if (p.out.state == State::Sliding) {
                most = std::fmax(most, std::fabs(p.out.travel - last));
                last = p.out.travel;
            }
        }
        Check("insert: follows the hand smoothly", most < 1.5f);
        Check("insert: not put away while it is gripped", p.out.state == State::Sliding);
        p.in.grip[1] = false;
        p.Once();
        Check("insert: in", p.out.state == State::Sheathed && p.out.place == 1.0f);
        Check("insert: the scabbard only turned in its holster",
              p.out.back < 0.001f && scabbardMoved == (tilt != 0.0f));
        p.Run(1500);
        Check("insert: all the way in", p.out.travel < 0.1f);
        Check("insert: in its holster", !p.out.moved);
        // It can be drawn again at once, without asking the game.
        p.in.bladeValid = false;
        p.Rest();
        p.Run(30);
        p.in.grip[1] = true;
        p.Move(1, -75.0f, 700);
        Check("insert: drawn again at once", p.out.state == State::Held && p.drawPresses == 1);
    }
    for (const int wrong : {0, 1}) {
        Player p;  // 38 cm beside the mouth, and then pointing too far across it
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(100);
        Blade(&p, 80.0f, wrong ? 2.05f : 0.0f, wrong ? 0.0f : 38.0f);
        p.Run(200);
        Check("insert: must line up", p.out.state == State::Held);
    }
    {
        Player p;  // pulled out again
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(100);
        for (float out = 80.0f; out > 40.0f; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        Check("insert: half in", p.out.state == State::Sliding && Near(p.out.pull, 41.0f, 0.5f));
        for (float out = 40.0f; out < 100.0f && p.out.state != State::Held; out += 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        Check("insert: pulled out again", p.out.state == State::Held);
        // Just out, it must leave the mouth before it can go back in.
        Blade(&p, 80.0f, 0.0f, 0.0f);
        p.Run(100);
        Check("insert: not again by itself", p.out.state == State::Held);
    }
}

// The scabbard taken in the left hand with the sword out beside it (the owner, 2026-12-06:
// "if you hold the katana by the holster with the scabbard empty, it will instantly sheath,
// and we gotta make sure that doesn't happen"). In the logs of that day the blade was taken
// in 13 times within 0.7 s of the grip, 31 to 40 cm off and turned 92 to 143 degrees the image
// before. Holding the two must stay harmless: only a tip that goes into the mouth goes in.
void TestHeldBeside() {
    struct Pose {
        float out, tilt, off;
    };
    // 33 cm off at 109 degrees (the edge of the old 34 cm and 110), and 20 cm off at 100.
    for (const Pose pose : {Pose{56.0f, 1.9f, 33.0f}, Pose{56.0f, 1.75f, 20.0f}}) {
        Player p;
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 50.0f);
        p.Run(1500);  // well away first, and long in his hand: it may go back
        Blade(&p, pose.out, pose.tilt, pose.off);
        p.Run(200);
        Check("held beside: on the hip it stays out", p.out.state == State::Held);
        p.in.at[0][0] = kGrab[0][0];
        p.in.grip[0] = true;
        bool in = false;
        for (int t = 0; t < 3000; t += 14) {  // the scabbard comes to the blade, and stays
            Blade(&p, pose.out, pose.tilt, pose.off);
            p.Once();
            in = in || p.out.inserting || p.out.state != State::Held;
        }
        Check("held beside: the left grip does not put it away", !in && p.out.hold[0]);
        // The tip brought into the held scabbard's mouth still goes in, turned up to 90
        // degrees (83 here: more than on the hip).
        Blade(&p, 130.0f, 0.6f, 0.0f);
        p.Run(300);
        Blade(&p, 70.0f, 1.45f, 10.0f);
        p.Run(30);
        Check("held beside: the tip into the mouth goes in", p.out.inserting);
    }
}

// The sword on the scabbard: how far off their curve, and how far turned from it.
void OnScabbard(const Player& p, float* aside, float* turned) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float local[16] = {};
    Check("on the scabbard: readable",
          tsv::nativesword::Carry(p.out.sword, p.out.scabbard, kIdentity, local));
    float curve[16];
    AlongCurve(p.out.travel, kCurve, curve);
    *aside = std::fmax(*aside, std::hypot(local[12] - curve[12], local[13] - curve[13],
                                          local[14] - curve[14]));
    *turned = std::fmax(*turned, std::hypot(local[8] - curve[8], local[9] - curve[9],
                                            local[10] - curve[10]));
}

// It goes in on one straight line, wherever the hand goes, and at any angle of the
// scabbard. In the headset it curved, because the line was worked out from the hand
// again for every image.
void TestStraight() {
    for (const bool held : {false, true}) {
        for (const float turn : {-2.0f, 0.0f, 1.3f, 2.8f}) {
            if (!held && turn != 0.0f) {
                continue;
            }
            for (const float tilt : {-0.9f, 0.0f, 0.6f, 1.4f}) {
                Player p;
                DrawIt(&p);
                Blade(&p, 130.0f, tilt, 0.0f);
                p.Run(100);
                if (held) {
                    p.in.grip[0] = true;
                    p.Run(300);
                    for (int i = 0; i < 60; ++i) {  // in front of him, and turned
                        p.yaw += turn / 60.0f;
                        p.pitch += 0.5f * turn / 60.0f;
                        p.in.at[0][0] += 0.8f;
                        p.in.at[0][1] += 0.5f;
                        Blade(&p, 130.0f, tilt, 0.0f);
                        p.Once();
                    }
                    Check("straight: the scabbard is held there",
                          p.out.hold[0] && p.out.back > 40.0f);
                }
                Blade(&p, 80.0f, tilt, 0.0f);
                p.Run(1000);  // it comes to the line from his hand, and catches up
                if (tilt > (held ? 1.57f : 1.35f)) {
                    Check("straight: too steep", p.out.state == State::Held);
                    continue;
                }
                Check("straight: entered",
                      p.out.state == State::Sliding && p.out.place == 1.0f);
                float aside = 0.0f, turned = 0.0f, last = p.out.travel, step = 0.0f;
                for (int i = 0; i < 78 && p.out.state == State::Sliding; ++i) {
                    Blade(&p, 80.0f - i, tilt, 0.0f);
                    p.in.at[1][0] += 0.3f * std::sin(0.2f * i);  // a hand that shakes
                    p.in.at[1][1] += 0.3f * std::sin(0.13f * i);
                    if (held) {  // and the scabbard moves and turns meanwhile
                        p.yaw += 0.004f;
                        p.in.at[0][2] += 0.1f;
                    }
                    p.Once();
                    OnScabbard(p, &aside, &turned);
                    step = std::fmax(step, std::fabs(p.out.travel - last));
                    last = p.out.travel;
                }
                Check("straight: never leaves the scabbard's line", aside < 0.05f);
                Check("straight: never turns from it", turned < 0.005f);
                Check("straight: goes in smoothly", step < 3.0f);
                p.in.grip[1] = false;
                p.Once();
                Check("straight: put away",
                      p.out.state == State::Sheathed && p.drawPresses == 1);
            }
        }
    }
}

// A held scabbard is fixed to the hand. It used to keep the holster's angle while the
// wrist turned, and seemed to float.
void TestAttached() {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (const int kind : {0, 1, 2}) {  // stored, sheathed, and in his hand
        for (const float angle : {-2.9f, -1.0f, 0.0f, 1.6f}) {
            Player p;
            if (kind == 1) {
                p.in.drawn = 1;
                p.Run(50);
            } else if (kind == 2) {
                DrawIt(&p);
                Blade(&p, 130.0f, 0.3f, 60.0f);
            }
            p.yaw = angle;
            p.pitch = 0.4f * angle;
            p.Run(100);
            p.in.grip[0] = true;
            p.Once();
            Check("attached: held", p.out.hold[0]);
            Check("attached: taking hold does not move it",
                  p.out.back < 0.01f && Near(p.out.scabbard[0], 1.0f, 0.001f) &&
                      Near(p.out.scabbard[10], 1.0f, 0.001f));
            float first[16], now[16], off = 0.0f, aside = 0.0f, turned = 0.0f;
            tsv::nativesword::Carry(p.out.scabbard, p.in.leftHand, kIdentity, first);
            for (int i = 0; i < 400; ++i) {
                p.yaw += 0.05f * std::sin(0.03f * i);
                p.pitch += 0.04f * std::cos(0.05f * i);
                p.in.at[0][0] += 0.9f * std::sin(0.02f * i);
                p.in.at[0][1] += 0.7f * std::cos(0.04f * i);
                p.in.at[0][2] += 0.5f * std::sin(0.07f * i);
                p.Once();
                Check("attached: readable", tsv::nativesword::Carry(
                                                p.out.scabbard, p.in.leftHand, kIdentity, now));
                for (int k = 0; k < 16; ++k) {
                    off = std::fmax(off, std::fabs(now[k] - first[k]));
                }
                if (kind != 2) {
                    OnScabbard(p, &aside, &turned);
                    Check("attached: the sword stays in it", p.out.travel < 0.01f);
                }
            }
            Check("attached: never moves or turns in the hand", off < 0.02f);
            Check("attached: nor does the sword in it", aside < 0.02f && turned < 0.002f);
            Check("attached: moving it is not a draw", p.drawPresses == (kind == 2 ? 1 : 0));

            // Let go near the hip, it goes back smoothly, with its angle.
            for (int k = 0; k < 3; ++k) {
                p.in.at[0][k] = kGrab[0][k];
            }
            p.yaw = angle;
            p.pitch = 0.4f * angle + 0.6f;
            p.Once();
            p.in.grip[0] = false;
            float last[16], jump = 0.0f;
            for (int k = 0; k < 16; ++k) {
                last[k] = p.out.scabbard[k];
            }
            const bool near = p.out.back <= kHip;
            for (int i = 0; i < 100 && near; ++i) {
                p.Once();
                for (int k = 0; k < 11; ++k) {
                    jump = std::fmax(jump, std::fabs(p.out.scabbard[k] - last[k]));
                }
                for (int k = 0; k < 16; ++k) {
                    last[k] = p.out.scabbard[k];
                }
            }
            Check("attached: goes back near the hip", !near || (!p.out.moved && jump < 0.2f));
        }
    }
    // Drawn from a scabbard that is turned, along its own line.
    for (const float turn : {-2.5f, -1.2f, 1.2f, 2.5f}) {
        Player p;
        p.in.grip[0] = true;
        p.Run(100);
        for (int i = 0; i < 60; ++i) {
            p.yaw += turn / 60.0f;
            p.pitch += 0.7f * turn / 60.0f;
            p.in.at[0][1] += 0.7f;
            p.Once();
        }
        ToModel(kGrab[1], p.out.scabbard, p.in.at[1]);
        p.Run(50);
        p.in.grip[1] = true;
        p.Run(100);
        Check("attached: the handle is where it is drawn", p.out.hold[1]);
        Check("attached: not a pull yet", p.drawPresses == 0 && p.out.pull < 0.1f);
        for (int i = 1; i <= 70 && p.out.state != State::Held; ++i) {
            const float out[3] = {kGrab[1][0], kGrab[1][1], kGrab[1][2] - i};
            ToModel(out, p.out.scabbard, p.in.at[1]);
            p.Once();
            if (p.out.state == State::Sliding) {
                float aside = 0.0f, turned = 0.0f;
                OnScabbard(p, &aside, &turned);
                Check("attached: straight out of it", aside < 0.5f && turned < 0.02f);
            }
        }
        Check("attached: drawn at any angle", p.out.state == State::Held && p.drawPresses == 1);
        Check("attached: and the scabbard is still held", p.out.hold[0]);
    }
    {
        Player p;  // picked up, it has the place it was last held with
        p.yaw = 0.5f;
        p.in.grip[0] = true;
        p.Run(100);
        float first[16], now[16];
        tsv::nativesword::Carry(p.out.scabbard, p.in.leftHand, kIdentity, first);
        p.in.at[0][1] += 60.0f;
        p.Once();
        p.in.grip[0] = false;
        p.Once();
        Check("attached: dropped", p.out.scabbardDropped);
        p.in.dt = 5.0f;  // also after a menu
        p.Once();
        p.in.dt = 1.0f / 72.0f;
        p.yaw = -1.4f;
        p.pitch = 0.9f;
        p.in.canPickScabbard = true;
        p.Run(50);
        p.in.grip[0] = true;
        p.Once();
        Check("attached: picked up", p.out.hold[0] && !p.out.scabbardDropped);
        float off = 0.0f;
        tsv::nativesword::Carry(p.out.scabbard, p.in.leftHand, kIdentity, now);
        for (int k = 0; k < 16; ++k) {
            off = std::fmax(off, std::fabs(now[k] - first[k]));
        }
        Check("attached: as it was last held", off < 0.02f);
    }
}

void TestTimer() {
    float limit = kTimer;
    Check("timer: the game's own otherwise", !HoldTimer(limit, false) && limit == 15.0f);
    Check("timer: held off in his hand", HoldTimer(limit, true) && limit == kNoTimer);
    for (float other : {0.0f, 5.0f, 14.9f, kNoTimer, std::numeric_limits<float>::quiet_NaN()}) {
        const float before = other;
        Check("timer: another limit is left alone",
              !HoldTimer(other, true) && (other == before || before != before));
    }
    // The check itself: is the clock inside a pair of times, with the limit either side?
    const auto inside = [](int clock, int start, int end, double seconds) {
        return clock + seconds * 1440.0 >= start && clock - seconds * 1440.0 <= end;
    };
    const int never = -14400;
    for (const int clock : {0, 30000, 1440 * 3600 * 5}) {
        Check("timer: the game's would end",
              !inside(clock + 16 * 1440, clock, clock, kTimer));
        Check("timer: ours does not, hours later",
              inside(clock + 1440 * 3600 * 6, clock, clock, kNoTimer));
        Check("timer: nor when it was never set", inside(clock, never, never, kNoTimer));
    }
    Check("timer: fits in the game's whole numbers", kNoTimer * 1440.0 < 2147483647.0 / 4);
}

// Only letting go of the right grip, with most of the blade inside, puts it away.
void TestRelease() {
    for (const float out : {70.0f, 40.0f, 33.0f, 10.0f}) {
        Player p;
        DrawIt(&p);
        Blade(&p, 130.0f, 0.2f, 0.0f);
        p.Run(100);
        for (float at = 80.0f; at >= out; at -= 1.0f) {
            Blade(&p, at, 0.2f, 0.0f);
            p.Once();
        }
        p.Run(300);
        Check("release: nothing while gripped", p.out.state == State::Sliding);
        p.in.grip[1] = false;
        p.Run(1000);
        Check("release: 60% in is put away, and less falls",
              p.out.state == (out < kDeep ? State::Sheathed : State::Dropped));
        Check("release: shown there", p.out.place == (out < kDeep ? 1.0f : 0.0f));
    }
    {
        Player p;  // moving the scabbard onto a held sword never puts it away
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(100);
        Blade(&p, 100.0f, 0.0f, 0.0f);
        p.in.grip[0] = true;
        p.Run(200);
        Check("release: the scabbard is held", p.out.hold[0]);
        for (int i = 0; i < 60; ++i) {
            p.Move(0, i < 30 ? -2.5f : 2.5f, 28);
            Check("release: the scabbard alone never puts it away",
                  p.out.state == State::Held || p.out.state == State::Sliding);
        }
    }
    {
        Player p;  // losing the hand is not letting go
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(100);
        for (float at = 80.0f; at >= 10.0f; at -= 1.0f) {
            Blade(&p, at, 0.0f, 0.0f);
            p.Once();
        }
        p.in.valid[1] = false;
        p.Run(1000);
        Check("release: a lost hand keeps it", p.out.state == State::Held);
    }
}

// Letting go of the right grip drops it, and only picking it up or fast travel gives it
// back.
void TestDrop() {
    const auto drawn = [](Player* p) {
        DrawIt(p);
        Blade(p, 130.0f, 0.3f, 40.0f);
        p->Run(300);
        Check("drop: holding it keeps it", p->out.state == State::Held);
        Check("drop: the grip is never the game's", p->out.inReach[1]);
    };
    {
        // His death (2026-12-10): let go at once, the grip still held and the hand not known
        // (his arms the game's), where a lost hand alone never drops it.
        Player p;
        drawn(&p);
        p.in.valid[1] = false;
        p.Run(20);
        Check("death: a lost hand alone keeps it", p.out.state == State::Held);
        p.in.death = true;
        p.Once();
        Check("death: let go at once, grip held, hand lost", p.out.state == State::Dropped && !p.out.hold[1]);
    }
    {
        Player p;
        drawn(&p);
        p.in.grip[1] = false;
        p.Once();
        Check("drop: letting go drops it at once", p.out.state == State::Dropped);
        Check("drop: nothing is pressed", !p.out.pressDraw && !p.out.hold[1]);
        Check("drop: a grip out of reach is the game's", !p.out.inReach[1]);
        // It cannot be drawn at the scabbard, or by the game's own ways.
        p.Rest();
        p.in.bladeValid = false;
        p.Run(50);
        p.in.grip[1] = true;
        p.Move(1, -75.0f, 700);
        Check("drop: there is nothing to draw",
              p.out.state == State::Dropped && !p.out.hold[1] && p.drawPresses == 1);
        p.in.grip[1] = false;
        p.in.asked = true;
        p.in.drawn = 0;
        p.Run(300);
        Check("drop: D-pad right does not give it back",
              p.out.state == State::Dropped && p.in.drawn == 1);
        p.in.asked = false;
        // Menus, and a moment of not knowing.
        for (const bool menu : {true, false}) {
            p.in.dt = menu ? 3.0f : 1.0f / 72.0f;
            p.in.drawn = menu ? 1 : -1;
            p.Once();
            p.in.dt = 1.0f / 72.0f;
            p.in.drawn = 1;
            p.Run(50);
            Check("drop: a menu does not give it back", p.out.state == State::Dropped);
        }
        // A grip that was already pressed does not pick it up when it gets there.
        p.in.grip[1] = true;
        p.Run(50);
        p.in.canPickUp = true;
        p.Run(50);
        Check("drop: the grip must be pressed there", p.out.state == State::Dropped);
        p.in.grip[1] = false;
        p.Run(50);
        Check("drop: can be picked up", p.out.state == State::Dropped && p.out.inReach[1]);
        p.in.grip[1] = true;
        p.Once();
        p.in.canPickUp = false;
        Check("drop: picked up", p.out.state == State::Held && p.out.place == 0.0f);
        p.Run(300);
        Check("drop: and stays in his hand", p.out.state == State::Held);
        // It can be put away without being moved away first.
        for (float out = 80.0f; out > 10.0f; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        p.in.grip[1] = false;
        p.Once();
        Check("drop: then it can be put away", p.out.state == State::Sheathed);
    }
    for (const int game : {1, 0}) {
        Player p;
        drawn(&p);
        p.in.grip[1] = false;
        p.Run(50);
        p.in.giveBack = true;
        p.in.drawn = game;
        p.gameWorks = game == 1;
        p.Once();
        p.in.giveBack = false;
        Check("drop: fast travel gives it back",
              p.out.state == (game ? State::Sheathed : State::Stored));
    }
    {
        // The real one: the first image after it came 70 s after the last one, and that
        // is the only image with the news. Then the same when the sword is not known yet.
        for (const int game : {1, 0, -1}) {
            Player p;
            drawn(&p);
            p.in.grip[1] = false;
            p.Run(50);
            p.in.dt = 70.0f;
            p.in.giveBack = true;
            p.in.drawn = game;
            p.Once();
            p.in.dt = 1.0f / 72.0f;
            p.in.giveBack = false;
            p.in.drawn = game < 0 ? 1 : game;
            p.Run(50);
            Check("drop: fast travel after a long gap gives it back",
                  p.out.state == (game ? State::Sheathed : State::Stored));
        }
    }
    {
        Player p;  // losing the hand is not letting go, even if the grip then is
        drawn(&p);
        p.in.valid[1] = false;
        p.Run(600);
        p.in.grip[1] = false;
        p.Run(300);
        Check("drop: not when the hand is lost", p.out.state == State::Held);
        p.in.valid[1] = true;
        p.Run(300);
        Check("drop: nor when it comes back", p.out.state == State::Held);
        p.in.grip[1] = true;
        p.Run(50);
        p.in.grip[1] = false;
        p.Once();
        Check("drop: until it is held and let go again", p.out.state == State::Dropped);
    }
    {
        Player p;  // letting go in a menu
        drawn(&p);
        p.in.grip[1] = false;
        p.in.dt = 3.0f;
        p.Once();
        p.in.dt = 1.0f / 72.0f;
        p.Run(500);
        Check("drop: not in a menu", p.out.state == State::Held && p.out.inReach[1]);
    }
    {
        Player p;  // let go before it is known where the sword is, then held again
        DrawIt(&p);
        p.in.bladeValid = false;
        p.in.grip[1] = false;
        p.Run(50);
        Check("drop: waits until it is known where it is", p.out.state == State::Held);
        p.in.grip[1] = true;
        p.Run(50);
        Blade(&p, 130.0f, 0.3f, 40.0f);
        p.Run(50);
        Check("drop: held again in time", p.out.state == State::Held);
        p.in.bladeValid = false;
        p.in.grip[1] = false;
        p.Run(50);
        Blade(&p, 130.0f, 0.3f, 40.0f);
        p.Once();
        Check("drop: otherwise it falls then", p.out.state == State::Dropped);
        // The bow: the game puts it away, and will not draw it. It stays dropped, the
        // mod does not ask while the bow is used, and then asks every 3 s.
        p.gameWorks = false;
        p.in.busy = true;
        p.in.drawn = 0;
        const int before = p.drawPresses;
        p.Run(10000);
        Check("drop: the bow does not give it back", p.out.state == State::Dropped);
        Check("drop: nothing is asked while it is used", p.drawPresses == before);
        p.in.busy = false;
        p.Run(10000);
        Check("drop: still dropped if the game refuses", p.out.state == State::Dropped);
        Check("drop: asked again, but not all the time",
              p.drawPresses - before >= 3 && p.drawPresses - before <= 4);
        p.Rest();
        p.in.grip[1] = true;
        p.Move(1, -75.0f, 700);
        Check("drop: it cannot be drawn from the hip then", p.out.state == State::Dropped);
        p.in.grip[1] = false;
        p.gameWorks = true;
        p.Run(4000);
        Check("drop: drawn in the game again",
              p.in.drawn == 1 && p.out.state == State::Dropped && !p.out.redrawing);
        p.in.canPickUp = true;
        p.Run(50);
        p.in.grip[1] = true;
        p.Once();
        Check("drop: and can be picked up", p.out.state == State::Held);
    }
}

// The scabbard goes with the left hand, with or without the sword in it. Let go away
// from the hip, it falls, and has to be picked up.
void TestScabbard() {
    const auto carry = [](Player* p, float far) {
        p->in.grip[0] = true;
        p->Run(200);
        Check("scabbard: held", p->out.hold[0]);
        float last = p->out.back, step = 0.0f;
        for (int i = 0; i < 60; ++i) {
            p->in.at[0][1] += far / 60.0f;
            p->Once();
            step = std::fmax(step, std::fabs(p->out.back - last));
            last = p->out.back;
        }
        Check("scabbard: goes with the hand", Near(p->out.back, std::fabs(far), 0.1f));
        Check("scabbard: without a jump", step < 2.0f);
        Check("scabbard: it keeps its place in the hand",
              Near(p->out.scabbard[13] - p->out.leftWrist[1], -kGrab[0][1], 0.1f));
    };
    // Every state in which it can be let go: stored, sheathed and in his hand.
    for (const int kind : {0, 1, 2}) {
        for (const float far : {20.0f, 60.0f}) {
            Player p;
            if (kind == 1) {
                p.in.drawn = 1;
                p.Run(50);
            } else if (kind == 2) {
                DrawIt(&p);
            }
            const State before = p.out.state;
            const int presses = p.drawPresses;
            carry(&p, far);
            if (kind != 2) {
                Check("scabbard: the sword is still in it",
                      Near(p.out.sword[13], p.out.scabbard[13], 0.01f) && p.out.travel < 0.01f);
            }
            p.in.grip[0] = false;
            p.Once();
            Check("scabbard: falls only away from the hip",
                  p.out.scabbardDropped == (far > kHip));
            Check("scabbard: the sword's state stays", p.out.state == before);
            Check("scabbard: nothing is pressed", p.drawPresses == presses);
            if (far < kHip) {
                p.Run(800);
                Check("scabbard: back in the holster", !p.out.moved && p.out.back < 0.1f);
                continue;
            }
            // On the ground, nothing can be drawn from it, or put in it.
            p.in.canPickScabbard = false;
            if (kind != 2) {
                p.Rest();
                p.Run(50);
                Check("scabbard: the grips are the game's",
                      !p.out.inReach[0] && !p.out.inReach[1]);
                p.in.grip[0] = p.in.grip[1] = p.in.thumb = true;
                p.Move(1, -75.0f, 700);
                Check("scabbard: cannot be drawn from",
                      p.out.state == before && !p.out.hold[0] && !p.out.hold[1] &&
                          p.drawPresses == presses);
                p.in.grip[0] = p.in.grip[1] = p.in.thumb = false;
            } else {
                Blade(&p, 130.0f, 0.0f, 0.0f);
                p.Run(50);
                for (float out = 80.0f; out > 20.0f; out -= 1.0f) {
                    Blade(&p, out, 0.0f, 0.0f);
                    p.Once();
                }
                Check("scabbard: nothing to slide it into",
                      p.out.state == State::Held && !p.out.nearMouth);
            }
            // Menus and a moment of not knowing.
            for (const bool menu : {true, false}) {
                p.in.dt = menu ? 5.0f : 1.0f / 72.0f;
                const int game = p.in.drawn;
                p.in.drawn = menu ? game : -1;
                p.Once();
                Check("scabbard: a menu does not give it back", p.out.scabbardDropped);
                p.in.dt = 1.0f / 72.0f;
                p.in.drawn = game;
                p.Run(50);
                Check("scabbard: nor afterwards",
                      p.out.scabbardDropped && p.out.state == before);
            }
            // Picked up anywhere, with the grip pressed there.
            p.in.grip[0] = true;
            p.Run(50);
            p.in.canPickScabbard = true;
            p.Run(50);
            Check("scabbard: the grip must be pressed there", p.out.scabbardDropped);
            p.in.grip[0] = false;
            p.Run(50);
            Check("scabbard: can be picked up", p.out.inReach[0]);
            p.in.at[0][0] = 30.0f;
            p.in.at[0][1] = 35.0f;
            p.in.at[0][2] = -20.0f;
            p.in.grip[0] = true;
            p.Once();
            p.in.canPickScabbard = false;
            p.Run(300);
            Check("scabbard: picked up", !p.out.scabbardDropped && p.out.hold[0]);
            Check("scabbard: its mouth is at the hand",
                  Near(p.out.scabbard[12], 30.0f - kGrab[0][0], 0.1f) &&
                      Near(p.out.scabbard[13], 35.0f - kGrab[0][1], 0.1f) &&
                      Near(p.out.scabbard[14], -20.0f - kGrab[0][2], 0.1f));
        }
    }
    {
        Player p;  // drawn from a scabbard that is held in front: it must not go home first
        carry(&p, 50.0f);
        p.in.at[1][1] += 50.0f;
        p.Run(50);
        p.in.grip[1] = true;
        p.Run(100);
        Check("scabbard: the handle is where the scabbard is", p.out.hold[1]);
        float least = 1000.0f;
        for (int i = 0; i < 60 && p.out.state != State::Held; ++i) {
            p.Move(1, -1.2f, 14);
            least = std::fmin(least, p.out.back);
        }
        Check("scabbard: drawn in front", p.out.state == State::Held);
        Check("scabbard: stays in the hand meanwhile", least > 49.5f);
    }
    {
        Player p;  // letting go in the middle of a draw does not drop it
        p.in.grip[0] = p.in.grip[1] = true;
        p.Run(100);
        p.Move(1, -10.0f, 200);
        p.Move(0, 40.0f, 400);
        Check("scabbard: in a draw", p.out.state == State::Sliding);
        p.in.grip[0] = false;
        p.Once();
        Check("scabbard: not dropped in a draw",
              !p.out.scabbardDropped && p.out.state == State::Sliding);
    }
    {
        Player p;  // a lost hand does not drop it
        carry(&p, 60.0f);
        p.in.valid[0] = false;
        p.Run(600);
        p.in.grip[0] = false;
        p.Run(100);
        Check("scabbard: a lost hand does not drop it", !p.out.scabbardDropped);
    }
    for (const float gap : {1.0f / 72.0f, 70.0f}) {
        for (const int game : {0, 1, -1}) {
            Player p;  // fast travel, with and without the long gap
            carry(&p, 60.0f);
            p.in.grip[0] = false;
            p.Once();
            p.in.dt = gap;
            p.in.giveBack = true;
            p.in.drawn = game;
            p.Once();
            p.in.dt = 1.0f / 72.0f;
            p.in.giveBack = false;
            p.in.drawn = game < 0 ? 0 : game;
            p.Run(50);
            Check("scabbard: fast travel gives it back", !p.out.scabbardDropped);
            p.Rest();
            p.Run(50);
            Check("scabbard: and it can be held", p.out.inReach[0] && p.out.inReach[1]);
        }
    }
    {
        Player p;  // both of them on the ground, and only the katana picked up
        DrawIt(&p);
        Blade(&p, 130.0f, 0.3f, 40.0f);
        p.Run(200);
        carry(&p, 60.0f);
        p.in.grip[0] = false;
        p.Once();
        p.in.grip[1] = false;
        p.Once();
        Check("scabbard: both can be dropped",
              p.out.scabbardDropped && p.out.state == State::Dropped);
        p.in.canPickUp = true;
        p.Run(50);
        p.in.grip[1] = true;
        p.Once();
        Check("scabbard: the katana alone can be picked up",
              p.out.scabbardDropped && p.out.state == State::Held);
    }
}

// The scabbard lights up only when the player tries to put the sword away.
void TestShowTarget() {
    const auto shows = [](const Player& p) {
        return ShowTarget(p.out.nearMouth, p.out.miss, p.out.inserting, p.out.lined);
    };
    Player p;
    Check("target: not with the sword put away", !shows(p));
    p.in.grip[1] = true;
    p.Run(50);
    bool any = false;
    for (int i = 0; i < 60; ++i) {
        p.Move(1, -1.25f, 14);
        any = any || shows(p);
    }
    Check("target: not while it is drawn", !any && p.out.state == State::Held);
    Blade(&p, 70.0f, 0.0f, 25.0f);
    p.Run(400);
    Check("target: not just after that, until it has been away", !shows(p));
    Blade(&p, 130.0f, 0.0f, 60.0f);
    p.Run(50);
    Check("target: not away from the scabbard", !shows(p));
    Blade(&p, 70.0f, 0.0f, 37.0f);
    p.Run(50);
    Check("target: near it, even if it is too far off to go in",
          shows(p) && p.out.state == State::Held);
    Blade(&p, 70.0f, 2.05f, 10.0f);
    p.Run(50);
    Check("target: or turned too far", shows(p) && p.out.state == State::Held);
    p.in.valid[1] = false;
    p.Run(500);
    p.in.grip[1] = false;  // a lost hand, so this does not drop it
    p.Run(50);
    p.in.valid[1] = true;
    p.Run(50);
    // Bout 227: a blade in the hand by its hold goes in without the grip, so it shows.
    Check("target: held without the grip, it shows", p.out.state == State::Held && shows(p));
    p.in.grip[1] = true;
    Blade(&p, 75.0f, 0.4f, 0.0f);
    p.Once();
    Check("target: while it lines up", p.out.inserting && shows(p));
    p.Run(500);
    Check("target: not once it is in line", p.out.state == State::Sliding && !shows(p));
}

// The log has to say why a blade near the mouth did not go in.
void TestMiss() {
    Player p;
    DrawIt(&p);
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(50);
    Check("miss: not away from it yet", p.out.nearMouth && p.out.miss == kNotAway);
    Blade(&p, 130.0f, 0.0f, 0.0f);
    p.Run(50);
    Check("miss: too far out", p.out.miss == 0 || p.out.miss == kTooFarOut);
    Blade(&p, 70.0f, 0.0f, 37.0f);
    p.Run(50);
    Check("miss: too far off", p.out.nearMouth && p.out.miss == kTooFarOff);
    Blade(&p, 70.0f, 2.05f, 0.0f);
    p.Run(50);
    Check("miss: turned too far", p.out.nearMouth && p.out.miss == kTooTurned);
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(50);
    Check("miss: none when it goes in", p.out.state == State::Sliding && p.out.miss == 0);
}

// Bout 125: "the sword too easy to put in when trying to swing". A swing that sweeps past
// the mouth, already fast before it gets there, is not taken in; a still blade there is.
void TestSwingPastMouth() {
    Player p;
    DrawIt(&p);
    Blade(&p, 130.0f, 0.0f, 0.0f);
    p.Run(200);
    // Fast toward the mouth: 6 cm an image (about 430 cm/s), through the place it would enter.
    for (float out = 130.0f; out >= 70.0f; out -= 6.0f) {
        Blade(&p, out, 0.0f, 0.0f);
        p.Once();
        Check("swing: a fast blade past the mouth does not go in", p.out.state == State::Held);
    }
    // Then held still there: it goes in.
    p.Run(100);
    Check("swing: a still blade at the mouth goes in", p.out.state == State::Sliding);
}

// Bout 108: in the game's dash strike its animation swept the blade past the mouth with the
// grip held, and the katana was sheathed. While the game has his body, nothing goes in.
void TestGameMove() {
    Player p;
    DrawIt(&p);
    Blade(&p, 130.0f, 0.0f, 0.0f);
    p.Run(50);
    p.in.gameMove = true;
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(300);
    Check("game move: the blade at the mouth does not go in", p.out.state == State::Held);
    p.in.gameMove = false;
    Blade(&p, 130.0f, 0.0f, 0.0f);
    p.Run(50);
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(50);
    Check("game move: once it is over, it goes in", p.out.state == State::Sliding);
}

// Nothing but the player's own draw puts it in his hand, or takes it out of it.
void TestGate() {
    {
        Player p;
        p.in.drawn = 1;  // a button, a roll or the game
        for (int i = 0; i < 100; ++i) {
            p.Once();
            Check("gate: the game's draw stays in the scabbard",
                  p.out.state == State::Sheathed && p.out.place == 1.0f && !p.out.pressDraw);
        }
        p.in.dt = 3.0f;
        p.Once();
        p.in.dt = 1.0f / 72.0f;
        Check("gate: after a menu too", p.out.state == State::Sheathed && p.out.place == 1.0f);
        DrawIt(&p);
        Check("gate: then the player draws it", p.drawPresses == 0);
    }
    for (const bool menu : {true, false}) {
        Player p;  // in his hand, it stays there through a menu or a moment of not knowing
        DrawIt(&p);
        p.in.dt = menu ? 3.0f : p.in.dt;
        p.in.drawn = menu ? 1 : -1;
        p.Once();
        p.in.dt = 1.0f / 72.0f;
        p.in.drawn = 1;
        p.Run(50);
        Check("gate: stays in his hand", p.out.state == State::Held && p.out.place == 0.0f);
    }
    {
        Player p;  // the game puts it away by itself
        DrawIt(&p);
        p.Run(17000);
        p.in.drawn = 0;
        p.Once();
        Check("gate: drawn again at once", p.out.pressDraw && p.out.redrawing);
        p.Run(300);
        Check("gate: still in his hand", p.out.state == State::Held && p.in.drawn == 1 &&
                                             p.out.place == 0.0f && !p.out.redrawing);
        p.in.drawn = 0;  // again straight away: the game wins
        p.Run(300);
        Check("gate: no back and forth",
              p.out.state == State::Stored && p.drawPresses == 2 && !p.out.pressDraw);
    }
    {
        Player p;  // in the middle of sliding
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -40.0f, 500);
        p.in.drawn = 0;
        p.Run(300);
        Check("gate: sliding goes on", p.out.state == State::Sliding && p.out.hold[1] &&
                                           Near(p.out.travel, 40.0f, 0.1f) && p.in.drawn == 1);
    }
    {
        Player p;  // the player asked for it, and then the game refuses to draw
        DrawIt(&p);
        p.in.asked = true;
        p.in.drawn = 0;
        p.Run(50);
        Check("gate: the player's own way still works",
              p.out.state == State::Stored && p.drawPresses == 1);
        Player q;
        DrawIt(&q);
        q.gameWorks = false;
        q.in.drawn = 0;
        q.Run(1500);
        Check("gate: gives up if the game refuses",
              q.out.state == State::Stored && q.drawPresses == 2 && !q.out.pressDraw);
        Player b;  // the bow came up (bout 22): the game put the sword away for it
        DrawIt(&b);
        b.in.busy = true;
        b.in.drawn = 0;
        b.Run(1500);
        Check("gate: put away for the bow, not drawn again",
              b.out.state == State::Stored && b.drawPresses == 1 && !b.out.pressDraw);
    }
}

// The scabbard stays in one place on his hips, whatever the game does with it.
void TestHolster() {
    Holster holster;
    float hips[16], joint[16], local[16], out[16] = {};
    Joint(0.0f, 0.4f, 19.6f, -15.5f, 20.9f, local);
    Joint(0.3f, 0.1f, 2.0f, 5.0f, 95.0f, hips);
    Compose(local, hips, joint);
    Check("holster: nothing until it is known",
          !holster.Update(false, 0.014f, hips, joint, out) && out[0] == 0.0f);
    Check("holster: learned", holster.Update(true, 0.014f, hips, joint, out));
    float worst = 0.0f;
    for (int i = 0; i < 400; ++i) {
        // He walks and turns, and the game swings a drawn sword's scabbard around.
        float swung[16], wanted[16];
        Joint(0.02f * i, 0.2f * std::sin(0.1f * i), 3.0f * i, -2.0f * i, 95.0f, hips);
        Joint(0.8f * std::sin(0.2f * i), 1.0f, 30.0f, -5.0f, 30.0f, swung);
        Compose(swung, hips, joint);
        Compose(local, hips, wanted);
        Check("holster: pinned", holster.Update(false, 0.014f, hips, joint, out));
        for (int k = 0; k < 16; ++k) {
            worst = std::fmax(worst, std::fabs(out[k] - wanted[k]));
        }
    }
    Check("holster: does not move on his hips", worst < 0.02f);
    // A short swing while it is stored barely changes it, but a new place is learned.
    float swung[16], before[16];
    for (int k = 0; k < 16; ++k) {
        before[k] = out[k];
    }
    Joint(0.0f, 0.4f, 29.6f, -15.5f, 20.9f, swung);
    Compose(swung, hips, joint);
    for (int i = 0; i < 14; ++i) {
        holster.Update(true, 0.014f, hips, joint, out);
    }
    Check("holster: a short swing barely counts", tsv::nativesword::Distance(before, out) < 1.0f);
    for (int i = 0; i < 1500; ++i) {
        holster.Update(true, 0.014f, hips, joint, out);
    }
    Check("holster: a new place is learned", tsv::nativesword::Distance(joint, out) < 0.1f);
    Check("holster: rigid", tsv::nativesword::Rigid(out));
    joint[0] = joint[1] = joint[2] = 0.0f;
    Check("holster: collapsed joint refused", !holster.Update(true, 0.014f, hips, joint, out));
}

// How far the blade that is shown goes through the scabbard's side (cm): the furthest
// any point of it inside the scabbard is from the scabbard's middle. Both are curved.
float Through(const Player& p) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float shown[16], local[16];
    if (p.out.place >= 1.0f) {
        for (int i = 0; i < 16; ++i) {
            shown[i] = p.out.sword[i];
        }
    } else if (!Blend(p.in.blade, p.out.sword, p.out.place, shown)) {
        return 0.0f;
    }
    if (!tsv::nativesword::Carry(shown, p.out.scabbard, kIdentity, local)) {
        return 1000.0f;
    }
    float most = 0.0f;
    for (float z = 2.0f; z <= 85.0f; z += 1.0f) {
        const float at[3] = {0.0f, CurveY(z, kCurve), z};
        float point[3];
        ToModel(at, local, point);
        if (point[2] > 1.0f && point[2] < 86.0f) {
            most = std::fmax(most, std::hypot(point[0], point[1] - CurveY(point[2], kCurve)));
        }
    }
    return most;
}

void TestTurn() {
    for (const float roll : {-3.0f, -1.2f, 0.0f, 0.7f, 3.1f}) {
        for (const float yaw : {-1.0f, 0.0f, 0.8f}) {
            for (const float pitch : {-0.9f, 0.0f, 1.1f}) {
                // Rolled round Z, and then turned the short way to a direction.
                const float z[3] = {std::sin(pitch) * std::cos(yaw),
                                    std::sin(pitch) * std::sin(yaw), std::cos(pitch)};
                const float at[3] = {4.0f, 5.0f, 6.0f};
                const float rolled[16] = {std::cos(roll), std::sin(roll), 0, 0,
                                          -std::sin(roll), std::cos(roll), 0, 0,
                                          0, 0, 1, 0, 0, 0, 0, 1};
                float tilt[16], m[16];
                Tilted(z, at, tilt);
                Compose(rolled, tilt, m);
                Check("turn: the roll is read at any angle", Near(Roll(m), roll, 0.001f));
                float half[16];
                for (int i = 0; i < 16; ++i) {
                    half[i] = m[i];
                }
                TurnHalf(half);
                const float apart = std::fabs(Roll(half) - Roll(m));
                Check("turn: half way round", Near(apart, 3.14159f, 0.001f));
                Check("turn: in its place, along the same line",
                      tsv::nativesword::Rigid(half) && half[10] == m[10] && half[12] == m[12] &&
                          half[14] == m[14]);
                TurnHalf(half);
                Check("turn: and back", half[0] == m[0] && half[5] == m[5]);
            }
        }
    }
    // With the joint turned, the places to take hold are still the same on his hip.
    for (const bool turned : {false, true}) {
        Player p;
        p.in.turned = turned;
        const float s = turned ? -1.0f : 1.0f;  // seen from the turned joint
        for (int side = 0; side < 2; ++side) {
            p.in.at[side][0] = s * kGrab[side][0];
            p.in.at[side][1] = s * kGrab[side][1];
        }
        p.Run(50);
        Check("turn: both can be taken there", p.out.inReach[0] && p.out.inReach[1]);
        p.in.grip[0] = p.in.grip[1] = true;
        p.Run(100);
        Check("turn: and are", p.out.hold[0] && p.out.hold[1]);
        p.Move(1, -70.0f, 700);
        Check("turn: and it can be drawn", p.out.state == State::Held);
    }
    for (const float curve : {0.0f, 300.0f, -400.0f}) {
        Player p;  // any curve can be drawn, and put away
        p.in.curve = curve;
        DrawIt(&p);
        Blade(&p, 130.0f, 0.4f, 0.0f);
        p.Run(100);
        for (float out = 80.0f; out > 5.0f; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        p.in.grip[1] = false;
        p.Run(800);
        Check("turn: any curve works", p.out.state == State::Sheathed && p.out.travel < 0.1f &&
                                           Near(p.out.sword[13], 0.0f, 0.01f));
    }
}

void TestCurve() {
    Check("curve: the guard is on the line", Near(CurveY(0.0f, kCurve), 0.0f, 0.001f));
    // The boxes of Jin's own katana and scabbard, with some of their thickness taken off.
    Check("curve: the tip fits in the katana's box", CurveY(85.6f, kCurve) <= 5.6f - 1.0f);
    Check("curve: and the end in the scabbard's", CurveY(88.5f, kCurve) <= 5.3f - 1.0f);
    Check("curve: 400 cm did not fit", CurveY(85.6f, 400.0f) > 5.6f);
    Check("curve: it can be level somewhere else",
          Near(CurveY(30.0f, kCurve, 30.0f), -CurveY(60.0f, kCurve, 30.0f) +
                                                 2.0f * CurveY(30.0f, kCurve, 30.0f), 0.8f));
    Check("curve: a level that makes no sense is the default",
          ValidLevel(500.0f) == kLevel && ValidLevel(-80.0f) == kLevel && ValidLevel(30.0f) == 30.0f);
    Check("curve: the other way", Near(CurveY(kClear, -kCurve), -CurveY(kClear, kCurve)));
    Check("curve: straight", CurveY(50.0f, 0.0f) == 0.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const float bad : {10.0f, -149.0f, 20000.0f, nan}) {
        Check("curve: one that makes no sense is the default", ValidCurve(bad) == kCurve);
    }
    for (const float good : {0.0f, 150.0f, -400.0f, 650.0f}) {
        Check("curve: the player's own is used", ValidCurve(good) == good);
    }
    for (const float radius : {0.0f, 300.0f, 400.0f, -400.0f, 3000.0f}) {
        float last[3] = {};
        for (float travel = 0.0f; travel <= kOutside; travel += 2.0f) {
            float m[16];
            AlongCurve(travel, radius, m);
            Check("curve: rigid", tsv::nativesword::Rigid(m));
            if (travel == 0.0f) {
                Check("curve: starts at rest",
                      Near(m[12], 0.0f, 0.001f) && Near(m[13], 0.0f, 0.001f) &&
                          Near(m[14], 0.0f, 0.001f) && Near(m[10], 1.0f, 0.0001f));
            }
            // Every point that is still inside is on the scabbard's own curve.
            float off = 0.0f;
            for (float z = 0.0f; z <= kClear; z += 2.0f) {
                const float at[3] = {0.0f, CurveY(z, radius), z};
                float point[3];
                ToModel(at, m, point);
                if (point[2] >= 0.0f) {
                    off = std::fmax(off, std::hypot(point[0],
                                                    point[1] - CurveY(point[2], radius)));
                }
            }
            Check("curve: the blade follows the scabbard's curve", off < 0.02f);
            if (travel > 0.0f) {
                Check("curve: each step is as long as the pull",
                      Near(std::hypot(m[12] - last[0], m[13] - last[1], m[14] - last[2]),
                           2.0f, 0.02f));
            }
            for (int i = 0; i < 3; ++i) {
                last[i] = m[12 + i];
            }
        }
    }
}

// The blade must not go through the side of the scabbard, on its way out or in.
void TestClip() {
    float worstOut = 0.0f, worstIn = 0.0f, gap = 0.0f, aside = 0.0f, turned = 0.0f;
    const float ways[][3] = {{0.0f, 0.0f, -80.0f},    {-45.0f, -70.0f, -63.0f},
                             {-30.0f, -45.0f, -50.0f}, {40.0f, -40.0f, -60.0f},
                             {0.0f, -70.0f, -40.0f}};
    for (const auto& way : ways) {
        for (const bool both : {false, true}) {
            Player p;
            p.in.grip[0] = both;
            p.in.grip[1] = true;
            p.Run(100);
            for (int i = 0; i < 140; ++i) {  // the pull, and then 0.7 s more
                for (int k = 0; k < 3 && i < 90 && p.out.state != State::Held; ++k) {
                    p.in.at[1][k] += way[k] / 90.0f;
                }
                // In the hand, the game's grip turns it well away from the scabbard.
                const float z[3] = {0.6f, 0.0f, -0.8f};
                const float at[3] = {p.in.at[1][0], p.in.at[1][1], p.in.at[1][2] - 5.0f};
                Tilted(z, at, p.in.blade);
                p.in.bladeValid = p.out.state == State::Held && p.out.place <= 0.0f;
                p.Once();
                if (p.out.state == State::Sliding) {
                    gap = std::fmax(gap, std::hypot(p.out.anchor[0] - p.in.at[1][0],
                                                    p.out.anchor[1] - p.in.at[1][1],
                                                    p.out.anchor[2] - p.in.at[1][2]));
                }
                if (p.out.place > 0.0f) {
                    worstOut = std::fmax(worstOut, Through(p));
                }
                if (p.out.state == State::Sliding) {  // it never turns from the scabbard
                    OnScabbard(p, &aside, &turned);
                }
            }
            Check("clip: it came out", p.out.state == State::Held && p.out.place == 0.0f);
        }
    }
    for (const float tilt : {-1.1f, -0.5f, 0.0f, 0.7f, 1.2f}) {
        for (const float off : {-18.0f, 0.0f, 15.0f}) {
            for (const float speed : {0.7f, 3.0f}) {
                Player p;
                DrawIt(&p);
                Blade(&p, 130.0f, tilt, off);
                p.Run(200);
                bool lined = false;
                for (float out = 83.0f; out > 2.0f; out -= speed) {
                    Blade(&p, out, tilt, off);
                    p.Once();
                    lined = lined || (p.out.inserting && p.out.lined > 0.6f);  // still turning
                    if (p.out.state == State::Sliding && lined) {
                        worstIn = std::fmax(worstIn, Through(p));
                    }
                }
                Check("clip: it went in", p.out.state == State::Sliding);
                // Let go at once, even if it is still catching up.
                p.in.grip[1] = false;
                p.Once();
                Check("clip: and is put away", p.out.state == State::Sheathed);
                for (int i = 0; i < 60; ++i) {
                    p.Once();
                    worstIn = std::fmax(worstIn, Through(p));
                }
                Check("clip: all the way in", p.out.travel < 0.1f);
            }
        }
    }
    std::printf("  clip: up to %.1f cm out and %.1f cm in, hand up to %.0f cm off\n", worstOut,
                worstIn, gap);
    Check("clip: the blade never turns while it is drawn", turned < 0.001f && aside < 0.02f);
    Check("clip: not on the way out", worstOut < 0.1f);
    Check("clip: not on the way in", worstIn < 0.1f);
}

// Whether the blade that is shown goes through the scabbard's wall: part of it is inside
// the scabbard, and part of it, past the mouth, is outside. Both are curved. A blade that
// is beside the scabbard, or all inside it, does not.
bool Crosses(const Player& p) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float local[16];
    if (!tsv::nativesword::Carry(p.out.sword, p.out.scabbard, kIdentity, local)) {
        return true;
    }
    bool inside = false, outside = false;
    for (float z = 0.0f; z <= kClear; z += 0.5f) {
        const float at[3] = {0.0f, CurveY(z, kCurve), z};
        float point[3];
        ToModel(at, local, point);
        if (point[2] > 3.0f && point[2] < 86.0f) {
            const float off = std::hypot(point[0], point[1] - CurveY(point[2], kCurve));
            inside = inside || off < 2.0f;
            outside = outside || off > 3.5f;
        }
    }
    return inside && outside;
}

// In the headset, the blade came to the mouth from the side: 20 to 35 cm off, and 50 to 90
// degrees from the scabbard. `along` is the part of the blade nearest to the mouth.
void TestFromTheSide() {
    int tried = 0, crossed = 0, frames = 0;
    for (const float along : {38.0f, 50.0f, 62.0f, 76.0f}) {
        for (const float off : {8.0f, 14.0f, 19.5f}) {
            for (const float turn : {0.3f, 0.8f, 1.1f, 1.3f}) {
                for (int way = 0; way < 8; ++way) {
                    for (const float round : {0.0f, 1.6f, 3.1f, -1.5f}) {
                        Player p;
                        DrawIt(&p);
                        Blade(&p, 130.0f, 0.0f, 60.0f);
                        p.Run(200);
                        // The blade's direction, and from the mouth to its nearest point.
                        const float a = 0.785398f * way;
                        const float z[3] = {std::sin(turn) * std::cos(a),
                                            std::sin(turn) * std::sin(a), std::cos(turn)};
                        float side[3] = {-std::sin(a), std::cos(a), 0.0f};
                        float up[3] = {z[1] * side[2] - z[2] * side[1],
                                       z[2] * side[0] - z[0] * side[2],
                                       z[0] * side[1] - z[1] * side[0]};
                        float at[3], hand[3];
                        for (int k = 0; k < 3; ++k) {
                            at[k] = -z[k] * along +
                                    off * (std::cos(round) * side[k] + std::sin(round) * up[k]);
                            hand[k] = at[k];
                        }
                        Tilted(z, at, p.in.blade);
                        p.in.bladeValid = true;
                        ToModel(hand, p.out.scabbard, p.in.at[1]);
                        p.Once();
                        if (p.out.state != State::Sliding || Crosses(p)) {
                            continue;  // it did not enter, or it starts inside the wall
                        }
                        ++tried;
                        bool any = false;
                        for (int i = 0; i < 70 && p.out.state == State::Sliding; ++i) {
                            p.Once();
                            if (Crosses(p)) {
                                any = true;
                                ++frames;
                            }
                        }
                        crossed += any ? 1 : 0;
                        Check("from the side: it goes in", p.out.state == State::Sliding &&
                                                               p.out.lined >= 1.0f);
                    }
                }
            }
        }
    }
    std::printf("  from the side: %d of %d went through the wall (%d images)\n", crossed, tried,
                frames);
    Check("from the side: enough were tried", tried > 100);
    Check("from the side: never through the wall", crossed == 0);
}

// The player wants putting it away to feel the same as drawing it: with the hand in the
// same place, the scabbard has to point the same way, whichever way the sword goes.
void TestSameSwivel() {
    const float places[][3] = {{-20.0f, -25.0f, -30.0f}, {15.0f, -20.0f, -35.0f},
                               {-30.0f, 10.0f, -25.0f},  {0.0f, -12.0f, -45.0f},
                               {10.0f, 25.0f, -20.0f},   {-4.0f, -7.0f, -12.0f}};
    float worst = 0.0f;
    for (const float tilt : {-0.8f, 0.0f, 0.6f}) {
        Player in;  // put away with one hand, held on the same part of the handle
        DrawIt(&in);
        Blade(&in, 130.0f, 0.0f, 60.0f);
        in.Run(200);
        const float z[3] = {std::sin(tilt), 0.0f, std::cos(tilt)};
        const float at[3] = {-z[0] * 60.0f, 0.0f, -z[2] * 60.0f};
        Tilted(z, at, in.in.blade);
        ToModel(kGrab[1], in.in.blade, in.in.at[1]);
        in.Run(700);
        Check("same swivel: it is going in", in.out.state == State::Sliding && in.out.inserting);
        Player out;  // drawn
        out.in.grip[1] = true;
        out.Run(100);
        out.Move(1, -20.0f, 300);
        for (const auto& place : places) {
            float from[2][3];
            for (int k = 0; k < 3; ++k) {
                from[0][k] = in.in.at[1][k];
                from[1][k] = out.in.at[1][k];
            }
            for (int i = 1; i <= 40; ++i) {  // there, and then still for a moment
                for (int k = 0; k < 3; ++k) {
                    const float to = kGrab[1][k] + place[k];
                    in.in.at[1][k] = from[0][k] + (to - from[0][k]) * i / 40.0f;
                    out.in.at[1][k] = from[1][k] + (to - from[1][k]) * i / 40.0f;
                }
                in.Once();
                out.Once();
            }
            in.Run(700);
            out.Run(700);
            Check("same swivel: both are still sliding",
                  in.out.state == State::Sliding && out.out.state == State::Sliding);
            float dot = 0.0f;
            for (int k = 0; k < 3; ++k) {
                dot += in.out.scabbard[8 + k] * out.out.scabbard[8 + k];
            }
            worst = std::fmax(worst, std::acos(std::fmin(1.0f, dot)) * 57.3f);
            Check("same swivel: its mouth stays on the hip",
                  in.out.back < 0.001f && out.out.back < 0.001f);
        }
    }
    std::printf("  same swivel: up to %.1f degrees apart\n", worst);
    Check("same swivel: the same both ways", worst < 0.5f);
}

// On the hip, the scabbard turns smoothly toward a draw, around its mouth, and back when
// the blade is out. Nothing else turns it.
void TestSwivel() {
    const float ways[][3] = {{0.0f, 0.0f, -80.0f},    {-45.0f, -70.0f, -63.0f},
                             {60.0f, -30.0f, -50.0f}, {-60.0f, 40.0f, -20.0f}};
    for (const auto& way : ways) {
        Player p;
        p.in.grip[1] = true;
        p.Run(100);
        float last[3] = {0.0f, 0.0f, 1.0f}, step = 0.0f, most = 0.0f, atFree = 0.0f;
        for (int i = 0; i < 260; ++i) {
            for (int k = 0; k < 3 && i < 90 && p.out.state != State::Held; ++k) {
                p.in.at[1][k] += way[k] / 90.0f;
            }
            const State before = p.out.state;
            p.Once();
            float dot = 0.0f;
            for (int k = 0; k < 3; ++k) {
                dot += last[k] * p.out.scabbard[8 + k];
                last[k] = p.out.scabbard[8 + k];
            }
            step = std::fmax(step, std::acos(std::fmin(1.0f, dot)) * 57.3f);
            const float angle = std::acos(std::fmin(1.0f, p.out.scabbard[10]));
            most = std::fmax(most, angle);
            if (before != State::Held && p.out.state == State::Held) {
                atFree = angle;
            }
            Check("swivel: its mouth stays on the hip", p.out.back < 0.001f);
        }
        const bool straight = way[0] == 0.0f;
        Check("swivel: only as far as it may", most <= kSwivel + 0.001f);
        Check("swivel: toward the pull", straight ? most < 0.01f : atFree > 0.15f);
        Check("swivel: smoothly", step < 6.0f);
        Check("swivel: back when the blade is out", !p.out.moved);
    }
    {
        Player p;  // a hand that only holds the handle turns nothing
        p.in.grip[1] = true;
        p.Run(50);
        for (int i = 0; i < 40; ++i) {
            p.in.at[1][0] += 0.1f;
            p.Once();
        }
        Check("swivel: not before the draw", !p.out.moved && p.drawPresses == 0);
        Check("swivel: the joint in the hand waits in the scabbard", p.out.place == 1.0f);
        p.Move(1, -40.0f, 400);
        Check("swivel: it was there when the game drew it", p.drawPresses == 1);
    }
    for (const bool held : {false, true}) {
        for (const float tilt : {-1.0f, -0.4f, 0.0f, 0.5f, 1.1f}) {
            Player p;  // put away with one hand, it turns toward the blade; held, it does not
            DrawIt(&p);
            Blade(&p, 130.0f, 0.0f, 60.0f);
            p.Run(200);
            if (held) {
                p.in.grip[0] = true;
                p.Run(200);
            }
            Blade(&p, 75.0f, tilt, 0.0f);
            float hand[3];  // from here the hand does not move with the scabbard
            for (int k = 0; k < 3; ++k) {
                hand[k] = p.in.at[1][k];
            }
            float step = 0.0f, last[3] = {0.0f, 0.0f, 1.0f}, aside = 0.0f, turned = 0.0f;
            for (int i = 0; i < 60; ++i) {
                p.Once();
                for (int k = 0; k < 3; ++k) {
                    p.in.at[1][k] = hand[k];
                }
                float dot = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    dot += last[k] * p.out.scabbard[8 + k];
                    last[k] = p.out.scabbard[8 + k];
                }
                step = std::fmax(step, std::acos(std::fmin(1.0f, dot)) * 57.3f);
                if (p.out.lined >= 1.0f) {
                    OnScabbard(p, &aside, &turned);
                }
            }
            Check("swivel: it is going in", p.out.state == State::Sliding && p.out.inserting);
            const float wanted = held ? 0.0f : std::fmin(kSwivel, std::fabs(tilt));
            Check("swivel: toward a blade that comes in, with one hand",
                  Near(std::acos(std::fmin(1.0f, p.out.scabbard[10])), wanted, 0.02f));
            Check("swivel: smoothly then too", step < 8.0f);
            Check("swivel: and the blade is still on its curve", aside < 0.05f && turned < 0.002f);
        }
    }
    {
        Player p;  // let go in the middle, it turns back with the sword
        p.in.grip[1] = true;
        p.Run(50);
        for (int i = 0; i < 48; ++i) {
            p.in.at[1][1] -= 0.6f;
            p.in.at[1][2] -= 0.6f;
            p.Once();
        }
        Check("swivel: turned", p.out.state == State::Sliding && p.out.moved);
        p.in.grip[1] = false;
        p.Run(2500);
        Check("swivel: and back", p.out.state == State::Sheathed && !p.out.moved);
    }
}

// The player's real pulls in the first headset test went up to 80 cm sideways.
void TestSideways() {
    for (const bool both : {false, true}) {
        Player p;
        p.in.grip[0] = both;
        p.in.grip[1] = true;
        p.Run(50);
        // 45 left, 70 up and 63 out (one hand), which counted as 64 before.
        const float far1[3] = {-45.0f, -70.0f, -63.0f};
        const float far2[3] = {-30.0f, -45.0f, -50.0f};
        const float* far = both ? far2 : far1;
        float turned = 0.0f, gap = 0.0f;
        float last[3] = {0.0f, 0.0f, 1.0f};
        bool rigid = true, moved = false;
        float farthest = 0.0f, swivelled = 0.0f;
        for (int i = 0; i < 120 && p.out.state != State::Held; ++i) {
            for (int k = 0; k < 3; ++k) {
                p.in.at[1][k] += far[k] / 120.0f;
                p.in.at[0][k] += both ? (k == 2 ? 25.0f : 5.0f) / 120.0f : 0.0f;
            }
            p.Once();
            rigid = rigid && tsv::nativesword::Rigid(p.out.sword) &&
                    tsv::nativesword::Rigid(p.out.scabbard);
            moved = moved || p.out.moved;
            farthest = std::fmax(farthest, p.out.back);
            swivelled = std::fmax(swivelled, std::acos(std::fmin(1.0f, p.out.scabbard[10])));
            if (p.out.state == State::Sliding) {
                float dot = 0.0f, apart = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    dot += last[k] * p.out.sword[8 + k];
                    last[k] = p.out.sword[8 + k];
                    const float d = p.out.anchor[k] - p.in.at[1][k];
                    apart += d * d;
                }
                turned = std::fmax(turned, std::acos(std::fmin(1.0f, dot)) * 57.3f);
                gap = std::fmax(gap, i > 15 ? std::sqrt(apart) : 0.0f);
            }
        }
        Check("sideways: comes out", p.out.state == State::Held);
        Check("sideways: rigid", rigid);
        Check("sideways: the scabbard only leaves the hip when it is held",
              (farthest > 0.01f) == both);
        Check("sideways: on the hip it turns a little toward the pull",
              both || (moved && swivelled > 0.3f && swivelled <= kSwivel + 0.01f));
        Check("sideways: turns smoothly", turned < 6.0f);
        // His hand stays on the handle, which stays on the scabbard's curve (TestClip).
        // How far it may be from the player's is for the player to judge: printed below.
        std::printf("  sideways, %s: turned up to %.1f degrees a frame, hand up to %.1f cm off\n",
                    both ? "both hands" : "one hand", turned, gap);
    }
    // It used to ignore a pull to the side. In the headset, the hands were 82 cm further
    // apart, 91 degrees off, and none of it counted: the sword felt stuck.
    for (const bool both : {false, true}) {
        for (int way = 0; way < 12; ++way) {
            for (const float off : {60.0f, 80.0f, 91.0f, 100.0f}) {  // degrees
                Player p;
                p.in.grip[0] = both;
                p.in.grip[1] = true;
                p.Run(100);
                const float a = 0.5235988f * way, t = off * 0.0174533f;
                float last = 0.0f, backward = 0.0f, jump = 0.0f;
                for (int i = 0; i < 82 && p.out.state != State::Held; ++i) {
                    p.in.at[1][0] += std::sin(t) * std::cos(a);
                    p.in.at[1][1] += std::sin(t) * std::sin(a);
                    p.in.at[1][2] -= std::cos(t);
                    p.Once();
                    if (p.out.state != State::Held) {
                        backward = std::fmax(backward, last - p.out.pull);
                        jump = std::fmax(jump, p.out.pull - last);
                        last = p.out.pull;
                    }
                }
                Check("not stuck: any pull away from the scabbard frees it",
                      p.out.state == State::Held);
                Check("not stuck: pulling further never counts as less", backward < 0.05f);
                Check("not stuck: and does not jump", jump < 6.0f);
            }
        }
    }
    for (const float off : {90.0f, 180.0f}) {
        Player p;  // a small move to the side is not a draw, and nor is pushing it in
        p.in.grip[1] = true;
        p.Run(50);
        const float t = off * 0.0174533f;
        const int cm = off > 100.0f ? 50 : 5;
        for (int i = 0; i < cm; ++i) {
            p.in.at[1][1] -= std::sin(t);
            p.in.at[1][2] -= std::cos(t);
            p.Once();
        }
        Check("not stuck: not by accident, or by pushing it in",
              p.drawPresses == 0 && p.out.pull < 0.5f);
    }
}

// Letting go of the scabbard in the middle of a draw must not make the pull jump.
void TestDropScabbard() {
    Player p;
    p.in.grip[0] = p.in.grip[1] = true;
    p.Run(50);
    p.Move(1, -25.0f, 300);
    p.Move(0, 22.0f, 300);
    p.Run(300);
    const float before = p.out.travel;
    p.in.grip[0] = false;
    float most = 0.0f, last = before;
    for (int i = 0; i < 60; ++i) {
        p.Once();
        most = std::fmax(most, std::fabs(p.out.travel - last));
        last = p.out.travel;
    }
    Check("scabbard let go: was both", Near(before, 47.0f, 0.1f));
    Check("scabbard let go: no jump", most < 6.0f && Near(last, 25.0f, 0.2f));
}

// The right wrist's place while only the left hand turns, 45 cm into a draw.
void WobbleLeft(bool aim, float degrees, float* moved, float* step, bool* sliding) {
    Player p;
    p.in.aim = aim;
    p.in.grip[0] = p.in.grip[1] = true;
    p.Run(200);
    p.Move(1, -45.0f, 800);
    p.Run(500);
    float low[3], high[3], last[3];
    std::memcpy(low, p.out.anchor, sizeof(low));
    std::memcpy(high, low, sizeof(high));
    std::memcpy(last, low, sizeof(last));
    *step = 0.0f;
    for (int i = 0; i < 144; ++i) {
        p.pitch = degrees * 0.0174533f * std::sin(6.2831853f * 4.0f * i / 72.0f);
        p.yaw = 0.5f * p.pitch;
        p.Once();
        *step = std::fmax(*step, std::hypot(p.out.anchor[0] - last[0], p.out.anchor[1] - last[1],
                                            p.out.anchor[2] - last[2]));
        for (int k = 0; k < 3; ++k) {
            low[k] = std::fmin(low[k], p.out.anchor[k]);
            high[k] = std::fmax(high[k], p.out.anchor[k]);
        }
        std::memcpy(last, p.out.anchor, sizeof(last));
    }
    *moved = std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]);
    *sliding = p.out.state == State::Sliding;
}

void TestAim() {
    float moved = 0.0f, step = 0.0f;
    bool sliding = false;
    for (const float degrees : {3.0f, 10.0f, 20.0f}) {
        WobbleLeft(true, degrees, &moved, &step, &sliding);
        Check("aim: the left hand does not shake the right one",
              sliding && moved < 1.5f && step < 0.4f);
    }
    WobbleLeft(false, 10.0f, &moved, &step, &sliding);
    Check("aim: without it, it did", sliding && moved > 12.0f);

    // Pulling to the side: the drawn hand stays at the player's, and nothing jumps.
    for (const float side : {-25.0f, 25.0f}) {
        Player p;
        p.in.aim = true;
        p.in.grip[0] = p.in.grip[1] = true;
        p.Run(200);
        float jump = 0.0f, last[16];
        std::memcpy(last, p.out.scabbard, sizeof(last));
        const auto watch = [&] {
            jump = std::fmax(jump, std::hypot(p.out.scabbard[8] - last[8],
                                              p.out.scabbard[9] - last[9],
                                              p.out.scabbard[10] - last[10]));
            std::memcpy(last, p.out.scabbard, sizeof(last));
        };
        for (int i = 0; i < 60; ++i) {
            p.in.at[1][0] += side / 60.0f;
            p.in.at[1][2] -= 40.0f / 60.0f;
            p.Once();
            watch();
        }
        p.Run(300);
        watch();
        Check("aim: still in the scabbard", p.out.state == State::Sliding);
        Check("aim: the drawn hand is at the player's",
              std::hypot(p.out.anchor[0] - p.in.at[1][0], p.out.anchor[1] - p.in.at[1][1],
                         p.out.anchor[2] - p.in.at[1][2]) < 3.0f);
        Check("aim: the scabbard turned to it", p.out.scabbard[8] * side < -0.2f * 25.0f);
        Check("aim: it stays rigid", tsv::nativesword::Rigid(p.out.scabbard));
        float relative[16];
        Check("aim: the blade never turns in the scabbard",
              tsv::nativesword::Carry(p.out.sword, p.out.scabbard, kHomeJoint, relative) &&
                  std::fabs(relative[8]) < 0.001f);
        for (int i = 0; i < 200; ++i) {  // out, and back to where the left hand has it
            p.in.at[1][2] -= i < 30 ? 1.0f : 0.0f;
            p.Once();
            watch();
        }
        Check("aim: then it goes back", p.out.state == State::Held && p.out.scabbard[10] > 0.999f);
        Check("aim: without a jump", jump < 0.16f);
    }
    // Never further than on the hip, even for a hand far to the side.
    Player p;
    p.in.aim = true;
    p.in.grip[0] = p.in.grip[1] = true;
    p.Run(200);
    p.Move(1, -20.0f, 300);
    for (int i = 0; i < 30; ++i) {
        p.in.at[1][0] += 1.2f;
        p.Once();
    }
    Check("aim: only so far", p.out.state == State::Sliding &&
                                  p.out.scabbard[10] > std::cos(kSwivel) - 0.002f &&
                                  p.out.scabbard[10] < std::cos(kSwivel) + 0.05f);
}

// Draws it, puts its tip in, pushes it in until `depth` is out, and pulls it back out.
// Returns how far that was, or -1 if it did not come free.
float PullBack(float depth, float tilt, bool* started) {
    Player p;
    DrawIt(&p);
    Blade(&p, 130.0f, 0.0f, 50.0f);
    p.Run(300);
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(30);
    *started = p.out.inserting;
    p.Move(1, 70.0f - depth, 500);
    p.Run(500);
    *started = *started && p.out.inserting;
    for (int i = 1; i <= 130; ++i) {
        p.in.at[1][0] += std::sin(tilt);
        p.in.at[1][2] -= std::cos(tilt);
        p.Once();
        if (p.out.state == State::Held) {
            // It must not go straight back in, or fall.
            p.Run(700);
            return p.out.state == State::Held ? static_cast<float>(i) : -2.0f;
        }
    }
    return -1.0f;
}

void TestPullBack() {
    for (const float depth : {50.0f, 30.0f, 10.0f}) {
        for (const float tilt : {0.0f, 0.7f, 1.2f}) {
            bool started = false;
            const float out = PullBack(depth, tilt, &started);
            Check("pull back: it was on its way in", started);
            // How far the hand was then from where it is with the blade all the way in:
            // as in a draw, and at least a clear pull from where it had got to.
            const float far_ = std::hypot(out * std::sin(tilt), depth + out * std::cos(tilt));
            Check("pull back: free as in a draw",
                  out > 0.0f && far_ >= kFree - 0.5f &&
                      far_ <= std::fmax(kFree, depth + kPullBack) + 2.5f);
        }
    }
    // A hand that wavers on the way in does not pull it out.
    Player p;
    DrawIt(&p);
    Blade(&p, 130.0f, 0.0f, 50.0f);
    p.Run(300);
    Blade(&p, 70.0f, 0.0f, 0.0f);
    p.Run(30);
    p.Move(1, 15.0f, 300);
    for (int i = 0; i < 4; ++i) {
        p.Move(1, -12.0f, 150);
        p.Move(1, 12.0f, 150);
    }
    Check("pull back: wavering does not free it", p.out.inserting);
    p.Move(1, 60.0f, 500);
    p.in.grip[1] = false;
    p.Run(100);
    Check("pull back: it can still be put away", p.out.state == State::Sheathed);
}

// The left grip is for whichever is nearer: the scabbard, or the hilt in his right hand.
void TestLeftAtHilt() {
    for (const int how : {0, 1, 2, 3}) {
        Player p;
        DrawIt(&p);
        p.in.at[0][0] += 10.0f;  // 10 cm from the scabbard
        p.in.leftToHilt = how == 1 ? 5.0f : how == 2 ? 15.0f : 1.0e9f;
        p.in.leftOnHilt = how == 3;
        p.Run(50);
        p.in.grip[0] = true;
        p.Run(50);
        Check("at the hilt: only the nearer one", p.out.hold[0] == (how == 0 || how == 2));
        if (how == 0) {  // once held, the scabbard stays in the hand
            p.in.leftToHilt = 1.0f;
            p.Run(100);
            Check("at the hilt: a held scabbard stays", p.out.hold[0]);
        }
    }
    Player p;  // the hilt only counts while it is in his hand, even when it is nearer
    p.in.at[0][0] += 10.0f;
    p.in.leftToHilt = 1.0f;
    p.in.grip[0] = true;
    p.Run(50);
    Check("at the hilt: not while it is stored", p.out.hold[0]);
}

float Apart(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

// The biggest difference between two joints' directions.
float Turned(const float a[16], const float b[16]) {
    return std::fmax(Apart(a, b), std::fmax(Apart(a + 4, b + 4), Apart(a + 8, b + 8)));
}

void TestHoldHand() {
    float hand[16];
    HoldHand(0.0f, hand);
    // As it was recorded, all three directions.
    const float recorded[16] = {-0.42f, 0.67f, -0.61f, 0, -0.90f, -0.39f, 0.19f, 0,
                                -0.11f, 0.63f, 0.77f,  0, 7.66f,  -6.43f, 20.86f, 1};
    Check("hold hand: turned as recorded", Turned(hand, recorded) < 0.03f);
    // Only moved along the fingers, so that the scabbard is deeper in the palm.
    float by[3], along = 0.0f;
    for (int k = 0; k < 3; ++k) {
        by[k] = hand[12 + k] - recorded[12 + k];
        along += by[k] * recorded[k];
    }
    Check("hold hand: 2.4 cm along the fingers, and no other way",
          Near(along, 2.4f, 0.03f) && Near(std::hypot(by[0], by[1], by[2]), 2.4f, 0.03f));
    // Where the scabbard's middle line crosses the middle of the hand's width: as far
    // along the fingers as the sword does in the same hand, and as far out as before.
    const float* x = hand;
    const float* y = hand + 4;
    const float* z = hand + 8;
    const float* w = hand + 12;
    const float at = (w[0] * z[0] + w[1] * z[1] + w[2] * z[2]) / z[2];
    const float to[3] = {-w[0], -w[1], at - w[2]};
    Check("hold hand: it crosses the palm where the sword does",
          Near(to[0] * x[0] + to[1] * x[1] + to[2] * x[2], 9.0f, 0.2f) &&
              Near(to[0] * y[0] + to[1] * y[1] + to[2] * y[2], 3.2f, 0.2f));
    Check("hold hand: the weight turns it where the fingers are", Near(kHoldMiddle, 16.74f));
    HoldHand(3.1415927f, hand);  // the joint turned half way
    Check("hold hand: turned half way round it",
          tsv::nativesword::Rigid(hand) && Near(hand[12], -6.65f, 0.02f) &&
              Near(hand[13], 4.82f, 0.02f) && Near(hand[14], 19.40f, 0.02f) &&
              Near(hand[0], 0.42f, 0.02f) &&
              Near(hand[8], 0.11f, 0.02f) && Near(hand[10], 0.77f, 0.02f));
}

// However and wherever it is taken, his hand goes to the scabbard, and then both go to
// the player's hand: one grip, with the sword in it or not, and on the hip too.
void TestScabbardAnchor() {
    const float offsets[][3] = {{8.0f, 0.0f, 6.0f}, {-10.0f, 5.0f, -8.0f}, {0.0f, -6.0f, 18.0f}};
    for (const int how : {0, 1, 2}) {  // in it, drawn, and shown in it again
        for (const bool turned : {false, true}) {
            for (const auto& offset : offsets) {
                Player p;
                p.in.anchors = true;
                p.in.turned = turned;
                if (turned) {
                    for (int side = 0; side < 2; ++side) {
                        p.in.at[side][0] = -p.in.at[side][0];
                        p.in.at[side][1] = -p.in.at[side][1];
                    }
                }
                if (how == 1) {
                    DrawIt(&p);
                } else if (how == 2) {
                    p.in.drawn = 1;
                    p.Run(50);
                }
                p.yaw = 0.4f;
                p.pitch = -0.3f;
                for (int k = 0; k < 3; ++k) {
                    p.in.at[0][k] = (turned && k < 2 ? -kGrab[0][k] : kGrab[0][k]) + offset[k];
                }
                p.Run(50);
                const State before = p.out.state;
                p.in.grip[0] = true;
                p.Once();
                Check("anchor: taken, and nothing has moved",
                      p.out.hold[0] && p.out.leftShare < 0.1f && p.out.back < 0.01f);
                float jump = 0.0f, last[3] = {p.out.scabbard[12], p.out.scabbard[13],
                                              p.out.scabbard[14]};
                bool first = false;
                for (int i = 0; i < 60; ++i) {
                    p.Once();
                    first = first || (p.out.leftShare < 1.0f && p.out.back > 0.01f);
                    jump = std::fmax(jump, Apart(p.out.scabbard + 12, last));
                    std::memcpy(last, p.out.scabbard + 12, sizeof(last));
                    Check("anchor: the drawn wrist is where the scabbard expects it",
                          p.out.leftShare < 1.0f ||
                              Apart(p.out.leftWrist, p.out.leftHand + 12) < 0.01f);
                }
                Check("anchor: first only his hand moves", !first);
                Check("anchor: never a jump", jump < 5.0f);
                float own[16], on[16];
                HoldHand(turned ? 3.1415927f : 0.0f, own);
                Compose(own, p.out.scabbard, on);
                Check("anchor: in the game's one grip, at the player's hand",
                      Apart(on + 12, p.in.at[0]) < 0.05f &&
                          Turned(on, p.in.leftHand) < 0.01f && p.out.leftGap < 0.05f &&
                          Turned(p.out.leftHand, p.in.leftHand) < 0.01f);
                Check("anchor: nothing starts", p.out.state == before);
                // Grabbed and let go without moving, it goes back and does not fall.
                p.in.grip[0] = false;
                p.Once();
                const float from[3] = {p.out.leftHand[12], p.out.leftHand[13],
                                       p.out.leftHand[14]};
                Check("anchor: lets go, and does not fall",
                      !p.out.hold[0] && !p.out.scabbardDropped && p.out.leftShare > 0.8f);
                p.Run(100);
                Check("anchor: his hand does not go back with the scabbard",
                      Apart(p.out.leftHand + 12, from) < 0.01f);
                p.Run(900);
                Check("anchor: both are back",
                      p.out.leftShare == 0.0f && p.out.back < 0.1f && !p.out.scabbardDropped);
            }
        }
    }
    // Taken away from the hip, it does fall.
    Player p;
    p.in.anchors = true;
    p.in.grip[0] = true;
    p.Run(600);
    p.Move(0, 40.0f, 400);
    p.in.grip[0] = false;
    p.Run(50);
    Check("anchor: far from the hip, it falls", p.out.scabbardDropped);

    Player off;  // without anchors, nothing changes
    off.in.at[0][0] += 8.0f;
    off.in.grip[0] = true;
    off.Run(800);
    Check("anchor: off", off.out.hold[0] && off.out.leftShare == 0.0f &&
                             off.out.back < 0.01f &&
                             Apart(off.out.leftWrist, off.in.at[0]) < 0.01f);
}

// With the right hand on the handle, the scabbard waits: its glide must not draw the
// sword or change a pull. It comes once the handle is let go, or the sword is out.
void TestAnchorThenDraw() {
    for (const int frames : {1, 8, 14, 20, 60}) {  // before, in and after the glide
        Player p;
        p.in.anchors = p.in.aim = true;
        p.in.drawn = 1;
        p.in.at[0][0] -= 6.0f;
        p.Run(50);
        p.in.grip[0] = true;
        for (int i = 0; i < frames; ++i) {
            p.Once();
        }
        for (int k = 0; k < 3; ++k) {  // the player reaches for the handle where it is now
            float at[3];
            ToModel(kGrab[1], p.out.sword, at);
            p.in.at[1][k] = at[k];
        }
        p.in.grip[1] = true;
        p.Run(300);
        Check("anchor draw: holding it does nothing",
              p.out.hold[1] && p.out.state == State::Sheathed && p.out.pull < 0.5f);
        float most = 0.0f, last = p.out.pull;
        const float z[3] = {p.out.scabbard[8], p.out.scabbard[9], p.out.scabbard[10]};
        int steps = 0;
        while (p.out.state != State::Held && steps < 120) {
            for (int k = 0; k < 3; ++k) {
                p.in.at[1][k] -= z[k];
            }
            p.Once();
            ++steps;
            if (p.out.state != State::Held) {
                most = std::fmax(most, std::fabs(p.out.pull - last));
                last = p.out.pull;
            }
        }
        Check("anchor draw: out after the usual pull",
              p.out.state == State::Held && std::abs(steps - static_cast<int>(kFree)) <= 3);
        Check("anchor draw: the pull never jumps", most < 2.0f);
    }
}

void TestAnchorPull() {
    for (const float pulled : {0.0f, 20.0f}) {
        for (const float side : {-12.0f, 12.0f}) {
            Player p;
            p.in.anchors = p.in.aim = true;
            p.in.drawn = 1;
            p.Run(50);
            p.in.grip[1] = true;
            p.Run(200);
            if (pulled > 0.0f) {
                p.Move(1, -pulled, 300);
            }
            p.Run(400);
            const State before = p.out.state;
            const float pull = p.out.pull;
            p.in.at[0][0] += side;
            p.in.at[0][2] += 8.0f;
            p.yaw = 0.3f;
            p.Run(30);
            p.in.grip[0] = true;
            float most = 0.0f;
            for (int i = 0; i < 72; ++i) {
                p.Once();
                most = std::fmax(most, std::fabs(p.out.pull - pull));
            }
            Check("anchor pull: only his hand has glided",
                  p.out.hold[0] && p.out.leftShare == 1.0f && p.out.leftGap > 5.0f);
            Check("anchor pull: no draw starts, and none ends", p.out.state == before);
            Check("anchor pull: the pull stays", most < 0.5f);
            if (side > 0.0f) {
                p.in.grip[1] = false;
                p.Run(900);
                Check("anchor pull: not drawn", p.out.state == State::Sheathed);
            } else {
                p.Move(1, -75.0f, 700);
                p.Run(900);
                Check("anchor pull: drawn", p.out.state == State::Held);
            }
            Check("anchor pull: then it comes to the hand",
                  p.out.hold[0] && p.out.leftGap < 0.05f);
        }
    }
}

// Dies with the sword in his hand. The game has it put away as it loads.
void TestDeath() {
    for (const bool gone : {false, true}) {          // the scabbard is on the ground
        for (const bool stopped : {false, true}) {   // the pose stops, or the game is unknown
            for (const bool late : {false, true}) {  // the game refuses to draw at first
                Player p;
                DrawIt(&p);
                if (gone) {
                    p.in.at[0][0] = kGrab[0][0];
                    p.in.grip[0] = true;
                    p.Run(50);
                    p.Move(0, 60.0f, 400);
                    p.in.grip[0] = false;
                    p.Run(50);
                }
                Check("death: set up", p.out.state == State::Held &&
                                           p.out.scabbardDropped == gone);
                p.gameWorks = !late;
                p.in.drawn = stopped ? 0 : -1;
                p.in.dt = stopped ? 2.0f : 1.0f / 72.0f;
                p.Once();
                p.in.drawn = 0;
                p.in.dt = 1.0f / 72.0f;
                p.Once();
                if (!gone) {
                    Check("death: in the scabbard on his hip", p.out.state == State::Stored);
                    continue;
                }
                Check("death: still in his hand", p.out.state == State::Held);
                p.Run(5000);
                Check("death: it stays there, whatever the game says",
                      p.out.state == State::Held && p.out.scabbardDropped);
                p.gameWorks = true;
                p.Run(5000);
                Check("death: and the game has it drawn again",
                      p.out.state == State::Held && p.in.drawn == 1);
                p.in.giveBack = true;  // a fast travel
                p.Once();
                p.in.giveBack = false;
                p.Run(50);
                Check("death: a fast travel gives the scabbard back",
                      !p.out.scabbardDropped && p.out.state == State::Held);
            }
        }
    }
}

// Picked up after a bad grip and a death, it is always in the game's grip.
void TestScabbardPickUp() {
    for (const bool turned : {false, true}) {
        Player p;
        p.in.anchors = true;
        p.in.turned = turned;
        DrawIt(&p);
        p.in.at[0][0] = (turned ? -kGrab[0][0] : kGrab[0][0]) + 15.0f;  // an odd grip
        p.in.at[0][1] = turned ? -kGrab[0][1] : kGrab[0][1];
        p.yaw = 1.2f;
        p.in.grip[0] = true;
        p.Run(50);
        Check("pick up: held", p.out.hold[0]);
        p.in.at[0][0] += 60.0f;
        p.Run(20);
        p.in.grip[0] = false;
        p.Run(50);
        Check("pick up: dropped", p.out.scabbardDropped);
        p.in.drawn = -1;  // a death
        p.Run(50);
        p.in.drawn = 1;
        p.Run(50);
        Check("pick up: still dropped", p.out.scabbardDropped);
        p.in.canPickScabbard = true;
        p.in.grip[0] = true;
        p.Run(250);
        float own[16], on[16];
        HoldHand(turned ? 3.1415927f : 0.0f, own);
        Compose(own, p.out.scabbard, on);
        Check("pick up: in the game's grip, at the player's hand",
              p.out.hold[0] && Apart(on + 12, p.in.at[0]) < 0.05f &&
                  Turned(on, p.in.leftHand) < 0.01f);
    }
}

void TestPutAwayHold() {
    PutAwayHold hold;
    Check("hold: not when the game drew it", !hold.Update(false, true));
    Check("hold: while it is out", hold.Update(true, false));
    bool kept = true;
    for (int i = 0; i < 72 * 120; ++i) {
        kept = kept && hold.Update(false, true);
    }
    Check("hold: for as long as it is sheathed by hand", kept);
    Check("hold: out again", hold.Update(true, false) && hold.Update(false, true));
    Check("hold: not once the game has put it away", !hold.Update(false, false));
    Check("hold: and not when the game draws it after that", !hold.Update(false, true));
}

// The scabbard and the sword come back with it, and nothing else changes.
// The lethal tanto's put-back (Input::restore; live 2026-12-10 16:51:49: the game put its sword
// away in its assassination, the left trigger read as the bow, and the sword went to Stored).
void TestAssassinRestore() {
    {
        Player p;
        DrawIt(&p);
        p.in.busy = true;  // the old reading of the assassination's left trigger
        p.gameWorks = false;
        p.in.drawn = 0;    // the game put it away in its move
        p.Once();
        Check("restore: set up: the bow reading gives the sword up", p.out.state == State::Stored);
        p.in.busy = false;
        p.in.grip[1] = false;  // the hand relaxed in the move
        p.in.restore = true;
        p.Run(300);
        Check("restore: the game is asked to draw it", p.out.state == State::Drawing && p.drawPresses > 0);
        p.Run(3000);
        Check("restore: asked again and again, never given up", p.out.state == State::Drawing);
        p.gameWorks = true;
        p.Run(500);
        Check("restore: drawn: held at once", p.out.state == State::Held && p.in.drawn == 1);
        p.in.restore = false;
        p.in.grip[1] = true;  // the sticky hold (CameraProbe.cpp): held as by the grip
        p.Run(500);
        Check("restore: it stays in the hand after", p.out.state == State::Held);
    }
    {
        Player p;
        DrawIt(&p);
        p.gameWorks = false;
        p.in.drawn = 0;
        p.in.restore = true;
        p.Run(4000);
        Check("restore: held while the game has it away: kept, never Stored",
              p.out.state == State::Held);
        p.gameWorks = true;
        p.Run(1000);
        Check("restore: and drawn again in the game", p.out.state == State::Held && p.in.drawn == 1);
    }
    {
        Player p;
        p.in.drawn = 1;  // drawn in the game, shown in the scabbard (Sheathed)
        p.Run(100);
        p.in.restore = true;
        p.Run(100);
        Check("restore: drawn in the game: held at once", p.out.state == State::Held);
    }
}

void TestGiveBack() {
    for (const bool withSword : {false, true}) {
        Player p;
        if (!withSword) {
            DrawIt(&p);
        }
        p.in.grip[0] = true;
        p.Run(50);
        p.Move(0, 60.0f, 400);
        p.in.grip[0] = false;
        p.Run(50);
        Check("give back: the scabbard is on the ground", p.out.scabbardDropped);
        p.in.drawn = -1;  // a death, and then the game has it put away
        p.Run(50);
        p.in.drawn = 0;
        p.in.giveBack = true;
        p.Once();
        p.in.giveBack = false;
        p.Run(500);
        Check("give back: both are there again",
              !p.out.scabbardDropped && p.out.state == State::Stored && p.out.place == 1.0f);
    }
}

void TestOneHand() {
    Player p;
    p.in.valid[0] = false;  // the other controller is not needed
    p.in.grip[1] = true;
    p.Move(1, -8.0f, 300);
    Check("one hand: 8 cm is not a draw", p.out.hold[1] && p.drawPresses == 0);
    p.Move(1, -4.0f, 150);
    Check("one hand: 12 cm starts it", p.drawPresses == 1 && p.out.state == State::Sliding);
    p.Move(1, -38.0f, 700);
    Check("one hand: not out at 50 cm", p.out.state == State::Sliding);
    p.Move(1, -2.0f, 100);
    Check("one hand: out at 60%", p.out.state == State::Held);
    Check("one hand: never jumps", p.biggestStep < 5.0f);
}

void TestThumb() {
    Player p;
    p.in.thumb = true;
    p.Run(100);
    Check("thumb: nothing without the scabbard", p.drawPresses == 0);
    p.in.thumb = false;
    p.in.grip[0] = true;
    p.Run(100);
    p.in.thumb = true;  // held: the push lasts as long as the click (2026-12-06)
    p.Run(600);
    // Bout 208: the push only raises the hilt (the koiguchi); the game is not asked to draw.
    Check("thumb: raises the hilt", p.drawPresses == 0 && Near(p.out.travel, kThumb, 0.05f));
    Check("thumb: stays up, put away", p.out.state == State::Stored && p.out.thumbUp > 0.98f);
    p.in.grip[1] = true;
    p.in.at[1][2] -= kThumb;  // where the raised handle is
    p.Once();
    p.Move(1, -(42.0f - kThumb), 700);
    Check("thumb: not out at 42 cm", p.out.state == State::Sliding);
    p.in.grip[0] = false;  // letting go of the scabbard does not lose the thumb push
    p.Run(300);
    p.Move(1, -2.0f, 50);
    Check("thumb: out at 50%", p.out.state == State::Held && p.drawPresses == 1);

    Player q;
    q.in.grip[0] = true;
    q.Run(100);
    q.in.thumb = true;
    q.Run(300);
    q.in.grip[0] = false;
    float step = 0.0f, last = q.out.travel;
    for (int t = 0; t < 300; t += 14) {  // it slides back in, which takes about 0.2 s
        q.Once();
        step = std::fmax(step, std::fabs(q.out.travel - last));
        last = q.out.travel;
    }
    Check("thumb: letting go puts it back", q.out.state == State::Stored && q.out.travel < 0.5f);
    Check("thumb: it slides back smoothly", step > 0.0f && step < 0.2f * kThumb);
    q.Run(4000);
    Check("thumb: and it stays, never drawn", q.out.state == State::Stored && q.drawPresses == 0);
}

// With anchors, a hilt that the thumb has raised can be pushed down again.
void Along(Player* p, float out, int ms) {  // the right hand, out of the scabbard or in
    const int steps = ms / 14 > 0 ? ms / 14 : 1;
    for (int i = 0; i < steps; ++i) {
        for (int k = 0; k < 3; ++k) {
            p->in.at[1][k] -= p->out.scabbard[8 + k] * out / steps;
        }
        p->Once();
    }
}

void Raise(Player* p, bool anchors) {
    p->in.anchors = anchors;
    p->in.grip[0] = true;
    p->Run(600);
    p->in.thumb = true;  // held, as the right hand takes it; let go after that, it stays
    p->Run(600);
    Check("push down: raised, not drawn", p->out.state == State::Stored &&
                                              Near(p->out.travel, kThumb, 0.1f) &&
                                              p->drawPresses == 0);
    ToModel(kGrab[1], p->out.sword, p->in.at[1]);  // where the raised handle really is
    p->in.grip[1] = true;
    p->Run(200);
    p->in.thumb = false;
    p->Run(50);
    Check("push down: the right hand has the handle",
          p->out.hold[1] && Near(p->out.pull, kThumb, 0.1f) &&
              Near(p->out.travel, kThumb, 0.1f));
}

void TestPushDown() {
    {
        Player p;  // a small push does nothing, and then it goes down with the hand
        Raise(&p, true);
        Check("push down: his thumb holds it up", p.out.thumbUp > 0.98f);
        Along(&p, -1.5f, 100);
        p.Run(200);
        Check("push down: not for a small push",
              Near(p.out.travel, kThumb, 0.1f) && p.out.thumbUp > 0.98f);
        float step = 0.0f, last = p.out.travel, up = p.out.thumbUp;
        bool together = true;
        for (int i = 0; i < 30; ++i) {
            Along(&p, -0.4f, 14);
            step = std::fmax(step, std::fabs(p.out.travel - last));
            together = together && p.out.thumbUp <= up + 0.001f &&
                       Near(p.out.thumbUp, std::fmin(1.0f, p.out.travel / kThumb), 0.02f);
            last = p.out.travel;
            up = p.out.thumbUp;
        }
        p.Run(300);
        Check("push down: smoothly", step < 1.0f);
        Check("push down: his thumb goes with the guard", together);
        Check("push down: all the way in, and his thumb has let go",
              p.out.travel < 0.1f && p.out.thumbUp == 0.0f &&
                  p.out.state == State::Stored && p.out.hold[1] && p.drawPresses == 0);
        // It needs the usual pull again, and not the shorter one after the thumb.
        // The hand is 13.5 - kThumb cm further in than where it is with the sword all the way in.
        Along(&p, 13.5f - kThumb + kFreeThumb + 4.0f, 700);
        Check("push down: the shorter pull is over", p.out.state == State::Sliding);
        Along(&p, 6.0f, 200);
        Check("push down: and the usual one frees it", p.out.state == State::Held);
    }
    {
        Player p;  // half way down and out again, and then letting go of the handle
        Raise(&p, true);
        p.in.thumb = true;  // L3 held again: it stays up without the hand (a push from there)
        Along(&p, -4.5f, 200);
        p.Run(200);
        const float half = p.out.travel;
        Check("push down: half way", half > 0.2f * kThumb && half < 0.6f * kThumb);
        Along(&p, 4.5f, 200);
        p.Run(200);
        Check("push down: back up with the hand", Near(p.out.travel, kThumb, 0.2f));
        // The thumb came up too, and not only the hand: it stays when that lets go.
        p.in.grip[1] = false;
        p.Run(400);
        Check("push down: and his thumb holds it up there",
              Near(p.out.travel, kThumb, 0.2f) && p.out.thumbUp > 0.97f);
        ToModel(kGrab[1], p.out.sword, p.in.at[1]);
        p.in.grip[1] = true;
        p.Run(200);
        Check("push down: taken again", p.out.hold[1]);
        Along(&p, -4.5f, 200);
        p.Run(200);
        p.in.grip[1] = false;
        p.Run(400);
        Check("push down: it stays where it was pushed to",
              p.out.state == State::Stored && Near(p.out.travel, half, 0.4f));
        p.in.thumb = false;
        p.Once();
        p.in.thumb = true;  // another click takes it up again, without a jump
        float step = 0.0f, last = p.out.travel;
        for (int i = 0; i < 40; ++i) {
            p.Once();
            step = std::fmax(step, std::fabs(p.out.travel - last));
            last = p.out.travel;
        }
        Check("push down: another click", Near(p.out.travel, kThumb, 0.1f) && step < 2.0f);
    }
    {
        Player p;  // another click while the right hand has pushed it down
        Raise(&p, true);
        Along(&p, -4.5f, 300);
        p.Run(300);
        const float low = p.out.travel;
        Check("push down: low, and still held",
              low > 0.25f * kThumb && low < 0.75f * kThumb && p.out.hold[1]);
        p.in.thumb = true;
        float step = 0.0f, last = p.out.travel;
        for (int i = 0; i < 40; ++i) {
            p.Once();
            step = std::fmax(step, std::fabs(p.out.travel - last));
            last = p.out.travel;
        }
        Check("push down: a click raises it in the hand, without a jump",
              Near(p.out.travel, kThumb, 0.1f) && step < 2.0f);
    }
    {
        Player p;  // pushed all the way in and let go, it is just put away
        Raise(&p, true);
        Along(&p, -14.0f, 400);
        p.Run(200);
        p.in.grip[1] = false;
        p.Run(400);
        // Bout 208: never drawn, so the game's sword stays put away (it used to be left drawn,
        // shown sheathed, the game's put-away timer held off).
        Check("push down: put away",
              p.out.state == State::Stored && p.out.thumbUp == 0.0f && p.drawPresses == 0);
        p.in.thumb = true;
        p.Run(400);
        Check("push down: and it can be raised again",
              p.out.state == State::Stored && Near(p.out.travel, kThumb, 0.1f));
    }
    {
        Player p;  // a draw is as it was, and the thumb lets go when the blade is out
        Raise(&p, true);
        Along(&p, 14.0f, 300);
        p.Run(100);
        Check("push down: the thumb has let go by kThumb + 14 cm",
              Near(p.out.travel, kThumb + 14.0f, 0.3f) && p.out.thumbUp == 0.0f);
        Along(&p, 19.0f, 400);
        Check("push down: not out short of the thumb's pull", p.out.state == State::Sliding);
        Along(&p, kFreeThumb - kThumb - 33.0f + 1.0f, 100);
        Check("push down: out after the shorter pull", p.out.state == State::Held);
    }
    Player off;  // without anchors, it cannot be pushed down, as before
    Raise(&off, false);
    Along(&off, -14.0f, 400);
    off.Run(300);
    Check("push down: off", off.out.state == State::Stored &&
                                Near(off.out.travel, kThumb, 0.1f));
}

// A click with the sword out, or on its way in, must not keep it from going in.
void TestClickOut() {
    for (const bool anchors : {false, true}) {
        for (const int when : {0, 1, 2}) {  // never, with the sword out, and on its way in
            Player p;
            p.in.anchors = anchors;
            DrawIt(&p);
            p.in.at[0][0] = kGrab[0][0];
            p.in.grip[0] = true;
            p.Run(800);
            Check("click out: the scabbard is held, and the sword is out",
                  p.out.hold[0] && p.out.state == State::Held);
            const auto click = [&p] {
                p.in.thumb = true;
                p.Run(100);
                p.in.thumb = false;
                p.Run(100);
            };
            if (when == 1) {
                click();
                Check("click out: it holds nothing up", p.out.thumbUp == 0.0f);
            }
            Blade(&p, 130.0f, 0.0f, 50.0f);
            p.Run(300);
            Blade(&p, 70.0f, 0.0f, 0.0f);
            p.Run(30);
            Check("click out: on its way in", p.out.inserting);
            if (when == 2) {
                click();
            }
            for (float out = 70.0f; out > 0.5f; out -= 1.0f) {
                Blade(&p, out, 0.0f, 0.0f);
                p.Once();
            }
            p.Run(700);
            Check("click out: it goes all the way in, with the handle still held",
                  p.out.inserting && p.out.travel < 1.5f && p.out.thumbUp == 0.0f);
            p.in.grip[1] = false;
            p.Run(800);
            Check("click out: put away", p.out.state == State::Sheathed && p.out.travel < 0.1f);
            // And a click still raises it once it is in, while it is held.
            p.in.bladeValid = false;
            p.in.thumb = true;
            p.Run(500);
            Check("click out: a click in the scabbard still raises it",
                  p.out.state == State::Sheathed && Near(p.out.travel, kThumb, 0.1f));
        }
    }
}

// Bout 208: each L3 (Mushin's kick too, refused or not) raised the hilt AND had the game draw
// it. The hilt then waited 8 cm up for seconds with the game's put-away timer held off, and a
// right hand that came for the chest took it, pushed it back in and let go: "auto sheathes",
// four of them, with the game's sword left drawn. The koiguchi now asks the game for nothing:
// only the right hand's own pull past it draws.
void TestKoiguchi() {
    {
        Player p;
        p.in.anchors = true;
        p.in.grip[0] = true;
        p.Run(600);
        p.in.thumb = true;  // held throughout
        PutAwayHold timer;
        bool timerHeld = false;
        for (int t = 0; t < 4000; t += 14) {
            p.Once();
            timerHeld = timerHeld || timer.Update(p.out.state == State::Held ||
                                                      p.out.state == State::Sliding ||
                                                      p.out.state == State::Dropped,
                                                  p.out.state == State::Sheathed);
        }
        Check("koiguchi: L3 asks the game for nothing",
              p.drawPresses == 0 && p.out.state == State::Stored);
        Check("koiguchi: the hilt stays up under his thumb",
              Near(p.out.travel, kThumb, 0.1f) && p.out.thumbUp > 0.98f);
        Check("koiguchi: the game's put-away timer is left alone", !timerHeld);
        // The right hand takes the raised hilt, pushes it back in and lets go.
        ToModel(kGrab[1], p.out.sword, p.in.at[1]);
        p.in.grip[1] = true;
        p.Run(100);
        Along(&p, -12.0f, 350);
        p.in.grip[1] = false;
        p.Run(600);
        Check("koiguchi: pushed in and let go, it is put away and was never drawn",
              p.out.state == State::Stored && p.out.travel < 0.1f && p.drawPresses == 0);
    }
    {
        Player p;  // a pull past the koiguchi draws, from where the blade is
        p.in.anchors = true;
        p.in.grip[0] = true;
        p.Run(600);
        p.in.thumb = true;
        p.Run(500);
        ToModel(kGrab[1], p.out.sword, p.in.at[1]);
        p.in.grip[1] = true;
        p.Run(100);
        p.in.thumb = false;  // the right hand holds it up now
        p.Run(50);
        Along(&p, 2.0f, 100);
        p.Run(100);
        Check("koiguchi: 2 cm past it is not a draw",
              p.drawPresses == 0 && p.out.state == State::Stored &&
                  p.out.travel > kThumb - 0.1f && p.out.travel < kThumb + 2.0f);
        float step = 0.0f, last = p.out.travel;
        for (int i = 0; i < 10; ++i) {
            Along(&p, 0.3f, 14);
            step = std::fmax(step, std::fabs(p.out.travel - last));
            last = p.out.travel;
        }
        Check("koiguchi: 5 cm past it starts the draw",
              p.drawPresses == 1 && p.out.state == State::Sliding);
        Check("koiguchi: and the blade does not jump", step < 1.0f);
        Along(&p, kFreeThumb - kThumb - 5.0f + 2.0f, 500);
        p.Run(100);
        Check("koiguchi: out after the thumb's shorter pull", p.out.state == State::Held);
    }
    {
        Player p;  // shown sheathed, the game has it drawn: L3 raises it, nothing else
        p.in.drawn = 1;
        p.Run(100);
        p.in.grip[0] = true;
        p.Run(600);
        p.in.thumb = true;
        p.Run(4000);
        Check("koiguchi: shown sheathed, it stays so with the hilt up",
              p.out.state == State::Sheathed && Near(p.out.travel, kThumb, 0.1f) &&
                  p.drawPresses == 0);
        p.in.grip[0] = false;
        p.Run(500);
        Check("koiguchi: let go of the scabbard, the hilt goes back down",
              p.out.state == State::Sheathed && p.out.travel < 0.5f);
    }
}

// 2026-12-06 ("katana still not kicking up"): L3 with the left grip on the scabbard pushes the
// hilt up a few cm (kThumb), eased, for as long as the stick is clicked, and it goes back down
// when let go, unless the right hand holds it or a standoff runs. The game is never asked to draw
// (bout 208). CameraProbe shows the raised sword (its thing on 637 while stored).
void TestThumbHeld() {
    Check("thumb held: a few cm", kThumb >= 3.0f && kThumb <= 5.0f);
    for (const bool shownSheathed : {false, true}) {
        Player p;
        p.in.drawn = shownSheathed ? 1 : 0;
        p.Run(100);
        p.in.grip[0] = true;
        p.Run(300);
        const State home = shownSheathed ? State::Sheathed : State::Stored;
        p.in.thumb = true;
        p.Once();
        Check("thumb held: the push is reported once, with its lift",
              p.out.pushed && Near(p.out.lift, kThumb, 0.01f));
        float step = 0.0f, last = p.out.travel;
        bool rising = true;
        for (int i = 0; i < 40; ++i) {
            p.Once();
            step = std::fmax(step, std::fabs(p.out.travel - last));
            rising = rising && p.out.travel >= last - 1.0e-4f && !p.out.pushed;
            last = p.out.travel;
        }
        Check("thumb held: eased up, never a jump", rising && step < 0.25f * kThumb);
        Check("thumb held: up while the click is held",
              Near(p.out.travel, kThumb, 0.05f) && p.out.state == home && p.drawPresses == 0);
        p.Run(3000);
        Check("thumb held: still up after 3 s, never drawn",
              Near(p.out.travel, kThumb, 0.05f) && p.out.state == home && p.drawPresses == 0);
        p.in.thumb = false;
        step = 0.0f;
        last = p.out.travel;
        bool falling = true;
        for (int i = 0; i < 60; ++i) {
            p.Once();
            step = std::fmax(step, std::fabs(p.out.travel - last));
            falling = falling && p.out.travel <= last + 1.0e-4f;
            last = p.out.travel;
        }
        Check("thumb held: let go, it eases back down",
              falling && step < 0.25f * kThumb && p.out.travel < 0.05f && p.out.lift == 0.0f);
        Check("thumb held: and it is still put away, never drawn",
              p.out.state == home && p.drawPresses == 0 && p.out.thumbUp == 0.0f);
    }
    {
        Player p;  // a kick sent for one image (Mushin's stick push) still shows
        p.in.grip[0] = true;
        p.Run(300);
        p.in.thumb = true;
        p.Once();
        p.in.thumb = false;
        float top = 0.0f;
        for (int t = 0; t < static_cast<int>(kThumbShowMs) - 30; t += 14) {
            p.Once();
            top = std::fmax(top, p.out.travel);
        }
        Check("thumb held: a one-image kick shows for a moment",
              top > 0.75f * kThumb && p.out.lift > 0.0f);
        p.Run(800);
        Check("thumb held: and then goes back down", p.out.travel < 0.05f && p.drawPresses == 0);
    }
    {
        Player p;  // the right hand on the raised hilt keeps it up, until it lets go
        p.in.anchors = true;
        p.in.grip[0] = true;
        p.Run(300);
        p.in.thumb = true;
        p.Run(500);
        ToModel(kGrab[1], p.out.sword, p.in.at[1]);
        p.in.grip[1] = true;
        p.Run(100);
        p.in.thumb = false;
        p.Run(500);
        Check("thumb held: the right hand holds it up",
              Near(p.out.travel, kThumb, 0.1f) && p.out.hold[1] && p.drawPresses == 0);
        p.in.grip[1] = false;
        p.Run(800);
        Check("thumb held: let go of both, it goes back down, never drawn",
              p.out.travel < 0.05f && p.out.state == State::Stored && p.drawPresses == 0);
    }
    {
        Player p;  // a standoff's kick holds it up after the click, for the draw-cut
        p.in.grip[0] = true;
        p.Run(300);
        p.in.standoff = true;
        p.in.thumb = true;
        p.Run(100);
        p.in.thumb = false;
        p.Run(1500);
        Check("thumb held: a standoff keeps it up",
              Near(p.out.travel, kThumb, 0.05f) && p.out.state == State::Stored);
        p.in.standoff = false;
        p.Run(800);
        Check("thumb held: the standoff over, it goes back down", p.out.travel < 0.05f);
    }
    {
        Player p;  // without the scabbard held, L3 is not the thumb's (Mushin's rule)
        p.in.thumb = true;
        p.Run(600);
        Check("thumb held: nothing without the left grip on the scabbard",
              p.out.travel < 0.01f && !p.out.pushed && p.drawPresses == 0);
    }
}

// Bout 208: with the hilt left sliding (the thumb up), the grab choice did not count the katana
// at all, and four presses on the hilt in a fight took the sticky bomb on his chest.
void TestHiltFree() {
    SwordDraw::Output o;
    const struct {
        State state;
        bool inserting, held, dropped, free;
    } rows[] = {
        {State::Stored, false, false, false, true},    {State::Sheathed, false, false, false, true},
        {State::Drawing, false, false, false, true},   {State::Sliding, false, false, false, true},
        {State::Sliding, true, true, false, false},    {State::Sliding, false, true, false, false},
        {State::Held, false, true, false, false},      {State::Held, false, false, false, false},
        {State::Dropped, false, false, false, false},  {State::Unknown, false, false, false, false},
        {State::Stored, false, false, true, false},    {State::Stored, false, true, false, false},
    };
    bool all = true;
    for (const auto& row : rows) {
        o.state = row.state;
        o.inserting = row.inserting;
        o.hold[1] = row.held;
        o.scabbardDropped = row.dropped;
        all = all && HiltFree(o) == row.free;
    }
    Check("hilt free: in the scabbard and not in the right hand", all);
    // Bout 208, 01:54:55: the hand at the raised hilt 15 cm off, the sticky bomb 12 (its reach),
    // the palm side-on.
    tsv::tanto::Reach r;
    r.katana = 15.0f;
    r.katanaLimit = kReach[1];
    r.gadget = 12.0f;
    r.gadgetReach = 12.0f;
    r.palmKnown = true;
    r.palm[0] = 1.0f;
    o = SwordDraw::Output{};
    o.state = State::Sliding;
    r.katanaFree = HiltFree(o);
    Check("hilt free: a sliding hilt beats the bomb a little further off",
          tsv::tanto::Choose(r) == tsv::tanto::Pick::Katana);
    r.katanaFree = false;  // the old rule
    Check("hilt free: (the old rule gave it to the bomb)",
          tsv::tanto::Choose(r) == tsv::tanto::Pick::Gadget);
}

// Bout 208: one left press took the bow (the controllers' thread) and, 17 ms later, the
// scabbard too; letting go of the bow 2 s later dropped the scabbard 45 cm from the hip, with
// the sword in it.
void TestGripClaim() {
    GripClaim c;
    Check("claim: a free press is the sword's", c.Update(true, false, false));
    Check("claim: something else coming near later does not take it",
          c.Update(true, true, false));
    Check("claim: the bow does, at any time", !c.Update(true, false, true));
    c.Update(false, false, false);
    Check("claim: a press that starts on something else is its", !c.Update(true, true, false));
    Check("claim: until it is let go", !c.Update(true, false, false));
    c.Update(false, false, false);
    Check("claim: the next press is the sword's again", c.Update(true, false, false));
    // The draw, as bout 208: the scabbard taken, the bow's claim one image later.
    Player p;
    GripClaim left;
    p.in.grip[0] = left.Update(true, false, false);
    p.Once();
    Check("claim: the scabbard taken first", p.out.hold[0]);
    for (int t = 0; t < 2000; t += 14) {
        p.in.grip[0] = left.Update(true, false, true);  // the bow holds the left grip
        p.in.at[0][2] += t < 600 ? 1.0f : 0.0f;  // and the hand goes 45 cm off
        p.Once();
    }
    Check("claim: the bow's grip leaves the scabbard on the hip",
          !p.out.hold[0] && !p.out.scabbardDropped && p.out.back < 1.0f);
    p.in.grip[0] = left.Update(false, false, false);  // the bow put away
    p.Run(500);
    Check("claim: nothing falls when the bow is let go", !p.out.scabbardDropped);
}

void TestLetGo() {
    Player p;
    p.in.grip[0] = p.in.grip[1] = true;
    p.Run(50);
    p.Move(1, -40.0f, 500);
    p.in.grip[1] = false;
    p.Run(50);
    const float sliding = p.out.travel;
    Check("let go: slides back in", p.out.state == State::Sliding && sliding > 1.0f && sliding < 40.0f);
    // Taking hold again keeps going from there: the hand has to be near the handle.
    p.Rest();
    p.in.at[1][2] -= sliding;
    p.in.grip[1] = true;
    p.Once();
    Check("let go: caught again without a jump",
          p.out.hold[1] && Near(p.out.travel, sliding));
    p.in.grip[1] = false;
    p.Run(1000);
    Check("let go: put away", p.out.state == State::Sheathed && p.out.place == 1.0f);
    // A menu, or a moment when the game's sword cannot be read, does not take it out.
    p.in.dt = 3.0f;
    p.Once();
    Check("let go: stays put away after a menu",
          p.out.state == State::Sheathed && p.out.place == 1.0f);
    p.in.dt = 1.0f / 72.0f;
    p.in.drawn = -1;
    p.Run(200);
    Check("let go: unknown for now", p.out.state == State::Unknown && p.out.place == 0.0f);
    p.in.drawn = 1;
    p.Run(50);
    Check("let go: and put away again",
          p.out.state == State::Sheathed && p.out.place == 1.0f);
    p.in.drawn = 0;
    p.Run(50);
    Check("let go: the game can put it away too",
          p.out.state == State::Stored && p.out.place == 1.0f);

    // A grip that was pressed elsewhere does not take hold when it gets there.
    Player q;
    q.in.at[1][2] = -60.0f;
    q.Run(50);
    q.in.grip[1] = true;
    q.Run(50);
    q.Rest();
    q.Run(50);
    Check("reach: must be pressed there", !q.out.hold[1] && q.out.inReach[1]);
}

void TestGame() {
    // The game refuses to draw: no endless presses, and the hand has to take hold again.
    Player p;
    p.gameWorks = false;
    p.in.grip[1] = true;
    p.Run(50);
    p.Move(1, -15.0f, 200);
    p.Run(3000);
    Check("refused: one press", p.drawPresses == 1 && p.out.state == State::Stored);
    Check("refused: lets go", !p.out.hold[1] && p.out.travel == 0.0f && p.out.weight == 0.0f);

    Player q;
    q.in.drawn = 1;
    q.Run(50);
    Check("game drew it", q.out.state == State::Sheathed && q.out.place == 1.0f);
}

void TestLost() {
    // A hand lost for a moment keeps its place. For longer, it lets go.
    Player p;
    p.in.grip[1] = true;
    p.Run(50);
    p.Move(1, -40.0f, 500);
    p.Run(200);
    p.in.valid[1] = false;
    p.Run(150);
    Check("lost briefly: kept", p.out.hold[1] && Near(p.out.travel, 40.0f, 0.1f));
    p.Run(400);
    Check("lost: lets go", !p.out.hold[1]);

    // Not known, or the pose stopped: nothing is changed, and no button stays pressed.
    for (const bool unknown : {true, false}) {
        Player q;
        q.in.grip[0] = q.in.grip[1] = true;
        q.Run(50);
        q.Move(1, -40.0f, 500);
        q.in.drawn = unknown ? -1 : 1;
        q.in.dt = unknown ? 1.0f / 72.0f : 2.0f;
        q.Once();
        Check("reset: nothing is changed",
              q.out.place == (unknown ? 0.0f : 1.0f) && q.out.travel == 0.0f &&
                  q.out.back == 0.0f &&
                  q.out.weight == 0.0f && !q.out.pressDraw &&
                  !q.out.hold[0] && !q.out.hold[1]);
        q.in.drawn = 1;
        q.in.dt = 1.0f / 72.0f;
        q.Run(50);
        Check("reset: then in the scabbard",
              q.out.state == State::Sheathed && !q.out.hold[1]);
    }
}

// Walking and turning move the hips and both hands together: not a pull.
void TestMoving() {
    Player p;
    p.in.grip[0] = p.in.grip[1] = true;
    float most = 0.0f;
    // Shorter than kEscapeMs: both hands held on it that long draw it (never stuck).
    for (int i = 0; i < 60; ++i) {
        float joint[16], hand[3];
        Joint(0.1f * i, 0.4f * std::sin(0.33f * i), 16.0f * i, -10.0f * i, 90.0f, joint);
        for (int side = 0; side < 2; ++side) {
            ToModel(kGrab[side], joint, hand);
            Check("moving: readable", ToLocal(hand, joint, p.in.at[side]));
        }
        p.Once();
        most = std::fmax(most, p.out.pull);
    }
    Check("moving: is not a pull", most < 0.1f && p.out.state == State::Stored && p.drawPresses == 0);
}

Pad AllPressed() {
    Pad pad;
    pad.a = pad.b = pad.x = pad.y = pad.leftShoulder = pad.rightShoulder = pad.leftThumb = true;
    pad.leftTrigger = pad.rightTrigger = 1.0f;
    return pad;
}

// Bout 167: with a blade in his hand the left trigger is only the wipe's pinch. No value of it
// reaches the game (a light squeeze opened the bow's aim), the mod's own LT is taken off too,
// and an LT press is never an LB.
void TestLeftTrigger() {
    using tsv::xr::BladeInHand;
    using tsv::xr::KeepLeftTrigger;
    using tsv::xr::PadSources;
    SwordState held;
    held.known = true;  // drawn: not stored
    SwordState moving = held;
    moving.moving = true;
    SwordState tanto;
    tanto.known = tanto.stored = tanto.tanto = true;
    SwordState stored;
    stored.known = stored.stored = true;
    SwordState unknown;
    Check("lt: the katana drawn is a blade in his hand", BladeInHand(held));
    Check("lt: the katana on its way out too", BladeInHand(moving));
    Check("lt: the tanto out too", BladeInHand(tanto));
    Check("lt: put away it is not", !BladeInHand(stored));
    Check("lt: not known it is not", !BladeInHand(unknown));
    const float squeezes[] = {0.05f, 0.12f, 0.2f, 0.29f, 0.31f, 0.5f, 1.0f};
    for (const SwordState& sword : {held, moving, tanto}) {
        for (float squeeze : squeezes) {
            SwordButtons buttons;
            Pad pad;
            pad.leftTrigger = squeeze;
            buttons.Update(sword, &pad);
            const bool kept = KeepLeftTrigger(sword, &pad);
            Check("lt: no squeeze reaches the game with a blade", kept && pad.leftTrigger == 0.0f);
            Check("lt: an LT press is no LB", !pad.leftShoulder);
            // The bow's hold of LT, put down after the sword: taken off as well.
            pad.leftTrigger = 1.0f;
            Check("lt: the mod's LT is taken off too",
                  KeepLeftTrigger(sword, &pad) && pad.leftTrigger == 0.0f);
        }
    }
    {
        SwordButtons buttons;
        Pad pad;
        pad.leftTrigger = 0.6f;
        pad.leftShoulder = true;  // the player's left grip as well
        buttons.Update(held, &pad);
        KeepLeftTrigger(held, &pad);
        Check("lt: drawn, neither LT nor the grip's LB", pad.leftTrigger == 0.0f && !pad.leftShoulder);
    }
    for (const SwordState& sword : {stored, unknown}) {
        Pad pad;
        pad.leftTrigger = 0.7f;
        Check("lt: without a blade it is left alone",
              !KeepLeftTrigger(sword, &pad) && pad.leftTrigger == 0.7f);
    }
    {
        Pad pad;
        Check("lt: nothing to keep when it is up", !KeepLeftTrigger(held, &pad));
    }
    {
        // The pinch (DualWield.h, bout 230): RT holds the tanto beside the katana, never the game's.
        using tsv::xr::KeepPinchTrigger;
        SwordState pinched = held;
        pinched.pinch = true;
        Pad pad;
        pad.rightTrigger = 0.8f;
        Check("rt: kept while the tanto is pinched", KeepPinchTrigger(pinched, &pad) && pad.rightTrigger == 0.0f);
        pad.rightTrigger = 0.8f;
        Check("rt: left alone otherwise", !KeepPinchTrigger(held, &pad) && pad.rightTrigger == 0.8f);
        SwordState lost = pinched;
        lost.known = false;
        Check("rt: left alone when not known", !KeepPinchTrigger(lost, &pad) && pad.rightTrigger == 0.8f);
    }
    {
        PadSources sources;
        Pad pad;
        pad.leftTrigger = 0.8f;
        sources.Note("player", pad);
        pad.leftTrigger = 0.0f;
        sources.Note("sword", pad);
        pad.leftTrigger = 1.0f;
        pad.leftShoulder = true;
        sources.Note("bow", pad);
        sources.Note("gadgets", pad);
        Check("sources: LT named by the step that put it down",
              sources.lt() != nullptr && std::string(sources.lt()) == "bow");
        Check("sources: LB too, the first step keeps it",
              sources.lb() != nullptr && std::string(sources.lb()) == "bow");
        pad.leftTrigger = 0.05f;
        pad.leftShoulder = false;
        sources.Note("last", pad);
        Check("sources: up is null", sources.lt() == nullptr && sources.lb() == nullptr);
    }
}

// 2026-12-14 (the owner, the training yard): "hitting the RG is sending kunai". An empty right
// grip reached the game as RB, its quick-fire throw, so every press threw a kunai once Jin had
// some. The player's RB never reaches the game, whatever the sword; the mod's own RB (the draw
// with RB, and the gadgets' throws pressed after the sword's buttons) still does.
void TestEmptyRightGrip() {
    SwordState unknown;
    SwordState stored;
    stored.known = stored.stored = true;
    SwordState held;
    held.known = true;
    SwordState moving = held;
    moving.moving = true;
    SwordState tanto = stored;
    tanto.tanto = true;
    bool none = true;
    for (const SwordState& sword : {unknown, stored, held, moving, tanto}) {
        SwordButtons buttons;
        for (int press = 0; press < 6; ++press) {
            Pad pad;
            pad.rightShoulder = (press % 2) == 0;  // pressed, let go, pressed again
            buttons.Update(sword, &pad, 1000 + 50 * static_cast<uint64_t>(press));
            none = none && !pad.rightShoulder;
        }
    }
    Check("rb: an empty right grip never reaches the game (no kunai)", none);
    SwordState draw = stored;
    draw.draw = true;
    draw.drawWith = tsv::xr::DrawButton::RB;
    SwordButtons buttons;
    Pad pad;
    buttons.Update(draw, &pad, 1000);
    Check("rb: the draw's own RB still does", pad.rightShoulder);
}

void TestButtons() {
    {
        SwordButtons buttons;
        Pad pad = AllPressed();
        SwordState off;
        off.stored = off.moving = off.scabbard = off.draw = true;  // but not known
        off.inReach[0] = off.inReach[1] = true;
        buttons.Update(off, &pad);
        Check("buttons: unknown changes nothing but RB",
              pad.x && pad.y && pad.leftShoulder && !pad.rightShoulder && pad.leftThumb &&
                  !pad.dpadRight);
    }
    {
        SwordButtons buttons;
        SwordState sword;
        sword.known = sword.stored = true;
        Pad pad = AllPressed();
        buttons.Update(sword, &pad);
        Check("buttons: stored cannot draw", !pad.x && !pad.y && !pad.leftShoulder);
        Check("buttons: stored leaves the rest but RB",
              pad.a && pad.b && !pad.rightShoulder && pad.leftThumb && pad.rightTrigger == 1.0f);
        sword.draw = true;
        pad = Pad();
        buttons.Update(sword, &pad);
        Check("buttons: the draw presses LB", pad.leftShoulder && !pad.x && !pad.y);
        sword = {};
        sword.known = true;
        pad = AllPressed();
        buttons.Update(sword, &pad);
        // LB is never the player's while the sword is known: the guard is the blade's pose.
        Check("buttons: in his hand, all as before but LB and RB",
              pad.x && pad.y && !pad.leftShoulder && !pad.rightShoulder && pad.leftThumb);
        sword.moving = sword.scabbard = true;
        pad = AllPressed();
        pad.rightStickX = -1.0f;
        pad.dpadLeft = true;
        buttons.Update(sword, &pad);
        Check("buttons: on its way",
              !pad.rightShoulder && !pad.leftThumb && !pad.x && !pad.y && !pad.leftShoulder);
        Check("buttons: the rest is the player's",
              pad.dpadLeft && !pad.dpadRight && pad.rightStickX == -1.0f);
    }
    for (int side = 0; side < 2; ++side) {
        SwordButtons buttons;
        SwordState sword;
        sword.known = true;
        sword.inReach[side] = true;
        const auto press = [&](bool down) {
            Pad pad;
            pad.leftShoulder = side == 0 && down;
            pad.rightShoulder = side == 1 && down;
            buttons.Update(sword, &pad);
            return side == 0 ? pad.leftShoulder : pad.rightShoulder;
        };
        Check("grip: taken at once", !press(true));
        sword.inReach[side] = false;
        Check("grip: stays taken away from there", !press(true));
        sword.known = false;
        Check("grip: stays taken if the pose stops", !press(true));
        sword.known = true;
        Check("grip: let go", !press(false));
        // The left grip (LB) never reaches the game with the sword in his hand: no guard by
        // grip (the owner, 2026-12-04). Nor the right one (RB, the game's quick-fire throw:
        // a kunai at every empty press, 2026-12-14).
        Check("grip: pressed elsewhere reaches the game as neither LB nor RB", !press(true));
        sword.inReach[side] = true;
        Check("grip: held there it reaches the game as neither", !press(true));
        sword.known = false;
        Check("grip: unknown changes nothing but RB", press(true) == (side == 0));
    }
}

}  // namespace

// A standoff (StandoffInput.h): a pull on the hilt is the player's draw-cut, which lets the
// game's Y go, and the game draws for its strike. No draw by hand may start then.
void TestStandoff() {
    {
        Player p;
        p.in.standoff = true;
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -40.0f, 100);  // a fast draw-cut, 40 cm in 0.1 s
        p.Run(100);
        Check("standoff: a pull starts no draw by hand",
              p.out.state == State::Stored && p.drawPresses == 0);
        Check("standoff: the blade stays in the scabbard", p.out.travel < 0.5f);
        Check("standoff: the pull is still measured, for the release", p.out.pull > 30.0f);
        p.in.drawn = 1;  // the game draws for its strike
        p.Run(50);
        Check("standoff: the game's draw puts it in his hand",
              p.out.state == State::Held && p.out.place == 0.0f);
        p.Run(500);
        Check("standoff: it stays in his hand while the grip is held", p.out.state == State::Held);
    }
    {
        Player p;
        DrawIt(&p);
        p.in.standoff = true;
        p.in.drawn = 0;  // the game puts it away for the face-off
        const int before = p.drawPresses;
        p.Run(1500);
        Check("standoff: a sword the game put away is not drawn again",
              p.out.state == State::Stored && p.drawPresses == before);
    }
    {
        Player p;  // no hand on the hilt: the game's own draw, shown as it always was
        p.in.standoff = true;
        p.in.drawn = 1;
        p.Run(50);
        Check("standoff: without the hand, the game's draw is its own", p.out.state == State::Sheathed);
    }
    {
        Player p;  // the standoff's start: the scabbard held, the thumb pushes the hilt up
        p.in.grip[0] = true;
        p.Run(100);
        p.in.standoff = true;  // the thumb rest's start (Standoff.cpp ThumbRest), shown as a push
        p.in.thumb = true;
        p.Run(300);
        Check("standoff: the thumb push starts no draw", p.out.state == State::Stored && p.drawPresses == 0);
        Check("standoff: the hilt is held up by the thumb", std::fabs(p.out.travel - kThumb) < 0.5f);
        p.in.thumb = false;
        p.in.grip[1] = true;  // the right hand takes the hilt for the wait
        p.Run(300);
        Check("standoff: still up with the right hand on it", std::fabs(p.out.travel - kThumb) < 0.5f &&
                                                               p.out.state == State::Stored);
        p.in.grip[0] = p.in.grip[1] = false;
        p.Run(800);
        Check("standoff: let go of the scabbard, it goes back in", p.out.travel < 0.5f);
    }
    {
        Player p;  // outside a standoff the thumb push is the same koiguchi (bout 208)
        p.in.grip[0] = true;
        p.Run(100);
        p.in.thumb = true;
        p.Run(300);
        Check("standoff: no standoff, the thumb push draws nothing either",
              p.drawPresses == 0 && p.out.state == State::Stored &&
                  std::fabs(p.out.travel - kThumb) < 0.5f);
    }
    {
        Player p;  // the standoff over, a pull draws by hand again
        p.in.standoff = true;
        p.in.grip[1] = true;
        p.Run(100);
        p.in.standoff = false;
        p.Move(1, -75.0f, 700);
        p.Run(300);
        Check("standoff: after it, the draw by hand works", p.out.state == State::Held);
    }
}

// Never stuck (the owner, 2026-12-04: "make sure we never gate ourselves out of being able to
// sheathe or unsheathe"). NativeDraw.h kEscapeMs and kWatchdogMs, SwordButtons.h kTwiceMs.
namespace stuck {

// Runs the player for up to `ms`, until `done`; returns whether the escape `kind` fired on the
// way, or (with `watchdog`) the watchdog.
template <typename Done>
bool RunUntil(Player* p, int ms, Escape kind, bool watchdog, Done done) {
    bool seen = false;
    for (int t = 0; t < ms && !done(); t += 14) {
        p->Once();
        seen = seen || (watchdog ? p->out.watchdog : p->out.escape == kind);
    }
    return seen;
}

// The hilt held where the hilt of a sheathed sword is, the blade pushed in beside the
// scabbard further than the mouth takes it (or, `outOfMouth`, turned 150 degrees and out of
// the mouth: the sword held by the scabbard).
void HiltHome(Player* p, bool outOfMouth = false) {
    if (outOfMouth) {
        Blade(p, 80.0f, 2.6f, 0.0f);
    } else {
        Blade(p, 20.0f, 1.0f, 0.0f);  // 57 degrees, and 20 cm out: in past the mouth's reach
    }
    for (int i = 0; i < 3; ++i) {
        p->in.at[1][i] = kGrab[1][i];
        p->in.at[0][i] = kGrab[0][i];  // and the left hand takes the scabbard (bout 170)
    }
    p->in.grip[0] = false;
    p->Once();
    p->in.grip[0] = true;
}

void TestSheatheEscape() {
    Player p;
    DrawIt(&p);
    p.Run(1500);
    HiltHome(&p);
    p.Run(900);
    Check("escape: not before a second at the scabbard", p.out.state == State::Held);
    const bool fired =
        RunUntil(&p, 400, Escape::Sheathe, false, [&] { return p.out.state != State::Held; });
    Check("escape: put away whatever the gates after a second",
          p.out.state == State::Sheathed && fired);
    p.Run(2000);
    Check("escape: and it stays put away, the grip still down", p.out.state == State::Sheathed);
    // The hilt held there with the blade out of the mouth is the sword held by the scabbard
    // (the owner, 2026-12-06: "if you hold the katana by the holster with the scabbard empty,
    // it will instantly sheath"): it stays in his hand.
    Player h;
    DrawIt(&h);
    h.Run(1500);
    HiltHome(&h, true);
    const bool held =
        RunUntil(&h, 3000, Escape::Sheathe, false, [&] { return h.out.state != State::Held; });
    Check("escape: never for a sword held by the scabbard",
          !held && h.out.state == State::Held && h.out.hold[0]);
    Player q;
    DrawIt(&q);
    q.in.gameMove = true;
    HiltHome(&q);
    q.Run(2000);
    Check("escape: never in the game's move", q.out.state == State::Held);
    // Bout 208 (and 174, 183): mid-fight, the scabbard in the left hand and the sword held low
    // beside its mouth for a second put it away, enemies 2.5 m off. Never in a fight; once the
    // fight is over, the second counts again.
    Player f;
    DrawIt(&f);
    f.Run(1500);
    f.in.fight = true;
    HiltHome(&f);
    const bool fought =
        RunUntil(&f, 4000, Escape::Sheathe, false, [&] { return f.out.state != State::Held; });
    Check("escape: never in a fight", !fought && f.out.state == State::Held && f.out.hold[0]);
    f.in.fight = false;
    f.Run(900);
    Check("escape: after the fight, not before a second", f.out.state == State::Held);
    const bool after =
        RunUntil(&f, 400, Escape::Sheathe, false, [&] { return f.out.state != State::Held; });
    Check("escape: after the fight, put away again", after && f.out.state == State::Sheathed);
    // A fight does not keep the blade out of the mouth: the player's own put-away still works.
    Player g;
    DrawIt(&g);
    g.in.fight = true;
    g.in.at[0][0] = kGrab[0][0];  // as TestClickOut: the scabbard held, the blade brought back
    g.in.grip[0] = true;
    g.Run(800);
    Blade(&g, 130.0f, 0.0f, 50.0f);
    g.Run(300);
    Blade(&g, 70.0f, 0.0f, 0.0f);
    g.Run(30);
    Check("escape: in a fight the mouth still takes it", g.out.inserting);
}

void TestDrawEscape() {
    for (int drawn = 0; drawn < 2; ++drawn) {
        const State rest = drawn ? State::Sheathed : State::Stored;
        Player p;
        p.in.drawn = drawn;
        p.Run(100);
        Check("draw escape: at rest", p.out.state == rest);
        p.in.grip[0] = p.in.grip[1] = true;  // both hands on it, no pull
        p.Run(900);
        Check("draw escape: not before a second", p.out.state == rest);
        const bool fired = RunUntil(&p, 300, Escape::Draw, false,
                                    [&] { return p.out.escape == Escape::Draw; });
        Check("draw escape: drawn without a pull", fired);
        p.Run(600);
        Check("draw escape: in his hand", p.out.state == State::Held);
        p.Run(3000);  // the hand still at the hilt's place: not put back
        Check("draw escape: holding still does not put it back", p.out.state == State::Held);
    }
    // A standoff: the game draws for its strike, so no escape here (the pad's double press is).
    Player s;
    s.in.standoff = true;
    s.in.grip[0] = s.in.grip[1] = true;
    s.Run(3000);
    Check("draw escape: not in a standoff", s.out.state == State::Stored && s.drawPresses == 0);
}

void TestWatchdog() {
    {
        Player p;  // half drawn and held still: in his hand
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -30.0f, 400);
        Check("watchdog: half drawn", p.out.state == State::Sliding);
        p.Run(2700);
        Check("watchdog: not before 3 s", p.out.state == State::Sliding);
        const bool fired = RunUntil(&p, 1000, Escape::None, true,
                                    [&] { return p.out.state != State::Sliding; });
        Check("watchdog: half drawn, still: in his hand",
              fired && p.out.state == State::Held && p.out.stalled == State::Sliding);
    }
    {
        Player p;  // on its way in and held still: put away
        DrawIt(&p);
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(200);
        Blade(&p, 80.0f, 0.0f, 0.0f);
        p.Run(100);
        Check("watchdog: going in", p.out.state == State::Sliding && p.out.inserting);
        const bool fired = RunUntil(&p, 6000, Escape::None, true,
                                    [&] { return p.out.state != State::Sliding; });
        Check("watchdog: going in, still: put away", fired && p.out.state == State::Sheathed);
    }
    {
        Player p;  // the game never draws, with the most presses: never left in Drawing
        p.gameWorks = false;
        p.in.tries = 16;
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -20.0f, 200);
        Check("watchdog: asked to draw", p.out.state == State::Drawing);
        p.Run(3200);
        Check("watchdog: the game refused: stored", p.out.state == State::Stored);
    }
    {
        Player p;  // the thumb's koiguchi is the player's own, while the left grip holds it
        p.in.grip[0] = true;
        p.Run(100);
        p.in.thumb = true;
        p.Run(100);
        const bool fired = RunUntil(&p, 6000, Escape::None, true, [] { return false; });
        Check("watchdog: not the koiguchi", !fired && p.out.state == State::Stored &&
                                                std::fabs(p.out.travel - kThumb) < 0.5f);
        p.in.grip[0] = false;
        p.Run(500);
        Check("watchdog: the koiguchi ends when let go",
              p.out.state == State::Stored && p.out.travel < 0.5f && p.drawPresses == 0);
    }
}

// The game's own ways on the pad, in every state of the sword: its sheathe gesture (D-pad
// right held and the right stick) always reaches the game, and X or Y pressed twice does.
void TestPad() {
    bool gesture = true, doubled = true, single = true;
    for (int bits = 0; bits < 256; ++bits) {
        SwordState sword;
        sword.known = (bits & 1) != 0;
        sword.stored = (bits & 2) != 0;
        sword.moving = (bits & 4) != 0;
        sword.scabbard = (bits & 8) != 0;
        sword.handle = (bits & 16) != 0;
        sword.draw = (bits & 32) != 0;
        sword.tanto = (bits & 64) != 0;
        sword.inReach[0] = sword.inReach[1] = (bits & 128) != 0;
        for (const bool shoulder : {false, true}) {
            SwordButtons buttons;
            Pad pad = AllPressed();
            pad.leftShoulder = pad.rightShoulder = shoulder;
            pad.dpadRight = true;
            pad.rightStickX = 1.0f;
            pad.rightStickY = 0.25f;
            buttons.Update(sword, &pad, 5000);
            tsv::xr::KeepLeftTrigger(sword, &pad);
            gesture = gesture && pad.dpadRight && pad.rightStickX == 1.0f &&
                      pad.rightStickY == 0.25f;
        }
        for (const bool y : {false, true}) {
            SwordButtons buttons;
            uint64_t now = 10000;
            const auto press = [&](bool down) {
                Pad pad;
                (y ? pad.y : pad.x) = down;
                buttons.Update(sword, &pad, now);
                now += 14;
                return y ? pad.y : pad.x;
            };
            press(true);
            press(false);
            now += 200;
            const bool second = press(true);
            doubled = doubled && second && press(true);
            press(false);
            now += 2000;
            single = single && (press(true) == !(sword.known && (sword.stored || sword.moving)));
        }
    }
    Check("pad: the game's sheathe gesture always reaches it", gesture);
    Check("pad: X or Y twice always reaches the game, and stays down", doubled);
    Check("pad: one press alone still cannot draw it", single);
    {
        SwordButtons buttons;
        SwordState sword;
        sword.known = sword.stored = true;
        uint64_t now = 10000;
        Pad pad;
        pad.y = true;
        buttons.Update(sword, &pad, now);
        pad = Pad();
        buttons.Update(sword, &pad, now += 14);
        pad.y = true;
        buttons.Update(sword, &pad, now += 600);
        Check("pad: twice too slowly is not a draw", !pad.y && !buttons.TakeDoublePress());
        pad = Pad();
        buttons.Update(sword, &pad, now += 14);
        pad.y = true;
        buttons.Update(sword, &pad, now += 100);
        Check("pad: twice, logged once",
              pad.y && buttons.TakeDoublePress() && !buttons.TakeDoublePress());
    }
    {
        // no_katana.txt (docs/NO-KATANA.md): Jin owns no katana, so the double press draws
        // nothing: X and Y twice stay off the game while it is stored.
        SwordButtons buttons;
        SwordState sword;
        sword.known = sword.stored = true;
        sword.noKatana = true;
        uint64_t now = 10000;
        Pad pad;
        pad.x = true;
        buttons.Update(sword, &pad, now);
        pad = Pad();
        buttons.Update(sword, &pad, now += 14);
        pad.x = true;
        buttons.Update(sword, &pad, now += 100);
        Check("pad: no katana owned, X twice draws nothing", !pad.x);
        pad = Pad();
        pad.dpadRight = true;
        buttons.Update(sword, &pad, now += 14);
        Check("pad: no katana owned, the D-pad still reaches the game", pad.dpadRight);
    }
    {
        // vr_input.txt xy_keep (the owner, 2026-12-15: "X attack and Y attack are coming through
        // when they shouldn't"): in play the player's X never reaches the game, drawn or stored,
        // single or twice; Y only with a prompt shown, riding, or (the prompt not readable) twice.
        for (const bool stored : {false, true}) {
            SwordButtons buttons;
            SwordState sword;
            sword.known = true;
            sword.stored = stored;
            sword.xyKeep = sword.inPlay = sword.promptKnown = true;
            uint64_t now = 10000;
            bool anyX = false, anyY = false;
            for (int i = 0; i < 6; ++i) {
                Pad pad;
                pad.x = pad.y = (i % 2) == 0;
                buttons.Update(sword, &pad, now += 60);
                anyX = anyX || pad.x;
                anyY = anyY || pad.y;
            }
            Check(stored ? "xy_keep: stored, X never, mashed or twice"
                         : "xy_keep: drawn, X never (the light attack)", !anyX);
            Check(stored ? "xy_keep: stored, no prompt: Y never" : "xy_keep: drawn, no prompt: Y never",
                  !anyY && !buttons.TakeDoublePress());
            Check("xy_keep: the reason", buttons.Kept(0) == tsv::xr::FaceKept::Attack &&
                                             buttons.Kept(1) == tsv::xr::FaceKept::NoPrompt);
        }
        {
            // A prompt shown: Y goes, and stays down while held though the prompt moves on.
            SwordButtons buttons;
            SwordState sword;
            sword.known = sword.stored = true;
            sword.xyKeep = sword.inPlay = sword.promptKnown = sword.promptUp = true;
            Pad pad;
            pad.y = true;
            buttons.Update(sword, &pad, 10000);
            Check("xy_keep: Y takes a shown prompt", pad.y && buttons.Kept(1) == tsv::xr::FaceKept::None);
            sword.promptUp = false;  // the game's interact begins: no longer "current"
            pad = Pad();
            pad.y = true;
            buttons.Update(sword, &pad, 10500);
            Check("xy_keep: a held prompt stays held", pad.y);
            pad = Pad();
            buttons.Update(sword, &pad, 10600);
            pad.y = true;
            buttons.Update(sword, &pad, 12000);
            Check("xy_keep: the next Y with no prompt is kept", !pad.y);
        }
        {
            SwordButtons buttons;
            SwordState sword;
            sword.known = sword.stored = true;
            sword.xyKeep = sword.inPlay = sword.promptKnown = true;
            sword.riding = true;
            Pad pad;
            pad.y = true;
            pad.x = true;
            buttons.Update(sword, &pad, 10000);
            Check("xy_keep: riding, Y dismounts, X still kept", pad.y && !pad.x);
        }
        {
            // The prompt not readable: Y's double press is the way, X stays kept.
            SwordButtons buttons;
            SwordState sword;
            sword.known = sword.stored = true;
            sword.xyKeep = sword.inPlay = true;
            Pad pad;
            pad.y = true;
            buttons.Update(sword, &pad, 10000);
            const bool first = pad.y;
            pad = Pad();
            buttons.Update(sword, &pad, 10050);
            pad.y = true;
            buttons.Update(sword, &pad, 10150);
            Check("xy_keep: no prompt reading: Y only twice", !first && pad.y && buttons.TakeDoublePress());
        }
        {
            // Not in play (a menu, a scene): the old rules; the mod's draw with X still presses.
            SwordButtons buttons;
            SwordState sword;
            sword.known = true;
            sword.xyKeep = true;
            sword.inPlay = false;
            Pad pad;
            pad.x = true;
            buttons.Update(sword, &pad, 10000);
            Check("xy_keep: not in play, drawn: X as before", pad.x);
            SwordButtons draws;
            SwordState drawing;
            drawing.known = drawing.stored = drawing.draw = true;
            drawing.drawWith = tsv::xr::DrawButton::X;
            drawing.xyKeep = drawing.inPlay = true;
            Pad none;
            draws.Update(drawing, &none, 10000);
            Check("xy_keep: the mod's own draw with X still presses it", none.x);
            SwordButtons off;
            SwordState old;
            old.known = old.stored = true;
            old.inPlay = true;  // xy_keep off: the old double press
            Pad p;
            p.x = true;
            off.Update(old, &p, 10000);
            p = Pad();
            off.Update(old, &p, 10050);
            p.x = true;
            off.Update(old, &p, 10150);
            Check("xy_keep off: the old double press", p.x);
        }
    }
    // The D-pad from the right stick click: no snap turn eats the gesture's right stick.
    using tsv::xr::Dpad;
    using tsv::xr::StickShift;
    StickShift shift;
    StickShift::Output o = shift.Update(true, 0.0f, 0.0f, 1000);
    Check("pad: no D-pad, the stick may snap", !StickShift::StickToGame(o));
    o = shift.Update(true, 1.0f, 0.0f, 1100);
    Check("pad: D-pad right held, the right stick is the game's",
          o.dpad == Dpad::Right && StickShift::StickToGame(o));
}

// Whatever the two blades are doing and whatever holds the hands, once the player lets go of
// what he holds there is a way to draw a blade and to put each one away. The pieces are the
// real ones: Tanto.h's rules and its Draw, SwordDraw, as CameraProbe joins them. The reins
// and the bow only take grips (Reins.h, BowGrips.h), so letting go of them gives the grips
// back; the bow is also `busy` (no redraw), and a standoff is `standoff`. Mushin and the
// blade wipe's latch only read the sword's state (Mushin.h, BladeWipe.h): they are in the
// loop to show that nothing of theirs matters.
void TestNoLockout() {
    using TS = tsv::tanto::State;
    using tsv::tanto::Draw;
    const TS tantos[] = {TS::Stored, TS::Sliding,   TS::Held,
                         TS::Inserting, TS::Returning, TS::Dropped};
    const State katanas[] = {State::Stored, State::Sheathed, State::Held, State::Dropped};
    int combos = 0, bad = 0;
    for (const TS start : tantos) {
        Draw tanto;  // brought there by its own Draw
        const auto step = [&](bool grip, bool take, float handZ, bool tip) {
            Draw::Input in;
            in.dt = 1.0f / 72.0f;
            in.known = in.handValid = true;
            in.grip = grip;
            in.take = take;
            in.hand[2] = handZ;
            in.length = 26.0f;
            in.bladeKnown = tip;
            in.along[2] = 0.95f;
            in.tip[2] = 0.5f;
            tanto.Update(in);
        };
        if (start != TS::Stored) {
            step(true, true, 0.0f, false);
        }
        if (start == TS::Returning) {
            step(true, false, -5.0f, false);
            step(false, false, -5.0f, false);
        } else if (start != TS::Stored && start != TS::Sliding) {
            for (int i = 0; i < 30; ++i) {
                step(true, false, -30.0f, false);
            }
            if (start == TS::Inserting) {
                step(true, false, -30.0f, true);
            } else if (start == TS::Dropped) {
                step(false, false, -30.0f, false);
            }
        }
        if (tanto.state() != start) {
            ++bad;
            std::printf("FAIL lockout: the tanto could not be set up (%d)\n",
                        static_cast<int>(start));
            continue;
        }
        for (const State katana : katanas) {
            for (int flags = 0; flags < 32; ++flags) {
                const bool bow = (flags & 2) != 0, standoff = (flags & 16) != 0;
                ++combos;
                // The tanto, let go of for 2 s.
                Draw t = tanto;
                Draw::Output to{};
                for (int i = 0; i < 144; ++i) {
                    Draw::Input in;
                    in.dt = 1.0f / 72.0f;
                    in.known = in.handValid = true;
                    in.hand[2] = -30.0f;
                    to = t.Update(in);
                }
                const bool tantoAtRest = to.state == TS::Stored || to.state == TS::Dropped;
                const bool katanaFree = tsv::tanto::KatanaMayBeTaken(to.state);
                // The katana in its state; a sword in his hand stays held (letting go drops it).
                Player p;
                if (katana == State::Sheathed) {
                    p.in.drawn = 1;
                } else if (katana == State::Held || katana == State::Dropped) {
                    DrawIt(&p);
                    if (katana == State::Dropped) {
                        p.in.bladeValid = true;
                        p.in.grip[1] = false;
                    }
                }
                p.in.busy = bow;
                p.in.standoff = standoff;
                p.in.grip[0] = false;
                p.Run(200);
                const State k = p.out.state;
                const bool held = k == State::Held;
                const bool tantoFree = tsv::tanto::TantoMayBeTaken(held, p.out.hold[1]);
                const bool atRest = k == State::Stored || k == State::Sheathed;
                // Never both shut: a blade is in his hand, or one may be taken.
                const bool someWay = held || (katanaFree && (atRest || k == State::Dropped)) ||
                                     (tantoFree && to.state == TS::Stored);
                bool away = true;  // in his hand: the escape puts it away, whatever the flags
                if (held) {
                    Player q = p;
                    HiltHome(&q);
                    q.Run(1300);
                    away = q.out.state == State::Sheathed;
                }
                bool draws = true;  // at rest: the escape draws it (in a standoff, the pad)
                if (atRest && katanaFree && !standoff) {
                    Player q = p;
                    q.in.grip[0] = q.in.grip[1] = true;
                    q.Run(2200);
                    draws = q.out.state == State::Held;
                }
                if (!(tantoAtRest && someWay && away && draws)) {
                    ++bad;
                    std::printf("FAIL lockout: tanto %d katana %d flags %d (rest %d way %d away "
                                "%d draw %d)\n",
                                static_cast<int>(start), static_cast<int>(katana), flags,
                                tantoAtRest, someWay, away, draws);
                }
            }
        }
    }
    Check("lockout: every combination has a way out", bad == 0 && combos == 6 * 4 * 32);
}

}  // namespace stuck

void TestNeverStuck() {
    stuck::TestSheatheEscape();
    stuck::TestDrawEscape();
    stuck::TestWatchdog();
    stuck::TestPad();
    stuck::TestNoLockout();
}

// The roof's ridge (RidgeDraw.h, ridge_draw.txt; the owner, 2026-12-18: "auto sheathes weapons and
// doesn't let me pull them out"): where the game will not have its sword drawn, the mod holds it.
void TestModHold() {
    {
        Player p;  // a hand draw on the ridge: the game refuses, the sword comes out all the same
        p.gameWorks = false;
        p.in.keepOut = true;
        p.in.holdOnRefusal = true;
        p.in.grip[1] = true;
        p.Run(50);
        bool started = false, drawing = false;
        const int steps = 700 / 14;
        for (int i = 0; i < steps; ++i) {
            p.in.at[1][2] += -75.0f / steps;
            p.Once();
            drawing = drawing || p.out.state == State::Drawing;
            started = started || p.out.modHoldStarted == ModHold::Ridge;
        }
        p.Run(300);
        Check("mod hold: the ridge's draw started as a draw", drawing);
        Check("mod hold: the ridge's draw became the mod's", started);
        Check("mod hold: in the hand", p.out.state == State::Held && p.out.modHold && p.out.place == 0.0f);
        Check("mod hold: the game still has it put away", p.in.drawn == 0);
        Check("mod hold: one press only, the first", p.drawPresses == 1);
        p.Run(5000);
        Check("mod hold: no presses while on the ridge", p.drawPresses == 1 && p.out.state == State::Held);
        // Off the ridge: offered to the game at once, which takes it.
        p.gameWorks = true;
        p.in.keepOut = false;
        p.Once();
        Check("mod hold: offered as the ridge ends", p.out.handBack && p.out.pressDraw);
        p.Once();
        Check("mod hold: the game took it over",
              p.in.drawn == 1 && !p.out.modHold && p.out.modHoldEnded == ModHoldEnd::GameDrew &&
                  p.out.state == State::Held);
        p.Run(300);
        Check("mod hold: still in the hand, the game's", p.out.state == State::Held && !p.out.modHold);
    }
    {
        Player p;  // in the hand, the game puts it away on the ridge: it stays in the hand
        DrawIt(&p);
        const int presses = p.drawPresses;
        p.in.keepOut = true;
        p.in.holdOnRefusal = true;
        p.gameWorks = false;
        p.in.drawn = 0;
        p.Once();
        Check("mod hold: kept in the hand", p.out.state == State::Held && p.out.modHold &&
                                               p.out.modHoldStarted == ModHold::Kept && !p.out.pressDraw);
        p.Run(4000);
        Check("mod hold: kept, no presses", p.out.state == State::Held && p.drawPresses == presses);
        // Put back by hand: the hold ends, and it is the game's stored sword again.
        Blade(&p, 130.0f, 0.0f, 0.0f);
        p.Run(200);
        Blade(&p, 80.0f, 0.0f, 0.0f);
        for (int i = 0; i < 20 && p.out.state != State::Sliding; ++i) {
            p.Once();
        }
        Check("mod hold: goes in", p.out.state == State::Sliding && p.out.inserting && p.out.modHold);
        for (float out = 80.0f; out > 3.0f && p.out.state == State::Sliding; out -= 1.0f) {
            Blade(&p, out, 0.0f, 0.0f);
            p.Once();
        }
        p.in.grip[1] = false;
        p.Once();
        Check("mod hold: ends in the scabbard", !p.out.modHold && p.out.modHoldEnded == ModHoldEnd::PutAway);
        p.Run(100);
        Check("mod hold: stored, as the game has it", p.out.state == State::Stored && p.in.drawn == 0);
        Check("mod hold: never pressed", p.drawPresses == presses);
    }
    for (const bool ridge : {true, false}) {
        Player p;  // held, lost from sight by the hop onto it, the game put it away meanwhile
        DrawIt(&p);
        p.in.drawn = -1;
        p.Run(300);
        Check("mod hold: not known", p.out.state == State::Unknown);
        p.in.drawn = 0;
        p.gameWorks = false;
        p.in.keepOut = ridge;
        p.in.holdOnRefusal = ridge;
        p.Once();
        if (ridge) {
            Check("mod hold: back in the hand", p.out.state == State::Held && p.out.modHold &&
                                                    p.out.modHoldStarted == ModHold::Restored);
            p.Run(1000);
            Check("mod hold: stays", p.out.state == State::Held && p.out.modHold);
        } else {
            Check("mod hold: off the ridge, put away as before", p.out.state == State::Stored && !p.out.modHold);
        }
    }
    {
        Player p;  // lost too long, or the grip let go meanwhile: no restore
        DrawIt(&p);
        p.in.drawn = -1;
        p.Run(4100);
        p.in.drawn = 0;
        p.in.keepOut = true;
        p.Once();
        Check("mod hold: too long out of sight", p.out.state == State::Stored && !p.out.modHold);
        Player q;
        DrawIt(&q);
        q.in.drawn = -1;
        q.Run(300);
        q.in.grip[1] = false;
        q.in.drawn = 0;
        q.in.keepOut = true;
        q.Once();
        Check("mod hold: the grip let go", q.out.state == State::Stored && !q.out.modHold);
        Player r;  // let go while out of sight and taken again: not the same hold
        DrawIt(&r);
        r.in.drawn = -1;
        r.Run(200);
        r.in.grip[1] = false;
        r.Run(100);
        r.in.grip[1] = true;
        r.Run(100);
        r.in.drawn = 0;
        r.in.keepOut = true;
        r.Once();
        Check("mod hold: a grip let go meanwhile", r.out.state == State::Stored && !r.out.modHold);
        Player t;  // the ridge's key only comes 2.5 s after the loss (the thatch climb before it)
        DrawIt(&t);
        t.in.drawn = -1;
        t.Run(300);
        t.in.drawn = 0;
        t.gameWorks = false;
        t.Run(2200);
        Check("mod hold: off the ridge yet, stored", t.out.state == State::Stored && !t.out.modHold);
        t.in.keepOut = true;
        t.Run(100);
        Check("mod hold: back in the hand once on the ridge", t.out.state == State::Held && t.out.modHold);
    }
    {
        Player p;  // any_refusal: refused off the ridge, the mod holds it after the game's wait
        p.gameWorks = false;
        p.in.holdOnRefusal = true;
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -75.0f, 700);
        p.Run(600);
        Check("mod hold: a refusal becomes the mod's",
              p.out.modHold && p.in.drawn == 0 && p.out.state == State::Held);
        const int presses = p.drawPresses;
        p.Run(7000);
        Check("mod hold: offered to the game every few seconds", p.drawPresses == presses + 2);
        p.gameWorks = true;
        p.Run(3500);
        Check("mod hold: taken over once the game will", p.in.drawn == 1 && !p.out.modHold &&
                                                             p.out.state == State::Held);
    }
    {
        Player p;  // neither: refused as before
        p.gameWorks = false;
        p.in.grip[1] = true;
        p.Run(50);
        p.Move(1, -75.0f, 700);
        p.Run(800);
        Check("mod hold: off, refused as before", p.out.state == State::Stored && !p.out.modHold);
    }
    {
        Player p;  // with the bow up nothing is kept
        DrawIt(&p);
        p.in.keepOut = true;
        p.in.busy = true;
        p.in.drawn = 0;
        p.gameWorks = false;
        p.Run(100);
        Check("mod hold: not with the bow", p.out.state == State::Stored && !p.out.modHold);
    }
}

int main() {
    TestLocal();
    TestBlend();
    TestTwoHands();
    TestButter();
    TestInsert();
    TestStickyInsert();
    TestHeldBeside();
    TestStraight();
    TestAttached();
    TestTimer();
    TestStandoff();
    TestCurve();
    TestTurn();
    TestClip();
    TestFromTheSide();
    TestSwivel();
    TestSameSwivel();
    TestRelease();
    TestDrop();
    TestScabbard();
    TestShowTarget();
    TestMiss();
    TestGameMove();
    TestSwingPastMouth();
    TestGate();
    TestHolster();
    TestSideways();
    TestDropScabbard();
    TestAim();
    TestPullBack();
    TestHoldHand();
    TestScabbardAnchor();
    TestAnchorPull();
    TestAnchorThenDraw();
    TestDeath();
    TestScabbardPickUp();
    TestLeftAtHilt();
    TestPutAwayHold();
    TestGiveBack();
    TestAssassinRestore();
    TestOneHand();
    TestThumb();
    TestPushDown();
    TestClickOut();
    TestKoiguchi();
    TestThumbHeld();
    TestHiltFree();
    TestGripClaim();
    TestLetGo();
    TestGame();
    TestLost();
    TestMoving();
    TestButtons();
    TestEmptyRightGrip();
    TestLeftTrigger();
    TestNeverStuck();
    TestModHold();
    std::printf("native_draw: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
