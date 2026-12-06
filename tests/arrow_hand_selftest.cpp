// Offline checks for the draw hand with an arrow (ArrowHand.h): the poses for each stage, their
// 0.1 s blend, the pinch and the hook as posed, the nock in the hook as the solve sees it, the
// arrow seated in the hand, and the straight wrist. Run:
//   build\bin\arrow_hand_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "game/ArrowHand.h"
#include "game/ArrowNock.h"

using namespace tsv;
using namespace tsv::arrowhand;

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

constexpr float kDeg = 0.0174532925f;
constexpr float kStep = 1.0f / 72.0f;  // an image at 72 fps
const float kNan = std::numeric_limits<float>::quiet_NaN();

float Distance(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

float AngleOf(const float a[3], const float b[3]) {
    const float c = nativearms::Dot(a, b) / std::sqrt(nativearms::Dot(a, a) * nativearms::Dot(b, b));
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, c)));
}

// The made-up skeleton of finger_pose_selftest: flat, straight hands. The right one has its
// fingers along -X, its palm -Y and its thumb's side +Z, its own X pointing back.
struct Skeleton {
    std::vector<float> m = std::vector<float>(655 * 16, 0.0f);

    Skeleton() {
        for (int side = 0; side < 2; ++side) {
            for (uint32_t j = 0; j < 25; ++j) {
                float* a = At(side, j);
                a[0] = a[5] = a[10] = a[15] = 1.0f;
            }
            const float z[fingers::kFingers] = {0.3f, 2.3f, 4.2f, 5.7f, -2.5f};
            for (int f = 0; f < fingers::kFingers; ++f) {
                const float start = f == fingers::kThumb ? 3.3f : 9.7f;
                const float x[4] = {f == fingers::kThumb ? 0.0f : 3.0f, start, start + 4.0f,
                                    start + 6.6f};
                for (int i = 0; i < 4; ++i) {
                    if (f == fingers::kThumb && i == 0) {
                        continue;
                    }
                    float* a = At(side, fingers::kChain[f][i]);
                    const float s = side == 0 ? 1.0f : -1.0f;
                    a[12] = s * x[i];
                    a[13] = 0.0f;
                    a[14] = s * z[f];
                    const float own[9] = {1, 0, 0, 0, 0, 1, 0, -1, 0};
                    const float thumb[9] = {1, 0, 0, 0, -1, 0, 0, 0, -1};
                    for (int row = 0; row < 3; ++row) {
                        std::memcpy(a + row * 4, (f == fingers::kThumb ? thumb : own) + row * 3,
                                    3 * sizeof(float));
                    }
                }
            }
        }
    }

    float* At(int side, uint32_t joint) {
        return m.data() + (fingers::kHands[side] + joint) * 16;
    }

    fingers::Finger Get(int side, int finger) {
        fingers::Finger out{};
        Check("read: a finger", fingers::Read(m.data(), side, finger, &out));
        return out;
    }

    // The right hand in one of the arrow's grips.
    void Pose(int grip) {
        float share[fingers::kGripCount] = {};
        share[grip] = 1.0f;
        Check("pose: the hand changes", fingers::PoseHand(m.data(), 1, 0.0f, share));
    }
};

float TotalBend(const fingers::Finger& f) { return f.bend[0] + f.bend[1] + f.bend[2]; }

void TestPoseFor() {
    Check("pose: no arrow, the game's", PoseFor(false, false) == Pose::None);
    Check("pose: no arrow on the string either", PoseFor(false, true) == Pose::None);
    Check("pose: a free arrow is pinched", PoseFor(true, false) == Pose::Free);
    Check("pose: on the string it is hooked", PoseFor(true, true) == Pose::Hooked);
    Check("pose: names", std::strcmp(PoseName(Pose::Hooked), "hooked") == 0 &&
                             std::strcmp(PoseName(Pose::Free), "free") == 0 &&
                             std::strcmp(PoseName(Pose::None), "none") == 0);
}

