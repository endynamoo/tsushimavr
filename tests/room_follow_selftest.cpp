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

// ---- Strict room scale (UpdateStrict, LeadExcess) ----

// A made-up game for the strict mode. The player's neck `p` is where it has moved in the room
// (world axes, cm). The camera measures its lead over Jin's neck as the room has it: what the
// mover has really moved him (`seen`, its total) and what the lead dropped (`dropped`) are
// taken out; that is the view's own bookkeeping (CameraProbe's recentre). The game then moves
// him by the stick (`stickStep` an update), keeps him on this side of a wall at x = `wall`
// (only what it checks, his own step: our add comes after, and it pushes him out of the wall
// in the next update), and the mover adds the room's share.
struct StrictWorld {
    Mover mover;
    float jin[2] = {0.0f, 0.0f};
    float wall = 1.0e9f;
    float wallY = 1.0e9f;  // a second wall, at y, for a corner
    float stickStep[2] = {0.0f, 0.0f};
    float bump = 0.0f;  // the game's own move of him along X, once
    double dropped[2] = {0.0, 0.0};
    float lead = 10.0f;
    float lean[2] = {0.0f, 0.0f};  // as the camera measured it last
    float view[2] = {0.0f, 0.0f};  // Jin plus the lead: where the view is across the floor
    double seen[2] = {0.0, 0.0};

    void Camera(const float p[2]) {
        seen[0] = mover.total()[0];
        seen[1] = mover.total()[1];
        lean[0] = static_cast<float>(p[0] - seen[0] - dropped[0]);
        lean[1] = static_cast<float>(p[1] - seen[1] - dropped[1]);
        if (mover.blocked()) {  // StrictLeadExcess, heading +X
            float excess[2];
            LeadExcess(lean, 0.0f, lead, 5.0f, lead, excess);
            dropped[0] += excess[0];
            dropped[1] += excess[1];
            lean[0] -= excess[0];
            lean[1] -= excess[1];
        }
        view[0] = jin[0] + lean[0];
        view[1] = jin[1] + lean[1];
    }
    void Game(float dt, bool fresh = true) {
        float next[2] = {jin[0] + stickStep[0] + bump, jin[1] + stickStep[1]};
        bump = 0.0f;
        // The game's own collision: out of the wall (our last add included), and its own step
        // stopped at it.
        next[0] = std::fmin(next[0], wall);
        next[1] = std::fmin(next[1], wallY);
        const bool stick = stickStep[0] != 0.0f || stickStep[1] != 0.0f;
        float add[2];
        mover.UpdateStrict(jin, next, lean, seen, fresh, stick, dt, add);
        jin[0] = next[0] + add[0];
        jin[1] = next[1] + add[1];
    }
    void Update(const float p[2], float dt) {
        Camera(p);
        Game(dt);
    }
};

void TestStrictSettings() {
    const Settings d = Parse("");
    Check("strict: the default (an empty file)", d.strict && Near(d.lead, 10.0, 1e-6));
    Check("strict: legacy", !Parse("legacy\n").strict && !Parse("LEGACY 1").strict);
    Check("strict: legacy 0 is strict", Parse("legacy 0").strict);
    Check("strict: strict 0 is legacy", !Parse("strict 0").strict);
    Check("strict: words", Parse("# a comment\nstrict\n").strict && !Parse("strict # no\nlegacy").strict);
    Check("strict: lead", Near(Parse("lead 14").lead, 14.0, 1e-6) &&
                              Near(Parse("lead: 50").lead, 30.0, 1e-6) &&
                              Near(Parse("lead 1").lead, 4.0, 1e-6));
    Check("strict: lead with legacy", !Parse("legacy\nlead 12").strict &&
                                          Near(Parse("legacy\nlead 12").lead, 12.0, 1e-6));
}

