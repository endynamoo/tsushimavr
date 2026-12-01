// Offline checks for hands that stop at solid things (HandTouch.h). Run:
//   build\bin\hand_touch_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

#include "game/HandTouch.h"

using namespace tsv::handtouch;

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

struct Box {
    float low[3], high[3];
};

// Made-up solid boxes. As in the game, a ray that starts inside one does not hit it.
struct World {
    std::vector<Box> boxes;

    bool Cast(const float from[3], const float to[3], float at[3], float out[3]) const {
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

    // How deep any of the points is in a box.
    float Depth(const float points[kPoints][3]) const {
        float most = 0.0f;
        for (const Box& box : boxes) {
            for (int i = 0; i < kPoints; ++i) {
                float in = 1.0e9f;
                for (int k = 0; k < 3; ++k) {
                    in = std::min(in, std::min(points[i][k] - box.low[k],
                                               box.high[k] - points[i][k]));
                }
                most = std::max(most, in);
            }
        }
        return most;
    }
};

// A player whose shoulder is at the origin.
struct Player {
    World world;
    Hand hand;
    float anchor[3] = {0.0f, 0.0f, 0.0f};
    float points[kPoints][3] = {}, drawn[kPoints][3] = {}, last[3] = {};
    float jump = 0.0f;   // the most that the hand was drawn away in one update, beyond the
    float deepest = 0.0f;  // player's own move; and the deepest that a point has been
    bool known = false;
    float lastWrist[3] = {};

    float thumb[3] = {0.0f, 0.0f, 0.0f};  // 0: across the fingers, and as level as it can be

    void Update(const float wrist[3], const float fingers[3], bool active = true,
                float dt = 1.0f / 72.0f) {
        float across[3] = {thumb[0], thumb[1], thumb[2]};
        if (Dot(across, across) == 0.0f) {
            across[0] = -fingers[1];
            across[1] = fingers[0];
            if (Dot(across, across) < 0.01f) {
                across[1] = 1.0f;  // the fingers point up
            }
            const float length = std::sqrt(Dot(across, across));
            across[0] /= length;
            across[1] /= length;
        }
        for (int i = 0; i < kPoints; ++i) {
            for (int k = 0; k < 3; ++k) {
                points[i][k] = wrist[k] + fingers[k] * kAlong[i] + across[k] * kAcross[i];
            }
        }
        hand.Update(anchor, points, active, dt,
                    [this](const float* a, const float* b, float* at, float* out) {
                        return world.Cast(a, b, at, out);
                    });
        float off[3];
        Apply(hand.contact(), points, off);
        float moved = 0.0f, own = 0.0f;
        for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < kPoints; ++i) {
                drawn[i][k] = points[i][k] + off[k];
            }
            moved += (drawn[0][k] - last[k]) * (drawn[0][k] - last[k]);
            own += (wrist[k] - lastWrist[k]) * (wrist[k] - lastWrist[k]);
            last[k] = drawn[0][k];
            lastWrist[k] = wrist[k];
        }
        if (known) {
            jump = std::max(jump, std::sqrt(moved) - std::sqrt(own));
        }
        known = true;
        if (active) {
            deepest = std::max(deepest, world.Depth(drawn));
        }
    }

    // Moves the wrist in a straight line.
    void Go(const float from[3], const float to[3], const float fingers[3], int updates,
            bool active = true) {
        for (int i = 1; i <= updates; ++i) {
            const float t = static_cast<float>(i) / updates;
            const float at[3] = {from[0] + (to[0] - from[0]) * t,
                                 from[1] + (to[1] - from[1]) * t,
                                 from[2] + (to[2] - from[2]) * t};
            Update(at, fingers, active);
        }
    }

    float Off() const {
        const float d[3] = {drawn[0][0] - points[0][0], drawn[0][1] - points[0][1],
                            drawn[0][2] - points[0][2]};
        return std::sqrt(Dot(d, d));
    }
};

const Box kWall = {{50.0f, -500.0f, -500.0f}, {80.0f, 500.0f, 500.0f}};
const float kForward[3] = {1.0f, 0.0f, 0.0f};
const float kUp[3] = {0.0f, 0.0f, 1.0f};
const float kLeft[3] = {0.0f, 1.0f, 0.0f};