void TestBlend() {
    Blend blend;
    Check("blend: nothing to start with", blend.in() == 0.0f && blend.free() == 0.0f &&
                                              blend.hooked() == 0.0f);
    // Taken from the quiver: in 0.1 s, eased, all of it the free hold.
    float last = 0.0f, most = 0.0f;
    for (int i = 0; i < 4; ++i) {
        blend.Update(Pose::Free, 0.0125f);
    }
    Check("blend: half way after 0.05 s", std::fabs(blend.in() - 0.5f) < 1.0e-4f);
    Check("blend: all of it the free hold", blend.hooked() == 0.0f &&
                                                std::fabs(blend.free() - blend.in()) < 1.0e-6f);
    for (int i = 0; i < 4; ++i) {
        blend.Update(Pose::Free, 0.0125f);
    }
    Check("blend: in after 0.1 s", std::fabs(blend.free() - 1.0f) < 1.0e-5f);
    // The nock: a cross-fade to the hook in 0.1 s that never lets the game's fingers through.
    bool whole = true, rising = true;
    last = blend.hooked();
    for (int i = 0; i < 8; ++i) {
        blend.Update(Pose::Hooked, kStep);
        whole = whole && std::fabs(blend.free() + blend.hooked() - 1.0f) < 1.0e-5f;
        rising = rising && blend.hooked() >= last;
        most = std::fmax(most, blend.hooked() - last);
        last = blend.hooked();
    }
    Check("blend: the free hold and the hook add up to the whole hand", whole);
    Check("blend: the hook only comes in", rising);
    Check("blend: hooked after 0.1 s", std::fabs(blend.hooked() - 1.0f) < 1.0e-5f);
    Check("blend: no jump on the way (at most a quarter an image)", most < 0.25f && most > 0.0f);
    // Loosed: the game's fingers again in 0.1 s.
    for (int i = 0; i < 4; ++i) {
        blend.Update(Pose::None, 0.0125f);
    }
    Check("blend: half way out after 0.05 s", std::fabs(blend.in() - 0.5f) < 1.0e-4f &&
                                                  std::fabs(blend.hooked() - 0.5f) < 1.0e-4f);
    for (int i = 0; i < 4; ++i) {
        blend.Update(Pose::None, 0.0125f);
    }
    Check("blend: out after 0.1 s", blend.in() == 0.0f && blend.hooked() == 0.0f &&
                                        blend.free() == 0.0f);
    // An arrow that comes straight onto the string (the triggers' bow) never shows the pinch.
    bool neverFree = true;
    for (int i = 0; i < 10; ++i) {
        blend.Update(Pose::Hooked, kStep);
        neverFree = neverFree && blend.free() == 0.0f;
    }
    Check("blend: straight to the hook from the game's fingers", neverFree &&
                                                                    blend.hooked() == 1.0f);
    // Let down while it is half way out, and nocked again: from where it was.
    blend.Update(Pose::None, 0.05f);
    const float was = blend.hooked();
    blend.Update(Pose::Free, kStep);
    Check("blend: back in from where it was, no jump",
          std::fabs(blend.free() + blend.hooked() - blend.in()) < 1.0e-5f &&
              std::fabs(blend.in() - was) < 0.25f);
    // Times that are not an image's change nothing.
    const float in = blend.in(), hooked = blend.hooked();
    for (const float dt : {kNan, -0.01f, 0.6f, std::numeric_limits<float>::infinity()}) {
        blend.Update(Pose::None, dt);
    }
    Check("blend: a bad time changes nothing", blend.in() == in && blend.hooked() == hooked);
}

