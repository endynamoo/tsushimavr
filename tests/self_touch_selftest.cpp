// Offline checks for hands that stop at Jin's own body (src/game/SelfTouch.h).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <vector>

#include "game/SelfTouch.h"
#include "game/TouchBuzz.h"

using namespace tsv::selftouch;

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

constexpr float kDt = 1.0f / 72.0f;
const float kForward[3] = {1.0f, 0.0f, 0.0f};
const float kLeft[3] = {0.0f, 1.0f, 0.0f};
const float kUp[3] = {0.0f, 0.0f, 1.0f};
// As thin as the hilt, and as thick as a torso. Both stand upright.
const Capsule kHilt = {{40.0f, 0.0f, -30.0f}, {40.0f, 0.0f, 30.0f}, 1.2f};
const Capsule kBody = {{40.0f, 0.0f, -60.0f}, {40.0f, 0.0f, 60.0f}, 11.0f};

struct Player {
    std::vector<Capsule> things;
    Hand hand;
    float balls[kBalls][3] = {}, drawn[kBalls][3] = {}, last[3] = {}, lastReal[3] = {};
    float deepest = 0.0f;  // how deep the drawn hand has been
    float jump = 0.0f;     // the most it moved in one update, beyond the player's own move
    bool known = false;

    void Update(const float wrist[3], const float fingers[3], const float thumb[3],
                float share = 1.0f, float dt = kDt) {
        Balls(wrist, fingers, thumb, balls);
        float off[3];
        hand.Update(balls, things.data(), static_cast<int>(things.size()), share, dt, off);
        float moved[3], own[3];
        for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < kBalls; ++i) {
                drawn[i][k] = balls[i][k] + off[k];
            }
            moved[k] = drawn[1][k] - last[k];
            own[k] = balls[1][k] - lastReal[k];
            last[k] = drawn[1][k];
            lastReal[k] = balls[1][k];
        }
        if (known) {
            jump = std::max(jump, Length(moved) - Length(own));
        }
        known = true;
        for (const Capsule& c : things) {
            for (int i = 0; i < kBalls; ++i) {
                float way[3];
                deepest = std::max(deepest, -Apart(drawn[i], kRadius[i], c, way));
            }
        }
    }

    void Go(const float from[3], const float to[3], const float fingers[3],
            const float thumb[3], int updates) {
        for (int i = 1; i <= updates; ++i) {
            const float t = static_cast<float>(i) / updates;
            const float at[3] = {from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t,
                                 from[2] + (to[2] - from[2]) * t};
            Update(at, fingers, thumb);
        }
    }

    float Off() const {
        const float d[3] = {drawn[1][0] - balls[1][0], drawn[1][1] - balls[1][1],
                            drawn[1][2] - balls[1][2]};
        return Length(d);
    }
};

void TestApart() {
    float way[3];
    const float side[3] = {40.0f, 5.0f, 0.0f}, end[3] = {40.0f, 0.0f, 35.0f};
    Check("apart: beside it", std::fabs(Apart(side, 1.0f, kHilt, way) - 2.8f) < 0.001f &&
                                  std::fabs(way[1] - 1.0f) < 0.001f);
    Check("apart: past its end", std::fabs(Apart(end, 1.0f, kHilt, way) - 2.8f) < 0.001f &&
                                     std::fabs(way[2] - 1.0f) < 0.001f);
    for (const Capsule& c : {kHilt, Capsule{{0, 0, 0}, {9, 0, 0}, 2.0f},
                             Capsule{{0, 0, 0}, {0, 9, 0}, 2.0f},
                             Capsule{{1, 1, 1}, {1, 1, 1}, 2.0f}}) {
        const float on[3] = {0.5f * (c.a[0] + c.b[0]), 0.5f * (c.a[1] + c.b[1]),
                             0.5f * (c.a[2] + c.b[2])};
        Check("apart: on its line there is still a way out",
              std::fabs(Apart(on, 1.0f, c, way) + 1.0f + c.radius) < 0.001f &&
                  std::fabs(Length(way) - 1.0f) < 0.001f);
        const float ab[3] = {c.b[0] - c.a[0], c.b[1] - c.a[1], c.b[2] - c.a[2]};
        Check("apart: across it", std::fabs(Dot(way, ab)) < 0.001f);
    }
}