void TestStrictFollow() {
    for (const float rate : {72.0f, 90.0f, 156.0f}) {
        const float dt = 1.0f / rate;
        // No dead zone: a 2 cm move is followed all the way, at once.
        StrictWorld small;
        const float two[2] = {2.0f, 0.0f};
        small.Update(two, dt);
        Check("strict: a 2 cm move, in one update", Near(small.jin[0], 2.0, 0.01));
        small.Update(two, dt);
        small.Update(two, dt);
        Check("strict: and it stays there", Near(small.jin[0], 2.0, 0.01) &&
                                               Near(small.mover.total()[0], 2.0, 0.01));
        const float tiny[2] = {0.3f, -0.2f};
        StrictWorld sway;
        for (int i = 0; i < 10; ++i) sway.Update(tiny, dt);
        Check("strict: even a 3 mm sway", Near(sway.jin[0], 0.3, 0.03) &&
                                             Near(sway.jin[1], -0.2, 0.03));

        // Walking across the room at 1.4 m/s, and turning: the lag is one update's walk.
        StrictWorld walk;
        LagStats lag;
        for (int i = 0; i < static_cast<int>(3.0f * rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {140.0f * t, 30.0f * std::sin(2.0f * t)};
            walk.Camera(p);
            if (i > 0) lag.Add(std::hypot(walk.lean[0], walk.lean[1]));
            walk.Game(dt);
        }
        const float oneUpdate = 153.0f * dt;  // the walk's fastest: 140 forward, 60 across
        Check("strict: walking, the lag is one update at most", lag.most() <= oneUpdate + 0.01f);
        Check("strict: walking at 156 updates, under 1 cm",
              rate < 150.0f || lag.most() < 1.0f);
        Check("strict: the total is how far he moved",
              Near(walk.mover.total()[0], walk.jin[0], 0.01) &&
                  Near(walk.mover.total()[1], walk.jin[1], 0.01));

        // Standing still after the walk: none left.
        const float stop[2] = {140.0f * 3.0f, 0.0f};
        for (int i = 0; i < 5; ++i) walk.Update(stop, dt);
        walk.Camera(stop);
        Check("strict: under the player when still", std::hypot(walk.lean[0], walk.lean[1]) < 0.05f);
    }

    // Two game updates for one image: each ask is moved once, not twice.
    StrictWorld twice;
    const float p[2] = {5.0f, 0.0f};
    twice.Camera(p);
    twice.Game(1.0f / 144.0f);
    twice.Game(1.0f / 144.0f);
    Check("strict: two updates, no overshoot", Near(twice.jin[0], 5.0, 0.01));

    // An old ask moves nothing.
    StrictWorld stale;
    stale.Camera(p);
    stale.Game(1.0f / 72.0f, false);
    Check("strict: an old ask moves nothing", stale.jin[0] == 0.0f);

    // A catch-up (after a pair let go): at most kStrictMostSpeed.
    StrictWorld catchUp;
    const float far_[2] = {60.0f, 0.0f};
    catchUp.Update(far_, 0.01f);
    Check("strict: a catch-up's speed", Near(catchUp.jin[0], kStrictMostSpeed * 0.01, 0.01));
    for (int i = 0; i < 30; ++i) catchUp.Update(far_, 0.01f);
    Check("strict: and it gets there", Near(catchUp.jin[0], 60.0, 0.01));

    // A pause, a teleport: nothing.
    Mover m;
    const float now[2] = {0.0f, 0.0f}, ask[2] = {5.0f, 0.0f};
    const double total[2] = {0.0, 0.0};
    float out[2];
    m.UpdateStrict(now, now, ask, total, true, false, 0.5f, out);
    Check("strict: nothing after a pause", out[0] == 0.0f);
    const float jumped[2] = {300.0f, 0.0f};
    m.UpdateStrict(now, jumped, ask, total, true, false, 0.01f, out);
    Check("strict: nothing on a teleport", out[0] == 0.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float bad[2] = {nan, 0.0f};
    m.UpdateStrict(now, now, bad, total, true, false, 0.01f, out);
    Check("strict: an unreadable ask moves nothing", out[0] == 0.0f && out[1] == 0.0f);
}

void TestStrictStick() {
    for (const float rate : {72.0f, 156.0f}) {
        const float dt = 1.0f / rate;
        // The stick runs him at 5 m/s; the player stands still: nothing added, no wall.
        StrictWorld run;
        run.stickStep[0] = 500.0f * dt;
        const float still[2] = {0.0f, 0.0f};
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) run.Update(still, dt);
        Check("stick: standing still adds nothing", std::fabs(run.mover.total()[0]) < 0.01 &&
                                                       run.mover.added() < 0.01f);
        Check("stick: no wall", !run.mover.blocked() && run.mover.pushed() < 0.01f);
        // The player steps aside while it runs him: the step is added on top.
        float most = 0.0f;
        for (int i = 0; i < static_cast<int>(rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float side[2] = {0.0f, std::fmin(40.0f, 80.0f * t)};
            run.Camera(side);
            most = std::fmax(most, std::fabs(run.lean[1]));
            run.Game(dt);
        }
        Check("stick: a step aside, followed on top", Near(run.mover.total()[1], 40.0, 0.05));
        Check("stick: with the lag of one update", most <= 80.0f * dt + 0.01f);
        Check("stick: still no wall", !run.mover.blocked());
        // Running backwards against the player's forward step is not a wall either.
        StrictWorld back;
        back.stickStep[0] = -400.0f * dt;
        for (int i = 0; i < static_cast<int>(rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float fwd[2] = {std::fmin(30.0f, 60.0f * t), 0.0f};
            back.Update(fwd, dt);
        }
        Check("stick: his run against the player's step is not a wall",
              !back.mover.blocked() && Near(back.mover.total()[0], 30.0, 0.05));
    }
}

void TestStrictWall() {
    for (const float rate : {72.0f, 156.0f}) {
        const float dt = 1.0f / rate;
        StrictWorld w;
        w.wall = 30.0f;
        float furthest = 0.0f, mostView = -1.0e9f;
        // The player walks 50 cm past the wall.
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {std::fmin(80.0f, 100.0f * t), 0.0f};
            w.Update(p, dt);
            furthest = std::fmax(furthest, w.jin[0]);
            mostView = std::fmax(mostView, w.view[0]);
        }
        // Into it by no more than about one update's walk, for an update or two.
        Check("wall (strict): he stays on this side",
              w.jin[0] <= 30.01f && furthest < 30.0f + 100.0f * dt + 1.0f);
        Check("wall (strict): blocked", w.mover.blocked());
        Check("wall (strict): the view stops at the lead", mostView <= 30.0f + w.lead + 3.0f &&
                                                             w.view[0] <= 30.0f + w.lead + 0.01f);
        Check("wall (strict): the rest was dropped", w.dropped[0] > 35.0);
        const float added = w.mover.added();
        const float stay[2] = {80.0f, 0.0f};
        float deepest = 0.0f;
        for (int i = 0; i < 100; ++i) {
            w.Update(stay, dt);
            deepest = std::fmax(deepest, w.jin[0]);
        }
        // Only a half-cm try every kStrictProbe s.
        Check("wall (strict): nothing more into it but its tries",
              w.mover.added() - added <= kStrictProbeStep * (100.0f * dt / kStrictProbe + 1.0f) &&
                  deepest <= 30.0f + kStrictProbeStep + 0.01f && w.mover.blocked());
        // Along the wall: he slides.
        for (int i = 0; i < static_cast<int>(rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {80.0f, std::fmin(40.0f, 60.0f * t)};
            w.Update(p, dt);
        }
        Check("wall (strict): he slides along it", w.jin[1] > 39.0f && w.jin[0] <= 30.01f);
        // Back from it: the view moves at once, and then he follows.
        const float before = w.view[0];
        const float backStep[2] = {79.0f, 40.0f};
        w.Update(backStep, dt);
        Check("wall (strict): stepping back moves the view at once",
              Near(w.view[0], before - 1.0f, 0.05));
        for (int i = 0; i < static_cast<int>(rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {79.0f - std::fmin(60.0f, 80.0f * t), 40.0f};
            w.Update(p, dt);
        }
        const float home[2] = {19.0f, 40.0f};
        for (int i = 0; i < 5; ++i) w.Update(home, dt);
        Check("wall (strict): free again", !w.mover.blocked());
        w.Camera(home);
        Check("wall (strict): under the player again", std::hypot(w.lean[0], w.lean[1]) < 0.05f);
        Check("wall (strict): the total is still right",
              Near(w.mover.total()[0], w.jin[0], 0.05) && Near(w.mover.total()[1], w.jin[1], 0.05));
    }
}

// A corner: walls at x = 30 and y = 20, the player walking past both.
void TestStrictCorner() {
    for (const float rate : {72.0f, 156.0f}) {
        const float dt = 1.0f / rate;
        StrictWorld w;
        w.wall = 30.0f;
        w.wallY = 20.0f;
        float furthest[2] = {0.0f, 0.0f};
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {std::fmin(80.0f, 80.0f * t), std::fmin(80.0f, 100.0f * t)};
            w.Update(p, dt);
            furthest[0] = std::fmax(furthest[0], w.jin[0]);
            furthest[1] = std::fmax(furthest[1], w.jin[1]);
        }
        Check("corner: in it", Near(w.jin[0], 30.0, 0.05) && Near(w.jin[1], 20.0, 0.05));
        Check("corner: never far into either wall",
              furthest[0] < 30.0f + 100.0f * dt + 1.0f && furthest[1] < 20.0f + 130.0f * dt + 1.0f);
        const float added = w.mover.added();
        const float stay[2] = {80.0f, 80.0f};
        for (int i = 0; i < 100; ++i) w.Update(stay, dt);
        Check("corner: nothing more into it", w.mover.added() - added < 0.05f);
        // Back out of the corner: free, and under the player again.
        for (int i = 0; i < static_cast<int>(2.0f * rate); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float p[2] = {80.0f - std::fmin(90.0f, 90.0f * t), 80.0f - std::fmin(110.0f, 110.0f * t)};
            w.Update(p, dt);
        }
        const float home[2] = {-10.0f, -30.0f};
        for (int i = 0; i < 5; ++i) w.Update(home, dt);
        w.Camera(home);
        Check("corner: free again", !w.mover.blocked());
        Check("corner: under the player again", std::hypot(w.lean[0], w.lean[1]) < 0.05f);
    }
}

// A wall that goes (a door, someone who stood in the way): its next try finds it gone.
void TestStrictWallGone() {
    const float dt = 1.0f / 90.0f;
    StrictWorld w;
    w.wall = 30.0f;
    const float p[2] = {38.0f, 0.0f};
    for (int i = 0; i < 90; ++i) w.Update(p, dt);
    Check("wall gone: blocked first", w.mover.blocked() && w.jin[0] <= 30.01f);
    w.wall = 1.0e9f;
    int frees = -1;
    for (int i = 0; i < 90; ++i) {
        w.Update(p, dt);
        if (frees < 0 && !w.mover.blocked()) frees = i;
    }
    Check("wall gone: free within a try", frees >= 0 && static_cast<float>(frees) * dt <= kStrictProbe + 0.05f);
    w.Camera(p);
    Check("wall gone: under the player again", std::hypot(w.lean[0], w.lean[1]) < 0.05f);
}

// The game's own move once against ours (a stagger, a turn on the spot) is not a wall.
void TestStrictBump() {
    const float dt = 1.0f / 90.0f;
    StrictWorld w;
    float p[2] = {0.0f, 0.0f};
    for (int i = 0; i < 90; ++i) {
        p[0] = 50.0f * static_cast<float>(i) * dt;
        w.Camera(p);
        if (i == 45) {
            w.bump = -3.0f;  // the game moves him back 3 cm, once
        }
        w.Game(dt);
    }
    Check("bump: not a wall", !w.mover.blocked());
    for (int i = 0; i < 5; ++i) w.Update(p, dt);
    w.Camera(p);
    Check("bump: under the player again", std::hypot(w.lean[0], w.lean[1]) < 0.05f);
}

void TestLeadExcess() {
    float out[2];
    const float inside[2] = {6.0f, 6.0f};
    LeadExcess(inside, 0.0f, 10.0f, 5.0f, 10.0f, out);
    Check("lead: inside, nothing", out[0] == 0.0f && out[1] == 0.0f);
    const float ahead[2] = {25.0f, 0.0f};
    LeadExcess(ahead, 0.0f, 10.0f, 5.0f, 10.0f, out);
    Check("lead: ahead, onto the edge", Near(out[0], 15.0, 1e-4) && Near(out[1], 0.0, 1e-4));
    const float behind[2] = {-9.0f, 0.0f};
    LeadExcess(behind, 0.0f, 10.0f, 5.0f, 10.0f, out);
    Check("lead: behind, the short back", Near(out[0], -4.0, 1e-4));
    // Jin facing +Y: his forward is the world's +Y, his back -Y.
    const float turned[2] = {0.0f, -8.0f};
    LeadExcess(turned, 1.5707963f, 10.0f, 5.0f, 10.0f, out);
    Check("lead: turned, behind him", Near(out[1], -3.0, 1e-3) && Near(out[0], 0.0, 1e-3));
    // What is left is on the ellipse, in the same direction.
    const float diag[2] = {20.0f, 20.0f};
    LeadExcess(diag, 0.3f, 10.0f, 5.0f, 12.0f, out);
    const float kept[2] = {diag[0] - out[0], diag[1] - out[1]};
    const float c = std::cos(0.3f), s = std::sin(0.3f);
    const float x = kept[0] * c + kept[1] * s, y = -kept[0] * s + kept[1] * c;
    const float ax = x >= 0.0f ? 10.0f : 5.0f;
    Check("lead: kept on the ellipse", Near((x / ax) * (x / ax) + (y / 12.0f) * (y / 12.0f), 1.0, 1e-3));
    Check("lead: same direction", Near(kept[0] * diag[1] - kept[1] * diag[0], 0.0, 1e-3));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float bad[2] = {nan, 0.0f};
    LeadExcess(bad, 0.0f, 10.0f, 5.0f, 10.0f, out);
    Check("lead: nan, nothing", out[0] == 0.0f && out[1] == 0.0f);
}

void TestLagStats() {
    LagStats s;
    Check("lag: empty", s.Median() == 0.0f && s.most() == 0.0f && s.seen() == 0);
    for (const float v : {3.0f, 1.0f, 2.0f}) s.Add(v);
    Check("lag: odd median", Near(s.Median(), 2.0, 1e-6) && Near(s.most(), 3.0, 1e-6));
    s.Add(10.0f);
    Check("lag: even median", Near(s.Median(), 2.5, 1e-6) && Near(s.most(), 10.0, 1e-6));
    s.Add(std::numeric_limits<float>::quiet_NaN());
    Check("lag: nan ignored", s.seen() == 4);
    for (int i = 0; i < 2000; ++i) s.Add(0.5f);
    Check("lag: many", s.seen() == 2004 && Near(s.Median(), 0.5, 1e-6) && Near(s.most(), 10.0, 1e-6));
    s.Reset();
    Check("lag: reset", s.seen() == 0 && s.Median() == 0.0f);
}

}  // namespace

int main() {
    TestFollow();
    TestWall();
    TestLimits();
    TestRoom();
    TestStrictSettings();
    TestStrictFollow();
    TestStrictStick();
    TestStrictWall();
    TestStrictCorner();
    TestStrictWallGone();
    TestStrictBump();
    TestLeadExcess();
    TestLagStats();
    std::printf("room_follow: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
