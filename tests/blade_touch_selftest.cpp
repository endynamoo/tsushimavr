// Offline checks for the drawn katana that stops at solid things (BladeTouch.h). Run:
//   build\bin\blade_touch_selftest.exe
// With the variable BLADE_DEBUG set, it also prints each step of some of them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#include "game/BladeTouch.h"

using namespace tsv::bladetouch;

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

bool Debug() {
    size_t size = 0;
    return getenv_s(&size, nullptr, 0, "BLADE_DEBUG") == 0 && size > 0;
}

struct Box {
    float low[3], high[3];
};

// Made-up solid boxes. As in the game, a ray that starts inside one does not hit it.
struct World {
    std::vector<Box> boxes;
    mutable int rays = 0;
    mutable bool trace = false;

    bool Cast(const float from[3], const float to[3], float at[3], float out[3]) const {
        ++rays;
        if (trace) {
            const bool hit = CastBoxes(from, to, at, out);
            std::printf("      ray %.1f %.1f %.1f -> %.1f %.1f %.1f: %d\n", from[0], from[1],
                        from[2], to[0], to[1], to[2], hit ? 1 : 0);
            return hit;
        }
        return CastBoxes(from, to, at, out);
    }

    bool CastBoxes(const float from[3], const float to[3], float at[3], float out[3]) const {
        float best = 2.0f;
        for (const Box& box : boxes) {
            float enter = -1.0e9f, leave = 1.0e9f;
            int axis = -1;
            bool miss = false;
            for (int k = 0; k < 3; ++k) {
                const float d = to[k] - from[k];
                if (std::fabs(d) < 1.0e-6f) {
                    miss = miss || from[k] <= box.low[k] || from[k] >= box.high[k];
                    continue;
                }
                const float a = (box.low[k] - from[k]) / d, b = (box.high[k] - from[k]) / d;
                if (std::min(a, b) > enter) {
                    enter = std::min(a, b);
                    axis = k;
                }
                leave = std::min(leave, std::max(a, b));
            }
            if (miss || axis < 0 || enter > leave || enter < 0.0f || enter > 1.0f ||
                enter >= best) {
                continue;
            }
            best = enter;
            for (int k = 0; k < 3; ++k) {
                at[k] = from[k] + (to[k] - from[k]) * enter;
                out[k] = 0.0f;
            }
            out[axis] = to[axis] > from[axis] ? -1.0f : 1.0f;
        }
        return best <= 1.0f;
    }

    // How deep a point is in any box, less its radius (below 0: out).
    float Depth(const float p[3], float radius) const {
        float most = -1.0e9f;
        for (const Box& box : boxes) {
            float in = 1.0e9f;
            for (int k = 0; k < 3; ++k) {
                in = std::min(in, std::min(p[k] - box.low[k], box.high[k] - p[k]));
            }
            most = std::max(most, in + radius);
        }
        return most;
    }

    // The deepest of many places along a line (the blade between its points).
    float LineDepth(const float a[3], const float b[3]) const {
        float most = -1.0e9f;
        for (int i = 0; i <= 40; ++i) {
            const float t = static_cast<float>(i) / 40.0f;
            const float p[3] = {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t,
                                a[2] + (b[2] - a[2]) * t};
            most = std::max(most, Depth(p, 0.0f));
        }
        return most;
    }
};

