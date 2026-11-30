// Offline checks for room scale (RoomFollow.h). Run:
//   build\bin\room_follow_selftest.exe

#include <cmath>
#include <cstdio>
#include <limits>

#include "game/CameraMath.h"
#include "game/RoomFollow.h"

using namespace tsv::roomfollow;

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

bool Near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

// A made-up game: Jin, the player's neck in the world, and a wall at X.
struct World {
    Follow follow;
    Mover mover;
    float jin[2] = {0.0f, 0.0f};
    float asked[2] = {0.0f, 0.0f};  // added to his position, and answered next update
    float wall = 1.0e9f;
    double furthest = -1.0e9;

    // One update of the game, with the player's neck at `x`, `y` and this much lower.
    void Update(float x, float y, float drop, bool allowed, float dt) {
        const float offset[3] = {x - jin[0], y - jin[1], -drop};
        float left[2], add[2];
        follow.Update(offset, allowed, left);
        float next[2] = {jin[0], jin[1]};
        next[0] = std::fmin(next[0], wall);  // the game moves him back out of the wall
        mover.Update(jin, next, left, dt, add);
        jin[0] = next[0] + add[0];
        jin[1] = next[1] + add[1];
        furthest = std::fmax(furthest, jin[0]);
    }
};

void TestFollow() {
    for (const float rate : {60.0f, 144.0f}) {
        for (const float angle : {0.0f, 1.0f, 2.5f, 4.4f}) {
            const float x = 60.0f * std::cos(angle), y = 60.0f * std::sin(angle);
            World w;
            float before = 60.0f;
            bool steady = true;
            for (int i = 0; i < static_cast<int>(1.5f * rate); ++i) {
                w.Update(x, y, 0.0f, true, 1.0f / rate);
                const float left = std::hypot(x - w.jin[0], y - w.jin[1]);
                steady = steady && left <= before + 0.001f;
                before = left;
            }
            Check("follow: Jin comes under the player", before <= kStop + 0.01f);
            Check("follow: never goes past", steady);
            Check("follow: then stops", !w.follow.following());
            Check("follow: the total is how far he moved",
                  Near(w.mover.total()[0], w.jin[0], 0.01) &&
                      Near(w.mover.total()[1], w.jin[1], 0.01));
        }
    }

    World small;
    for (int i = 0; i < 300; ++i) {
        small.Update(kStart - 1.0f, 0.0f, 0.0f, true, 1.0f / 72.0f);
    }
    Check("follow: a small move is not a step", small.jin[0] == 0.0f);

    // A lean lowers the neck, and a step does not.
    for (const float lean : {20.0f, 27.0f, 34.0f}) {
        World w;
        for (int i = 0; i < 300; ++i) {
            w.Update(lean, 0.0f, LeanDrop(lean), true, 1.0f / 72.0f);
        }
        Check("follow: a lean does not move him", w.jin[0] == 0.0f);
        World step;
        for (int i = 0; i < 300; ++i) {
            step.Update(lean, 0.0f, 0.0f, true, 1.0f / 72.0f);
        }
        Check("follow: a step that far does", step.jin[0] > lean - kStop - 0.01f);
    }
    // Walking makes the neck go up and down a little. That is not a lean.
    World bob;
    for (int i = 0; i < 300; ++i) {
        bob.Update(10.0f, 0.0f, 2.5f, true, 1.0f / 72.0f);
    }
    Check("follow: a small step with a small drop is still a step",
          bob.jin[0] > 10.0f - kStop - 0.01f);
    World far_;
    for (int i = 0; i < 300; ++i) {
        far_.Update(60.0f, 0.0f, 40.0f, true, 1.0f / 72.0f);
    }
    Check("follow: crouching and walking further than a lean moves him",
          far_.jin[0] > 60.0f - kStop - 0.01f);

    // Walking across a room at 1.4 m/s: he keeps up, and only stays a little behind.
    World walk;
    float most = 0.0f;
    for (int i = 0; i < 144; ++i) {
        const float x = 140.0f * static_cast<float>(i) / 72.0f;
        walk.Update(x, 0.0f, 0.0f, true, 1.0f / 72.0f);
        most = std::fmax(most, x - walk.jin[0]);
    }
    Check("follow: keeps up with walking", most < 14.0f);

    // Not allowed (the stick, riding, climbing and so on): stops at once.
    World stop;
    for (int i = 0; i < 10; ++i) {
        stop.Update(60.0f, 0.0f, 0.0f, true, 1.0f / 72.0f);
    }
    const float at = stop.jin[0];
    for (int i = 0; i < 50; ++i) {
        stop.Update(60.0f, 0.0f, 0.0f, false, 1.0f / 72.0f);
    }
    Check("follow: had started", at > 1.0f && at < 60.0f);
    Check("follow: stops when it is not allowed", stop.jin[0] == at);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float bad[3] = {nan, 0.0f, 0.0f};
    float out[2];
    Follow follow;
    follow.Update(bad, true, out);
    Check("follow: an unreadable place does nothing",
          !follow.following() && out[0] == 0.0f && out[1] == 0.0f);
}