void TestTables() {
    using fingers::kGripPoses;
    using fingers::kRightArrow;
    using fingers::kRightDraw;
    Check("tables: both for the right hand",
          kGripPoses[kRightArrow].side == 1 && kGripPoses[kRightDraw].side == 1);
    Check("tables: the right thumb's base stays the game's",
          !kGripPoses[kRightArrow].base && !kGripPoses[kRightDraw].base);
    const auto& hook = kGripPoses[kRightDraw].bend;
    const auto& pinch = kGripPoses[kRightArrow].bend;
    // The hook: the index and middle fingers straight at the knuckle, bent in the middle.
    for (int f = 0; f < 2; ++f) {
        Check("tables: the hook's back of the hand is flat", hook[f][0] <= 20.0f);
        Check("tables: the hook bends at the middle joints", hook[f][1] >= 80.0f &&
                                                                 hook[f][2] >= 40.0f);
    }
    for (int f = 2; f < 4; ++f) {
        Check("tables: the ring and little fingers curled out of the string",
              hook[f][0] >= 40.0f && hook[f][0] + hook[f][1] + hook[f][2] >= 170.0f);
    }
    Check("tables: the thumb relaxed in the hook",
          hook[fingers::kThumb][0] + hook[fingers::kThumb][1] + hook[fingers::kThumb][2] <=
              45.0f);
    Check("tables: the pinch's thumb closes on the index",
          pinch[fingers::kThumb][0] + pinch[fingers::kThumb][1] >= 40.0f);
    bool loose = true;
    for (int f = 1; f < 4; ++f) {
        loose = loose && pinch[f][0] >= pinch[f - 1][0] && pinch[f][1] < 90.0f;
    }
    Check("tables: the pinch's other fingers loosely curled, more toward the little", loose);
}

void TestPoints() {
    // The hook, as posed.
    Skeleton hook;
    hook.Pose(fingers::kRightDraw);
    const fingers::Finger index = hook.Get(1, 0), middle = hook.Get(1, 1);
    for (const fingers::Finger* f : {&index, &middle}) {
        float last[3], forward[3] = {-1.0f, 0.0f, 0.0f};  // the right hand's fingers
        for (int k = 0; k < 3; ++k) {
            last[k] = f->tip[k] - f->joint[3][k];
        }
        Check("points: the hooked fingers' tips point back at the palm",
              nativearms::Dot(last, forward) < 0.0f);
    }
    float point[3];
    Check("points: the hook", HookPoint(index.joint[3], middle.joint[3], point));
    Check("points: the hook between the index and middle fingers",
          std::fabs(Distance(point, index.joint[3]) - Distance(point, middle.joint[3])) < 1.0e-4f);
    // On the palm's side of the knuckles (the right palm is -Y), and ahead of the wrist.
    Check("points: the hook below the knuckles, in the fingers",
          index.joint[1][1] - point[1] > 2.0f && point[0] < -8.0f);
    float far_[3] = {middle.joint[3][0], middle.joint[3][1], middle.joint[3][2] + 9.0f};
    Check("points: no hook from fingers of two hands", !HookPoint(index.joint[3], far_, point));
    float bad[3] = {kNan, 0.0f, 0.0f};
    Check("points: no hook from what is not a number", !HookPoint(bad, middle.joint[3], point));

    // The pinch, as posed: halfway between the thumb's tip and the index's middle bone.
    Skeleton pinch;
    pinch.Pose(fingers::kRightArrow);
    const fingers::Finger pIndex = pinch.Get(1, 0), pThumb = pinch.Get(1, fingers::kThumb);
    float at[3];
    Check("points: the pinch", PinchPoint(pIndex, pThumb, at));
    float side[3];
    for (int k = 0; k < 3; ++k) {
        side[k] = 0.5f * (pIndex.joint[2][k] + pIndex.joint[3][k]);
    }
    Check("points: halfway between the thumb and the index's side",
          std::fabs(Distance(at, side) - Distance(at, pThumb.tip)) < 1.0e-4f &&
              std::fabs(Distance(side, pThumb.tip) - 2.0f * Distance(at, side)) < 1.0e-4f);
    fingers::Finger broken = pThumb;
    broken.tip[1] = kNan;
    Check("points: no pinch from what is not a number", !PinchPoint(pIndex, broken, at));

    // The nock: the knuckle, the hook as far as it is in.
    const float knuckle[3] = {0.0f, 0.0f, 0.0f}, hooked[3] = {4.0f, -2.0f, 0.0f};
    float nock[3];
    NockAt(knuckle, hooked, 0.0f, nock);
    Check("nock: the knuckle without the hook", Distance(nock, knuckle) == 0.0f);
    NockAt(knuckle, hooked, 1.0f, nock);
    Check("nock: the hook once it is in", Distance(nock, hooked) < 1.0e-6f);
    NockAt(knuckle, hooked, 0.5f, nock);
    Check("nock: half way while it comes in", std::fabs(nock[0] - 2.0f) < 1.0e-6f &&
                                                  std::fabs(nock[1] + 1.0f) < 1.0e-6f);
    NockAt(knuckle, hooked, kNan, nock);
    Check("nock: not a number, the knuckle", Distance(nock, knuckle) == 0.0f);
    NockAt(knuckle, nullptr, 1.0f, nock);
    Check("nock: no hook, the knuckle", Distance(nock, knuckle) == 0.0f);
    NockAt(knuckle, hooked, 3.0f, nock);
    Check("nock: never past the hook", Distance(nock, hooked) < 1.0e-6f);
}

