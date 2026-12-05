// Offline checks for keeping Jin upright (src/game/NativePosture.h).
//
//   build\bin\native_posture_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/NativePosture.h"

using namespace tsv::nativeposture;
namespace legs = tsv::nativelegs;
namespace spine = tsv::nativespine;
namespace turning = tsv::nativeturn;

namespace {

constexpr uint32_t kCount = 655;
constexpr float kDeg = 0.0174532925f;
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 20) {
            std::printf("FAIL %s value=%.5f\n", name, value);
        }
    }
}

float* At(std::vector<float>& joints, uint32_t joint) {
    return joints.data() + joint * 16 + 12;
}

// A body whose spine leans so that the head is `ahead` cm in front of the hips.
std::vector<float> MakeSkeleton(float ahead) {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[14] = 90.0f;
    }
    const float lean = std::asin(ahead / 68.0f);
    const auto put = [&](uint32_t joint, float along) {
        float* p = At(joints, joint);
        p[0] = std::sin(lean) * along;
        p[1] = 0.0f;
        p[2] = 90.0f + std::cos(lean) * along;
    };
    for (uint32_t j = 13; j <= 590; ++j) {  // the head, arms and the rest
        put(j, 55.0f);
    }
    put(legs::kHips, 0.0f);
    put(4, 2.0f);
    put(5, 12.0f);
    put(7, 24.0f);
    put(10, 36.0f);
    put(spine::kNeckBase, 50.0f);
    put(kHead, 68.0f);
    for (int side = 0; side < 2; ++side) {
        const legs::LegJoints& leg = legs::kLegs[side];
        const float y = side == 0 ? 9.0f : -9.0f;
        for (uint32_t j = leg.hip; j <= leg.last; ++j) {
            At(joints, j)[0] = 0.0f;
            At(joints, j)[1] = y;
            At(joints, j)[2] = 60.0f;
        }
        const float reach = 76.0f;
        const float down = (legs::kThighCm * legs::kThighCm - legs::kShinCm * legs::kShinCm +
                            reach * reach) / (2.0f * reach);
        const float out = std::sqrt(legs::kThighCm * legs::kThighCm - down * down);
        const float p[4][3] = {{0.0f, y, 85.0f}, {out, y, 85.0f - down},
                               {0.0f, y, 85.0f - reach}, {14.0f, y, 3.0f}};
        const uint32_t chain[4] = {leg.hip, leg.knee, leg.ankle, leg.toe};
        for (int i = 0; i < 4; ++i) {
            std::memcpy(At(joints, chain[i]), p[i], sizeof(p[i]));
        }
    }
    return joints;
}

float Apart(const float* a, const float* b) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

}  // namespace

// The game's crouch (its button): the view keeps the standing height, upright stays on.
void TestGameCrouch() {
    Check("crouch: upright standing", UprightAllowed(95.0f, 1.0f, false));
    Check("crouch: upright in the game's crouch", UprightAllowed(55.0f, 1.0f, false));
    Check("crouch: not in a roll", !UprightAllowed(30.0f, 1.0f, false) && !UprightAllowed(60.0f, 1.0f, true));
    Check("crouch: not tilted", !UprightAllowed(95.0f, 0.9f, false));
    Check("crouch: not NAN", !UprightAllowed(NAN, 1.0f, false));
    StandingHead s;
    Check("view: nothing learnt, the head as it is", s.Update(55.0f, 120.0f, true, 0.01f) == 120.0f);
    Check("view: standing, the head as it is", s.Update(95.0f, 165.0f, true, 0.01f) == 165.0f && s.known());
    for (int i = 0; i < 200; ++i) {
        s.Update(95.0f, 168.0f, true, 0.02f);
    }
    Check("view: standing learnt", std::fabs(s.standing() - 168.0f) < 0.5f, s.standing());
    float h = s.Update(55.0f, 120.0f, true, 0.01f);
    Check("view: the game's crouch keeps the standing height", std::fabs(h - s.standing()) < 1e-3f && s.crouched(), h);
    Check("view: or drops at most maxDrop", std::fabs(s.Update(55.0f, 120.0f, true, 0.01f, 20.0f) - (s.standing() - 20.0f)) < 1e-3f);
    Check("view: a crouch that drops less is its own", s.Update(65.0f, 160.0f, true, 0.01f, 20.0f) == 160.0f);
    Check("view: a roll is the game's", s.Update(30.0f, 60.0f, true, 0.01f) == 60.0f && !s.crouched());
    Check("view: not on foot (riding, climbing, a move)", s.Update(55.0f, 120.0f, false, 0.01f) == 120.0f);
    Check("view: the standing height is not learnt in a crouch", std::fabs(s.standing() - 168.0f) < 0.5f);
    Check("view: NAN is passed on", std::isnan(s.Update(55.0f, NAN, true, 0.01f)));
    // Bout 174: the game's crouch holds his hips at 68 to 71 cm; a crouch-walk at 71 is not
    // standing, so the standing head is not learnt from it.
    for (int i = 0; i < 200; ++i) {
        s.Update(71.0f, 134.0f, true, 0.02f);
    }
    Check("view: bout 174, hips at 71 are the crouch, not standing",
          std::fabs(s.standing() - 168.0f) < 0.5f && s.crouched(), s.standing());
    Check("view: walking hips (90) are standing", s.Update(90.0f, 166.0f, true, 0.02f) == 166.0f &&
                                                      !s.crouched());
}