// The hand, with its palm, its edge or its fingertips first, at all kinds of speeds.
void TestStops() {
    struct Way {
        const float* fingers;
        const float* thumb;
        float first;  // how far in front of the wrist the hand meets it
    };
    const Way ways[] = {{kUp, kLeft, 2.5f}, {kUp, kForward, 5.1f}, {kForward, kUp, 17.8f}};
    for (const Capsule& thing : {kHilt, kBody}) {
        for (const Way& way : ways) {
            for (const int updates : {3, 10, 60}) {  // from 14 m/s to 0.7
                Player p;
                p.things = {thing};
                const float from[3] = {-5.0f, 0.0f, -8.0f};
                const float to[3] = {39.0f - way.first * 0.5f, 0.0f, -8.0f};
                p.Go(from, to, way.fingers, way.thumb, updates);
                Check("stops: never in it", p.deepest < 0.02f);
                Check("stops: on the side that it came from", p.drawn[1][0] < 40.0f);
                Check("stops: at its surface, and no sooner",
                      std::fabs(p.drawn[0][0] + way.first - (40.0f - thing.radius)) < 0.3f);
                Check("stops: was not let go", p.hand.released() == 0);
                p.jump = 0.0f;
                p.Go(to, from, way.fingers, way.thumb, 40);
                Check("stops: comes back out with the player",
                      p.Off() < 0.01f && !p.hand.touching());
                Check("stops: without a jump", p.jump < 1.5f);
            }
        }
    }
}

void TestThrough() {
    // Right through the hilt, in one to six updates, and not exactly at its middle.
    for (const int updates : {1, 2, 3, 6}) {
        for (const float aside : {0.0f, 0.4f, -1.0f}) {
            Player p;
            p.things = {kHilt};
            const float from[3] = {20.0f, aside, -5.0f}, to[3] = {55.0f, aside, -5.0f};
            p.Update(from, kUp, kLeft);
            p.Update(from, kUp, kLeft);
            p.Go(from, to, kUp, kLeft, updates);
            Check("through: does not jump through it", p.drawn[1][0] < 40.0f &&
                                                           p.deepest < 0.02f);
        }
    }
    // Further to the side, it slides round it and reaches the player's hand.
    Player round;
    round.things = {kBody};
    const float a[3] = {10.0f, 9.0f, 0.0f}, b[3] = {75.0f, 9.0f, 0.0f};
    round.Go(a, b, kUp, kLeft, 90);
    Check("through: never in the body", round.deepest < 0.02f);
    for (int i = 0; i < 60; ++i) {
        round.Update(b, kUp, kLeft);
    }
    Check("through: gets round it", round.Off() < 0.05f && round.hand.released() <= 1);
    Check("through: smoothly", round.jump < kSlide * kDt + kStep + 1.0f);
}

// Held in front of the hilt, with the player's hand behind it. Then nothing is in the way.
void TestCatchUp() {
    Player p;
    p.things = {kHilt};
    const float from[3] = {20.0f, 0.0f, -5.0f}, behind[3] = {60.0f, 0.0f, -5.0f};
    p.Update(from, kUp, kLeft);
    p.Go(from, behind, kUp, kLeft, 4);
    Check("catch up: held in front", p.drawn[1][0] < 40.0f && p.Off() > 20.0f);
    p.jump = 0.0f;
    p.things.clear();
    p.Update(behind, kUp, kLeft);
    Check("catch up: it has started", p.Off() > 5.0f);
    for (int i = 0; i < 10; ++i) {
        p.Update(behind, kUp, kLeft);
    }
    Check("catch up: quickly, and no faster than it may",
          p.jump < kSlide * kDt + 2.0f * kStep && p.Off() < 0.05f);
}

// Pressed in between two things, it has to get out of both.
void TestWedge() {
    for (const float apart : {8.5f, 9.5f, 10.5f}) {
        for (const float lean : {-0.8f, 0.0f, 1.3f}) {
            Player p;
            p.things = {{{40.0f, -apart, -60.0f}, {40.0f, -apart + 2.0f, 60.0f}, 8.0f},
                        {{40.0f, apart, -60.0f}, {40.0f, apart + 1.0f, 60.0f}, 8.0f}};
            const float from[3] = {10.0f, lean, 0.0f}, in[3] = {41.0f, lean, 0.0f};
            p.Go(from, in, kUp, kLeft, 60);
            for (int i = 0; i < 30; ++i) {
                p.Update(in, kUp, kLeft);
            }
            Check("wedge: out of both", p.deepest < 0.05f && p.drawn[1][0] < 40.0f);
        }
    }
}

