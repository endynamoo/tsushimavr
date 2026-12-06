// Offline checks for VR archery (src/game/VrBow.h): the draw, the arrow's line, the aim
// through the game camera, its smoothing and the right stick that turns the camera.
//
//   build\bin\vr_bow_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/VrBow.h"

namespace vrbow = tsv::vrbow;
using vrbow::Event;
using vrbow::Stage;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

constexpr float kDeg = vrbow::kDegree;

// The draw these checks were made for: RT past 28 cm, full at 52 (0.7 of that since bout 197,
// bow_nock.txt's start and full).
vrbow::Config Bout193() {
    vrbow::Config c;
    c.drawStart = 0.28f;
    c.fullDraw = 0.52f;
    return c;
}

// The hands along one line, `apart` metres, 90 updates a second.
struct Archer {
    vrbow::Config config = Bout193();
    vrbow::Draw draw;
    vrbow::DrawOutput last;
    uint64_t now = 1000;
    bool up = true;
    bool tracked = true;
    float apart = 0.1f;
    float trigger = 0.0f;
    bool gameShot = false;  // one update: the game launched an arrow
    int events[16] = {};
    bool everRT = false;

    vrbow::DrawOutput Step(int ms = 11) {
        now += static_cast<uint64_t>(ms);
        vrbow::DrawInput in;
        in.bowUp = up;
        in.tracked = tracked;
        in.bowHand[0] = 0.0f;
        in.bowHand[1] = 1.4f;
        in.bowHand[2] = -0.5f;
        in.drawHand[0] = 0.0f;
        in.drawHand[1] = 1.4f;
        in.drawHand[2] = -0.5f + apart;
        in.trigger = trigger;
        in.now = now;
        in.gameShot = gameShot;
        gameShot = false;
        last = draw.Update(config, in);
        ++events[static_cast<int>(last.event)];
        everRT |= last.holdRT;
        return last;
    }

    void Run(int ms) {
        for (int t = 0; t < ms; t += 11) {
            Step();
        }
    }

    // Moves the drawing hand to `to` metres over `ms`.
    void Pull(float to, int ms) {
        const float from = apart;
        for (int t = 11; t <= ms; t += 11) {
            apart = from + (to - from) * static_cast<float>(t) / static_cast<float>(ms);
            Step();
        }
        apart = to;
    }

    int Count(Event event) const { return events[static_cast<int>(event)]; }
};