void TestWall() {
    const float* ways[3] = {kForward, kUp, kLeft};
    for (const float* fingers : ways) {
        for (const float depth : {5.0f, 20.0f, 45.0f}) {
            for (const int updates : {4, 20, 100}) {
                Player p;
                p.world.boxes = {kWall};
                const float start[3] = {15.0f, 5.0f, -10.0f};
                const float end[3] = {50.0f + depth - fingers[0] * 17.0f, 15.0f, 5.0f};
                p.Go(start, end, fingers, updates);
                float gap = 1.0e9f;
                for (int i = 0; i < kPoints; ++i) {
                    gap = std::min(gap, 50.0f - p.drawn[i][0] - kRadius[i]);
                }
                Check("wall: the hand is against it", std::fabs(gap) < 0.1f);
                Check("wall: never inside it", p.deepest <= 0.0f);
                Check("wall: follows the player along it",
                      std::fabs(p.drawn[0][1] - end[1]) < 0.1f &&
                          std::fabs(p.drawn[0][2] - end[2]) < 0.1f);
                // Along the wall, then out again.
                const float side[3] = {end[0], end[1] - 60.0f, end[2] + 20.0f};
                p.Go(end, side, fingers, 40);
                Check("wall: slides along it", std::fabs(p.drawn[0][1] - side[1]) < 0.1f &&
                                                   p.deepest <= 0.0f && p.hand.touching());
                p.jump = 0.0f;
                p.Go(side, start, fingers, 60);
                Check("wall: comes out with the player", p.Off() < 0.01f &&
                                                             !p.hand.touching());
                Check("wall: without a jump", p.jump < 0.5f);
                Check("wall: was not let go", p.hand.released() == 0);
            }
        }
    }

    // Held still against it, with a little noise: the drawn hand does not shake.
    Player still;
    still.world.boxes = {kWall};
    const float a[3] = {10.0f, 0.0f, 0.0f}, b[3] = {70.0f, 0.0f, 0.0f};
    still.Go(a, b, kUp, 40);
    float low = 1.0e9f, high = -1.0e9f;
    for (int i = 0; i < 200; ++i) {
        const float noisy[3] = {70.0f + 0.3f * static_cast<float>(i % 3), 0.0f, 0.0f};
        still.Update(noisy, kUp);
        low = std::min(low, still.drawn[0][0]);
        high = std::max(high, still.drawn[0][0]);
    }
    Check("wall: does not shake", high - low < 0.02f);

    // Turned against it: the fingertips stay out.
    for (int i = 0; i <= 60; ++i) {
        const float angle = 1.5707963f * static_cast<float>(i) / 60.0f;
        const float turned[3] = {std::sin(angle), 0.0f, std::cos(angle)};
        const float wrist[3] = {45.0f, 0.0f, 0.0f};
        still.Update(wrist, turned);
    }
    Check("wall: turning the hand keeps the fingers out", still.deepest <= 0.0f);

    // The pose's newer place is up to 8 cm further on.
    Player late;
    late.world.boxes = {kWall};
    const float c[3] = {30.0f, 0.0f, 0.0f}, d[3] = {42.0f, 0.0f, 0.0f};
    late.Go(c, d, kUp, 10);
    float newer[kPoints][3], off[3];
    for (int i = 0; i < kPoints; ++i) {
        for (int k = 0; k < 3; ++k) {
            newer[i][k] = late.points[i][k] + (k == 0 ? 11.0f : 0.0f);
        }
    }
    Apply(late.hand.contact(), newer, off);
    Check("wall: a newer place stays out too", newer[0][0] + off[0] <= 46.1f);
}

// With the edge of the palm first, the edge stops it, and not the middle.
void TestEdge() {
    for (const float way : {1.0f, -1.0f}) {  // the thumb's side, and the other one
        for (const int updates : {4, 20, 100}) {
            Player p;
            p.world.boxes = {kWall};
            p.thumb[0] = way;
            const float start[3] = {15.0f, 0.0f, 0.0f}, end[3] = {65.0f, 0.0f, 0.0f};
            p.Go(start, end, kUp, updates);
            Check("edge: its edge is against the wall",
                  std::fabs(50.0f - p.drawn[0][0] - 3.6f - 1.8f) < 0.1f && p.deepest <= 0.0f);
            p.jump = 0.0f;
            p.Go(end, start, kUp, 60);
            Check("edge: comes out again", p.Off() < 0.01f && p.jump < 0.5f);
        }
    }
    // A post that is beside the middle of the palm, and not beside its edge.
    Player post;
    post.world.boxes = {{{40.0f, 3.0f, -200.0f}, {50.0f, 4.2f, 200.0f}}};
    post.thumb[1] = 1.0f;
    const float from[3] = {15.0f, 0.0f, 0.0f}, to[3] = {60.0f, 0.0f, 0.0f};
    post.Go(from, to, kUp, 60);
    Check("edge: a post that only its edge meets stops it",
          post.drawn[0][0] < 39.0f && post.deepest <= 0.0f);
}

void TestCorner() {
    Player p;
    p.world.boxes = {kWall, {{-500.0f, 30.0f, -500.0f}, {500.0f, 60.0f, 500.0f}},
                     {{-500.0f, -500.0f, -60.0f}, {500.0f, 500.0f, -30.0f}}};
    const float a[3] = {10.0f, 0.0f, 0.0f}, b[3] = {65.0f, 45.0f, -45.0f};
    p.Go(a, b, kForward, 50);
    Check("corner: never inside", p.deepest <= 0.0f);
    // The edge of the palm is against the wall at 30: 3.6 cm to the side, and 1.8 thick.
    Check("corner: in the corner", p.drawn[2][0] > 47.0f &&
                                       std::fabs(p.drawn[0][1] - 24.6f) < 0.15f &&
                                       p.drawn[0][2] < -25.0f);
    p.jump = 0.0f;
    p.Go(b, a, kForward, 50);
    for (int i = 0; i < 60; ++i) {  // the last of the glide
        p.Update(a, kForward);
    }
    Check("corner: comes out", p.Off() < 0.01f && p.jump < 0.5f);
}

