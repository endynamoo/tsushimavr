// Offline checks for Jin's head on the camera (src/game/HeadFollow.h, head_view.txt `follow`,
// 2026-12-09):
// 1. Frames: forward and up made square, the head joint's axes as logged, the view in his root.
// 2. Turns: axis and angle both ways, the head brought onto the headset, the neck limit and the
//    fade, too far kept.
// 3. The subtree turned rigidly about the pivot: places, axes, lengths and distances kept,
//    joints outside left alone.
// 4. The head_view.txt words `follow` and `neck_limit` (Headwear.h ParseHeadView).

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/HeadFollow.h"
#include "game/Headwear.h"

using namespace tsv::headfollow;

namespace {

int g_failed = 0;
int g_passed = 0;

void Check(const char* what, bool ok) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL: %s\n", what);
    }
}

bool Near(float a, float b, float tolerance = 1.0e-4f) { return std::fabs(a - b) <= tolerance; }

bool NearMatrix(const float a[9], const float b[9], float tolerance = 1.0e-4f) {
    for (int i = 0; i < 9; ++i) {
        if (!Near(a[i], b[i], tolerance)) return false;
    }
    return true;
}

bool Orthonormal(const float m[9]) {
    float p[9];
    TransposeMultiply(m, m, p);
    const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float det[3];
    Cross(m, m + 3, det);
    return NearMatrix(p, id, 1.0e-4f) && Near(Dot(det, m + 6), 1.0f, 1.0e-4f);
}

void Frames() {
    const float forward[3] = {2.0f, 0.0f, 0.3f};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    float f[9];
    Check("frame: made", FrameFromForwardUp(forward, up, f));
    Check("frame: orthonormal and right handed", Orthonormal(f));
    Check("frame: forward kept", Near(f[0], 2.0f / std::sqrt(4.09f)) &&
                                     Near(f[2], 0.3f / std::sqrt(4.09f)));
    Check("frame: left is +Y for forward +X, up +Z", Near(f[4], 1.0f));
    const float parallel[3] = {0.0f, 0.0f, 3.0f};
    Check("frame: parallel forward and up refused", !FrameFromForwardUp(parallel, up, f));
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    Check("frame: no forward refused", !FrameFromForwardUp(zero, up, f));

    // Head joint 18 as logged on a body facing ahead: x up, y right, z forward.
    const float joint[16] = {0.08f, -0.02f, 1.00f, 0, -0.02f, -1.00f, -0.02f, 0,
                             1.00f, -0.02f, -0.09f, 0, 3.0f, 0.0f, 160.0f, 1};
    float head[9];
    Check("head joint: frame made", HeadFrameFromJoint(joint, head));
    Check("head joint: faces forward", head[0] > 0.99f);
    Check("head joint: left is +Y", head[4] > 0.99f);
    Check("head joint: up is +Z", head[8] > 0.99f);

    // His root turned 90 degrees left in the world: world +Y is his forward.
    const float root[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 0, 1};
    const float viewForward[3] = {0.0f, 1.0f, 0.0f};
    const float viewUp[3] = {0.0f, 0.0f, 1.0f};
    float view[9];
    Check("view: in his root frame", ViewFrameInModel(root, viewForward, viewUp, view));
    const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    Check("view: straight ahead of him is the identity", NearMatrix(view, id));
}

