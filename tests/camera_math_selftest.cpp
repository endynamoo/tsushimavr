// Offline checks for the VR camera composition (src/game/CameraMath.h).
//
//   build\bin\camera_math_selftest.exe

#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "game/CameraMath.h"

using namespace tsv::cameramath;

namespace {

int g_checks = 0;
int g_failures = 0;
constexpr float kPi = 3.14159265358979f;

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

void Near3(const char* name, const float* a, float x, float y, float z, float tolerance = 1.0e-3f) {
    Near(name, a[0], x, tolerance);
    Near(name, a[1], y, tolerance);
    Near(name, a[2], z, tolerance);
}

// Game camera with a heading and a pitch (positive looks up).
void MakeBase(float heading, float pitch, float out[16]) {
    const float ch = std::cos(heading), sh = std::sin(heading);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {ch * cp,  sh * cp,  sp,   0.0f,   // forward
                         -sh,      ch,       0.0f, 0.0f,   // left
                         -ch * sp, -sh * sp, cp,   0.0f,   // up
                         1000.0f,  2000.0f,  300.0f, 1.0f};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

HeadSample Head(float ax, float ay, float az, float radians) {
    HeadSample h;
    const float s = std::sin(radians * 0.5f);
    h.orientation[0] = ax * s;
    h.orientation[1] = ay * s;
    h.orientation[2] = az * s;
    h.orientation[3] = std::cos(radians * 0.5f);
    return h;
}

void CheckRigid(const float m[16]) {
    for (int a = 0; a < 3; ++a) {
        for (int b = 0; b < 3; ++b) {
            float d = 0.0f;
            for (int i = 0; i < 3; ++i) {
                d += m[a * 4 + i] * m[b * 4 + i];
            }
            Near("orthonormal", d, a == b ? 1.0f : 0.0f);
        }
    }
    // forward x left = up, the same handedness as the live game matrix.
    Near("handed x", m[1] * m[6] - m[2] * m[5], m[8]);
    Near("handed y", m[2] * m[4] - m[0] * m[6], m[9]);
    Near("handed z", m[0] * m[5] - m[1] * m[4], m[10]);
}

}  // namespace

int main() {
    float base[16], out[16];
    const HeadSample neutral;
    const Recenter zero = MakeRecenter(neutral);
    Near("neutral recenter yaw", zero.yaw, 0.0f);

    // Neutral head: game heading and position, level horizon, pitch dropped.
    for (const float heading : {0.0f, 1.0f, -2.5f, 3.0f}) {
        for (const float pitch : {0.0f, -0.6f, 0.5f}) {
            MakeBase(heading, pitch, base);
            ComposeView(base, neutral, zero, out);
            CheckRigid(out);
            Near3("neutral forward", out, std::cos(heading), std::sin(heading), 0.0f);
            Near3("neutral up", out + 8, 0.0f, 0.0f, 1.0f);
            Near3("neutral position", out + 12, 1000.0f, 2000.0f, 300.0f, 1.0e-2f);
        }
    }

    // Base facing +X (left is +Y). Each rotation must match the physical head.
    MakeBase(0.0f, -0.4f, base);
    ComposeView(base, Head(0, 1, 0, kPi / 2), zero, out);  // turn left
    CheckRigid(out);
    Near3("turn left faces +Y", out, 0.0f, 1.0f, 0.0f);
    ComposeView(base, Head(1, 0, 0, kPi / 6), zero, out);  // look up
    CheckRigid(out);
    Near("look up raises forward", out[2], 0.5f);
    ComposeView(base, Head(0, 0, 1, kPi / 6), zero, out);  // tilt to the left shoulder
    CheckRigid(out);
    Near("tilt left lowers the left axis", out[6], -0.5f);

    // Translation is 1:1 (10 cm -> 10 cm) along the axes the player faces.
    HeadSample moved;
    moved.position[2] = -0.10f;  // step forward
    ComposeView(base, moved, zero, out);
    Near3("10 cm forward", out + 12, 1010.0f, 2000.0f, 300.0f, 1.0e-2f);
    moved = HeadSample{};
    moved.position[0] = 0.10f;  // step right
    ComposeView(base, moved, zero, out);
    Near3("10 cm right", out + 12, 1000.0f, 1990.0f, 300.0f, 1.0e-2f);
    moved = HeadSample{};
    moved.position[1] = -0.10f;  // crouch
    ComposeView(base, moved, zero, out);
    Near3("10 cm down", out + 12, 1000.0f, 2000.0f, 290.0f, 1.0e-2f);

    // Recentering while turned and off-origin maps exactly onto the game camera.
    HeadSample offset = Head(0, 1, 0, 1.1f);
    offset.position[0] = 0.4f;
    offset.position[1] = 1.3f;
    offset.position[2] = -0.7f;
    const Recenter recenter = MakeRecenter(offset);
    MakeBase(2.0f, 0.2f, base);
    ComposeView(base, offset, recenter, out);
    CheckRigid(out);
    Near3("recentered forward", out, std::cos(2.0f), std::sin(2.0f), 0.0f);
    Near3("recentered position", out + 12, 1000.0f, 2000.0f, 300.0f, 1.0e-2f);

    // A stick turn and an equal head turn give the same facing.
    float stick[16], head[16];
    MakeBase(0.5f, 0.0f, base);
    ComposeView(base, neutral, zero, stick);
    MakeBase(0.0f, 0.0f, base);
    ComposeView(base, Head(0, 1, 0, 0.5f), zero, head);
    Near3("stick equals head turn", stick, head[0], head[1], head[2]);

    // The displayed eye pose and the rendered eye view must be the same camera, for
    // any head rotation, game heading and recentre.
    for (const float turn : {0.0f, 1.3f, -2.4f}) {
        HeadSample tilted = Head(0.36f, 0.48f, 0.8f, turn);
        tilted.position[0] = 0.2f;
        tilted.position[1] = 1.5f;
        const Recenter origin = MakeRecenter(Head(0, 1, 0, 0.4f));
        float centre[16], views[2][16];
        MakeBase(0.9f, -0.3f, base);
        ComposeView(base, tilted, origin, centre);
        for (int eye = 0; eye < 2; ++eye) {
            float fromPose[16];
            ComposeView(base, EyeSample(tilted, eye, 0.032f), origin, fromPose);
            EyeView(centre, eye, 0.032f, views[eye]);
            for (int i = 0; i < 16; ++i) {
                Near("eye view equals eye pose", views[eye][i], fromPose[i], 1.0e-2f);
            }
        }
        float along = 0.0f;
        for (int i = 0; i < 3; ++i) {
            along += (views[0][12 + i] - views[1][12 + i]) * centre[4 + i];
        }
        Near("left eye is 6.4 cm to the left", along, 6.4f, 1.0e-2f);
    }

    // Only the player's own turns rotate the view, including across +-180 degrees.
    {
        ViewHeading view;
        Near("heading starts at Jin's front", view.Update(1.0f, false, 1.0f), 1.0f);
        Near("auto-follow ignored", view.Update(1.6f, false, 1.0f), 1.0f);
        Near("Jin turning does not turn the view", view.Update(1.6f, false, -2.0f), 1.0f);
        Near("stick turn applied", view.Update(1.8f, true, -2.0f), 1.2f);
        Near("auto-follow ignored again", view.Update(0.3f, false, -2.0f), 1.2f);
        // The 15:44:30 recenter: the game camera was 155 degrees away from Jin.
        view.Reset();
        const float camera = -148.2f / 57.2957795f, jin = 6.8f / 57.2957795f;
        Near("reset faces Jin's way, not the camera's", view.Update(camera, false, jin), jin);
        Near("no jump after the reset", view.Update(camera, false, jin), jin);
        Near("stick turn after the reset", view.Update(camera + 0.3f, true, jin), jin + 0.3f);
        view.Reset();
        Near("reset near the seam", view.Update(3.1f, false, 3.1f), 3.1f);
        const float wrapped = view.Update(-3.1f, true, 0.0f);
        Near("turn across the seam", WrapRadians(wrapped - 3.1f), 2.0f * kPi - 6.2f);
    }

    // ViewHeading::Turn: nothing before the first update, then it adds and wraps.
    {
        ViewHeading view;
        Near("no turn before the first update", view.Turn(0.5f), 0.0f);
        view.Update(3.0f, false, 3.0f);
        Near("turn adds", view.Turn(0.1f), 3.1f);
        Near("turn wraps", view.Turn(0.1f), 3.2f - 2.0f * kPi);
        Near("NaN is no turn", view.Turn(NAN), 3.2f - 2.0f * kPi);
    }

    // Auto-centre on the horse (ViewFollow).
    const float kDeg = kPi / 180.0f;
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        const FollowTuning tuning;
        float view = 0.0f, horse = 0.0f, rate = 0.0f, fastest = 0.0f, jerk = 0.0f;
        ViewFollow follow;
        const auto run = [&](float seconds, float horseRate, bool on) {
            for (int i = 0; i < static_cast<int>(seconds * fps + 0.5f); ++i) {
                horse = WrapRadians(horse + horseRate * dt);
                const float step = follow.Update(view, horse, on, dt, tuning);
                view = WrapRadians(view + step);
                const float now = step / dt;
                fastest = std::fmax(fastest, std::fabs(now));
                jerk = std::fmax(jerk, std::fabs(now - rate) / dt);
                rate = now;
            }
        };
        // The logged ride: about 36 degrees a second at most. Turned left 120 degrees.
        run(1.0f, 0.0f, true);
        Near("a straight horse does not turn the view", view, 0.0f);
        run(120.0f / 36.0f, 36.0f * kDeg, true);
        const float lag = std::fabs(WrapRadians(horse - view)) / kDeg;
        Near("the view keeps up in the turn (degrees behind)", lag < 25.0f ? 1.0f : 0.0f, 1.0f);
        run(3.0f, 0.0f, true);
        Near("and settles on the horse", WrapRadians(horse - view) / kDeg, 0.0f, 2.0f);
        Near("no faster than 90 degrees a second", fastest <= 90.5f * kDeg ? 1.0f : 0.0f,
             1.0f);
        Near("speeds up and slows down gently", jerk <= 181.0f * kDeg ? 1.0f : 0.0f, 1.0f);

        // A glance that steers the horse 30 degrees for a quarter of a second is left
        // alone, and so is a gap smaller than 10 degrees, however long.
        const float before = view;
        horse = WrapRadians(view + 30.0f * kDeg);
        run(0.25f, 0.0f, true);
        horse = before;
        run(1.0f, 0.0f, true);
        Near("a glance does not turn the view", WrapRadians(view - before), 0.0f, 1.0e-4f);
        horse = WrapRadians(view + 8.0f * kDeg);
        run(5.0f, 0.0f, true);
        Near("a small gap is left alone", WrapRadians(view - before), 0.0f, 1.0e-4f);

        // A gap that lasts is closed, across the seam too, without passing the horse.
        view = 170.0f * kDeg;
        horse = -100.0f * kDeg;  // 90 degrees to the left, across +-180
        follow.Reset();
        rate = 0.0f;
        float passed = 0.0f;
        for (int i = 0; i < static_cast<int>(4.0f * fps); ++i) {
            view = WrapRadians(view + follow.Update(view, horse, true, dt, tuning));
            passed = std::fmax(passed, WrapRadians(view - horse));
        }
        Near("closes a gap across the seam", WrapRadians(horse - view) / kDeg, 0.0f, 2.0f);
        Near("never past the horse", passed / kDeg < 0.5f ? 1.0f : 0.0f, 1.0f);

        // Turned off half way (the player turns with the stick): it eases out.
        view = 0.0f;
        horse = 90.0f * kDeg;
        follow.Reset();
        rate = 0.0f;
        jerk = 0.0f;
        run(0.8f, 0.0f, true);
        const float moving = follow.rate();
        Near("it was turning", moving > 20.0f * kDeg ? 1.0f : 0.0f, 1.0f);
        run(0.05f, 0.0f, false);
        Near("off eases out, not at once", follow.rate() > 0.0f ? 1.0f : 0.0f, 1.0f);
        run(1.0f, 0.0f, false);
        Near("then stops", follow.rate(), 0.0f);
        Near("without a jolt", jerk <= 181.0f * kDeg ? 1.0f : 0.0f, 1.0f);

        // A time of 0 turns it off; a pause starts again from rest.
        FollowTuning off = tuning;
        off.time = 0.0f;
        ViewFollow none;
        float still = 0.0f;
        for (int i = 0; i < static_cast<int>(2.0f * fps); ++i) {
            still += none.Update(still, 1.0f, true, dt, off);
        }
        Near("a time of 0 never turns", still, 0.0f);
        Near("a pause is no turn", follow.Update(0.0f, 1.0f, true, 1.0f, tuning), 0.0f);
        Near("and stops it", follow.rate(), 0.0f);
        Near("NaN is no turn", follow.Update(NAN, 1.0f, true, dt, tuning), 0.0f);
    }
    // RideTarget: with the stick pushed, the game steers the horse to where the player
    // looks. A head held 20 degrees to one side must not send horse and view round in
    // circles; a 60-degree look still turns them; without the stick it is the horse alone.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        const FollowTuning tuning;
        const auto ride = [&](float look, bool steer, bool target) {
            ViewFollow follow;
            RideTarget aim;
            float view = 0.0f, horse = 0.0f, start = 0.0f;
            for (int i = 0; i < static_cast<int>(12.0f * fps); ++i) {
                if (i == static_cast<int>(10.0f * fps)) {
                    start = view;
                }
                // The horse turns to the look, at most 90 degrees a second.
                const float goal = steer ? view + look : horse;
                const float turn = std::fmax(-kPi / 2.0f,
                                             std::fmin(kPi / 2.0f, WrapRadians(goal - horse) / 0.5f));
                horse = WrapRadians(horse + turn * dt);
                const float aimAt = target ? aim.Update(horse, look, steer, dt) : horse;
                view = WrapRadians(view + follow.Update(view, aimAt, true, dt, tuning));
            }
            return std::fabs(WrapRadians(view - start)) / 2.0f;  // radians per second
        };
        Near("plain follow circles with a held head (deg/s)",
             ride(20.0f * kDeg, true, false) / kDeg > 10.0f ? 1.0f : 0.0f, 1.0f);
        Near("a head held 20 degrees off does not circle", ride(20.0f * kDeg, true, true) / kDeg,
             0.0f, 0.1f);
        Near("a 60-degree look still turns", ride(60.0f * kDeg, true, true) / kDeg > 15.0f
                                                 ? 1.0f : 0.0f, 1.0f);
        Near("no stick: the head does not count", ride(20.0f * kDeg, false, true), 0.0f, 1.0e-4f);