void TestPost() {
    const Box post = {{40.0f, -5.0f, -200.0f}, {50.0f, 5.0f, 200.0f}};
    // Straight at it: stops in front.
    Player front;
    front.world.boxes = {post};
    const float a[3] = {15.0f, 0.0f, 0.0f}, b[3] = {65.0f, 0.0f, 0.0f};
    front.Go(a, b, kUp, 40);
    Check("post: stops in front", front.drawn[0][0] < 36.1f && front.deepest <= 0.0f);
    // Then to its side, where nothing is in the way: back to the player, smoothly.
    const float c[3] = {65.0f, 40.0f, 0.0f};
    front.jump = 0.0f;
    front.Go(b, c, kUp, 60);
    for (int i = 0; i < 60; ++i) {
        front.Update(c, kUp);
    }
    Check("post: comes back past it", front.Off() < 0.1f);
    Check("post: glides and does not jump", front.jump < 6.0f);

    // Round it: the hand gets behind, and is not pulled to the front.
    Player round;
    round.world.boxes = {post};
    const float s[3] = {15.0f, 25.0f, 0.0f}, e[3] = {65.0f, 25.0f, 0.0f};
    const float behind[3] = {65.0f, 0.0f, 0.0f};
    round.Go(a, s, kUp, 20);
    round.Go(s, e, kUp, 30);
    round.Go(e, behind, kUp, 30);
    Check("post: reaches round it", round.Off() < 0.01f && round.deepest <= 0.0f);
}

void TestLetGo() {
    Player p;
    p.world.boxes = {kWall};
    const float a[3] = {20.0f, 0.0f, 0.0f}, b[3] = {140.0f, 0.0f, 0.0f};
    p.Go(a, b, kUp, 120);
    Check("let go: after 60 cm", p.hand.released() >= 1);
    for (int i = 0; i < 60; ++i) {
        p.Update(b, kUp);
    }
    Check("let go: comes to the player", p.Off() < 0.1f);
    Check("let go: glides", p.jump < 12.0f);

    // Turned off while it touches.
    Player off;
    off.world.boxes = {kWall};
    const float c[3] = {80.0f, 0.0f, 0.0f};
    off.Go(a, c, kUp, 60);
    Check("off: was touching", off.Off() > 25.0f);
    off.jump = 0.0f;
    for (int i = 0; i < 60; ++i) {
        off.Update(c, kUp, false);
    }
    Check("off: comes to the player", off.Off() < 0.1f && !off.hand.touching());
    Check("off: glides", off.jump < 8.0f);
}

void TestBad() {
    Player p;
    p.world.boxes = {kWall};
    const float a[3] = {20.0f, 0.0f, 0.0f}, b[3] = {70.0f, 0.0f, 0.0f};
    p.Go(a, b, kUp, 30);
    p.world.boxes.push_back({{-500.0f, 2000.0f, -500.0f}, {500.0f, 2100.0f, 500.0f}});
    p.anchor[1] = 5000.0f;
    const float far_[3] = {20.0f, 5000.0f, 0.0f};
    p.Update(far_, kUp);
    Check("bad: a teleport starts again", p.Off() == 0.0f && !p.hand.touching() &&
                                              p.hand.released() == 0);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float bad[3] = {nan, 0.0f, 0.0f};
    p.hand.Update(p.anchor, p.points, true, nan,
                  [](const float*, const float*, float*, float*) { return true; });
    Check("bad: a bad time does nothing", p.hand.contact().count == 0);
    p.Update(bad, kUp);
    Check("bad: an unreadable hand does nothing", p.hand.contact().count == 0);
    // Surfaces that cannot be read are left out.
    Hand hand;
    float points[kPoints][3] = {
        {30, 0, 0}, {30, 0, 9}, {30, 0, 17}, {30, 3.6f, 8.5f}, {30, -3.6f, 8.5f}};
    const float anchor[3] = {0.0f, 0.0f, 0.0f};
    hand.Update(anchor, points, true, 0.01f,
                [nan](const float*, const float*, float* at, float* out) {
                    at[0] = at[1] = at[2] = out[0] = out[1] = out[2] = nan;
                    return true;
                });
    bool finite = true;
    float off[3];
    Apply(hand.contact(), points, off);
    for (const float v : off) {
        finite = finite && std::isfinite(v);
    }
    Check("bad: an unreadable surface gives a place", finite);
    Player open;
    const float start[3] = {10.0f, 0.0f, 0.0f};
    open.Go(start, b, kForward, 30);
    Check("bad: nothing near, nothing moves", open.Off() == 0.0f);
}

}  // namespace

int main() {
    TestWall();
    TestEdge();
    TestCorner();
    TestPost();
    TestLetGo();
    TestBad();
    std::printf("hand_touch: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