void TestDraw() {
    {
        Archer a;
        a.up = false;
        a.trigger = 1.0f;
        a.Run(300);
        Check("bow down: idle", a.last.stage == Stage::Idle && !a.everRT);
    }
    {
        Archer a;
        a.config.on = true;
        a.Step();
        Check("raised", a.last.stage == Stage::Ready && a.Count(Event::Raised) == 1);
        a.trigger = 1.0f;
        a.Step();
        Check("nocked near the bow", a.last.stage == Stage::Nocked && a.last.event == Event::Nocked);
        Check("no RT while nocked", !a.last.holdRT);
        a.Pull(0.38f, 300);
        Check("drawing past 28 cm", a.last.stage == Stage::Drawing && a.last.holdRT);
        Check("tension part way", a.last.tension > 0.3f && a.last.tension < 0.5f);
        a.Pull(0.65f, 300);
        Check("full draw", a.last.stage == Stage::Full && a.Count(Event::Full) == 1);
        Check("full tension", Near(a.last.tension, 1.0f, 1e-4f));
        a.Pull(0.44f, 200);  // under full draw (0.52) less 5 cm
        Check("eased off: drawing again", a.last.stage == Stage::Drawing && a.last.holdRT);
        a.Pull(0.62f, 200);
        Check("full again clicks again", a.Count(Event::Full) == 2);
        a.trigger = 0.45f;
        a.Run(100);
        Check("a shaky finger does not let go", a.last.stage == Stage::Full && a.last.holdRT);
        a.trigger = 0.0f;
        a.Step();
        Check("loose", a.last.event == Event::Loose && a.last.stage == Stage::Ready);
        Check("loose lets go of RT", !a.last.holdRT);
        Check("loose remembers the full draw", Near(a.last.loosed, 1.0f, 1e-4f));
        Check("loose held for the draw", a.last.heldMs > 700 && a.last.heldMs < 1200);
        Check("one loose", a.Count(Event::Loose) == 1);
    }
    {
        // A quick shot still holds RT long enough for the game.
        Archer a;
        a.Step();
        a.trigger = 1.0f;
        a.Step();
        a.Pull(0.45f, 33);
        Check("quick: drawing", a.last.holdRT);
        a.trigger = 0.0f;
        a.Step();
        Check("quick: loose", a.last.event == Event::Loose);
        Check("quick: RT still held", a.last.holdRT);
        a.Run(100);
        Check("quick: RT held to the least time", a.last.holdRT);
        a.Run(100);
        Check("quick: then let go", !a.last.holdRT);
    }
    {
        // A press away from the bow does nothing, even if the hand then comes to it.
        Archer a;
        a.apart = 0.5f;
        a.Step();
        a.trigger = 1.0f;
        a.Step();
        Check("missed", a.last.event == Event::Missed && a.last.stage == Stage::Ready);
        a.Pull(0.1f, 200);
        a.Pull(0.5f, 200);
        Check("missed: never nocked, never RT", a.last.stage == Stage::Ready && !a.everRT);
        a.trigger = 0.0f;
        a.Pull(0.1f, 100);
        a.trigger = 1.0f;
        a.Step();
        Check("missed: a new press near the bow nocks", a.last.stage == Stage::Nocked);
    }
    {
        // Let go before the draw: no shot.
        Archer a;
        a.Step();
        a.trigger = 1.0f;
        a.Step();
        a.Pull(0.25f, 200);
        a.trigger = 0.0f;
        a.Step();
        Check("unnocked", a.last.event == Event::Unnocked && !a.everRT);
    }
    {
        // A trigger already held when the bow comes up does not nock.
        Archer a;
        a.up = false;
        a.trigger = 1.0f;
        a.Step();
        a.up = true;
        a.Run(200);
        Check("held before raising: ready", a.last.stage == Stage::Ready);
    }
    {
        // Lowering the bow mid-draw lets go of RT at once.
        Archer a;
        a.Step();
        a.trigger = 1.0f;
        a.Step();
        a.Pull(0.5f, 100);
        Check("lower: drawing", a.last.holdRT);
        a.up = false;
        a.Step();
        Check("lower: lowered", a.last.event == Event::Lowered && a.last.stage == Stage::Idle);
        Check("lower: RT up", !a.last.holdRT);
        Check("lower: no loose", a.Count(Event::Loose) == 0);
    }
    {
        // Tracking lost: the last distance holds.
        Archer a;
        a.Step();
        a.trigger = 1.0f;
        a.Step();
        a.Pull(0.5f, 100);
        a.tracked = false;
        a.apart = 0.0f;
        a.Run(100);
        Check("untracked: still drawing", a.last.stage == Stage::Drawing && a.last.holdRT &&
                                              Near(a.last.apart, 0.5f, 0.01f));
    }
}