void TestWall() {
    for (const float rate : {60.0f, 144.0f}) {
        World w;
        w.wall = 30.0f;
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            w.Update(80.0f, 0.0f, 0.0f, true, 1.0f / rate);
        }
        Check("wall: he stays on this side", w.jin[0] <= 30.01f && w.furthest < 35.1);
        Check("wall: he stops pushing", w.mover.blocked());
        Check("wall: what the game took back does not count",
              Near(w.mover.total()[0], w.jin[0], 0.01));
        const float added = w.mover.added();
        for (int i = 0; i < 200; ++i) {
            w.Update(80.0f, 0.0f, 0.0f, true, 1.0f / rate);
        }
        Check("wall: and adds nothing more", w.mover.added() == added);
        // Along the wall instead.
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            w.Update(30.0f, 60.0f, 0.0f, true, 1.0f / rate);
        }
        Check("wall: he can go along it", w.jin[1] > 60.0f - kStop - 0.01f);
        // Back, and toward it again.
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            w.Update(-40.0f, 60.0f, 0.0f, true, 1.0f / rate);
        }
        Check("wall: he can go away from it", w.jin[0] < -40.0f + kStop + 0.01f);
        Check("wall: the total is still right", Near(w.mover.total()[0], w.jin[0], 0.02) &&
                                                    Near(w.mover.total()[1], w.jin[1], 0.02));
    }
}

void TestLimits() {
    Mover mover;
    const float now[2] = {0.0f, 0.0f};
    const float left[2] = {500.0f, 0.0f};
    float out[2];
    mover.Update(now, now, left, 0.05f, out);
    Check("limits: one update", Near(out[0], kMostStep, 0.001));
    mover.Update(now, now, left, 1.0f, out);
    Check("limits: nothing after a pause", out[0] == 0.0f);
    const float jumped[2] = {300.0f, 0.0f};
    mover.Update(now, jumped, left, 0.01f, out);
    Check("limits: nothing on a teleport", out[0] == 0.0f);
    Mover slow;
    slow.Update(now, now, left, 0.01f, out);
    Check("limits: the speed", Near(out[0], kMostSpeed * 0.01, 0.001));

    // A teleport straight after a step is not a push back.
    Mover moved;
    moved.Update(now, now, left, 0.01f, out);
    const double total = moved.total()[0];
    const float away[2] = {-300.0f, 0.0f};
    moved.Update(now, away, left, 0.01f, out);
    Check("limits: a teleport is not a push back", moved.total()[0] == total);
}

// When Jin moves, the room's centre has to move the same way, or the view jumps.
void TestRoom() {
    using namespace tsv::cameramath;
    for (const float yaw : {0.0f, 0.9f, -2.2f}) {
        for (const float facing : {0.0f, 1.3f, 3.0f}) {
            HeadSample head;
            head.position[0] = 0.4f;
            head.position[1] = 1.7f;
            head.position[2] = -0.8f;
            Recenter centre;
            centre.position[0] = 0.1f;
            centre.position[1] = 1.6f;
            centre.position[2] = 0.2f;
            centre.yaw = yaw;
            float base[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, 200, 300, 1};
            float before[16], after[16];
            ComposeView(base, facing, head, centre, before);
            const double move[2] = {37.0, -21.0};
            float room[3];
            WorldToRoom(move, facing - yaw, room);
            for (int i = 0; i < 3; ++i) {
                centre.position[i] += room[i];
            }
            base[12] += static_cast<float>(move[0]);
            base[13] += static_cast<float>(move[1]);
            ComposeView(base, facing, head, centre, after);
            bool same = true;
            for (int i = 0; i < 16; ++i) {
                same = same && Near(before[i], after[i], 0.002);
            }
            Check("room: the view does not move with Jin", same);
        }
    }
}

}  // namespace

int main() {
    TestFollow();
    TestWall();
    TestLimits();
    TestRoom();
    std::printf("room_follow: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