void Turns() {
    const float axis[3] = {0.0f, 0.0f, 1.0f};
    float yaw[9];
    FromAxisAngle(axis, 30.0f * kDegree, yaw);
    const float x[3] = {1, 0, 0};
    float turned[3];
    for (int k = 0; k < 3; ++k) turned[k] = x[0] * yaw[k] + x[1] * yaw[3 + k] + x[2] * yaw[6 + k];
    Check("axis angle: +30 about up takes forward towards left", Near(turned[0], std::cos(0.5236f), 1e-3f) &&
                                                                    Near(turned[1], std::sin(0.5236f), 1e-3f));
    Check("axis angle: orthonormal", Orthonormal(yaw));
    Check("axis angle: its angle", Near(Angle(yaw), 30.0f * kDegree));
    float back[3];
    Check("axis angle: its axis", AxisOf(yaw, back) && Near(back[2], 1.0f));
    const float tilted[3] = {0.48f, -0.6f, 0.64f};
    float t[9], a[3];
    FromAxisAngle(tilted, 1.3f, t);
    Check("axis angle: a tilted axis back", AxisOf(t, a) && Near(a[0], 0.48f) && Near(a[1], -0.6f) &&
                                               Near(a[2], 0.64f) && Near(Angle(t), 1.3f));

    // The game's head ahead, the headset turned 40 degrees left and pitched 20 down.
    const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float pitch[9], view[9];
    const float leftAxis[3] = {0.0f, 1.0f, 0.0f};
    FromAxisAngle(leftAxis, 20.0f * kDegree, pitch);  // about +Y: forward goes down
    FromAxisAngle(axis, 40.0f * kDegree, yaw);
    Multiply(pitch, yaw, view);
    Turn whole = TurnHead(id, view, 60.0f * kDegree, 1.0f);
    float result[9];
    Multiply(id, whole.delta, result);
    Check("turn: the head onto the headset", NearMatrix(result, view) && !whole.clamped && !whole.kept);
    Check("turn: looking down is down", view[2] < -0.3f);

    // A head already turned: still lands on the headset.
    float head[9];
    const float roll[3] = {1.0f, 0.0f, 0.0f};
    FromAxisAngle(roll, 0.2f, head);
    whole = TurnHead(head, view, 60.0f * kDegree, 1.0f);
    Multiply(head, whole.delta, result);
    Check("turn: from a turned head too", NearMatrix(result, view) && Orthonormal(whole.delta));

    // The neck limit: 80 degrees wanted, 50 allowed, along the same way.
    FromAxisAngle(axis, 80.0f * kDegree, view);
    Turn limited = TurnHead(id, view, 50.0f * kDegree, 1.0f);
    Check("limit: clamped", limited.clamped && Near(limited.wanted, 80.0f * kDegree) &&
                                Near(limited.used, 50.0f * kDegree));
    Check("limit: the turn is the limit", Near(Angle(limited.delta), 50.0f * kDegree));
    float along[3];
    Check("limit: the same way", AxisOf(limited.delta, along) && Near(along[2], 1.0f));
    float rest[9];
    TransposeMultiply(limited.delta, view, rest);
    Check("limit: 30 degrees left to the headset", Near(Angle(rest), 30.0f * kDegree, 1e-3f));

    // The fade.
    Turn half = TurnHead(id, view, 90.0f * kDegree, 0.5f);
    Check("fade: half the way", Near(Angle(half.delta), 40.0f * kDegree, 1e-3f));
    Turn none = TurnHead(id, view, 90.0f * kDegree, 0.0f);
    Check("fade: none at the start", NearMatrix(none.delta, id));
    Check("fade: 0 at the start, half at 125 ms, 1 after", FadeIn(1000, 1000) == 0.0f &&
                                                           Near(FadeIn(1000, 1125), 0.5f) &&
                                                           FadeIn(1000, 5000) == 1.0f &&
                                                           FadeIn(0, 5000) == 0.0f &&
                                                           FadeIn(2000, 1000) == 0.0f);

    // Too far: the game's head kept.
    FromAxisAngle(axis, 175.0f * kDegree, view);
    Turn far = TurnHead(id, view, 60.0f * kDegree, 1.0f);
    Check("too far: kept", far.kept && NearMatrix(far.delta, id));
    Turn same = TurnHead(id, id, 60.0f * kDegree, 1.0f);
    Check("already there: nothing", !same.kept && !same.clamped && NearMatrix(same.delta, id));
}

