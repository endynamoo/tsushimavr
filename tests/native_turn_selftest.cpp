// Offline checks for turning Jin's body (src/game/NativeTurn.h).
//
//   build\bin\native_turn_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "game/NativeTurn.h"

using namespace tsv::nativeturn;
using tsv::nativearms::Cross;
using tsv::nativearms::Dot;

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

float Wrap(float angle) { return std::remainder(angle, 6.28318531f); }

std::vector<float> MakeSkeleton() {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = static_cast<float>(j % 13) - 6.0f;
        m[13] = static_cast<float>(j % 17) - 8.0f;
        m[14] = static_cast<float>(j % 160);
    }
    return joints;
}

float Distance(const std::vector<float>& joints, uint32_t a, uint32_t b) {
    const float* p = joints.data() + a * 16 + 12;
    const float* q = joints.data() + b * 16 + 12;
    const float d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
    return std::sqrt(Dot(d, d));
}

}  // namespace

int main() {
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const std::vector<float> rest = MakeSkeleton();
    const uint32_t hips = tsv::nativelegs::kHips;
    const uint32_t head = 18;

    for (const float degrees : {-180.0f, -100.0f, -10.0f, 45.0f, 90.0f}) {
        std::vector<float> posed = rest;
        Check("turn accepted", TurnBody(posed.data(), kCount, degrees * kDeg, up));
        Check("hips stay in place",
              std::fabs(posed[hips * 16 + 12] - rest[hips * 16 + 12]) < 1.0e-3f &&
                  std::fabs(posed[hips * 16 + 13] - rest[hips * 16 + 13]) < 1.0e-3f);
        // The camera's head position must be the drawn head's.
        float drawn[3];
        TurnedPoint(rest.data() + hips * 16 + 12, rest.data() + head * 16 + 12,
                    degrees * kDeg, drawn);
        for (int i = 0; i < 3; ++i) {
            Check("camera uses the drawn head",
                  std::fabs(drawn[i] - posed[head * 16 + 12 + i]) < 1.0e-2f, drawn[i]);
        }
        for (uint32_t j = 0; j < kCount; ++j) {
            const float* a = rest.data() + j * 16;
            const float* b = posed.data() + j * 16;
            if (!TurnsWithBody(j)) {
                Check("root markers untouched", std::memcmp(a, b, 64) == 0);
                continue;
            }
            Check("height kept", std::fabs(a[14] - b[14]) < 1.0e-3f);
            const float turned = std::atan2(b[1], b[0]);
            Check("faces the new way", std::fabs(Wrap(turned - degrees * kDeg)) < 1.0e-4f, turned);
            float cross[3];
            Cross(b, b + 4, cross);
            Check("still a rotation", std::fabs(Dot(cross, b + 8) - 1.0f) < 1.0e-3f);
            Check("body stays rigid",
                  std::fabs(Distance(posed, j, 3) - Distance(rest, j, 3)) < 1.0e-2f);
        }
    }
    {
        std::vector<float> posed = rest;
        const float notUnit[3] = {0.0f, 0.0f, 2.0f};
        Check("no turn accepted", TurnBody(posed.data(), kCount, 0.0f, up));
        Check("NaN refused", !TurnBody(posed.data(), kCount, NAN, up));
        Check("bad up refused", !TurnBody(posed.data(), kCount, 1.0f, notUnit));
        Check("short skeleton refused", !TurnBody(posed.data(), 654, 1.0f, up));
        Check("nothing changed", posed == rest);
    }

    // Hiding: every joint moves straight down by the same amount, and nothing turns,
    // shrinks or stretches.
    for (const float tilt : {0.0f, 0.3f}) {
        const float tilted[3] = {std::sin(tilt), 0.0f, std::cos(tilt)};
        std::vector<float> posed = rest;
        Check("hide accepted", SinkBody(posed.data(), kCount, tilted));
        for (uint32_t j = 0; j < kCount; ++j) {
            const float* a = rest.data() + j * 16;
            const float* b = posed.data() + j * 16;
            Check("rotation and size kept", std::memcmp(a, b, 48) == 0);
            for (int i = 0; i < 3; ++i) {
                Check("moved straight down",
                      std::fabs(a[12 + i] - tilted[i] * kHideDepth - b[12 + i]) < 1.0e-2f,
                      b[12 + i]);
            }
        }
    }
    {
        std::vector<float> posed = rest;
        const float notUnit[3] = {0.0f, 0.0f, 2.0f}, bad[3] = {NAN, 0.0f, 1.0f};
        Check("hide needs a unit up", !SinkBody(posed.data(), kCount, notUnit));
        Check("and a real one", !SinkBody(posed.data(), kCount, bad));
        Check("and the whole skeleton", !SinkBody(posed.data(), 654, up));
        Check("or it changes nothing", posed == rest);
    }

    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        BodyHeading body;
        float root = 0.0f, gaze = 0.0f, turn = 0.0f, drawn = 0.0f, largest = 0.0f;
        const auto run = [&](float seconds, bool standing) {
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                turn = body.Update(root, gaze, standing ? BodyMode::Standing : BodyMode::Game,
                                   false, dt);
                const float next = root + turn;
                largest = std::fmax(largest, std::fabs(Wrap(next - drawn)) / dt);
                drawn = next;
            }
        };
        run(1.0f, true);
        Check("starts with no turn", turn == 0.0f, turn);

        // The logged sidestep: the game turns him 100 degrees, then he stops.
        root = 100.0f * kDeg;
        run(1.0f, false);
        Check("walking follows the game", std::fabs(turn) < 1.0f * kDeg, turn);
        run(2.0f, true);
        Check("stopping faces the view", std::fabs(Wrap(root + turn - gaze)) < 3.5f * kDeg, turn);

        // Walking again gives the body back to the game.
        run(1.0f, false);
        Check("walking again follows the game", std::fabs(turn) < 1.0f * kDeg, turn);
        run(2.0f, true);

        // A short or small glance does not turn the body; a long look does.
        const float settled = root + turn;
        gaze = settled + 80.0f * kDeg;
        run(0.4f, true);
        Check("short glance ignored", std::fabs(Wrap(root + turn - settled)) < 1.0e-3f);
        gaze = settled + 35.0f * kDeg;
        run(3.0f, true);
        Check("small look ignored", std::fabs(Wrap(root + turn - settled)) < 1.0e-3f);
        gaze = settled + 80.0f * kDeg;
        run(3.0f, true);
        Check("long look followed", std::fabs(Wrap(root + turn - gaze)) < 3.5f * kDeg);
        // 45 degrees: followed now (from 40), and not with the old 50 (auto_center.txt).
        const float before = root + turn;
        gaze = before + 45.0f * kDeg;
        body.SetStanding(50.0f * kDeg, 0.5f);
        run(3.0f, true);
        Check("old setting ignores 45", std::fabs(Wrap(root + turn - before)) < 1.0e-3f);
        body.SetStanding(kStandStart, kStandWait);
        run(3.0f, true);
        Check("45 degrees followed", std::fabs(Wrap(root + turn - gaze)) < 3.5f * kDeg);
        body.SetStanding(NAN, 0.5f);
        gaze = root + turn - 38.0f * kDeg;
        run(3.0f, true);
        Check("a bad setting keeps the last", std::fabs(Wrap(root + turn - gaze)) > 30.0f * kDeg);

        // Across the seam, and no faster than the limit.
        gaze = -175.0f * kDeg;
        root = 175.0f * kDeg;
        run(1.0f, false);
        run(2.0f, true);
        Check("aligns across the seam", std::fabs(Wrap(root + turn - gaze)) < 3.5f * kDeg, turn);
        Check("never faster than 720 degrees per second", largest < 721.0f * kDeg, largest);

        // A gap keeps the turn; riding removes it at once.
        gaze = root + 90.0f * kDeg;
        run(3.0f, true);
        const float kept = turn;
        root += 1.0f;
        Check("a gap keeps the turn",
              body.Update(root, gaze, BodyMode::Standing, false, 2.0f) == kept);
        Check("and still has a turn to keep", std::fabs(kept) > 30.0f * kDeg, kept);
        Check("riding has no turn", body.Update(root, gaze, BodyMode::Walking, true, dt) == 0.0f);
        Check("NaN has no turn", body.Update(NAN, gaze, BodyMode::Standing, false, dt) == 0.0f);
        Check("finite after NaN",
              std::isfinite(body.Update(root, gaze, BodyMode::Walking, false, dt)));
    }

    // Moving: the whole body faces the view, whichever way the game faces him.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        for (int degrees = -180; degrees <= 180; degrees += 5) {
            BodyHeading body;
            body.Update(0.0f, 0.0f, BodyMode::Standing, false, dt);
            const float view = static_cast<float>(degrees) * kDeg;
            float turn = 0.0f;
            for (int i = 0; i < static_cast<int>(2.0f * fps); ++i) {
                turn = body.Update(0.0f, view, BodyMode::Walking, false, dt);
            }
            Check("body faces the view", std::fabs(Wrap(view - turn)) < 0.5f * kDeg, turn);
        }

        // Backing up, then letting go: 0.3 s for the game to spin him round, then he
        // slows down and stands. The drawn body must never leave the view.
        BodyHeading back;
        WalkGate gate;
        back.Update(0.0f, 0.0f, BodyMode::Standing, false, dt);
        float root[3] = {-14411.0f, -682416.0f, 5173.0f};
        float largest = 0.0f, late = 0.0f;
        for (int i = 0; i < static_cast<int>(4.0f * fps); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float heading = std::fmin(1.0f, t / 0.3f) * 180.0f * kDeg;
            const bool stick = t < 2.0f;
            // Speeds up over 0.2 s, and slows down over 0.6 s after letting go.
            const float speed = 425.0f * (stick ? std::fmin(1.0f, t / 0.2f)
                                                : std::fmax(0.0f, 1.0f - (t - 2.0f) / 0.6f));
            const bool standing = !stick && t > 2.8f;
            root[0] -= speed * dt;
            gate.Update(root, stick, standing, true, false, dt);
            const float turn = back.Update(heading, 0.0f,
                                           gate.following() ? BodyMode::Walking
                                           : standing       ? BodyMode::Standing
                                                            : BodyMode::Game,
                                           false, dt);
            const float off = std::fabs(Wrap(heading + turn));
            largest = std::fmax(largest, off);
            if (t > 1.0f) {
                late = std::fmax(late, off);
            }
        }
        Check("backing up does not spin the body", largest < 100.0f * kDeg, largest);
        Check("letting go does not flip it", late < 4.0f * kDeg, late);
    }
    // Running forward, then backward, with the view unchanged. The game turns the root,
    // and his 25 cm lean with it, but the drawn head must stay put in the world.
    for (int degrees = 0; degrees <= 180; degrees += 5) {
        const float root = static_cast<float>(degrees) * kDeg;
        const float middle[3] = {0.0f, 0.0f, 90.0f}, leaning[3] = {25.0f, 0.0f, 160.0f};
        float at[3];
        TurnedPoint(middle, leaning, Wrap(0.0f - root), at);  // drawn heading 0
        const float x = std::cos(root) * at[0] - std::sin(root) * at[1];
        const float y = std::sin(root) * at[0] + std::cos(root) * at[1];
        Check("head stays put when he reverses",
              std::fabs(x - 25.0f) < 1.0e-3f && std::fabs(y) < 1.0e-3f, x);
    }
    Check("standing keeps small looks free", ChestGoal(30.0f * kDeg, 0.0f) == 0.0f);
    Check("bad chest input", ChestGoal(NAN, 1.0f) == 0.0f);

    // When the body follows, and when the feet are placed too.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        struct Result {
            bool follow;
            float stride, travel;
        };
        const auto move = [&](float speed, float direction, float climb, bool input,
                              bool upright, bool released) {
            WalkGate gate;
            float root[3] = {-14411.0f, -682416.0f, 5173.0f};
            for (int i = 0; i < static_cast<int>(1.5f * fps); ++i) {
                gate.Update(root, input, speed == 0.0f, upright, released, dt);
                root[0] += std::cos(direction) * speed * dt;
                root[1] += std::sin(direction) * speed * dt;
                root[2] += climb * dt;
            }
            return Result{gate.following(), gate.stride(), gate.travel()};
        };
        for (const float direction : {1.0f, -2.0f}) {
            const Result run = move(500.0f, direction, 0.0f, true, true, false);
            Check("running follows", run.follow && run.stride > 0.9f);
            // World positions this large are only good to 0.06 cm per frame.
            Check("travel direction", std::fabs(Wrap(run.travel - direction)) < 3.0f * kDeg,
                  run.travel);
        }
        Check("walking follows", move(150.0f, 0.5f, 0.0f, true, true, false).follow);
        Check("a slope follows", move(400.0f, 0.5f, 200.0f, true, true, false).follow);
        Check("standing does not", !move(0.0f, 0.0f, 0.0f, true, true, false).follow);
        Check("moved by the game does not", !move(500.0f, 1.0f, 0.0f, false, true, false).follow);
        Check("climbing up does not", !move(70.0f, 1.0f, 150.0f, true, true, false).follow);
        const Result roll = move(500.0f, 1.0f, 0.0f, true, false, false);
        Check("a roll turns the body but leaves the legs", roll.follow && roll.stride == 0.0f);
        const Result ride = move(900.0f, 1.0f, 0.0f, true, true, true);
        Check("released does nothing", !ride.follow && ride.stride == 0.0f);

        WalkGate gate;
        const float bad[3] = {NAN, 0.0f, 0.0f};
        const float good[3] = {1.0f, 2.0f, 3.0f};
        gate.Update(bad, true, false, true, false, dt);
        Check("NaN does not", !gate.following() && gate.stride() == 0.0f);
        gate.Update(good, true, false, true, false, dt);
        gate.Update(good, true, false, true, false, dt);
        Check("recovers from NaN", std::isfinite(gate.speed()) && gate.speed() < 1.0f);
    }

    // Feet while walking, over a whole stride, in every direction.
    {
        using namespace tsv::nativelegs;
        const auto leg = [](std::vector<float>& joints, int side, float swing) {
            const LegJoints& l = kLegs[side];
            const float y = side == 0 ? 9.0f : -9.0f;
            const float hip[3] = {0.0f, y, 88.0f};
            const float reach[3] = {swing, 0.0f, -std::sqrt(76.0f * 76.0f - swing * swing)};
            const float down = (kThighCm * kThighCm - kShinCm * kShinCm + 76.0f * 76.0f) / 152.0f;
            const float out = std::sqrt(kThighCm * kThighCm - down * down);
            const float u[3] = {reach[0] / 76.0f, 0.0f, reach[2] / 76.0f};
            const float pole[3] = {-u[2], 0.0f, u[0]};
            for (uint32_t j = l.hip; j <= l.last; ++j) {  // spread along the bones
                float* p = joints.data() + j * 16 + 12;
                p[0] = 0.0f; p[1] = y; p[2] = 60.0f;
            }
            for (int i = 0; i < 3; ++i) {
                joints[l.hip * 16 + 12 + i] = hip[i];
                joints[l.knee * 16 + 12 + i] = hip[i] + u[i] * down + pole[i] * out;
                joints[l.ankle * 16 + 12 + i] = hip[i] + reach[i];
                joints[l.toe * 16 + 12 + i] = hip[i] + reach[i] + (i == 0 ? 14.0f : 0.0f);
            }
        };
        for (int degrees = -180; degrees <= 180; degrees += 15) {
            const float angle = static_cast<float>(degrees) * kDeg;
            for (int swing = -30; swing <= 30; swing += 5) {
                std::vector<float> walkRest = MakeSkeleton();
                leg(walkRest, 0, static_cast<float>(swing));
                leg(walkRest, 1, static_cast<float>(-swing));
                std::vector<float> posed = walkRest;
                bool feet = false;
                Check("walk accepted",
                      TurnBodyWalking(posed.data(), kCount, angle, 1.0f, 0.0f, up, &feet) && feet);
                float along[2], side[2];
                for (int s = 0; s < 2; ++s) {
                    const LegJoints& l = kLegs[s];
                    const float* a = posed.data() + l.ankle * 16 + 12;
                    const float* knee = posed.data() + l.knee * 16 + 12;
                    const float* hip = posed.data() + l.hip * 16 + 12;
                    const float cx = 0.5f * (posed[kLegs[0].hip * 16 + 12] +
                                             posed[kLegs[1].hip * 16 + 12]);
                    const float cy = 0.5f * (posed[kLegs[0].hip * 16 + 13] +
                                             posed[kLegs[1].hip * 16 + 13]);
                    const float sway = -std::sin(angle) * (s == 0 ? 9.0f : -9.0f);
                    along[s] = a[0] - cx - sway;
                    side[s] = -std::sin(angle) * (a[0] - cx) + std::cos(angle) * (a[1] - cy);
                    Check("foot keeps its stride",
                          std::fabs(along[s] - static_cast<float>(s ? -swing : swing)) < 0.1f,
                          along[s]);
                    Check("thigh length kept", std::fabs(std::hypot(knee[0] - hip[0],
                          knee[1] - hip[1], knee[2] - hip[2]) - kThighCm) < 0.05f);
                    Check("shin length kept", std::fabs(std::hypot(knee[0] - a[0],
                          knee[1] - a[1], knee[2] - a[2]) - kShinCm) < 0.05f);
                    const float bend = (knee[0] - 0.5f * (hip[0] + a[0])) * std::cos(angle) +
                                       (knee[1] - 0.5f * (hip[1] + a[1])) * std::sin(angle);
                    Check("knee bends forward", bend > 0.0f, bend);
                }
                if (std::abs(degrees) == 180 || degrees == 0) {
                    Check("legs do not cross", side[0] > 5.0f && side[1] < -5.0f, side[0]);
                }
                // The two blends meet the plain turn when he is not walking.
                std::vector<float> plain = walkRest, blended = walkRest;
                TurnBody(plain.data(), kCount, angle, up);
                TurnBodyWalking(blended.data(), kCount, angle, 0.0f, 0.0f, up, &feet);
                Check("no stride is a plain turn", plain == blended);
            }
        }
        // A lifted right foot, kicked up behind a forward run. The planted foot is
        // never lowered or tilted; the lifted one is, the more the body is turned.
        for (int degrees = -180; degrees <= 180; degrees += 15) {
            const float angle = static_cast<float>(degrees) * kDeg;
            std::vector<float> kick = MakeSkeleton();
            leg(kick, 0, 10.0f);
            leg(kick, 1, -10.0f);
            const LegJoints& l = kLegs[1];
            const float hip[3] = {0.0f, -9.0f, 88.0f};
            const float reach[3] = {-30.0f, 0.0f, -40.0f};  // ankle 48 cm up, behind him
            const float d = 50.0f, ux = reach[0] / d, uz = reach[2] / d;
            const float down = (kThighCm * kThighCm - kShinCm * kShinCm + d * d) / (2.0f * d);
            const float outward = std::sqrt(kThighCm * kThighCm - down * down);
            const float knee[3] = {hip[0] + ux * down - uz * outward, hip[1],
                                   hip[2] + uz * down + ux * outward};
            for (int i = 0; i < 3; ++i) {
                kick[l.knee * 16 + 12 + i] = knee[i];
                kick[l.ankle * 16 + 12 + i] = hip[i] + reach[i];
                kick[l.toe * 16 + 12 + i] = hip[i] + reach[i] - (i == 2 ? 15.0f : 0.0f);
            }
            std::vector<float> posed = kick;
            bool feet = false;
            Check("kick accepted",
                  TurnBodyWalking(posed.data(), kCount, angle, 1.0f, 0.0f, up, &feet) && feet);
            const float planted = kick[kLegs[0].ankle * 16 + 14];
            Check("planted foot keeps its height",
                  std::fabs(posed[kLegs[0].ankle * 16 + 14] - planted) < 0.05f);
            const float* a = posed.data() + kLegs[0].ankle * 16;
            Check("planted foot stays level", std::fabs(a[10] - 1.0f) < 1.0e-3f, a[10]);
            const float before = kick[l.ankle * 16 + 14] - planted;
            const float lift = posed[l.ankle * 16 + 14] - planted;
            const float expected = before * (1.0f - 0.3f * (1.0f - std::cos(angle)));
            Check("lifted foot is lowered", std::fabs(lift - expected) < 0.1f, lift);
            const float toe = posed[l.toe * 16 + 14] - posed[l.ankle * 16 + 14];
            if (degrees == 0) {
                Check("forward kick unchanged", posed == kick);
            }
            if (std::abs(degrees) == 180) {
                Check("backward kick is low", lift < 0.45f * before, lift);
                Check("backward foot is flat", toe > -7.0f && toe < -4.0f, toe);
            }
        }
        // A dodge the game animates sideways: the stride is kept along the movement.
        for (const float travel : {1.57079633f, -1.57079633f, 3.14159265f}) {
            std::vector<float> rest2 = MakeSkeleton();
            leg(rest2, 0, 20.0f);
            leg(rest2, 1, -20.0f);
            std::vector<float> posed = rest2;
            bool feet = false;
            Check("sideways travel accepted",
                  TurnBodyWalking(posed.data(), kCount, 0.5f, 1.0f, travel, up, &feet) && feet);
            for (int s2 = 0; s2 < 2; ++s2) {
                const auto place = [&](const std::vector<float>& j) {
                    const float cx = 0.5f * (j[kLegs[0].hip * 16 + 12] + j[kLegs[1].hip * 16 + 12]);
                    const float cy = 0.5f * (j[kLegs[0].hip * 16 + 13] + j[kLegs[1].hip * 16 + 13]);
                    const float* ankle = j.data() + kLegs[s2].ankle * 16 + 12;
                    return std::pair<float, float>{ankle[0] - cx, ankle[1] - cy};
                };
                const auto [x, y] = place(rest2);
                const auto [px, py] = place(posed);
                const float c = std::cos(travel), sn = std::sin(travel);
                const float sideways = -x * sn + y * c;
                const float want = x * c + y * sn - std::sin(0.5f) * sideways;
                Check("stride kept along the movement",
                      std::fabs(px * c + py * sn - want) < 0.1f, px * c + py * sn - want);
            }
        }

        // Legs that cannot be used still turn with the body, and say so.
        std::vector<float> odd = MakeSkeleton(), plain = odd;
        bool feet = true;
        Check("odd legs still turn", TurnBodyWalking(odd.data(), kCount, 1.0f, 1.0f, 0.0f, up, &feet));
        TurnBody(plain.data(), kCount, 1.0f, up);
        Check("as a plain turn", !feet && odd == plain);
    }

    std::printf("nativeturn: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
