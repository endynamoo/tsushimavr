// Offline checks for the prayer pose (game/PrayerPose.h): its words, its ease in and out, where
// the hands go and how they turn, and the blend from the controllers.
// Run: build\bin\prayer_pose_selftest.exe
#include <cmath>
#include <cstdio>

#include "game/CameraMath.h"
#include "game/NativeArms.h"
#include "game/PrayerPose.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float tolerance = 1.0e-3f) { return std::fabs(a - b) <= tolerance; }
bool Near3(const float a[3], float x, float y, float z, float tolerance = 1.0e-3f) {
    return Near(a[0], x, tolerance) && Near(a[1], y, tolerance) && Near(a[2], z, tolerance);
}
}  // namespace

int main() {
    using namespace tsv;
    using namespace tsv::prayerpose;

    // --- The words ---
    {
        const Config d = Parse(false, "");
        Check("on by default, 0.3 s", d.on && Near(d.ease, 0.3f));
        Check("off with no_prayer_pose.txt", !Parse(true, "").on);
        Check("off with the word", !Parse(false, "OFF").on);
        const Config c = Parse(false, "down 35, ahead 20\napart 4 tilt 10 ease 0.5");
        Check("numbers in cm and degrees", Near(c.down, 0.35f) && Near(c.ahead, 0.20f) &&
                                               Near(c.apart, 0.04f) && Near(c.tilt, 10.0f) &&
                                               Near(c.ease, 0.5f));
        const Config bad = Parse(false, "down 200 ahead x ease 0");
        Check("out of range keeps the default",
              Near(bad.down, 0.30f) && Near(bad.ahead, 0.22f) && Near(bad.ease, 0.3f));
    }

    // --- The ease ---
    {
        Ease e;
        Check("starts at the controllers", e.Weight() == 0.0f && !e.Active());
        float w = 0.0f;
        for (int i = 0; i < 9; ++i) w = e.Update(true, 1.0f / 60.0f, 0.3f);
        Check("half way in time is under half way in place (gentle start)",
              e.Linear() > 0.49f && e.Linear() < 0.51f && Near(w, 0.5f, 0.02f));
        float last = w;
        bool rising = true;
        for (int i = 0; i < 9; ++i) {
            const float next = e.Update(true, 1.0f / 60.0f, 0.3f);
            rising = rising && next >= last;
            last = next;
        }
        Check("in over 0.3 s, never back", rising && Near(last, 1.0f, 1.0e-4f));
        e.Update(true, 1.0f, 0.3f);
        Check("held there", e.Weight() == 1.0f);
        for (int i = 0; i < 3; ++i) e.Update(false, 0.05f, 0.3f);
        Check("out: half way after 0.15 s", Near(e.Weight(), 0.5f, 0.01f));
        for (int i = 0; i < 3; ++i) e.Update(false, 0.05f, 0.3f);
        Check("out over 0.3 s", e.Weight() < 1.0e-5f);
        e.Update(false, 0.016f, 0.3f);
        Check("and done", e.Weight() == 0.0f && !e.Active());
        Ease h;
        h.Update(true, 5.0f, 0.3f);
        Check("a hitch counts as 0.1 s", Near(h.Linear(), 0.1f / 0.3f, 1.0e-4f));
        Ease n;
        n.Update(true, NAN, 0.3f);
        n.Update(true, -1.0f, 0.3f);
        Check("a bad frame time does nothing", n.Weight() == 0.0f);
        Ease z;
        z.Update(true, 0.016f, 0.0f);
        Check("no ease time: at once", z.Weight() == 1.0f);
    }

    // --- Where the hands go ---
    const Config c;
    const float eye[3] = {0.1f, 1.6f, 0.2f};
    {
        const float forward[3] = {0.0f, 0.0f, -1.0f};  // the stage's -Z, right is +X
        float l[3], lq[4], r[3], rq[4];
        Target(0, eye, forward, c, l, lq);
        Target(1, eye, forward, c, r, rq);
        Check("left hand: left of the middle, under and ahead of the eyes",
              Near3(l, 0.1f - 0.025f, 1.3f, 0.2f - 0.22f));
        Check("right hand: right of it", Near3(r, 0.1f + 0.025f, 1.3f, 0.2f - 0.22f));
        Check("5 cm apart (the clap's 12 cm at most)", Near(r[0] - l[0], 0.05f));
        // The axes through the mod's hand mapping (NativeArms.h TargetFromGrip).
        float x[3], y[3], z[3];
        const float ux[3] = {1, 0, 0}, uy[3] = {0, 1, 0}, uz[3] = {0, 0, 1};
        cameramath::Rotate(lq, ux, x);
        cameramath::Rotate(lq, uy, y);
        cameramath::Rotate(lq, uz, z);
        const float zero[3] = {0, 0, 0};
        const nativearms::HandTarget left = nativearms::TargetFromGrip(0, zero, x, y, z, 0, 0);
        cameramath::Rotate(rq, ux, x);
        cameramath::Rotate(rq, uy, y);
        cameramath::Rotate(rq, uz, z);
        const nativearms::HandTarget right = nativearms::TargetFromGrip(1, zero, x, y, z, 0, 0);
        const float s = std::sin(15.0f * 0.0174532925f), co = std::cos(15.0f * 0.0174532925f);
        Check("fingers up, leaned 15 degrees forward, both hands",
              Near3(left.fingers, 0.0f, co, -s) && Near3(right.fingers, 0.0f, co, -s));
        Check("thumbs toward the chest", left.thumb[2] > 0.9f && right.thumb[2] > 0.9f);
        // Palms: left faces +X (right), right faces -X (left): toward each other.
        const float leftPalm = x[0];  // the right hand's +X, the same turn as the left's
        Check("palms face each other", Near(leftPalm, 1.0f) && Near(lq[0], rq[0]) &&
                                           Near(lq[1], rq[1]) && Near(lq[2], rq[2]) &&
                                           Near(lq[3], rq[3]));
        // With a palm length, the wrists sit under the grips, so the forearms rise to them.
        const nativearms::HandTarget withPalm =
            nativearms::TargetFromGrip(0, l, x, y, z, 8.0f, 0.0f);
        Check("the wrist under the grip", withPalm.wrist[1] < l[1]);
        const float n = lq[0] * lq[0] + lq[1] * lq[1] + lq[2] * lq[2] + lq[3] * lq[3];
        Check("a unit quaternion", Near(n, 1.0f, 1.0e-4f));
    }
    {
        // Facing the stage's +X: right is +Z; a forward with some height is levelled.
        const float forward[3] = {2.0f, 5.0f, 0.0f};
        float l[3], lq[4], r[3], rq[4];
        Target(0, eye, forward, c, l, lq);
        Target(1, eye, forward, c, r, rq);
        Check("turned with the heading", Near3(l, 0.1f + 0.22f, 1.3f, 0.2f - 0.025f) &&
                                              Near3(r, 0.1f + 0.22f, 1.3f, 0.2f + 0.025f));
        float x[3];
        const float ux[3] = {1, 0, 0};
        cameramath::Rotate(lq, ux, x);
        Check("palms across the new heading", Near3(x, 0.0f, 0.0f, 1.0f));
        const float none[3] = {0.0f, 0.0f, 0.0f};
        Target(0, eye, none, c, l, lq);
        Check("no heading: the stage's -Z", Near3(l, 0.1f - 0.025f, 1.3f, 0.2f - 0.22f));
    }

    // --- The blend ---
    {
        const float realPos[3] = {0.4f, 1.0f, -0.3f};
        const float realQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const float forward[3] = {0.0f, 0.0f, -1.0f};
        float prayPos[3], prayQ[4];
        Target(1, eye, forward, c, prayPos, prayQ);
        float p[3], q[4];
        Blend(realPos, realQ, prayPos, prayQ, 0.0f, p, q);
        Check("share 0: the controller", Near3(p, 0.4f, 1.0f, -0.3f) && Near(q[3], 1.0f));
        Blend(realPos, realQ, prayPos, prayQ, 1.0f, p, q);
        Check("share 1: the prayer pose",
              Near3(p, prayPos[0], prayPos[1], prayPos[2]) &&
                  Near(std::fabs(q[0] * prayQ[0] + q[1] * prayQ[1] + q[2] * prayQ[2] +
                                 q[3] * prayQ[3]),
                       1.0f));
        Blend(realPos, realQ, prayPos, prayQ, 0.5f, p, q);
        Check("half: half way", Near3(p, 0.5f * (0.4f + prayPos[0]), 0.5f * (1.0f + prayPos[1]),
                                      0.5f * (-0.3f + prayPos[2])));
        const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
        Check("half: a unit quaternion", Near(n, 1.0f, 1.0e-4f));
        // The same turn written with its sign flipped goes the short way: no spin.
        const float flipped[4] = {-prayQ[0], -prayQ[1], -prayQ[2], -prayQ[3]};
        float a[4], b[4];
        Blend(realPos, realQ, prayPos, prayQ, 0.3f, p, a);
        Blend(realPos, realQ, prayPos, flipped, 0.3f, p, b);
        Check("the sign of a quaternion does not matter",
              Near(std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]), 1.0f));
        Blend(realPos, realQ, prayPos, prayQ, 7.0f, p, q);
        Check("a share over 1 is 1", Near3(p, prayPos[0], prayPos[1], prayPos[2]));
        Blend(realPos, realQ, prayPos, prayQ, NAN, p, q);
        Check("no share: the controller", Near3(p, 0.4f, 1.0f, -0.3f));
        // Along an ease: each frame's hand between the last and the pose, never past it.
        Ease e;
        float lastDistance = 1.0e9f;
        bool closer = true;
        for (int i = 0; i < 30; ++i) {
            const float w = e.Update(true, 1.0f / 60.0f, c.ease);
            Blend(realPos, realQ, prayPos, prayQ, w, p, q);
            const float d = std::sqrt((p[0] - prayPos[0]) * (p[0] - prayPos[0]) +
                                      (p[1] - prayPos[1]) * (p[1] - prayPos[1]) +
                                      (p[2] - prayPos[2]) * (p[2] - prayPos[2]));
            closer = closer && d <= lastDistance + 1.0e-6f;
            lastDistance = d;
        }
        Check("eased in: closer each frame, there at the end", closer && lastDistance < 1.0e-4f);
    }

    std::printf("%s\n", g_failed == 0 ? "prayer_pose_selftest: all passed"
                                      : "prayer_pose_selftest: FAILED");
    return g_failed == 0 ? 0 : 1;
}
