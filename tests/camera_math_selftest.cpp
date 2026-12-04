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
        // Snap turn (turn_mode.txt): added at once, and the game camera's own turns are
        // still ignored after it.
        ViewHeading snap;
        Near("snap: nothing before the first update", snap.Turn(1.0f), 0.0f);
        Near("snap: starts at Jin's front", snap.Update(0.5f, false, 0.2f), 0.2f);
        Near("snap: 45 degrees right", snap.Turn(-kPi / 4.0f), 0.2f - kPi / 4.0f);
        Near("snap: the camera's drift is ignored", snap.Update(0.9f, false, 0.2f),
             0.2f - kPi / 4.0f);
        Near("snap: and back", snap.Turn(kPi / 4.0f), 0.2f);
        Near("snap: across the seam", snap.Turn(3.0f), WrapRadians(3.2f));
        snap.Reset();
        Near("snap: nothing after a reset", snap.Turn(1.0f), WrapRadians(3.2f));
        Near("snap: the reset faces Jin", snap.Update(0.9f, false, -1.0f), -1.0f);
    }

    // RideHeight: the horse's root carries a steep slope with no lag, and the gait's
    // bounce on top of it is mostly taken out, with no overshoot.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        RideHeight ride;
        float worstSlope = 0.0f, worstBounce = 0.0f;
        for (int i = 0; i < static_cast<int>(6.0f * fps); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float horse = 5000.0f + 250.0f * t;  // a 25% slope at 10 m/s
            const float bounce = 5.0f * std::sin(2.0f * kPi * 2.5f * t);  // 5 cm at 2.5 Hz
            const float eye = horse + 160.0f + bounce;
            const float out = ride.Update(eye, horse, dt);
            if (t > 1.0f) {
                worstSlope = std::fmax(worstSlope, std::fabs(out - (horse + 160.0f)));
            }
            worstBounce = std::fmax(worstBounce, std::fabs(out - eye));
        }
        Near("on a slope the eye stays within 2 cm of the bounce-free height",
             worstSlope < 2.0f ? 1.0f : 0.0f, 1.0f);
        Near("and the bounce is mostly gone", worstBounce > 3.0f ? 1.0f : 0.0f, 1.0f);

        // A real change in the saddle's height (he stands in the stirrups): reached in
        // about 0.5 s, never past it.
        RideHeight step;
        step.Update(160.0f, 0.0f, dt);
        float out = 160.0f, most = 160.0f;
        for (int i = 0; i < static_cast<int>(0.5f * fps); ++i) {
            out = step.Update(170.0f, 0.0f, dt);
            most = std::fmax(most, out);
        }
        Near("follows a real change", out, 170.0f, 0.5f);
        Near("never overshoots", most <= 170.001f ? 1.0f : 0.0f, 1.0f);

        // A time of 0, a pause or a bad height: the eye as it is.
        Near("a time of 0 is off", step.Update(150.0f, 0.0f, dt, 0.0f), 150.0f);
        Near("a pause starts again", step.Update(140.0f, 0.0f, 1.0f), 140.0f);
        Near("NaN horse leaves the eye", step.Update(130.0f, NAN, dt), 130.0f);
        Near("then starts again", step.Update(120.0f, 0.0f, dt), 120.0f);
    }
    Near("valid ride time", ValidRideTime(0.0f) && ValidRideTime(0.3f) && !ValidRideTime(-1.0f) &&
                                !ValidRideTime(NAN) ? 1.0f : 0.0f,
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