void TestTooFar() {
    Player p;
    p.things = {{{60.0f, 0.0f, -80.0f}, {60.0f, 0.0f, 80.0f}, 50.0f}};
    const float from[3] = {-10.0f, 3.0f, 0.0f}, in[3] = {55.0f, 3.0f, 0.0f};
    p.Go(from, in, kUp, kLeft, 100);
    Check("too far: it was let go", p.hand.released() >= 1);
    Check("too far: not before that", p.deepest > 10.0f);
    const unsigned once = p.hand.released();
    for (int i = 0; i < 60; ++i) {
        p.Update(in, kUp, kLeft);
    }
    p.jump = 0.0f;
    bool stays = true;
    for (int i = 0; i < 100; ++i) {
        p.Update(in, kUp, kLeft);
        stays = stays && p.Off() < 0.05f;
    }
    Check("too far: it stays with the player and does not flicker",
          stays && once == 1 && p.hand.released() == 1 && p.jump < 0.01f);
    // Out of it, it works again.
    p.Go(in, from, kUp, kLeft, 100);
    p.deepest = 0.0f;
    const float less_[3] = {25.0f, 3.0f, 0.0f};
    p.Go(from, less_, kUp, kLeft, 60);
    Check("too far: once it has been out, it stops again",
          p.deepest < 0.02f && p.Off() > 10.0f);
    Player near_;
    near_.things = p.things;
    const float less[3] = {30.0f, 3.0f, 0.0f};
    near_.Go(from, less, kUp, kLeft, 100);
    Check("too far: not when it is nearer",
          near_.hand.released() == 0 && near_.deepest < 0.02f && near_.Off() > 15.0f);
}

void TestShake() {
    // Pressed on it with a little noise, the drawn hand does not shake.
    for (const Capsule& thing : {kHilt, kBody}) {
        Player p;
        p.things = {thing};
        const float from[3] = {5.0f, 2.0f, 0.0f};
        const float to[3] = {40.0f - thing.radius, 2.0f, 0.0f};
        p.Go(from, to, kUp, kLeft, 40);
        for (int i = 0; i < 100; ++i) {
            p.Update(to, kUp, kLeft);
        }
        float low = 1.0e9f, high = -1.0e9f, worst = 0.0f;
        for (int i = 0; i < 200; ++i) {
            const float noise = 0.1f * static_cast<float>(i % 3 - 1);
            const float at[3] = {to[0] + noise, to[1], to[2]};
            p.Update(at, kUp, kLeft);
            low = std::min(low, p.drawn[1][0]);
            high = std::max(high, p.drawn[1][0]);
            worst = std::max(worst, p.jump);
        }
        Check("shake: it stays out, and is as steady as the player",
              p.deepest < 0.02f && high - low < 0.35f);
    }
}

void TestMoving() {
    // The thing moves into a still hand, as the other hand does. It is pushed along.
    Player p;
    Capsule palm = {{70.0f, 0.0f, 0.0f}, {70.0f, 0.0f, 9.0f}, 1.3f};
    const float at[3] = {40.0f, 0.0f, 0.0f};
    for (int i = 0; i < 60; ++i) {
        palm.a[0] = palm.b[0] = 70.0f - 0.6f * static_cast<float>(i);
        p.things = {palm};
        p.deepest = 0.0f;
        p.Update(at, kUp, kLeft);
        Check("moving: never in it", p.deepest < 0.02f);
    }
    Check("moving: the hand was pushed", p.drawn[1][0] < 33.0f);
    Check("moving: without a jump", p.jump < 1.5f);
}