void TestConfig() {
    const vrbow::Config off = vrbow::Parse(false, nullptr, 0);
    Check("parse: off without the file", !off.on);
    const vrbow::Config plain = vrbow::Parse(true, nullptr, 0);
    Check("parse: defaults", plain.on && plain.mode == 1 && plain.launch && !plain.steer &&
                                 Near(plain.aimDistance, 2000.0f, 1e-3f) &&
                                 Near(plain.fullStick, 12.0f, 1e-3f) && !plain.invertPitch &&
                                 plain.bowInHand);
    const float numbers[5] = {0.0f, 35.0f, 20.0f, 1.0f, 0.0f};
    const vrbow::Config set = vrbow::Parse(true, numbers, 5);
    Check("parse: numbers", set.mode == 0 && !set.steer && !set.launch &&
                                Near(set.aimDistance, 3500.0f, 1e-3f) &&
                                Near(set.fullStick, 20.0f, 1e-3f) && set.invertPitch &&
                                !set.bowInHand);
    const float wild[3] = {7.0f, 0.5f, 500.0f};
    const vrbow::Config kept = vrbow::Parse(true, wild, 3);
    Check("parse: out of range keeps defaults", kept.mode == 1 &&
                                                    Near(kept.aimDistance, 2000.0f, 1e-3f) &&
                                                    Near(kept.fullStick, 12.0f, 1e-3f));
    Check("parse: the arrow locked in at the nock and no reticle by default",
          plain.line == 3 && plain.reticle == 2 && plain.grips);
    const float eight[8] = {1.0f, 20.0f, 12.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    const vrbow::Config lines = vrbow::Parse(true, eight, 8);
    Check("parse: 7th and 8th numbers", lines.line == 0 && lines.reticle == 1);
    const float knuckles[7] = {1.0f, 20.0f, 12.0f, 0.0f, 1.0f, 1.0f, 2.0f};
    Check("parse: the old knuckles' line is 2", vrbow::Parse(true, knuckles, 7).line == 2);
    const float badEight[8] = {1.0f, 20.0f, 12.0f, 0.0f, 1.0f, 1.0f, 4.0f, -1.0f};
    const vrbow::Config badLines = vrbow::Parse(true, badEight, 8);
    Check("parse: 7th and 8th out of range keep defaults",
          badLines.line == 3 && badLines.reticle == 2);
    {
        const float origin[3] = {0.0f, 0.0f, 0.0f}, dir[3] = {1.0f, 0.0f, 0.0f};
        const float point[3] = {5.0f, 3.0f, 4.0f};
        float along = 0.0f;
        Check("from line: off and along", Near(vrbow::FromLine(point, origin, dir, &along), 5.0f,
                                               1e-4f) && Near(along, 5.0f, 1e-4f));
        Check("from line: on it", Near(vrbow::FromLine(origin, origin, dir, nullptr), 0.0f, 1e-6f));
    }
    for (int mode = 0; mode <= 3; ++mode) {
        const float one[1] = {static_cast<float>(mode)};
        const vrbow::Config c = vrbow::Parse(true, one, 1);
        Check("parse: modes", c.mode == mode && c.launch == (mode == 1 || mode == 2) &&
                                  c.steer == (mode == 2 || mode == 3));
    }
}

// The arrow's velocity at its launch, as the launch hook gives it.
void TestLaunch() {
    // The game aims up and to the side, at 6000 cm/s; the bow's line is level along +X.
    const float game[3] = {5000.0f, 2500.0f, 2000.0f};
    const float speed = std::sqrt(5000.0f * 5000.0f + 2500.0f * 2500.0f + 2000.0f * 2000.0f);
    const float line[3] = {2.0f, 0.0f, 0.0f};  // not unit: it is made so
    float out[3] = {9.0f, 9.0f, 9.0f};
    Check("launch: made", vrbow::LaunchVelocity(game, line, out));
    Check("launch: along the line", Near(out[1], 0.0f, 1e-3f) && Near(out[2], 0.0f, 1e-3f) &&
                                        out[0] > 0.0f);
    Check("launch: the game's speed", Near(out[0], speed, 0.05f));
    Check("launch: the turn it made", Near(vrbow::AngleBetween(game, out) / kDeg,
                                           std::acos(5000.0f / speed) / kDeg, 0.01f));
    // Nothing to keep: no speed, no line, or not a number.
    float kept[3] = {1.0f, 2.0f, 3.0f};
    const float still[3] = {0.0f, 0.0f, 0.0f};
    const float none[3] = {0.0f, 0.0f, 0.0f};
    const float wild[3] = {NAN, 0.0f, 0.0f};
    Check("launch: no speed", !vrbow::LaunchVelocity(still, line, kept));
    Check("launch: no line", !vrbow::LaunchVelocity(game, none, kept));
    Check("launch: not a number", !vrbow::LaunchVelocity(wild, line, kept));
    Check("launch: untouched", kept[0] == 1.0f && kept[1] == 2.0f && kept[2] == 3.0f);
    Check("angle: none", vrbow::AngleBetween(none, line) == 0.0f);
    const float back[3] = {-1.0f, 0.0f, 0.0f};
    Check("angle: opposite", Near(vrbow::AngleBetween(back, line) / kDeg, 180.0f, 0.01f));
    // The aim of the last drawn image is kept for the launch, a few images after RT is up.
    Check("fresh: no aim", !vrbow::LaunchFresh(0, 5000));
    Check("fresh: just drawn", vrbow::LaunchFresh(5000, 5000));
    Check("fresh: after the loose", vrbow::LaunchFresh(5000, 5000 + vrbow::kLaunchWindowMs));
    Check("fresh: too late", !vrbow::LaunchFresh(5000, 5001 + vrbow::kLaunchWindowMs));
    Check("fresh: from the future", !vrbow::LaunchFresh(5000, 4999));
}

void TestAim() {
    const float recenter[3] = {0.1f, 1.6f, 0.2f};
    const float eye[3] = {1000.0f, 2000.0f, 170.0f};
    {
        // A metre ahead of the recentred head (-Z on the stage) is +X in the game.
        const float ahead[3] = {0.1f, 1.6f, -0.8f};
        float world[3];
        vrbow::StageToWorld(ahead, recenter, 0.0f, eye, world);
        Check("stage: ahead", Near(world[0], 1100.0f, 0.01f) && Near(world[1], 2000.0f, 0.01f) &&
                                  Near(world[2], 170.0f, 0.01f));
        const float right[3] = {1.1f, 1.6f, 0.2f};
        vrbow::StageToWorld(right, recenter, 0.0f, eye, world);
        Check("stage: right is -Y", Near(world[1], 1900.0f, 0.01f));
        const float up[3] = {0.1f, 2.1f, 0.2f};
        vrbow::StageToWorld(up, recenter, 0.0f, eye, world);
        Check("stage: up is +Z", Near(world[2], 220.0f, 0.01f));
        // Turned a quarter: ahead is +Y.
        vrbow::StageToWorld(ahead, recenter, 90.0f * kDeg, eye, world);
        Check("stage: turned", Near(world[0], 1000.0f, 0.01f) && Near(world[1], 2100.0f, 0.01f));
    }
    {
        // The arrow from the drawing hand through the bow hand.
        const float bow[3] = {100.0f, 0.0f, 150.0f};
        const float drawn[3] = {40.0f, 0.0f, 150.0f};
        float dir[3];
        Check("line", vrbow::ArrowLine(bow, drawn, dir) && Near(dir[0], 1.0f, 1e-5f));
        const float close[3] = {97.0f, 0.0f, 150.0f};
        Check("line: hands too close", !vrbow::ArrowLine(bow, close, dir));
        // Raised 10 degrees and 30 to the left.
        const float h = 30.0f * kDeg, p = 10.0f * kDeg;
        const float aimed[3] = {bow[0] - 60.0f * std::cos(p) * std::cos(h),
                                bow[1] - 60.0f * std::cos(p) * std::sin(h),
                                bow[2] - 60.0f * std::sin(p)};
        float heading = 0.0f, pitch = 0.0f;
        Check("line: aimed", vrbow::ArrowLine(bow, aimed, dir));
        vrbow::Angles(dir, &heading, &pitch);
        Check("angles", Near(heading, h, 1e-4f) && Near(pitch, p, 1e-4f));
    }
    {
        // The camera, 3 m behind and 60 cm to the right of the bow, looks through the point
        // 20 m ahead on the arrow's line.
        const float bow[3] = {0.0f, 0.0f, 150.0f};
        const float dir[3] = {1.0f, 0.0f, 0.0f};
        const float camera[3] = {-300.0f, -60.0f, 170.0f};
        float aim[3];
        Check("aim from the camera", vrbow::AimFrom(camera, bow, dir, 2000.0f, aim));
        float heading = 0.0f, pitch = 0.0f;
        vrbow::Angles(aim, &heading, &pitch);
        Check("aim: a little left", Near(heading, std::atan2(60.0f, 2300.0f), 1e-4f));
        Check("aim: a little down", Near(pitch, std::atan2(-20.0f, std::hypot(2300.0f, 60.0f)), 1e-4f));
        // The camera's line passes through that point.
        const float t = 2300.0f / aim[0];
        Check("aim: through the point", Near(camera[1] + aim[1] * t, 0.0f, 0.01f) &&
                                            Near(camera[2] + aim[2] * t, 150.0f, 0.01f));
    }
}

void TestSmooth() {
    vrbow::AimSmooth smooth;
    smooth.Update(0.0f, 0.0f, 0.011f);
    Check("smooth: first sample", smooth.heading() == 0.0f);
    for (int i = 0; i < 6; ++i) {
        smooth.Update(10.0f * kDeg, -5.0f * kDeg, 1.0f / 90.0f);
    }
    Check("smooth: 63% in 67 ms", Near(smooth.heading(), 6.32f * kDeg, 0.2f * kDeg) &&
                                      Near(smooth.pitch(), -3.16f * kDeg, 0.1f * kDeg));
    for (int i = 0; i < 60; ++i) {
        smooth.Update(10.0f * kDeg, -5.0f * kDeg, 1.0f / 90.0f);
    }
    Check("smooth: arrives", Near(smooth.heading(), 10.0f * kDeg, 0.01f * kDeg));
    // Across the back: from 179 to -179 is 2 degrees, not 358.
    smooth.Reset();
    smooth.Update(179.0f * kDeg, 0.0f, 0.011f);
    for (int i = 0; i < 90; ++i) {
        smooth.Update(-179.0f * kDeg, 0.0f, 1.0f / 90.0f);
    }
    Check("smooth: wraps", Near(std::fabs(smooth.heading()), 179.0f * kDeg, 0.05f * kDeg) &&
                               smooth.heading() < 0.0f);
    // A pause starts again from the new aim.
    smooth.Update(0.0f, 0.0f, 0.5f);
    Check("smooth: after a pause", smooth.heading() == 0.0f);
    // A tremble of 1 degree at 8 Hz comes through at less than half.
    smooth.Reset();
    float most = 0.0f;
    for (int i = 0; i < 270; ++i) {
        const float t = static_cast<float>(i) / 90.0f;
        smooth.Update(1.0f * kDeg * std::sin(6.2831853f * 8.0f * t), 0.0f, 1.0f / 90.0f);
        if (i > 90) {
            most = std::fmax(most, std::fabs(smooth.heading()));
        }
    }
    Check("smooth: tremble is damped", most < 0.5f * kDeg);
}

// The game camera as a stick turns it: a dead zone, a top speed, a lag of `lag` updates.
struct Camera {
    float heading = 0.0f;
    float pitch = 0.0f;
    float speed = 120.0f;  // degrees a second at full stick
    float deadZone = 0.2f;
    bool invertY = false;
    int lag = 2;
    float queue[8][2] = {};

    void Step(float x, float y, float dt) {
        for (int i = 7; i > 0; --i) {
            queue[i][0] = queue[i - 1][0];
            queue[i][1] = queue[i - 1][1];
        }
        queue[0][0] = x;
        queue[0][1] = y;
        const auto respond = [this](float v) {
            const float size = std::fabs(v);
            const float out = size <= deadZone ? 0.0f : (size - deadZone) / (1.0f - deadZone);
            return v < 0.0f ? -out : out;
        };
        heading = tsv::cameramath::WrapRadians(heading - respond(queue[lag][0]) * speed * kDeg * dt);
        pitch += respond(queue[lag][1]) * speed * kDeg * dt * (invertY ? -1.0f : 1.0f);
    }
};

struct Run {
    float finalYaw = 0.0f, finalPitch = 0.0f;  // degrees off at the end
    float settleSeconds = -1.0f;                // first time both within 1 degree and stay
    int flips = 0;                              // sign changes of x after settling
    bool stopped[2] = {};
    int stoppedNow = 0;
    float rate = 0.0f;
};

Run Simulate(vrbow::Config config, Camera camera, float aimHeading, float aimPitch,
             float seconds) {
    vrbow::Steer steer;
    Run run;
    const float dt = 1.0f / 90.0f;
    float lastX = 0.0f;
    bool inside = false;
    for (int i = 0; i < static_cast<int>(seconds / dt); ++i) {
        const float eh = tsv::cameramath::WrapRadians(aimHeading - camera.heading);
        const float ep = aimPitch - camera.pitch;
        const vrbow::Steer::Output out =
            steer.Update(config, eh, ep, camera.heading, camera.pitch, dt);
        run.stoppedNow += out.stoppedNow[0] + out.stoppedNow[1];
        run.stopped[0] = out.stopped[0];
        run.stopped[1] = out.stopped[1];
        camera.Step(out.x, out.y, dt);
        const bool within = std::fabs(eh) < 1.0f * kDeg && std::fabs(ep) < 1.0f * kDeg;
        if (within && !inside) {
            run.settleSeconds = static_cast<float>(i) * dt;
        }
        if (!within) {
            run.settleSeconds = -1.0f;
        }
        inside = within;
        if (run.settleSeconds >= 0.0f && out.x * lastX < 0.0f) {
            ++run.flips;
        }
        lastX = out.x;
    }
    run.finalYaw = tsv::cameramath::WrapRadians(aimHeading - camera.heading) / kDeg;
    run.finalPitch = (aimPitch - camera.pitch) / kDeg;
    run.rate = steer.Rate(0);
    return run;
}

void TestSteer() {
    vrbow::Config config;
    config.on = true;
    config.steer = true;  // mode 2 or 3
    {
        const Run run = Simulate(config, Camera(), 40.0f * kDeg, 15.0f * kDeg, 2.0f);
        std::printf("steer: 40/15 degrees settled in %.2f s, left %.2f/%.2f, %d flips, rate %.0f\n",
                    run.settleSeconds, run.finalYaw, run.finalPitch, run.flips, run.rate);
        Check("steer: arrives", std::fabs(run.finalYaw) < 1.0f && std::fabs(run.finalPitch) < 1.0f);
        Check("steer: within a second", run.settleSeconds >= 0.0f && run.settleSeconds < 1.0f);
        Check("steer: no hunting", run.flips <= 1);
        Check("steer: measures the turn speed", run.rate > 60.0f && run.rate < 130.0f);
        Check("steer: nothing stopped", !run.stopped[0] && !run.stopped[1] && run.stoppedNow == 0);
    }
    {
        // To the right and down, and a slower, laggier camera.
        Camera slow;
        slow.speed = 60.0f;
        slow.lag = 4;
        const Run run = Simulate(config, slow, -25.0f * kDeg, -8.0f * kDeg, 2.0f);
        Check("steer: right and down", std::fabs(run.finalYaw) < 1.0f && std::fabs(run.finalPitch) < 1.0f);
        Check("steer: slow camera does not hunt", run.flips <= 2);
    }
    {
        // A fast camera with a small dead zone may hunt a little, but stays within a degree.
        Camera fast;
        fast.speed = 250.0f;
        fast.deadZone = 0.1f;
        const Run run = Simulate(config, fast, 10.0f * kDeg, 0.0f, 2.0f);
        Check("steer: fast camera stays close", std::fabs(run.finalYaw) < 1.0f);
    }
    {
        // Across the back of the circle.
        Camera camera;
        camera.heading = 170.0f * kDeg;
        const Run run = Simulate(config, camera, -170.0f * kDeg, 0.0f, 2.0f);
        Check("steer: the short way round", std::fabs(run.finalYaw) < 1.0f);
    }
    {
        // The game inverts the pitch: that axis stops after a few degrees the wrong way,
        // and the heading still arrives.
        Camera inverted;
        inverted.invertY = true;
        const Run run = Simulate(config, inverted, 20.0f * kDeg, 10.0f * kDeg, 2.0f);
        Check("steer: inverted pitch stops", run.stopped[1] && !run.stopped[0] && run.stoppedNow == 1);
        Check("steer: inverted pitch stays close", std::fabs(run.finalPitch) < 10.0f + 6.0f);
        Check("steer: heading still arrives", std::fabs(run.finalYaw) < 1.0f);
        // With invertPitch set, it arrives.
        vrbow::Config flipped = config;
        flipped.invertPitch = true;
        const Run fixed = Simulate(flipped, inverted, 20.0f * kDeg, 10.0f * kDeg, 2.0f);
        Check("steer: invertPitch fixes it", !fixed.stopped[1] && std::fabs(fixed.finalPitch) < 1.0f);
    }
    {
        // Off: no stick.
        vrbow::Config off = config;
        off.steer = false;
        vrbow::Steer steer;
        const vrbow::Steer::Output out = steer.Update(off, 0.5f, 0.3f, 0.0f, 0.0f, 0.011f);
        Check("steer: off", out.x == 0.0f && out.y == 0.0f);
    }
    {
        // Signs: an aim to the left pushes left, an aim above pushes up.
        vrbow::Steer steer;
        const vrbow::Steer::Output out = steer.Update(config, 5.0f * kDeg, 5.0f * kDeg, 0.0f, 0.0f, 0.011f);
        Check("steer: left and up", out.x < -vrbow::Steer::kLeast + 1e-4f && out.y > vrbow::Steer::kLeast - 1e-4f);
        const vrbow::Steer::Output full = steer.Update(config, -40.0f * kDeg, 0.0f, 0.0f, 0.0f, 0.011f);
        Check("steer: full push far off", Near(full.x, 1.0f, 1e-5f) && full.y == 0.0f);
    }
}

}  // namespace