// The game's matrix for a sword with its hand point at `hand`, pointing along `blade`.
void Sword(const float hand[3], const float blade[3], float out[16]) {
    float z[3] = {blade[0], blade[1], blade[2]};
    const float size = std::sqrt(Dot(z, z));
    for (float& v : z) {
        v /= size;
    }
    float x[3] = {0.0f, 0.0f, 1.0f};
    if (std::fabs(z[2]) > 0.9f) {
        x[0] = 1.0f;
        x[2] = 0.0f;
    }
    const float along = Dot(x, z);
    for (int k = 0; k < 3; ++k) {
        x[k] -= z[k] * along;
    }
    const float xs = std::sqrt(Dot(x, x));
    for (float& v : x) {
        v /= xs;
    }
    float y[3];
    Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = hand[k] - z[k] * kAlong[kHand];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

struct Player {
    World world;
    Blade blade;
    Shape shape = Straight(kAlong[kHand]);
    float turnLength = kTurnLength;
    float anchor[3] = {0.0f, 0.0f, 150.0f};
    float sword[16] = {};
    float points[kPoints][3] = {}, drawn[kPoints][3] = {};
    Correction fix;
    float deepest = -1.0e9f;  // of the drawn sword, while on
    float jump = 0.0f;        // the most that the tip moved in one update, beyond the player's
    int mostRays = 0;
    bool known = false;
    float lastTip[3] = {}, lastDrawnTip[3] = {};

    void Update(const float hand[3], const float way[3], bool active = true,
                float dt = 1.0f / 90.0f) {
        Sword(hand, way, sword);
        world.rays = 0;
        blade.Update(anchor, sword, shape, active, dt, turnLength,
                     [this](const float* a, const float* b, float* at, float* out) {
                         return world.Cast(a, b, at, out);
                     });
        mostRays = std::max(mostRays, world.rays);
        fix = Apply(blade.contact(), sword, shape, turnLength);
        float pivot[3];
        ToWorld(shape.local[kHand], sword, pivot);
        for (int i = 0; i < kPoints; ++i) {
            ToWorld(shape.local[i], sword, points[i]);
            Place(fix, pivot, points[i], drawn[i]);
        }
        if (active) {
            for (int i = 0; i < kPoints; ++i) {
                deepest = std::max(deepest, world.Depth(drawn[i], shape.radius[i] - 0.3f));
            }
            for (int i = 0; i + 1 < kPoints; ++i) {
                deepest = std::max(deepest, world.LineDepth(drawn[i], drawn[i + 1]) - 0.3f);
            }
        }
        if (known) {
            jump = std::max(jump, Distance(drawn[kTip], lastDrawnTip) -
                                      Distance(points[kTip], lastTip));
        }
        known = true;
        std::copy(points[kTip], points[kTip] + 3, lastTip);
        std::copy(drawn[kTip], drawn[kTip] + 3, lastDrawnTip);
    }

    void Go(const float from[3], const float to[3], const float way[3], int updates,
            bool active = true) {
        for (int i = 1; i <= updates; ++i) {
            const float t = static_cast<float>(i) / updates;
            const float at[3] = {from[0] + (to[0] - from[0]) * t,
                                 from[1] + (to[1] - from[1]) * t,
                                 from[2] + (to[2] - from[2]) * t};
            Update(at, way, active);
        }
    }

    float HandOff() const { return Distance(drawn[kHand], points[kHand]); }
    float TipOff() const { return Distance(drawn[kTip], points[kTip]); }
};

const Box kFloor = {{-500.0f, -500.0f, -200.0f}, {500.0f, 500.0f, 0.0f}};
const float kForward[3] = {1.0f, 0.0f, 0.0f};
const float kDown[3] = {0.0f, 0.0f, -1.0f};

void TestMath() {
    const float turns[4][3] = {{0.3f, -0.2f, 0.1f}, {0.0f, 0.0f, 1.5f}, {1e-8f, 0, 0},
                               {-0.9f, 0.4f, 0.7f}};
    for (const auto& t : turns) {
        float m[9], back[3];
        TurnMatrix(t, m);
        TurnVector(m, back);
        Check("math: a turn comes back the same",
              Distance(t, back) < 1.0e-4f);
        const float v[3] = {1.0f, 2.0f, 3.0f};
        float r[3];
        Turn(m, v, r);
        Check("math: a turn keeps lengths", std::fabs(Dot(r, r) - Dot(v, v)) < 1.0e-3f);
    }
    const float quarter[3] = {0.0f, 0.0f, 1.5707963f};
    float m[9], r[3];
    TurnMatrix(quarter, m);
    Turn(m, kForward, r);
    Check("math: a quarter turn round Z takes X to Y",
          std::fabs(r[0]) < 1e-5f && std::fabs(r[1] - 1.0f) < 1e-5f);
    Correction none;
    const float pivot[3] = {1, 2, 3}, p[3] = {4, 5, 6};
    float out[3];
    Place(none, pivot, p, out);
    Check("math: no correction changes nothing", Distance(p, out) == 0.0f);
}

void TestOpen() {
    Player p;
    const float a[3] = {0.0f, -40.0f, 100.0f}, b[3] = {30.0f, 40.0f, 60.0f};
    p.Go(a, b, kForward, 30);
    Check("open: nothing moves it", p.TipOff() == 0.0f && p.HandOff() == 0.0f);
    Check("open: not touching", !p.blade.touching());
    Check("open: at most 10 rays an update", p.mostRays <= 10);
    std::printf("open: %d rays an update at most\n", p.mostRays);
}

// Swung flat down to the ground, and pushed on into it.
void TestFloor() {
    for (const float length : {0.0f, kTurnLength}) {
        for (const int updates : {3, 12, 60}) {
            Player p;
            p.turnLength = length;
            p.world.boxes = {kFloor};
            const float high[3] = {0.0f, 0.0f, 60.0f}, low[3] = {0.0f, 0.0f, -20.0f};
            p.Go(high, low, kForward, updates);
            Check("floor: never in it", p.deepest <= 0.0f);
            Check("floor: on it", p.blade.touching() && p.drawn[kTip][2] < kRadius[kHand] + 1.0f);
            Check("floor: the hand is out of it", p.drawn[kHand][2] >= kRadius[kHand] - 0.3f);
            Check("floor: not let go", p.blade.released() == 0);
            // Slides along it with the player.
            const float side[3] = {0.0f, 40.0f, -20.0f};
            p.Go(low, side, kForward, 20);
            Check("floor: slides along it", std::fabs(p.drawn[kHand][1] - 40.0f) < 1.0f &&
                                               p.deepest <= 0.0f);
            // And up out of it with the player, at once.
            p.jump = 0.0f;
            const float up[3] = {0.0f, 40.0f, 60.0f};
            if (Debug()) {
                for (int i = 1; i <= 20; ++i) {
                    const float t = i / 20.0f;
                    const float at[3] = {0.0f, 40.0f, -20.0f + 80.0f * t};
                    p.Update(at, kForward);
                    std::printf("  rise z %.0f: hand %.1f tip %.1f drawn z %.1f/%.1f planes %d "
                                "rel %u turn %.2f move %.1f\n", at[2], p.HandOff(), p.TipOff(),
                                p.drawn[kHand][2], p.drawn[kTip][2], p.blade.contact().count,
                                p.blade.released(), Angle(p.fix), p.fix.move[2]);
                }
            } else {
                p.Go(side, up, kForward, 20);
            }
            if (!(p.TipOff() < 0.01f && !p.blade.touching()) || !(p.jump < 1.0f)) {
                std::printf("floor %.0f %d: tip off %.2f touching %d jump %.2f planes %d\n",
                            length, updates, p.TipOff(), p.blade.touching() ? 1 : 0, p.jump,
                            p.blade.contact().count);
            }
            Check("floor: comes out with the player", p.TipOff() < 0.01f && !p.blade.touching());
            Check("floor: without a jump", p.jump < 1.0f);
        }
    }
}

// The tip first, at a slope: it turns round the hand more than it moves the hand.
void TestTip() {
    float hands[2] = {0.0f, 0.0f}, tips[2] = {0.0f, 0.0f}, angles[2] = {0.0f, 0.0f};
    const float way[3] = {1.0f, 0.0f, -0.5f};
    for (int n = 0; n < 2; ++n) {
        Player p;
        p.turnLength = n == 0 ? 0.0f : kTurnLength;
        p.world.boxes = {kFloor};
        const float high[3] = {0.0f, 0.0f, 80.0f}, low[3] = {0.0f, 0.0f, 25.0f};
        p.Go(high, low, way, 20);
        Check("tip: never in the floor", p.deepest <= 0.0f);
        hands[n] = p.HandOff();
        tips[n] = p.drawn[kTip][2];
        angles[n] = Angle(p.fix);
    }
    Check("tip: only moved without a turn", angles[0] < 1.0e-4f);
    Check("tip: turns with it", angles[1] > 0.1f);
    Check("tip: the hand stays nearer the player's", hands[1] < 0.6f * hands[0]);
    Check("tip: both rest on the floor", tips[0] < 2.0f && tips[1] < 2.0f);
    std::printf("tip: the hand %.1f cm off when moved, %.1f cm when turned %.0f deg\n",
                hands[0], hands[1], angles[1] * 57.3f);
}

// A thrust into a wall stops the hand: nothing turns.
void TestThrust() {
    Player p;
    p.world.boxes = {{{50.0f, -500.0f, -500.0f}, {150.0f, 500.0f, 500.0f}}};
    const float from[3] = {-80.0f, 0.0f, 100.0f}, to[3] = {10.0f, 0.0f, 100.0f};
    p.Go(from, to, kForward, 30);
    Check("thrust: never in the wall", p.deepest <= 0.0f);
    Check("thrust: the tip is at the wall", p.drawn[kTip][0] > 50.0f - 2.0f);
    Check("thrust: does not turn", Angle(p.fix) < 0.01f);
    Check("thrust: the hand is held back",
          std::fabs(p.drawn[kHand][0] - (50.0f - kRadius[kTip] - (kAlong[kTip] - kAlong[kHand]))) <
              0.5f);
}

// A post thinner than the space between the points, swept across.
void TestPost() {
    for (const int updates : {6, 20}) {
        Player p;
        p.world.boxes = {{{-5.0f, -5.0f, -100.0f}, {5.0f, 5.0f, 300.0f}}};
        p.anchor[0] = -40.0f;  // the shoulder, not in the post
        p.anchor[1] = -60.0f;
        const float from[3] = {-45.0f, -40.0f, 100.0f}, to[3] = {-45.0f, 20.0f, 100.0f};
        if (Debug()) {
            for (int i = 1; i <= updates; ++i) {
                const float t = static_cast<float>(i) / updates;
                const float at[3] = {-45.0f, -40.0f + 60.0f * t, 100.0f};
                p.Update(at, kForward);
                std::printf("  post y %.1f: drawn y hand %.1f p3 %.1f p4 %.1f tip %.1f planes %d "
                            "missed %u rel %u deepest %.1f\n", at[1], p.drawn[kHand][1],
                            p.drawn[3][1], p.drawn[4][1], p.drawn[kTip][1],
                            p.blade.contact().count, p.blade.missed(), p.blade.released(),
                            p.deepest);
                std::printf("    let go: far %u, turned %u, round %u, corner %u\n",
                            p.blade.letGo(0), p.blade.letGo(1), p.blade.letGo(2),
                            p.blade.letGo(3));
                for (int n = 0; n < p.blade.contact().count; ++n) {
                    const Plane& q = p.blade.contact().planes[n];
                    std::printf("    plane z %.1f at %.1f %.1f %.1f out %.0f %.0f %.0f\n",
                                q.local[2], q.at[0], q.at[1], q.at[2], q.out[0], q.out[1],
                                q.out[2]);
                }
            }
        } else {
            p.Go(from, to, kForward, updates);
        }
        Check("post: never through it", p.deepest <= 0.0f);
        Check("post: stopped by it", p.drawn[kTip][1] < -5.0f && p.blade.touching());
    }
    // Faster than the post is thick (27 cm an update): the ray half way finds it.
    Player fast;
    fast.world.boxes = {{{-5.0f, -5.0f, -100.0f}, {5.0f, 5.0f, 300.0f}}};
    fast.anchor[0] = -40.0f;
    fast.anchor[1] = -60.0f;
    const float from[3] = {-45.0f, -40.0f, 100.0f}, to[3] = {-45.0f, 20.0f, 100.0f};
    fast.Go(from, to, kForward, 3);
    Check("post: fast, never through it", fast.deepest <= 0.0f && fast.drawn[kTip][1] < -5.0f);
}

void TestLetGo() {
    // Pushed far into a thick wall: the world never lets it in. It is kept out, and comes
    // back with the player's sword when that is out again.
    Player p;
    p.world.boxes = {{{50.0f, -500.0f, -500.0f}, {400.0f, 500.0f, 500.0f}}};
    const float from[3] = {-80.0f, 0.0f, 100.0f}, to[3] = {60.0f, 0.0f, 100.0f};
    p.Go(from, to, kForward, 60);
    for (int i = 0; i < 90; ++i) {
        p.Update(to, kForward);
        if (Debug() && i % 10 == 0) {
            std::printf("  let go %d: tip off %.1f planes %d released %u why %u %u %u %u %u\n",
                        i, p.TipOff(), p.blade.contact().count, p.blade.released(),
                        p.blade.letGo(0), p.blade.letGo(1), p.blade.letGo(2), p.blade.letGo(3),
                        p.blade.letGo(4));
        }
    }
    Check("let go: not into the wall", p.blade.released() == 0 && p.deepest <= 0.0f);
    Check("let go: kept out, though far", p.TipOff() > kMost && p.blade.kept() > 0 &&
                                              p.blade.touching());
    p.jump = 0.0f;
    p.Go(to, from, kForward, 30);
    Check("let go: back with the player", p.TipOff() < 0.5f && p.deepest <= 0.0f);
    Check("let go: back without a jump", p.jump < 4.0f);

    // A fast swing into a wall that goes on far past it, as in a test at a tree: the tip
    // gets 80 cm past where it stopped in 0.1 s. It stays out.
    Player f;
    f.world.boxes = {{{-500.0f, 40.0f, -500.0f}, {500.0f, 140.0f, 500.0f}}};
    const float hand[3] = {0.0f, 0.0f, 100.0f};
    for (int i = 0; i <= 20; ++i) {
        const float angle = -0.6f + 2.2f * static_cast<float>(i) / 20.0f;  // to 92 deg
        const float way[3] = {std::cos(angle), std::sin(angle), 0.0f};
        f.Update(hand, way);
    }
    for (int i = 0; i < 30; ++i) {
        const float way[3] = {std::cos(1.6f), std::sin(1.6f), 0.0f};
        f.Update(hand, way);
    }
    Check("let go: a fast swing stays out", f.deepest <= 0.0f && f.blade.released() == 0 &&
                                                f.blade.touching());
    std::printf("let go: a swing 92 deg into a wall, held %.0f deg and %.1f cm off\n",
                Angle(f.fix) * 57.3f, f.TipOff());

    // Far deeper than an arm: still held at the wall.
    Player d;
    d.world.boxes = {{{50.0f, -500.0f, -500.0f}, {400.0f, 500.0f, 500.0f}}};
    const float deep[3] = {200.0f, 0.0f, 100.0f};
    d.Go(from, deep, kForward, 90);
    Check("let go: deep in, still out", d.deepest <= 0.0f && d.blade.released() == 0 &&
                                            d.drawn[kTip][0] < 50.0f);

    // Held where the arm could not reach (the shoulder moved away): it starts again from the
    // shoulder, once, and stays out.
    Player a;
    a.world.boxes = {{{50.0f, -500.0f, -500.0f}, {400.0f, 500.0f, 500.0f}}};
    a.Go(from, to, kForward, 60);
    for (int i = 0; i < 40; ++i) {
        a.anchor[0] = -4.0f * static_cast<float>(i);
        a.Update(to, kForward);
    }
    Check("again: started again once", a.blade.letGo(Blade::kAgain) == 1);
    Check("again: never in the wall", a.deepest <= 0.0f && a.drawn[kTip][0] < 50.0f);

    // Off: no change, and a correction that there was glides away.
    Player q;
    q.world.boxes = {kFloor};
    const float high[3] = {0.0f, 0.0f, 60.0f}, low[3] = {0.0f, 0.0f, -10.0f};
    q.Go(high, low, kForward, 20);
    const float before = q.HandOff();
    q.Update(low, kForward, false);
    Check("off: glides, no jump", q.HandOff() > 0.5f * before && q.HandOff() <= before + 0.01f);
    for (int i = 0; i < 90; ++i) {
        q.Update(low, kForward, false);
    }
    Check("off: back at the player's", q.HandOff() < 0.01f && !q.blade.touching());
    Check("off: no planes", q.blade.contact().count == 0);
}

void TestBad() {
    Player p;
    p.world.boxes = {kFloor};
    const float high[3] = {0.0f, 0.0f, 60.0f}, low[3] = {0.0f, 0.0f, -10.0f};
    p.Go(high, low, kForward, 10);
    // A teleport.
    const float far[3] = {5000.0f, 0.0f, 60.0f};
    p.Update(far, kForward);
    Check("bad: a teleport starts again", p.blade.contact().count == 0 && p.TipOff() < 0.01f);
    // Not a number.
    float sword[16];
    Sword(high, kForward, sword);
    sword[13] = std::numeric_limits<float>::quiet_NaN();
    p.blade.Update(p.anchor, sword, p.shape, true, 0.01f, kTurnLength,
                   [&p](const float* a, const float* b, float* at, float* out) {
                       return p.world.Cast(a, b, at, out);
                   });
    Check("bad: not a number starts again", p.blade.contact().count == 0);
    // A surface that cannot be read.
    Player q;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Sword(high, kForward, sword);
    for (int i = 0; i < 3; ++i) {
        q.blade.Update(q.anchor, sword, q.shape, true, 0.01f, kTurnLength,
                       [nan](const float*, const float*, float* at, float* out) {
                           at[0] = at[1] = at[2] = out[0] = out[1] = out[2] = nan;
                           return true;
                       });
    }
    const Correction c = Apply(q.blade.contact(), sword, q.shape, kTurnLength);
    bool finite = true;
    for (int k = 0; k < 3; ++k) {
        finite = finite && std::isfinite(c.turn[k]) && std::isfinite(c.move[k]);
    }
    Check("bad: an unreadable surface gives a place", finite);
    // A bad time step.
    Player r;
    r.Update(high, kForward, true, 0.0f);
    r.Update(high, kForward, true, 2.0f);
    Check("bad: odd steps change nothing", r.TipOff() == 0.0f);
}

// A flat swing round the hand into a wall: the tip meets it first. Turning, the hand stays
// nearer the player's than when it is only moved.
void TestSwing() {
    float hands[2] = {};
    for (int n = 0; n < 2; ++n) {
        Player p;
        p.turnLength = n == 0 ? 0.0f : kTurnLength;
        p.world.boxes = {{{-500.0f, 40.0f, -500.0f}, {500.0f, 140.0f, 500.0f}}};
        const float hand[3] = {0.0f, 0.0f, 100.0f};
        for (int i = 0; i <= 30; ++i) {
            const float angle = -0.3f + 1.1f * static_cast<float>(i) / 30.0f;  // to 46 deg
            const float way[3] = {std::cos(angle), std::sin(angle), 0.0f};
            p.Update(hand, way);
        }
        Check("swing: never in the wall", p.deepest <= 0.0f);
        Check("swing: stopped at it", p.blade.touching() && p.drawn[kTip][1] > 35.0f);
        hands[n] = p.HandOff();
        std::printf("swing: the hand %.1f cm off, the tip %.1f cm (%s)\n", p.HandOff(),
                    p.TipOff(), n == 0 ? "moved" : "turned");
    }
    Check("swing: turned, the hand stays nearer the player's", hands[1] < 0.5f * hands[0]);
}

// Pressed on a table, then off its edge: it glides down, not at once.
void TestEdge() {
    Player p;
    p.world.boxes = {{{-200.0f, -200.0f, -200.0f}, {20.0f, 200.0f, 0.0f}}};
    const float way[3] = {0.0f, 1.0f, 0.0f};
    const float high[3] = {0.0f, -40.0f, 30.0f}, low[3] = {0.0f, -40.0f, -6.0f},
                off[3] = {50.0f, -40.0f, -6.0f};
    p.Go(high, low, way, 10);
    Check("edge: on the table", p.blade.touching() && p.deepest <= 0.0f);
    p.jump = 0.0f;
    p.Go(low, off, way, 25);
    Check("edge: off it, it glides", p.jump < 4.0f);
    for (int i = 0; i < 60; ++i) {
        p.Update(off, way);
        if (Debug() && i % 5 == 0) {
            std::printf("  edge %d: tip off %.2f hand off %.2f touching %d planes %d crossed %u "
                        "kept %u by ray %u\n", i, p.TipOff(), p.HandOff(),
                        p.blade.touching() ? 1 : 0, p.blade.contact().count, p.blade.crossed(),
                        p.blade.kept(), p.blade.byRay());
        }
    }
    Check("edge: then at the player's", p.TipOff() < 0.1f && !p.blade.touching());
}

// Pushed far into a wall, out again, and in again: it stops each time.
void TestThrough() {
    Player p;
    p.world.boxes = {{{50.0f, -500.0f, -500.0f}, {400.0f, 500.0f, 500.0f}}};
    const float from[3] = {-80.0f, 0.0f, 100.0f}, to[3] = {60.0f, 0.0f, 100.0f};
    p.Go(from, to, kForward, 60);
    Check("through: never let in", p.blade.released() == 0 && !p.blade.through());
    p.Go(to, from, kForward, 30);
    for (int i = 0; i < 60; ++i) {
        p.Update(from, kForward);
    }
    Check("through: out again", !p.blade.through() && p.TipOff() < 0.5f);
    p.deepest = -1.0e9f;
    const float near[3] = {-20.0f, 0.0f, 100.0f};
    p.Go(from, near, kForward, 30);
    Check("through: stops again", p.blade.touching() && p.deepest <= 0.0f);
}

// A thing with one side, such as a card of leaves or a thin wall from its back: a ray from
// inside or from behind does not find it. One that the blade's line goes into is still
// kept out by the surface that the ray along the blade met, or the blade waits.
struct OneSided {
    World world;  // its boxes are only found from below (out -Z)
    bool Cast(const float from[3], const float to[3], float at[3], float out[3]) const {
        return to[2] > from[2] && world.Cast(from, to, at, out);
    }
};

void TestOneSided() {
    // A thin sheet (2 cm) above the hand, found only from below. The player raises the sword
    // flat into it from below, and on through it.
    OneSided sheet;
    sheet.world.boxes = {{{-200.0f, -200.0f, 120.0f}, {200.0f, 200.0f, 122.0f}}};
    Blade blade;
    const Shape shape = Straight(kAlong[kHand]);
    const float anchor[3] = {0.0f, -40.0f, 100.0f};
    const float way[3] = {1.0f, 0.0f, 0.2f};
    float deepest = -1.0e9f;
    for (int i = 0; i <= 40; ++i) {
        const float hand[3] = {0.0f, 0.0f, 90.0f + static_cast<float>(i)};
        float sword[16];
        Sword(hand, way, sword);
        blade.Update(anchor, sword, shape, true, 1.0f / 90.0f, kTurnLength,
                     [&sheet](const float* a, const float* b, float* at, float* out) {
                         return sheet.Cast(a, b, at, out);
                     });
        const Correction fix = Apply(blade.contact(), sword, shape, kTurnLength);
        float pivot[3], points[kPoints][3], drawn[kPoints][3];
        ToWorld(shape.local[kHand], sword, pivot);
        for (int n = 0; n < kPoints; ++n) {
            ToWorld(shape.local[n], sword, points[n]);
            Place(fix, pivot, points[n], drawn[n]);
        }
        for (int n = 0; n + 1 < kPoints; ++n) {
            deepest = std::max(deepest, sheet.world.LineDepth(drawn[n], drawn[n + 1]));
        }
    }
    Check("one side: the blade's line stays out of it", deepest <= 0.0f);
    Check("one side: touching it", blade.touching());

    // Tilted up through where the sheet would be, and moved sideways under its edge: the
    // points move level, so only the ray along the blade finds it from below.
    OneSided edge;
    edge.world.boxes = {{{20.0f, 0.0f, 120.0f}, {200.0f, 200.0f, 122.0f}}};
    Blade side;
    const float up[3] = {1.0f, 0.0f, 0.6f};
    deepest = -1.0e9f;
    for (int i = 0; i <= 40; ++i) {
        const float hand[3] = {0.0f, -50.0f + 2.5f * static_cast<float>(i), 100.0f};
        float sword[16];
        Sword(hand, up, sword);
        side.Update(anchor, sword, shape, true, 1.0f / 90.0f, kTurnLength,
                    [&edge](const float* a, const float* b, float* at, float* out) {
                        return edge.Cast(a, b, at, out);
                    });
        const Correction fix = Apply(side.contact(), sword, shape, kTurnLength);
        float pivot[3], points[kPoints][3], drawn[kPoints][3];
        ToWorld(shape.local[kHand], sword, pivot);
        for (int n = 0; n < kPoints; ++n) {
            ToWorld(shape.local[n], sword, points[n]);
            Place(fix, pivot, points[n], drawn[n]);
        }
        for (int n = 0; n + 1 < kPoints; ++n) {
            deepest = std::max(deepest, edge.world.LineDepth(drawn[n], drawn[n + 1]));
        }
    }
    Check("one side: under its edge, the blade's line stays out", deepest <= 0.0f);
    Check("one side: under its edge, held", side.touching() && side.released() == 0);
    std::printf("one side: %u by the ray's own surface, %u waited, %u not found\n",
                side.byRay(), side.crossed(), side.missed());
}

// The pose is newer than the planes: they still keep it out.
void TestNewer() {
    Player p;
    p.world.boxes = {kFloor};
    const float high[3] = {0.0f, 0.0f, 40.0f}, low[3] = {0.0f, 0.0f, -5.0f};
    p.Go(high, low, kForward, 15);
    float deeper[16];
    const float lower[3] = {3.0f, 0.0f, -12.0f};
    Sword(lower, kForward, deeper);
    const Correction c = Apply(p.blade.contact(), deeper, p.shape, kTurnLength);
    float pivot[3];
    ToWorld(p.shape.local[kHand], deeper, pivot);
    float worst = -1.0e9f;
    for (int i = 0; i < kPoints; ++i) {
        float point[3], drawn[3];
        ToWorld(p.shape.local[i], deeper, point);
        Place(c, pivot, point, drawn);
        worst = std::max(worst, p.world.Depth(drawn, p.shape.radius[i] - 0.3f));
    }
    Check("newer: the planes keep a newer place out", worst <= 0.0f);
}

}  // namespace

int main() {
    TestMath();
    TestOpen();
    TestFloor();
    TestTip();
    TestThrust();
    TestPost();
    TestLetGo();
    TestBad();
    TestNewer();
    TestSwing();
    TestEdge();
    TestThrough();
    TestOneSided();
    std::printf("blade_touch: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