        RideTarget aim;
        Near("starts on the horse without the stick", aim.Update(1.0f, 0.3f, false, dt), 1.0f);
        for (int i = 0; i < static_cast<int>(10.0f * fps); ++i) {
            aim.Update(1.0f, 1.0f, true, dt);
        }
        Near("at most 25 degrees off the horse",
             WrapRadians(1.0f - aim.Update(1.0f, 1.0f, true, dt)), RideTarget::kHeadFree, 1.0e-3f);
        Near("NaN head is finite", std::isfinite(aim.Update(1.0f, NAN, true, dt)) ? 1.0f : 0.0f,
             1.0f);
        aim.Reset();
        Near("a reset starts again", aim.Update(-3.0f, 0.2f, false, dt), -3.0f);
    }
    Near("valid ride time", ValidFollowTime(0.0f) && ValidFollowTime(1.5f) &&
                                !ValidFollowTime(-1.0f) && !ValidFollowTime(NAN) ? 1.0f : 0.0f,
         1.0f);
    Near("valid ride start", ValidFollowStart(10.0f) && !ValidFollowStart(0.0f) &&
                                 !ValidFollowStart(NAN) ? 1.0f : 0.0f,
         1.0f);

    // Heading stays continuous through straight down and straight up.
    for (const float pitch : {-kPi / 2, -kPi / 2 + 0.05f, kPi / 2 - 0.05f, kPi / 2}) {
        MakeBase(0.7f, pitch, base);
        Near("polar heading", Heading(base, base + 8), 0.7f, 1.0e-2f);
    }

    // Live numbers from 2026-11-29: aspect 1.9907 view in a 1093x610 window.
    float tanH = 0.0f, tanV = 0.0f;
    ImageTangents(0.6158f, 0.3093f, 1.9907f, 1093.0f, 610.0f, &tanH, &tanV);
    Near("letterbox keeps width", tanH, 0.6158f);
    Near("letterbox square pixels", tanH / tanV, 1093.0f / 610.0f);
    ImageTangents(0.5f, 0.5f, 1.0f, 1600.0f, 900.0f, &tanH, &tanV);
    Near("pillarbox keeps height", tanV, 0.5f);
    Near("pillarbox square pixels", tanH / tanV, 1600.0f / 900.0f);
    ImageTangents(1.374f, 1.428f, 2560.0f / 1440.0f, 2560.0f, 1440.0f, &tanH, &tanV);
    Near("filled view keeps width", tanH, 1.374f);
    Near("filled view keeps height", tanV, 1.428f);
    ImageTangents(1.374f, 1.428f, 2.0f, 1600.0f, 900.0f, &tanH, &tanV);
    Near("filled letterbox keeps width", tanH, 1.374f);
    Near("filled letterbox adds the bars", tanV, 1.428f * 2.0f / (1600.0f / 900.0f));

    // Head anchor: no locomotion lag, bob reduced, stance changes followed.
    {
        HeadAnchor anchor;
        float root[3] = {0.0f, 0.0f, 0.0f}, headBone[3] = {7.0f, 0.0f, 166.0f}, eye[3];
        anchor.Update(root, root, headBone, 1.0f / 90.0f, eye);
        Near3("anchor starts on the head", eye, 7.0f, 0.0f, 166.0f);
        for (int i = 0; i < 90; ++i) {  // run 6 m/s; the skeleton is one frame older
            const float old[3] = {root[0], root[1], root[2]};
            root[0] += 600.0f / 90.0f;
            const float oldHead[3] = {old[0] + 7.0f, 0.0f, 166.0f};
            anchor.Update(root, old, oldHead, 1.0f / 90.0f, eye);
        }
        Near3("anchor does not lag a run", eye, root[0] + 7.0f, 0.0f, 166.0f, 1.0e-2f);
        float lowest = 1.0e9f, highest = -1.0e9f;
        for (int i = 0; i < 360; ++i) {  // +-5 cm bob at 2.5 Hz
            const float bob = 5.0f * std::sin(2.0f * kPi * 2.5f * static_cast<float>(i) / 90.0f);
            const float bobbing[3] = {root[0] + 7.0f, 0.0f, 166.0f + bob};
            anchor.Update(root, root, bobbing, 1.0f / 90.0f, eye);
            if (i > 180) {
                lowest = eye[2] < lowest ? eye[2] : lowest;
                highest = eye[2] > highest ? eye[2] : highest;
            }
        }
        Near("bob cut to under a third", highest - lowest < 10.0f / 3.0f ? 1.0f : 0.0f, 1.0f);
        for (int i = 0; i < 180; ++i) {  // crouch
            const float crouched[3] = {root[0] + 7.0f, 0.0f, 110.0f};
            anchor.Update(root, root, crouched, 1.0f / 90.0f, eye);
        }
        Near("crouch followed", eye[2], 110.0f, 0.1f);
    }

    // The covering FOV contains the headset frustum in both directions.
    for (const float aspect : {0.8f, 1.0f, 1.78f, 2.0f}) {
        const float t = std::tan(CoverFov(1.374f, 1.428f, aspect) * 0.5f);
        Near("covers vertical", t >= 1.427f ? 1.0f : 0.0f, 1.0f);
        Near("covers horizontal", t * aspect >= 1.373f ? 1.0f : 0.0f, 1.0f);
    }

    std::printf("cameramath: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