// The game's own shot at its hold limit (bout 193, BowGrips.h's kGameHoldMs), with the
// triggers: the draw ends, RT up, and the trigger still held nocks nothing until pressed again.
void TestGameShot() {
    Archer a;
    a.Step();
    a.trigger = 1.0f;
    a.Step();
    a.Pull(0.65f, 300);
    a.Run(3500);
    Check("game shot: drawn, RT held", a.last.stage == Stage::Full && a.last.holdRT);
    a.gameShot = true;
    a.Step();
    Check("game shot: the draw ends", a.last.event == Event::GameShot &&
                                          a.last.stage == Stage::Ready && !a.last.holdRT);
    Check("game shot: how long", a.last.heldMs > 3500 && Near(a.last.loosed, 1.0f, 1e-4f));
    a.Pull(0.1f, 300);
    Check("game shot: the held trigger does not nock", a.last.stage == Stage::Ready &&
                                                           a.Count(Event::Nocked) == 1);
    a.trigger = 0.0f;
    a.Step();
    Check("game shot: letting go shoots nothing", a.Count(Event::Loose) == 0 && !a.last.holdRT);
    a.trigger = 1.0f;
    a.Step();
    Check("game shot: pressed again, nocked", a.last.event == Event::Nocked);
}

int main() {
    TestDraw();
    TestGameShot();
    TestConfig();
    TestLaunch();
    TestAim();
    TestSmooth();
    TestSteer();
    std::printf("vr_bow_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