void Subtree() {
    // 30 joints: 0 to 9 the body, 10 to 19 the head, 20 to 29 the body again.
    std::vector<float> joints(30 * 16, 0.0f);
    for (int j = 0; j < 30; ++j) {
        float* m = &joints[j * 16];
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        if (j % 3 == 0) {  // a scaled one
            m[0] = m[5] = m[10] = 0.5f;
        }
        m[12] = static_cast<float>(j);
        m[13] = static_cast<float>(j % 4);
        m[14] = 150.0f + static_cast<float>(j % 7);
    }
    const std::vector<float> before = joints;
    const float pivot[3] = {10.0f, 2.0f, 153.0f};  // joint 10's place
    const float axis[3] = {0.0f, 0.6f, 0.8f};
    float delta[9];
    FromAxisAngle(axis, 0.7f, delta);
    TurnJoints(joints.data(), 30, 10, 19, pivot, delta);
    bool outsideKept = true;
    for (int j = 0; j < 30; ++j) {
        if (j >= 10 && j <= 19) continue;
        for (int i = 0; i < 16; ++i) outsideKept = outsideKept && joints[j * 16 + i] == before[j * 16 + i];
    }
    Check("subtree: the joints outside left alone", outsideKept);
    Check("subtree: the pivot joint stays put", Near(joints[10 * 16 + 12], 10.0f) &&
                                                    Near(joints[10 * 16 + 13], 2.0f) &&
                                                    Near(joints[10 * 16 + 14], 153.0f));
    bool distances = true, lengths = true, turned = true;
    for (int a = 10; a <= 19; ++a) {
        for (int b = 10; b <= 19; ++b) {
            const float* pa = &joints[a * 16 + 12];
            const float* pb = &joints[b * 16 + 12];
            const float* qa = &before[a * 16 + 12];
            const float* qb = &before[b * 16 + 12];
            const float d1 = std::hypot(pa[0] - pb[0], std::hypot(pa[1] - pb[1], pa[2] - pb[2]));
            const float d0 = std::hypot(qa[0] - qb[0], std::hypot(qa[1] - qb[1], qa[2] - qb[2]));
            distances = distances && Near(d0, d1, 1e-3f);
        }
        for (int row = 0; row < 3; ++row) {
            const float* r = &joints[a * 16 + row * 4];
            const float* q = &before[a * 16 + row * 4];
            lengths = lengths && Near(Dot(r, r), Dot(q, q), 1e-4f);
            // Each axis is the old axis times the turn.
            float want[3];
            for (int k = 0; k < 3; ++k) want[k] = q[0] * delta[k] + q[1] * delta[3 + k] + q[2] * delta[6 + k];
            turned = turned && Near(r[0], want[0]) && Near(r[1], want[1]) && Near(r[2], want[2]);
        }
        turned = turned && joints[a * 16 + 15] == 1.0f;
    }
    Check("subtree: rigid (every distance kept)", distances);
    Check("subtree: scale kept", lengths);
    Check("subtree: every axis turned", turned);
    // A place about the pivot: (p - pivot) * delta.
    const float* q = &before[15 * 16 + 12];
    const float rel[3] = {q[0] - pivot[0], q[1] - pivot[1], q[2] - pivot[2]};
    bool place = true;
    for (int k = 0; k < 3; ++k) {
        place = place && Near(joints[15 * 16 + 12 + k],
                              pivot[k] + rel[0] * delta[k] + rel[1] * delta[3 + k] + rel[2] * delta[6 + k]);
    }
    Check("subtree: a place turned about the pivot", place);
    std::vector<float> few = before;
    TurnJoints(few.data(), 12, 10, 19, pivot, delta);
    Check("subtree: never past the count", few[12 * 16 + 12] == before[12 * 16 + 12] &&
                                              few[11 * 16 + 12] != before[11 * 16 + 12]);
}

void Words() {
    using tsv::headwear::HeadView;
    using tsv::headwear::ParseHeadView;
    Check("follow: on by default", HeadView{}.follow && HeadView{}.neckLimitDeg == 60.0f);
    HeadView h = ParseHeadView("on\nfollow off\n");
    Check("follow: off", h.on && !h.follow && h.unknown == 0);
    h = ParseHeadView("follow on neck_limit 45");
    Check("follow: on and a limit", h.follow && h.neckLimitDeg == 45.0f && h.unknown == 0);
    h = ParseHeadView("neck_limit 2 neck_limit 120 neck_limit x");
    Check("neck_limit: out of 5 to 90 refused", h.neckLimitDeg == 60.0f && h.unknown == 3);
    h = ParseHeadView("follow");
    Check("follow: without on or off", h.follow && h.unknown == 1);
    h = ParseHeadView("follow maybe");
    Check("follow: a wrong word after it", h.follow && h.unknown == 2);
    Check("follow: a change is a change",
          ParseHeadView("follow off") != HeadView{} && ParseHeadView("neck_limit 30") != HeadView{});
    h = ParseHeadView("follow off off");
    Check("follow off, then off is the view's", !h.follow && !h.on && h.unknown == 0);
}

}  // namespace

int main() {
    Frames();
    Turns();
    Subtree();
    Words();
    std::printf("head_follow_selftest: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