// A rigid joint: turned `angle` about the unit `axis`, at `at`.
void Joint(const float axis[3], float angle, const float at[3], float out[16]) {
    std::memset(out, 0, 16 * sizeof(float));
    const float rows[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int row = 0; row < 3; ++row) {
        arrownock::Rotate(axis, angle, rows[row], out + row * 4);
    }
    std::memcpy(out + 12, at, 3 * sizeof(float));
    out[15] = 1.0f;
}

void TestSeat() {
    float axis[3] = {0.3f, 0.8f, -0.5f};
    nativearms::Normalize(axis);
    const float jointAt[3] = {10.0f, -4.0f, 120.0f};
    float held[16];
    Joint(axis, 0.7f, jointAt, held);
    const float plusX[3] = {1.0f, 0.0f, 0.0f};
    float a[3];
    arrownock::FromJoint(held, plusX, a);
    const float pinch[3] = {14.0f, -1.0f, 118.0f};
    float move[3];
    for (const float along : {0.0f, 3.0f, -2.5f}) {
        Check("seat: moves", Seat(held, plusX, along, pinch, kPinchBack, move));
        float nock[3];
        for (int k = 0; k < 3; ++k) {
            nock[k] = held[12 + k] + move[k] + a[k] * along;
        }
        float want[3];
        for (int k = 0; k < 3; ++k) {
            want[k] = pinch[k] - a[k] * kPinchBack;
        }
        Check("seat: the nock kPinchBack behind the pinch", Distance(nock, want) < 1.0e-4f);
    }
    float bent[16];
    std::memcpy(bent, held, sizeof(bent));
    bent[0] = 2.0f;
    Check("seat: not a rigid joint", !Seat(bent, plusX, 0.0f, pinch, 0.0f, move) &&
                                         move[0] == 0.0f && move[1] == 0.0f && move[2] == 0.0f);
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Check("seat: not an axis", !Seat(held, none, 0.0f, pinch, 0.0f, move));
    const float nowhere[3] = {kNan, 0.0f, 0.0f};
    Check("seat: not a place", !Seat(held, plusX, 0.0f, nowhere, 0.0f, move));
}

// The nock in the hook is the solve's nock: seated there, the arrow laid on its line has its
// nock exactly in the hook, through the whole lock-in.
void TestSolveNock() {
    const float plusX[3] = {1.0f, 0.0f, 0.0f};
    const float rest[3] = {60.0f, 5.0f, 140.0f};
    const float hook[3] = {-8.0f, -3.0f, 145.0f};
    float axis[3] = {0.0f, 0.4f, 1.0f};
    nativearms::Normalize(axis);
    for (const float angle : {0.0f, 0.9f, 2.4f}) {
        float held[16];
        const float gripAt[3] = {-12.0f, 2.0f, 138.0f};  // the game's grip, off the hook
        Joint(axis, angle, gripAt, held);
        float move[3];
        Check("solve: seated", Seat(held, plusX, 0.0f, hook, 0.0f, move));
        for (int k = 0; k < 3; ++k) {
            held[12 + k] += move[k];
        }
        arrownock::Line line;
        Check("solve: a line", arrownock::Pivot(rest, hook, nullptr, 12.0f * kDeg, &line));
        float onLine[16], slid = -1.0f;
        Check("solve: solved", arrownock::SolveArrow(held, plusX, hook, rest, line, 0.0f, onLine,
                                                     &slid));
        Check("solve: the arrow's nock in the hook", Distance(onLine + 12, hook) < 1.0e-3f);
        float dir[3];
        arrownock::FromJoint(onLine, plusX, dir);
        Check("solve: the arrow toward the rest", AngleOf(dir, line.dir) < 1.0e-3f);
        float most = 0.0f;
        for (int i = 0; i <= 10; ++i) {
            float shown[16];
            if (nativedraw::Blend(held, onLine, 0.1f * static_cast<float>(i), shown)) {
                most = std::fmax(most, Distance(shown + 12, hook));
            }
        }
        Check("solve: the nock stays in the hook through the lock-in", most < 1.0e-3f);
    }
}