void TestLetGo() {
    // Stuck behind something, with the player's hand free on the other side.
    Player p;
    p.things = {{{40.0f, -300.0f, 0.0f}, {40.0f, 300.0f, 0.0f}, 8.0f},
                {{40.0f, -300.0f, 14.0f}, {40.0f, 300.0f, 14.0f}, 8.0f},
                {{40.0f, -300.0f, -14.0f}, {40.0f, 300.0f, -14.0f}, 8.0f},
                {{40.0f, -300.0f, 28.0f}, {40.0f, 300.0f, 28.0f}, 8.0f},
                {{40.0f, -300.0f, -28.0f}, {40.0f, 300.0f, -28.0f}, 8.0f}};
    const float from[3] = {10.0f, 0.0f, -4.0f}, past[3] = {58.0f, 0.0f, -4.0f};
    p.Go(from, past, kUp, kLeft, 30);
    for (int i = 0; i < 360; ++i) {
        p.Update(past, kUp, kLeft);
    }
    Check("let go: not because the player's hand is free behind it",
          p.hand.released() == 0 && p.drawn[1][0] < 32.0f && p.Off() > 20.0f);
    const float further[3] = {75.0f, 0.0f, -4.0f};
    p.Go(past, further, kUp, kLeft, 60);
    p.jump = 0.0f;
    for (int i = 0; i < 90; ++i) {
        p.Update(further, kUp, kLeft);
    }
    Check("let go: once it is too far", p.hand.released() == 1 && p.Off() < 0.05f);
    Check("let go: it glides", p.jump < 9.0f);

    // Deep in something for long: it stays out, and is not let go before it is too far.
    Player deep;
    deep.things = {kBody};
    const float in[3] = {38.0f, 1.0f, 0.0f};
    deep.Go(from, in, kUp, kLeft, 40);
    for (int i = 0; i < 200; ++i) {
        deep.Update(in, kUp, kLeft);
    }
    Check("let go: not while the player's hand is in it",
          deep.hand.released() == 0 && deep.Off() > 5.0f && deep.deepest < 0.02f);

    // Turned off while it touches, such as when it takes hold of something.
    deep.jump = 0.0f;
    for (int i = 0; i < 60; ++i) {
        deep.Update(in, kUp, kLeft, 0.0f);
    }
    Check("let go: turned off, it glides to the player", deep.Off() < 0.05f && deep.jump < 3.0f);
    // And a share that fades moves it less and less.
    Player fade;
    fade.things = {kBody};
    fade.Go(from, in, kUp, kLeft, 40);
    const float whole = fade.Off();
    fade.Update(in, kUp, kLeft, 0.5f);
    Check("let go: half of it is half as far", std::fabs(fade.Off() - 0.5f * whole) < 0.1f);
}

// Pushed past something thin, and held there for 5 s. It went through after 0.25 s.
void TestHeld() {
    for (const float radius : {1.2f, 1.3f, 2.3f, 4.0f, 8.0f}) {
        for (const float past : {5.0f, 12.0f}) {
            for (const int updates : {7, 43}) {
                Player p;
                p.things = {{{40.0f, 0.0f, -40.0f}, {40.0f, 0.0f, 40.0f}, radius}};
                const float from[3] = {15.0f, 0.3f, 0.0f}, to[3] = {40.0f + past, 0.3f, 0.0f};
                p.Go(from, to, kUp, kLeft, updates);
                for (int i = 0; i < 360; ++i) {
                    p.Update(to, kUp, kLeft);
                }
                Check("held: still in front of it",
                      p.drawn[1][0] < 40.0f && p.deepest < 0.02f && p.hand.released() == 0);
                // To its side, and it comes to the player's hand by itself.
                const float side[3] = {40.0f + past, 30.0f, 0.0f};
                p.Go(to, side, kUp, kLeft, 60);
                for (int i = 0; i < 30; ++i) {
                    p.Update(side, kUp, kLeft);
                }
                Check("held: it does not stay stuck",
                      p.Off() < 0.05f && p.hand.released() == 0 && p.deepest < 0.02f);
            }
        }
    }
}