int main() {
    TestGameCrouch();
    const float up[3] = {0.0f, 0.0f, 1.0f};

    // The camera's head and the drawn head must agree, for every lean and body turn.
    for (const float ahead : {7.5f, 14.0f, 28.0f, 43.0f}) {
        for (int degrees = -180; degrees <= 180; degrees += 30) {
            const float turn = static_cast<float>(degrees) * kDeg;
            std::vector<float> joints = MakeSkeleton(ahead);
            float upright[3], camera[3];
            UprightHead(At(joints, legs::kHips), At(joints, kHead), 1.0f, up, upright);
            turning::TurnedPoint(At(joints, legs::kHips), upright, turn, camera);

            const std::vector<float> before = joints;
            Check("turn", turning::TurnBody(joints.data(), kCount, turn, up));
            Check("straighten", Straighten(joints.data(), kCount, turn, 1.0f, up));
            const float* head = At(joints, kHead);
            const float* hips = At(joints, legs::kHips);
            const float left = Apart(head, camera);
            Check("drawn head is near the camera's", left < 3.0f, left);
            Check("and at its height", std::fabs(head[2] - camera[2]) < 2.0f,
                  head[2] - camera[2]);
            Check("upright", std::fabs(Apart(head, hips) - kHeadAhead) < 3.0f,
                  Apart(head, hips));
            Check("hips do not move", Apart(hips, before.data() + legs::kHips * 16 + 12) < 1e-3f);
            if (ahead == 7.5f && degrees == 0) {
                Check("standing is left alone", Apart(head, before.data() + kHead * 16 + 12) < 0.1f);
            }

            // Auto-centre takes up what is left, exactly.
            const float shift[2] = {camera[0] - head[0], camera[1] - head[1]};
            Centre(joints.data(), kCount, shift, 0.0f, turn, up);
            Check("centred", Apart(At(joints, kHead), camera) < 0.02f,
                  Apart(At(joints, kHead), camera));
        }
    }

    // The camera's head stays put in the world as the game turns and leans him.
    for (int degrees = 0; degrees <= 180; degrees += 5) {
        const float root = static_cast<float>(degrees) * kDeg;
        const float hips[3] = {0.0f, 0.0f, 90.0f};
        const float head[3] = {14.0f + static_cast<float>(degrees) * 0.16f, 2.0f, 150.0f};
        float upright[3], at[3];
        UprightHead(hips, head, 1.0f, up, upright);
        turning::TurnedPoint(hips, upright, -root, at);  // the drawn body faces 0
        const float x = std::cos(root) * at[0] - std::sin(root) * at[1];
        const float y = std::sin(root) * at[0] + std::cos(root) * at[1];
        Check("camera does not move when he reverses",
              std::fabs(x - kHeadAhead) < 1e-3f && std::fabs(y) < 1e-3f, x);
    }
    {
        const float hips[3] = {0.0f, 0.0f, 90.0f};
        const float head[3] = {28.0f, 0.0f, 152.0f};
        float out[3];
        UprightHead(hips, head, 0.0f, up, out);
        Check("no weight is the game's head", std::memcmp(out, head, sizeof(out)) == 0);
        float last = head[2];
        for (int i = 1; i <= 20; ++i) {
            UprightHead(hips, head, static_cast<float>(i) / 20.0f, up, out);
            Check("rises as it straightens", out[2] >= last - 1e-4f, out[2]);
            last = out[2];
        }
        const float lying[3] = {60.0f, 0.0f, 80.0f};
        UprightHead(hips, lying, 1.0f, up, out);
        Check("lying down is left alone", std::memcmp(out, lying, sizeof(out)) == 0);
        const float bad[3] = {NAN, 0.0f, 150.0f};
        UprightHead(hips, bad, 1.0f, up, out);
        Check("NaN is passed on, for the caller's check", !std::isfinite(out[0]));
    }

    // Auto-centre: planted feet stay, moving feet go with the body, and it is limited.
    for (const float planted : {0.0f, 0.5f, 1.0f}) {
        std::vector<float> joints = MakeSkeleton(7.5f);
        const std::vector<float> before = joints;
        const float shift[2] = {6.0f, -4.0f};
        Centre(joints.data(), kCount, shift, planted, 0.0f, up);
        Check("body moved", std::fabs(At(joints, kHead)[0] - before[kHead * 16 + 12] - 6.0f) < 1e-3f);
        for (int side = 0; side < 2; ++side) {
            const legs::LegJoints& leg = legs::kLegs[side];
            const float* ankle = At(joints, leg.ankle);
            const float* old = before.data() + leg.ankle * 16 + 12;
            Check("feet move by the unplanted part",
                  std::fabs(ankle[0] - old[0] - 6.0f * (1.0f - planted)) < 0.05f &&
                      std::fabs(ankle[1] - old[1] + 4.0f * (1.0f - planted)) < 0.05f,
                  ankle[0] - old[0]);
            Check("feet keep their height", std::fabs(ankle[2] - old[2]) < 0.05f);
            const float* knee = At(joints, leg.knee);
            const float shin = std::sqrt(Apart(knee, ankle) * Apart(knee, ankle) +
                                         (knee[2] - ankle[2]) * (knee[2] - ankle[2]));
            Check("shin length kept", std::fabs(shin - legs::kShinCm) < 0.05f, shin);
        }
    }
    {
        std::vector<float> joints = MakeSkeleton(7.5f);
        const std::vector<float> before = joints;
        const float far[2] = {90.0f, 0.0f}, huge[2] = {900.0f, 0.0f}, bad[2] = {NAN, 0.0f};
        Check("huge shift refused", Centre(joints.data(), kCount, huge, 0.0f, 0.0f, up) == 0.0f);
        Check("NaN shift refused", Centre(joints.data(), kCount, bad, 0.0f, 0.0f, up) == 0.0f);
        Check("short skeleton refused", Centre(joints.data(), 600, far, 0.0f, 0.0f, up) == 0.0f);
        Check("NaN straighten refused", !Straighten(joints.data(), kCount, NAN, 1.0f, up));
        Check("no straighten changes nothing",
              Straighten(joints.data(), kCount, 0.0f, 0.0f, up) && joints == before);
        Check("shift is limited",
              std::fabs(Centre(joints.data(), kCount, far, 0.0f, 0.0f, up) - kMaxCentre) < 1e-3f);
    }

    // The saddle: the spine alone straightens him and closes the gap. The hips, legs
    // and everything else outside the spine must not move at all.
    const auto onlySpineMoved = [](const std::vector<float>& a, const std::vector<float>& b) {
        return std::memcmp(a.data(), b.data(), 4 * 64) == 0 &&
               std::memcmp(a.data() + 595 * 16, b.data() + 595 * 16, (kCount - 595) * 64) == 0;
    };
    for (const float ahead : {0.0f, 7.5f, 20.0f, 28.0f, 43.0f}) {
        for (int degrees = -180; degrees < 180; degrees += 30) {
            for (const float size : {0.0f, 2.0f, 8.0f, 15.0f, 40.0f}) {
                std::vector<float> joints = MakeSkeleton(ahead);
                const std::vector<float> before = joints;
                Check("saddle straighten", Straighten(joints.data(), kCount, 0.0f, 1.0f, up));
                const float angle = static_cast<float>(degrees) * kDeg;
                const float shift[3] = {std::cos(angle) * size, std::sin(angle) * size, 0.0f};
                const float from[2] = {At(joints, kHead)[0], At(joints, kHead)[1]};
                Check("saddle centre", SeatCentre(joints.data(), kCount, shift, up));
                const float scale = size > kMaxSeatCentre ? kMaxSeatCentre / size : 1.0f;
                const float goal[2] = {from[0] + shift[0] * scale, from[1] + shift[1] * scale};
                Check("head reaches the eye, up to the limit",
                      Apart(At(joints, kHead), goal) < 0.5f, Apart(At(joints, kHead), goal));
                Check("hips, legs and gear stay in the saddle", onlySpineMoved(before, joints));
                const float* hips = At(joints, legs::kHips);
                const float* neck = At(joints, spine::kNeckBase);
                const float length = std::sqrt(Apart(neck, hips) * Apart(neck, hips) +
                                               (neck[2] - hips[2]) * (neck[2] - hips[2]));
                Check("his back does not stretch", length < 50.5f, length);
            }
        }
    }
    {
        std::vector<float> joints = MakeSkeleton(7.5f);
        const std::vector<float> before = joints;
        const float bad[3] = {NAN, 0.0f, 0.0f}, huge[3] = {900.0f, 0.0f, 0.0f},
                    some[3] = {5.0f, 0.0f, 0.0f};
        Check("NaN gap refused", !SeatCentre(joints.data(), kCount, bad, up));
        Check("huge gap refused", !SeatCentre(joints.data(), kCount, huge, up));
        Check("short skeleton refused", !SeatCentre(joints.data(), 600, some, up));
        At(joints, kHead)[2] = 95.0f;  // bent right over, as when getting on
        const std::vector<float> over = joints;
        Check("bent right over is left alone",
              !SeatCentre(joints.data(), kCount, some, up) && joints == over);
        Check("refusals change nothing else", onlySpineMoved(before, joints));
    }

    // A tilted root, as on the horse. Seen from the world, the same body must get the
    // same result as with a level root.
    for (const float pitch : {-33.0f, -10.0f, 0.0f, 10.0f, 33.0f}) {
        for (const float roll : {-20.0f, 0.0f, 20.0f}) {
            // Rows forward, left and up: rolled, pitched, and turned to face 2 radians.
            const float p = pitch * kDeg, r = roll * kDeg, h = 2.0f;
            const float f[3] = {std::cos(p) * std::cos(h), std::cos(p) * std::sin(h),
                                std::sin(p)};
            const float side[3] = {-std::sin(h), std::cos(h), 0.0f};
            float top[3];
            tsv::nativearms::Cross(f, side, top);
            float world[16] = {0.0f};
            for (int i = 0; i < 3; ++i) {
                world[i] = f[i];
                world[4 + i] = side[i] * std::cos(r) + top[i] * std::sin(r);
                world[8 + i] = -side[i] * std::sin(r) + top[i] * std::cos(r);
            }
            world[12] = -20000.0f;
            world[13] = -674000.0f;
            world[14] = 4900.0f;
            world[15] = 1.0f;
            const float tiltedUp[3] = {world[2], world[6], world[10]};
            const auto toWorld = [&](const float* v, float* w) {
                for (int i = 0; i < 3; ++i) {
                    w[i] = v[0] * world[i] + v[1] * world[4 + i] + v[2] * world[8 + i];
                }
            };
            const auto toRoot = [&](const float* w, float* v) {
                for (int row = 0; row < 3; ++row) {
                    v[row] = tsv::nativearms::Dot(w, world + row * 4);
                }
            };
            // A body that is level in the world, put into the tilted root's frame.
            std::vector<float> joints = MakeSkeleton(28.0f);
            for (uint32_t j = 0; j < kCount; ++j) {
                for (int row = 0; row < 4; ++row) {
                    const float v[3] = {joints[j * 16 + row * 4], joints[j * 16 + row * 4 + 1],
                                        joints[j * 16 + row * 4 + 2]};
                    const float w[3] = {v[0] * std::cos(h) - v[1] * std::sin(h),
                                        v[0] * std::sin(h) + v[1] * std::cos(h), v[2]};
                    toRoot(w, joints.data() + j * 16 + row * 4);
                }
            }
            const std::vector<float> before = joints;

            // The exact mistake: an eye straight above, or on, the head leaves no gap.
            float eye[3], gap[3];
            toWorld(At(joints, kHead), eye);
            for (const float above : {0.0f, 8.0f, 100.0f}) {
                const float at[3] = {eye[0], eye[1], eye[2] + above};
                HeadGap(at, world, At(joints, kHead), gap);
                Check("no false gap under tilt",
                      std::sqrt(tsv::nativearms::Dot(gap, gap)) < 0.02f, gap[0]);
            }
            const float off[3] = {eye[0] + 6.0f, eye[1] - 8.0f, eye[2] + 30.0f};
            HeadGap(off, world, At(joints, kHead), gap);
            Check("a real gap keeps its size",
                  std::fabs(std::sqrt(tsv::nativearms::Dot(gap, gap)) - 10.0f) < 0.02f);
            Check("and is level", std::fabs(tsv::nativearms::Dot(gap, tiltedUp)) < 0.02f);

            // The camera's head and the drawn head agree, 7.5 cm ahead of the hips.
            float camera[3];
            UprightHead(At(joints, legs::kHips), At(joints, kHead), 1.0f, tiltedUp, camera);
            Check("tilted straighten", Straighten(joints.data(), kCount, 0.0f, 1.0f, tiltedUp));
            float drawn[3], wanted[3], hips[3];
            toWorld(At(joints, kHead), drawn);
            toWorld(camera, wanted);
            toWorld(At(joints, legs::kHips), hips);
            Check("drawn head is near the camera's under tilt", Apart(drawn, wanted) < 3.0f,
                  Apart(drawn, wanted));
            Check("and at its height", std::fabs(drawn[2] - wanted[2]) < 2.0f,
                  drawn[2] - wanted[2]);
            Check("upright in the world", std::fabs(Apart(drawn, hips) - kHeadAhead) < 1.0f,
                  Apart(drawn, hips));

            // Then the saddle closes what is left, and only the spine has moved.
            HeadGap(wanted, world, At(joints, kHead), gap);
            Check("tilted saddle centre",
                  SeatCentre(joints.data(), kCount, gap, tiltedUp));
            toWorld(At(joints, kHead), drawn);
            Check("head under the camera", Apart(drawn, wanted) < 0.3f, Apart(drawn, wanted));
            Check("hips and legs stay put under tilt", onlySpineMoved(before, joints));
        }
    }

    // Squaring: whatever turn the stance gives the chest, the shoulders end up square
    // with the drawn body, and the hips and legs are not touched.
    for (int stance = -80; stance <= 80; stance += 8) {
        for (int degrees = -180; degrees <= 180; degrees += 45) {
            for (const float amount : {0.0f, 0.5f, 1.0f}) {
                const float turn = static_cast<float>(degrees) * kDeg;
                const float off = static_cast<float>(stance) * kDeg;
                std::vector<float> joints = MakeSkeleton(7.5f);
                // Chest axes: +X up the spine, +Y to his right, +Z forward.
                float* m = joints.data() + spine::kChest * 16;
                const float c = std::cos(turn + off), s = std::sin(turn + off);
                const float axes[12] = {0, 0, 1, 0, s, -c, 0, 0, c, s, 0, 0};
                std::memcpy(m, axes, sizeof(axes));
                const std::vector<float> before = joints;
                float found = 0.0f;
                Check("square accepted",
                      SquareChest(joints.data(), kCount, turn, amount, up, &found));
                if (amount == 0.0f) {
                    Check("no weight changes nothing", joints == before);
                    continue;
                }
                Check("finds the stance", std::fabs(found - off) < 1e-3f, found);
                spine::Torso torso;
                Check("chest readable", spine::ReadTorso(joints.data(), kCount, &torso));
                const float left = std::remainder(
                    std::atan2(torso.forward[1], torso.forward[0]) - turn, 6.28318531f);
                const float fixable = std::fmax(-kMaxSquare, std::fmin(kMaxSquare, off));
                Check("chest is square, as far as the spine goes",
                      std::fabs(left - (off - fixable * amount)) < 2e-3f, left);
                Check("hips and legs untouched",
                      std::memcmp(joints.data(), before.data(), 4 * 64) == 0 &&
                          std::memcmp(joints.data() + 595 * 16, before.data() + 595 * 16,
                                      42 * 64) == 0);
            }
        }
    }
    {
        std::vector<float> joints = MakeSkeleton(7.5f);
        float* m = joints.data() + spine::kChest * 16;
        const float backward[12] = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0};
        std::memcpy(m, backward, sizeof(backward));
        const std::vector<float> before = joints;
        Check("a chest facing backward is left alone",
              !SquareChest(joints.data(), kCount, 0.0f, 1.0f, up) && joints == before);
        const float side[12] = {0, 1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0};
        std::memcpy(m, side, sizeof(side));
        const std::vector<float> lying = joints;
        Check("lying on his side is left alone",
              !SquareChest(joints.data(), kCount, 0.0f, 1.0f, up) && joints == lying);
        Check("NaN refused", !SquareChest(joints.data(), kCount, NAN, 1.0f, up));
        Check("short skeleton refused", !SquareChest(joints.data(), 600, 0.0f, 1.0f, up));
    }

    // The weight eases in and out, and riding ends it at once.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        UprightWeight weight;
        float value = 0.0f, largest = 0.0f;
        const auto run = [&](float seconds, bool wanted) {
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                const float next = weight.Update(wanted, false, dt);
                largest = std::fmax(largest, std::fabs(next - value));
                value = next;
            }
        };
        run(1.0f, true);
        Check("eases in", value > 0.98f, value);
        run(1.0f, false);
        Check("eases out", value < 0.02f, value);
        Check("never jumps", largest < 0.12f, largest);
        run(1.0f, true);
        Check("riding ends it", weight.Update(true, true, dt) == 0.0f);
        Check("a gap starts full", weight.Update(true, false, 2.0f) == 1.0f);
        Check("or off", weight.Update(false, false, 2.0f) == 0.0f);
    }

    // SeatLift: only the upper body (7-590) moves, along world up, at most 6 cm.
    {
        std::vector<float> joints(kCount * 16, 0.0f);
        for (uint32_t j = 0; j < kCount; ++j) {
            joints[j * 16 + 12] = static_cast<float>(j);
            joints[j * 16 + 14] = 100.0f;
        }
        const std::vector<float> before = joints;
        const float tilted[3] = {0.0f, 0.6f, 0.8f};
        const float notUnit[3] = {0.0f, 0.0f, 2.0f};
        Check("lift returns the move", SeatLift(joints.data(), kCount, 3.0f, tilted) == 3.0f);
        bool only = true;
        for (uint32_t j = 0; j < kCount; ++j) {
            const bool upper = j >= kUpperFirst && j <= kUpperLast;
            for (int i = 0; i < 3; ++i) {
                const float want = before[j * 16 + 12 + i] + (upper ? tilted[i] * 3.0f : 0.0f);
                only = only && std::fabs(joints[j * 16 + 12 + i] - want) < 1.0e-4f;
            }
            for (int i = 0; i < 12; ++i) {
                only = only && joints[j * 16 + i] == before[j * 16 + i];
            }
        }
        Check("only the upper body moves, along up", only);
        Check("at most 6 cm", SeatLift(joints.data(), kCount, -40.0f, tilted) == -kMaxSeatLift);
        Check("a tiny gap is left", SeatLift(joints.data(), kCount, 0.001f, tilted) == 0.0f);
        Check("needs a unit up", std::isnan(SeatLift(joints.data(), kCount, 2.0f, notUnit)));
        Check("needs a number", std::isnan(SeatLift(joints.data(), kCount, NAN, tilted)));
        Check("needs the whole skeleton", std::isnan(SeatLift(joints.data(), 590, 2.0f, tilted)));
    }

    std::printf("nativeposture: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