void TestStraighten() {
    nativearms::HandTarget bow{};
    const float bowWrist[3] = {50.0f, 0.0f, 140.0f};
    std::memcpy(bow.wrist, bowWrist, sizeof(bowWrist));
    bow.fingers[0] = 1.0f;  // pointing ahead
    bow.thumb[2] = 1.0f;
    float rest[3];
    RestGuess(bow, rest);
    Check("wrist: the rest at the bow hand's knuckles",
          std::fabs(rest[0] - 59.0f) < 1.0e-4f && rest[1] == 0.0f && rest[2] == 140.0f);

    nativearms::HandTarget draw{};
    const float wrist[3] = {-10.0f, 0.0f, 140.0f};
    std::memcpy(draw.wrist, wrist, sizeof(wrist));
    // Bent 60 degrees to the side at the wrist, the thumb up.
    draw.fingers[0] = std::cos(60.0f * kDeg);
    draw.fingers[1] = std::sin(60.0f * kDeg);
    draw.thumb[2] = 1.0f;
    const float line[3] = {1.0f, 0.0f, 0.0f};
    const nativearms::HandTarget full = Straighten(draw, rest, 1.0f);
    Check("wrist: straight, the hand along the arrow", AngleOf(full.fingers, line) < 1.0e-3f);
    Check("wrist: the wrist stays where it is", Distance(full.wrist, wrist) == 0.0f);
    Check("wrist: its roll is the hand's own (the thumb still up)",
          AngleOf(full.thumb, draw.thumb) < 1.0e-3f);
    Check("wrist: still a hand", std::fabs(nativearms::Dot(full.fingers, full.thumb)) < 1.0e-3f);
    const nativearms::HandTarget half = Straighten(draw, rest, 0.5f);
    const float halfAngle = AngleOf(half.fingers, line) / kDeg;
    Check("wrist: half way at half the share", halfAngle > 25.0f && halfAngle < 35.0f);
    const nativearms::HandTarget none = Straighten(draw, rest, 0.0f);
    Check("wrist: none at no share", std::memcmp(&none, &draw, sizeof(draw)) == 0);
    const nativearms::HandTarget nan = Straighten(draw, rest, kNan);
    Check("wrist: none at a share that is not a number", std::memcmp(&nan, &draw, sizeof(draw)) == 0);
    const float near_[3] = {-4.0f, 0.0f, 140.0f};
    const nativearms::HandTarget close = Straighten(draw, near_, 1.0f);
    Check("wrist: no line from a rest at the wrist", std::memcmp(&close, &draw, sizeof(draw)) == 0);
    nativearms::HandTarget away = draw;
    away.fingers[0] = -1.0f;
    away.fingers[1] = 0.0f;
    const nativearms::HandTarget back = Straighten(away, rest, 1.0f);
    Check("wrist: a hand pointing straight back is left alone",
          std::memcmp(&back, &away, sizeof(away)) == 0);
    // A smooth way in: no image turns it more than its share's step.
    float last = AngleOf(draw.fingers, line), step = 0.0f;
    for (int i = 1; i <= 20; ++i) {
        const nativearms::HandTarget now =
            Straighten(draw, rest, static_cast<float>(i) / 20.0f);
        const float angle = AngleOf(now.fingers, line);
        step = std::fmax(step, std::fabs(angle - last));
        last = angle;
    }
    Check("wrist: no jump on the way", step < 4.0f * kDeg);
}

}  // namespace

int main() {
    TestPoseFor();
    TestBlend();
    TestTables();
    TestPoints();
    TestSeat();
    TestSolveNock();
    TestStraighten();
    std::printf("arrow_hand: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