void TestBuzz() {
    namespace buzz = tsv::touchbuzz;
    // Moves toward a wall at x = 0, presses 3 cm into it, and stays with some noise.
    const auto touch = [](float speed, int* count) {
        buzz::Hand hand;
        float strength = 0.0f;
        *count = 0;
        float x = -30.0f;
        for (int i = 0; i < 20; ++i) {  // it is free for long enough first
            const float still[3] = {x, 0.0f, 0.0f};
            *count += hand.Update(still, still, kDt) > 0.0f ? 1 : 0;
        }
        for (int i = 0; i < 400; ++i) {
            x = std::min(3.0f, x + speed * kDt);
            const float real[3] = {x + 0.1f * static_cast<float>(i % 3 - 1), 0.0f, 0.0f};
            const float drawn[3] = {std::min(real[0], 0.0f), 0.0f, 0.0f};
            const float now = hand.Update(real, drawn, kDt);
            if (now > 0.0f) {
                strength = now;
                ++*count;
            }
        }
        return strength;
    };
    int slow = 0, medium = 0, fast = 0;
    const float a = touch(10.0f, &slow), b = touch(80.0f, &medium), c = touch(300.0f, &fast);
    Check("buzz: one pulse, however long it presses", slow == 1 && medium == 1 && fast == 1);
    Check("buzz: stronger when it is faster", a >= buzz::kLeast && a < b && b < c);
    Check("buzz: as strong as it gets", std::fabs(c - 1.0f) < 0.001f);

    // Right at the surface, its noise makes one pulse. After a real pause, there is another.
    buzz::Hand edge;
    int pulses = 0;
    const auto at = [&](float x, float dt = kDt) {
        const float real[3] = {x, 0.0f, 0.0f};
        const float drawn[3] = {std::min(x, 0.0f), 0.0f, 0.0f};
        pulses += edge.Update(real, drawn, dt) > 0.0f ? 1 : 0;
    };
    for (int i = 0; i < 30; ++i) {
        at(-1.0f);
    }
    for (int i = 0; i < 200; ++i) {
        at(i % 2 == 0 ? 0.6f : 0.05f);
    }
    Check("buzz: no buzzing at the surface", pulses == 1);
    for (int i = 0; i < 30; ++i) {
        at(-1.0f);
    }
    at(1.0f);
    Check("buzz: again after a pause", pulses == 2);

    // Nothing for a jump, the first update, or something unreadable.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    pulses = 0;
    edge = buzz::Hand();
    at(5.0f);
    Check("buzz: not at the first update", pulses == 0);
    edge = buzz::Hand();
    for (int i = 0; i < 30; ++i) {
        at(-100.0f);
    }
    at(5.0f);
    Check("buzz: not for a jump", pulses == 0);
    edge = buzz::Hand();
    for (int i = 0; i < 30; ++i) {
        at(-1.0f);
    }
    at(nan);
    at(1.0f, nan);
    Check("buzz: not for something unreadable", pulses == 0);
    for (int i = 0; i < 30; ++i) {
        at(-30.0f + static_cast<float>(i));
    }
    at(1.0f);
    Check("buzz: it works again after that", pulses == 1);
    // And it is not at full strength, as it would be if it kept a wrong speed.
    buzz::Hand after;
    const float bad[3] = {nan, 0.0f, 0.0f}, still[3] = {-1.0f, 0.0f, 0.0f};
    after.Update(bad, bad, kDt);
    for (int i = 0; i < 60; ++i) {
        after.Update(still, still, kDt);
    }
    const float in[3] = {0.5f, 0.0f, 0.0f}, wall[3] = {0.0f, 0.0f, 0.0f};
    const float strength = after.Update(in, wall, kDt);
    Check("buzz: with the right strength",
          std::fabs(strength - (buzz::kLeast + (1.0f - buzz::kLeast) * 108.0f / buzz::kFull)) <
              0.01f);
}

void TestBad() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float at[3] = {39.0f, 0.5f, 0.0f}, bad[3] = {nan, 0.0f, 0.0f};
    const float from[3] = {10.0f, 0.5f, 0.0f}, off_[3] = {10.0f, 500.0f, 0.0f};
    for (const int what : {0, 1, 2, 3, 4}) {
        Player p;
        // The second one is where the teleport ends.
        p.things = {kBody, {{11.0f, 500.0f, -60.0f}, {11.0f, 500.0f, 60.0f}, 11.0f}};
        p.Go(from, at, kUp, kLeft, 40);
        Check("bad: was touching", p.hand.touching());
        if (what == 1) {
            p.things = {{{nan, 0, 0}, {1, 1, 1}, 2.0f}};
        } else if (what == 2) {
            p.things = {{{0, 0, 0}, {1, 1, 1}, nan}};
        }
        float off[3] = {9.0f, 9.0f, 9.0f};
        float balls[kBalls][3];
        Balls(what == 0 ? bad : what == 4 ? off_ : at, kUp, kLeft, balls);
        p.hand.Update(balls, p.things.data(), static_cast<int>(p.things.size()), 1.0f,
                      what == 3 ? nan : kDt, off);
        Check("bad: changes nothing", off[0] == 0.0f && off[1] == 0.0f && off[2] == 0.0f);
    }
    Player none;
    none.Go(from, at, kUp, kLeft, 40);
    Check("bad: nothing there, nothing moves", none.Off() == 0.0f);
    // Where it is when it starts may be inside. It comes out, and stays out.
    Player inside;
    inside.things = {kBody};
    inside.Update(at, kUp, kLeft, 0.1f);
    Check("bad: it comes in gently", inside.Off() < 2.5f);
    for (int i = 0; i < 20; ++i) {
        inside.Update(at, kUp, kLeft);
    }
    inside.deepest = 0.0f;
    inside.Update(at, kUp, kLeft);
    Check("bad: and then it is out", inside.deepest < 0.02f);
}

}  // namespace

int main() {
    TestApart();
    TestStops();
    TestThrough();
    TestCatchUp();
    TestWedge();
    TestTooFar();
    TestShake();
    TestMoving();
    TestLetGo();
    TestHeld();
    TestBuzz();
    TestBad();
    std::printf("self_touch: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
