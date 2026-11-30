// Offline checks for drawing the horse backing up (src/game/NativeHorse.h).
//
//   build\bin\native_horse_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "game/NativeHorse.h"

using namespace tsv::nativehorse;

namespace {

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

float Distance(const float* a, const float* b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

// Mean positions from the recording. Each leg is then swung by `swing` cm.
std::vector<float> MakeHorse(const float swing[4]) {
    std::vector<float> joints(kJoints * 16, 0.0f);
    for (uint32_t j = 0; j < kJoints; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        if (!OnRoot(j)) {
            m[12] = static_cast<float>(j % 40) - 60.0f;
            m[13] = static_cast<float>(j % 7) - 3.0f;
            m[14] = 120.0f + static_cast<float>(j % 30);
        }
    }
    const float saddle[3] = {-37.0f, 0.3f, 148.3f};
    std::memcpy(At(joints, kSaddle), saddle, sizeof(saddle));
    const float front[7][3] = {{12.0f, 14.8f, 147.0f}, {39.5f, 16.0f, 115.0f},
                               {16.7f, 15.6f, 88.0f},  {32.7f, 13.9f, 52.0f},
                               {27.0f, 13.2f, 24.5f},  {30.5f, 13.1f, 14.6f},
                               {31.0f, 13.0f, 6.6f}};
    const float hind[6][3] = {{-114.6f, 17.9f, 132.6f}, {-92.7f, 19.0f, 90.5f},
                              {-131.3f, 11.4f, 54.3f},  {-119.4f, 11.3f, 21.3f},
                              {-114.3f, 11.6f, 13.6f},  {-112.8f, 11.3f, 4.8f}};
    for (int i = 0; i < 4; ++i) {
        const Leg& leg = kLegs[i];
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const uint32_t length = leg.last - leg.top + 1;
        const auto& points = front;
        for (uint32_t k = 0; k < length; ++k) {
            const float* p = i < 2 ? points[k] : hind[k];
            // The lower a joint, the more of the swing it gets.
            const float* top = i < 2 ? points[0] : hind[0];
            const float* low = i < 2 ? points[6] : hind[5];
            const float share = (top[2] - p[2]) / (top[2] - low[2]);
            float* at = At(joints, leg.top + k);
            at[0] = p[0] + swing[i] * share;
            at[1] = p[1] * side;
            at[2] = p[2];
        }
        for (uint32_t k = 0; k < 4; ++k) {  // hoof, hoof, one up, two up
            const uint32_t from = leg.last - (k < 2 ? 0 : k - 1);
            std::memcpy(At(joints, leg.extra + k), At(joints, from), 3 * sizeof(float));
        }
    }
    return joints;
}

}  // namespace

int main() {
    // Over a stride, in every direction.
    for (int degrees = -180; degrees <= 180; degrees += 15) {
        const float angle = static_cast<float>(degrees) * kDeg;
        const float c = std::cos(angle), s = std::sin(angle);
        for (int step = -30; step <= 30; step += 5) {
            const float a = static_cast<float>(step);
            const float swing[4] = {a, -a, -a, a};
            const std::vector<float> rest = MakeHorse(swing);
            std::vector<float> posed = rest;
            Check("accepted", TurnHorse(posed.data(), kJoints, angle));
            if (degrees == 0) {
                Check("no turn changes nothing", posed == rest);
                continue;
            }
            std::vector<float> before = rest;
            Check("the saddle stays in place", Distance(At(posed, kSaddle), At(before, kSaddle)) < 1e-3f);
            for (uint32_t j = 0; j < kJoints; ++j) {
                const float* x = before.data() + j * 16;
                const float* y = posed.data() + j * 16;
                if (OnRoot(j)) {
                    Check("root joints untouched", std::memcmp(x, y, 64) == 0);
                    continue;
                }
                for (int r = 0; r < 3; ++r) {
                    const float* v = y + r * 4;
                    Check("still a rotation",
                          std::fabs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] - 1.0f) < 1e-3f);
                }
            }
            // The body turns as one piece.
            for (const uint32_t j : {2u, 3u, 20u, 26u, 61u, 78u, 85u}) {
                Check("the body keeps its shape",
                      std::fabs(Distance(At(posed, j), At(posed, kSaddle)) -
                                Distance(At(before, j), At(before, kSaddle))) < 1e-2f);
                Check("and its height", std::fabs(At(posed, j)[2] - At(before, j)[2]) < 1e-3f);
            }
            for (int i = 0; i < 4; ++i) {
                const Leg& leg = kLegs[i];
                const float* hoof = At(posed, leg.last);
                const float* top = At(posed, leg.top);
                const float* oldHoof = At(before, leg.last);
                const float* oldTop = At(before, leg.top);
                Check("the hoof keeps its height", std::fabs(hoof[2] - oldHoof[2]) < 0.05f,
                      hoof[2] - oldHoof[2]);
                // Seen in the game's frame: the hoof's step along the way it walks.
                const float drawn = (hoof[0] - top[0]) * c + (hoof[1] - top[1]) * s;
                const float stride = oldHoof[0] - oldTop[0] - leg.rest;
                Check("the step follows the cosine",
                      std::fabs(drawn - leg.rest - stride * c) < 0.05f, drawn);
                if (degrees == 180 || degrees == -180) {
                    const float world = hoof[0] - top[0] + leg.rest;
                    Check("backing up, a planted hoof does not slide",
                          std::fabs(world - stride) < 0.05f, world - stride);
                }
                // The hoof keeps its angle to the ground.
                const float* m = posed.data() + leg.last * 16;
                Check("the hoof stays flat", std::fabs(m[10] - 1.0f) < 1e-3f, m[10]);
                // Nothing comes apart: each bone changes length by the stretch at most,
                // and the hoof not at all.
                for (uint32_t j = leg.top + 1; j <= leg.last; ++j) {
                    const float was = Distance(At(before, j), At(before, j - 1));
                    const float is = Distance(At(posed, j), At(posed, j - 1));
                    Check("no joint comes apart",
                          std::fabs(is / was - 1.0f) < (j > leg.hoof ? 1e-3f : 0.105f),
                          is - was);
                }
                const float full = Distance(hoof, top) / Distance(oldHoof, oldTop);
                Check("the leg hardly stretches", full > 0.89f && full < 1.11f, full);
                for (uint32_t k = 0; k < 2; ++k) {
                    Check("the extra joints stay on the hoof",
                          Distance(At(posed, leg.extra + k), hoof) < 0.02f);
                }
                Check("and above it",
                      Distance(At(posed, leg.extra + 2), At(posed, leg.last - 1)) < 0.02f &&
                          Distance(At(posed, leg.extra + 3), At(posed, leg.last - 2)) < 0.02f);
                Check("the legs stay on their own sides",
                      (-(hoof[0] - At(posed, kSaddle)[0]) * s +
                       (hoof[1] - At(posed, kSaddle)[1]) * c) *
                              (i % 2 == 0 ? 1.0f : -1.0f) > 5.0f);
            }
        }
    }

    // Big and raised steps: no bone stretches too far, and there is no jump from one
    // step to the next, even where the limits begin.
    for (int i = 0; i < 4; ++i) {
        const Leg& leg = kLegs[i];
        const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        for (const bool raise : {false, true}) {
            std::vector<float> last;
            for (int step = 0; step <= 1200; ++step) {
                std::vector<float> rest = MakeHorse(none);
                const float t = static_cast<float>(step) * 0.1f;
                const float x = raise ? 40.0f : t - 60.0f, z = raise ? t : 0.0f;
                for (uint32_t j = leg.top + 1; j <= leg.last; ++j) {
                    const float share = (At(rest, leg.top)[2] - At(rest, j)[2]) /
                                        (At(rest, leg.top)[2] - At(rest, leg.last)[2]);
                    At(rest, j)[0] += x * share;
                    At(rest, j)[2] += z * share;
                }
                for (uint32_t k = 0; k < 4; ++k) {
                    std::memcpy(At(rest, leg.extra + k), At(rest, leg.last - (k < 2 ? 0 : k - 1)),
                                3 * sizeof(float));
                }
                std::vector<float> posed = rest;
                Check("big step accepted", TurnHorse(posed.data(), kJoints, 3.14159265f));
                const float reach = Distance(At(posed, leg.hoof), At(posed, leg.top)) /
                                    Distance(At(rest, leg.hoof), At(rest, leg.top));
                Check("big steps stretch no more than the limit", reach < 1.105f, reach);
                Check("and do not shorten a leg by more than a quarter", reach > 0.75f, reach);
                Check("big steps keep the hoof's height",
                      std::fabs(At(posed, leg.last)[2] - At(rest, leg.last)[2]) < 0.05f);
                if (!last.empty()) {
                    for (uint32_t j = leg.top; j <= leg.last; ++j) {  // 1 mm steps
                        const float moved = Distance(At(posed, j), At(last, j));
                        Check("no jump between steps", moved < 1.0f, moved);
                    }
                }
                last = posed;
            }
        }
    }

    // The neck: a bend to either side comes out, spread along it, and nothing else does.
    for (int degrees = -80; degrees <= 80; degrees += 10) {
        for (const float amount : {0.0f, 0.5f, 1.0f}) {
            const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            std::vector<float> rest = MakeHorse(none);
            const float neck[6][3] = {{21.0f, 0.0f, 128.0f}, {36.0f, 0.0f, 129.0f},
                                      {48.0f, 0.0f, 145.0f}, {50.0f, 0.0f, 166.0f},
                                      {59.0f, 0.0f, 183.0f}, {78.0f, 0.0f, 190.0f}};
            for (uint32_t k = 0; k < 6; ++k) {
                std::memcpy(At(rest, 21 + k), neck[k], sizeof(neck[k]));
            }
            for (uint32_t j = kHead + 1; j <= kNeckLast; ++j) {
                const float at[3] = {90.0f, 0.0f, 170.0f};
                std::memcpy(At(rest, j), at, sizeof(at));
            }
            // Bend it like the game: a little more at each joint.
            const float part = static_cast<float>(degrees) * kDeg / 4.0f;
            for (const uint32_t joint : kNeck) {
                const float px = At(rest, joint)[0], py = At(rest, joint)[1];
                for (uint32_t j = joint; j <= kNeckLast; ++j) {
                    float* at = At(rest, j);
                    const float x = at[0] - px, y = at[1] - py;
                    at[0] = px + std::cos(part) * x - std::sin(part) * y;
                    at[1] = py + std::sin(part) * x + std::cos(part) * y;
                }
            }
            const auto bend = [](std::vector<float>& j) {
                return std::atan2(At(j, kHead)[1] - At(j, 21)[1], At(j, kHead)[0] - At(j, 21)[0]);
            };
            std::vector<float> posed = rest;
            const float from = bend(rest);
            Check("neck accepted", TurnHorse(posed.data(), kJoints, 0.0f, amount));
            if (amount == 0.0f) {
                Check("no neck change leaves the pose alone", posed == rest);
                continue;
            }
            const float size = std::fabs(from);
            const float kept = size <= kSway ? size : kSway + (size - kSway) * kPastSway;
            const float goal = from + (std::copysign(kept, from) - from) * amount;
            Check("a big side bend comes out, and sway stays",
                  std::fabs(bend(posed) - goal) < 0.02f, bend(posed));
            for (uint32_t j = 0; j < kJoints; ++j) {
                if (j < 21 || j > kNeckLast) {
                    Check("only the neck and head move",
                          std::memcmp(rest.data() + j * 16, posed.data() + j * 16, 64) == 0);
                } else {
                    Check("they keep their height",
                          std::fabs(At(posed, j)[2] - At(rest, j)[2]) < 1e-3f);
                }
            }
            for (uint32_t j = 22; j <= kHead; ++j) {
                Check("no neck bone changes length",
                      std::fabs(Distance(At(posed, j), At(posed, j - 1)) -
                                Distance(At(rest, j), At(rest, j - 1))) < 1e-2f);
            }
            const float* m = posed.data() + kHead * 16;
            const float* first = posed.data() + 21 * 16;
            const float whole = std::atan2(m[1], m[0]);
            Check("no joint takes more than its share",
                  std::fabs(std::atan2(first[1], first[0])) < std::fabs(whole) * 0.3f + 0.02f);
        }
    }
    {
        const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        std::vector<float> posed = MakeHorse(none);
        const std::vector<float> rest = posed;
        Check("NaN neck refused", !TurnHorse(posed.data(), kJoints, 1.0f, NAN) && posed == rest);
    }

    // A small turn barely moves the legs, so there is no pop when it starts.
    {
        const float swing[4] = {25.0f, -25.0f, -25.0f, 25.0f};
        std::vector<float> rest = MakeHorse(swing), posed = rest;
        TurnHorse(posed.data(), kJoints, 0.01f);
        for (const Leg& leg : kLegs) {
            Check("no pop at the start", Distance(At(posed, leg.last), At(rest, leg.last)) < 1.5f);
        }
    }

    // Anything unusable is refused, and a raised leg is turned but not swung.
    {
        const float swing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        const std::vector<float> rest = MakeHorse(swing);
        std::vector<float> posed = rest;
        Check("NaN turn refused", !TurnHorse(posed.data(), kJoints, NAN));
        Check("another skeleton refused", !TurnHorse(posed.data(), kJoints - 1, 1.0f));
        Check("refusals change nothing", posed == rest);
        std::vector<float> broken = rest;
        At(broken, 88)[0] = NAN;
        const float kept = At(broken, 10)[0];
        Check("a broken pose is refused",
              !TurnHorse(broken.data(), kJoints, 1.0f) && At(broken, 10)[0] == kept);
        std::vector<float> raised = rest;
        for (uint32_t j = kLegs[0].top + 1; j <= kLegs[0].last; ++j) {
            At(raised, j)[2] += 90.0f;
        }
        const float length = Distance(At(raised, kLegs[0].last), At(raised, kLegs[0].top));
        Check("a raised leg is accepted", TurnHorse(raised.data(), kJoints, 3.0f));
        Check("but not swung",
              std::fabs(Distance(At(raised, kLegs[0].last), At(raised, kLegs[0].top)) - length) <
                  1e-2f);
    }

    // Moving it keeps its shape, and leaves the root alone.
    {
        const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        const std::vector<float> rest = MakeHorse(none);
        std::vector<float> posed = rest;
        Check("move accepted", MoveHorse(posed.data(), kJoints, 30.0f, -40.0f));
        for (uint32_t j = 0; j < kJoints; ++j) {
            const float* a = rest.data() + j * 16;
            const float* b = posed.data() + j * 16;
            Check("only the place changes", std::memcmp(a, b, 48) == 0 && a[14] == b[14]);
            const float x = OnRoot(j) ? 0.0f : 30.0f, y = OnRoot(j) ? 0.0f : -40.0f;
            Check("by the same amount", std::fabs(b[12] - a[12] - x) < 1e-3f &&
                                            std::fabs(b[13] - a[13] - y) < 1e-3f);
        }
        posed = rest;
        Check("bad moves refused", !MoveHorse(posed.data(), kJoints, NAN, 0.0f) &&
                                       !MoveHorse(posed.data(), 121, 1.0f, 0.0f) &&
                                       posed == rest);
    }

    // The path: the game curves around, and the drawn horse goes straight.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        for (const float facing : {0.0f, 2.5f}) {
            for (const float way : {-1.0f, 1.0f}) {
                using Path = HorsePath::Mode;
                const float dt = 1.0f / fps;
                HorsePath path;
                // World positions as large as the logged ones.
                float at[2] = {-20000.0f, -674000.0f};
                float game = facing, most = 0.0f, side = 0.0f, forward = 0.0f, back = 0.0f;
                const float start[2] = {at[0], at[1]};
                float was[2] = {at[0], at[1]};
                float jump = 0.0f;
                bool began = false;
                const auto run = [&](float seconds, float speed, float rate, Path mode) {
                    side = forward = back = 0.0f;
                    for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                        game += rate * kDeg * dt;
                        at[0] += std::cos(game) * speed * dt;
                        at[1] += std::sin(game) * speed * dt;
                        path.Update(mode, true, at, facing, dt);
                        const float now[2] = {at[0] + path.x(), at[1] + path.y()};
                        const float d[2] = {now[0] - was[0], now[1] - was[1]};
                        if (began) {
                            jump = std::fmax(jump, std::hypot(d[0], d[1]) - speed * dt);
                            const float along =
                                d[0] * std::cos(facing) + d[1] * std::sin(facing);
                            side += std::fabs(-d[0] * std::sin(facing) + d[1] * std::cos(facing));
                            (along > 0.0f ? forward : back) += std::fabs(along);
                        }
                        began = true;
                        was[0] = now[0];
                        was[1] = now[1];
                        most = std::fmax(most, std::hypot(path.x(), path.y()));
                    }
                };
                run(0.1f, 0.0f, 0.0f, Path::Game);
                Check("no offset before a backup", path.x() == 0.0f && path.y() == 0.0f);
                run(1.2f, 117.0f, 150.0f * way, Path::Back);  // the recorded turn and walk
                // Rounding at these positions is up to 0.06 cm an image.
                const float rounding = 0.07f * 1.2f * fps;
                Check("no sideways movement in the turn", side < rounding, side);
                Check("and none forward", forward < rounding, forward);
                Check("without waiting for the turn",
                      back > 0.59f * 117.0f * 1.15f, back);
                Check("within the limit", most < HorsePath::kMost + 0.5f, most);
                Check("the turn itself fits in the limit", most < 0.9f * HorsePath::kMost,
                      most);
                Check("the turn needs a real offset", most > 30.0f, most);
                run(3.0f, 117.0f, 0.0f, Path::Back);
                Check("then straight back at full speed", back > 330.0f && side < 0.07f * 3.0f * fps,
                      back);
                const float held[2] = {path.x(), path.y()};
                run(3.0f, 0.0f, 0.0f, Path::Back);
                Check("nothing slides at rest", side + forward + back < 0.5f);
                run(1.2f, 200.0f, 150.0f * way, Path::Off);  // riding off: it turns back
                Check("riding off never goes backward",
                      back < rounding || most > HorsePath::kMost - 1.0f, back);
                Check("and moves off without a wait", forward > 0.5f * 200.0f * 1.15f, forward);
                Check("the limit still holds", most < HorsePath::kMost + 0.5f, most);
                run(0.5f, 0.0f, 0.0f, Path::Game);
                Check("ordinary riding does not slide at rest", side + forward + back < 0.2f);
                run(8.0f, 450.0f, 0.0f, Path::Game);
                Check("and riding closes the offset", std::hypot(path.x(), path.y()) < 0.01f);
                Check("never jumping", jump < 1.2f, jump);
                (void)start;
                (void)held;
            }
        }
    }
    {
        HorsePath path;
        const float a[2] = {0.0f, 0.0f}, b[2] = {20.0f, 10.0f}, far[2] = {900.0f, 0.0f};
        const float bad[2] = {NAN, 0.0f};
        const auto offset = [&] { return std::hypot(path.x(), path.y()); };
        const auto begin = [&] {
            path.Update(HorsePath::Mode::Back, true, a, 0.0f, 0.01f);
            path.Update(HorsePath::Mode::Back, true, b, 0.0f, 0.01f);
            return offset() > 10.0f;
        };
        Check("an offset to clear", begin());
        path.Update(HorsePath::Mode::Back, true, far, 0.0f, 0.01f);
        Check("a teleport clears it", offset() == 0.0f);
        path.Update(HorsePath::Mode::Back, false, a, 0.0f, 0.01f);
        Check("so does getting off", begin() && (path.Update(HorsePath::Mode::Back, false, b,
                                                            0.0f, 0.01f), offset() == 0.0f));
        Check("and a gap", begin() && (path.Update(HorsePath::Mode::Back, true, b, 0.0f, 2.0f),
                                       offset() == 0.0f));
        Check("and a bad place", begin() && (path.Update(HorsePath::Mode::Back, true, bad, 0.0f,
                                                        0.01f), offset() == 0.0f));
    }

    // The game horse's speed, which must not depend on the drawn one.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        HorseSpeed speed;
        float at[2] = {-20000.0f, -674000.0f};
        Check("no speed at first", !speed.Update(at, dt) && speed.speed() == 0.0f);
        const auto run = [&](float seconds, float v) {
            bool known = true;
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                at[0] += v * 0.6f * dt;
                at[1] -= v * 0.8f * dt;
                known = speed.Update(at, dt) && known;
            }
            return known;
        };
        for (const float v : {0.0f, 117.0f, 450.0f, 900.0f}) {
            Check("speed known", run(1.0f, v));
            Check("speed is right", std::fabs(speed.speed() - v) < 12.0f, speed.speed() - v);
        }
        at[0] += 1000.0f;
        Check("a teleport is not a speed", !speed.Update(at, dt) && speed.speed() == 0.0f);
        run(0.5f, 117.0f);
        Check("nor is a gap", !speed.Update(at, 2.0f) && speed.speed() == 0.0f);
        const float bad[2] = {NAN, 0.0f};
        Check("nor a bad place", !speed.Update(bad, dt) && speed.speed() == 0.0f);
        Check("nor the one after it", !speed.Update(at, dt));
        Check("and then it works again", run(1.0f, 117.0f) && speed.speed() > 100.0f);
    }

    // Which way it faces: a backup, letting go, and riding off again.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        HorseHeading horse;
        float root = 2.5f, turn = 0.0f, drawn = root, fastest = 0.0f;
        const auto run = [&](float seconds, float rate, bool backing, bool pulling,
                             bool pushing, bool riding = true) {
            for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
                root = Wrap(root + rate * kDeg * dt);
                turn = horse.Update(root, riding, backing, pulling, pushing, dt);
                const float next = Wrap(root + turn);
                fastest = std::fmax(fastest, std::fabs(Wrap(next - drawn)) / dt);
                drawn = next;
            }
        };
        run(1.0f, 60.0f, false, false, true);
        Check("ordinary riding is the game's", turn == 0.0f);
        run(0.5f, 0.0f, false, true, false);
        Check("so is the stop before a backup", turn == 0.0f);
        const float start = drawn;
        fastest = 0.0f;
        run(1.2f, 150.0f, true, true, true);  // the game turns it around
        run(3.0f, 0.0f, true, true, true);
        Check("it keeps facing the same way", std::fabs(Wrap(drawn - start)) < 1e-3f);
        Check("with a straight neck", horse.neck() > 0.99f, horse.neck());
        Check("through the game's whole turn", std::fabs(turn) > 170.0f * kDeg, turn);
        // As logged on 2026-11-29: the stick counts as pushed for 0.1 s after letting go.
        run(0.12f, 0.0f, false, false, true);
        run(5.0f, 0.0f, false, false, false);
        Check("and after letting go", std::fabs(Wrap(drawn - start)) < 1e-3f);
        for (int tap = 0; tap < 5; ++tap) {  // short pushes must not add up
            run(0.15f, 0.0f, false, false, true);
            run(0.1f, 0.0f, false, false, false);
        }
        Check("and after short taps", std::fabs(Wrap(drawn - start)) < 1e-3f);
        run(0.5f, 0.0f, false, true, false);
        run(2.0f, 0.0f, true, true, true);
        Check("a second pull keeps it too", std::fabs(Wrap(drawn - start)) < 1e-3f);
        Check("without moving at all", fastest < 1.0f * kDeg, fastest);

        // Riding straight off: the game turns back toward the drawn horse, whichever
        // way round it goes, so the drawn one hardly has to move.
        for (const float way : {1.0f, -1.0f}) {
            float moved = 0.0f, was = drawn;
            for (int i = 0; i < static_cast<int>(1.6f * fps); ++i) {
                const float left = Wrap(start - root);
                const float rate = std::fabs(left) < 3.0f * kDeg ? 0.0f : 150.0f * way;
                run(1.5f * dt, rate, false, false, true);
                moved += std::fabs(Wrap(drawn - was));
                was = drawn;
            }
            Check("riding off joins the game's heading", turn == 0.0f, turn);
            Check("and gives the neck back", horse.neck() < 0.3f, horse.neck());
            Check("and the drawn horse does not spin", moved < 20.0f * kDeg, moved);
            run(1.2f, 150.0f, true, true, true);  // back up again, for the other way
            run(1.0f, 0.0f, true, true, true);
            Check("it still holds after that", std::fabs(Wrap(drawn - start)) < 12.0f * kDeg);
        }

        // Riding off sideways: the game only comes part of the way, then the drawn horse
        // turns the rest, the short way.
        {
            const float side = Wrap(drawn + 90.0f * kDeg);
            float moved = 0.0f, was = drawn;
            for (int i = 0; i < static_cast<int>(3.0f * fps); ++i) {
                const float left = Wrap(side - root);
                const float rate =
                    std::fabs(left) < 3.0f * kDeg ? 0.0f : (left > 0.0f ? 150.0f : -150.0f);
                run(1.5f * dt, rate, false, false, true);
                moved += std::fabs(Wrap(drawn - was));
                was = drawn;
            }
            Check("sideways joins too", turn == 0.0f, turn);
            Check("by the short way", moved < 100.0f * kDeg, moved);
        }
        Check("no faster than 200 degrees a second", fastest < 202.0f * kDeg, fastest);

        run(1.0f, 150.0f, true, true, true);
        Check("a new backup holds again", turn != 0.0f);
        run(0.1f, 0.0f, true, true, true, false);
        Check("getting off ends it", turn == 0.0f);
        run(0.5f, 100.0f, true, true, true);
        Check("a gap ends it", horse.Update(root, true, false, false, false, 2.0f) == 0.0f);
        Check("NaN is the game's", horse.Update(NAN, true, true, true, true, dt) == 0.0f);
    }

    // Riding off to a side, as logged on 2026-11-29: the game's horse turns at about 115
    // to 150 degrees a second and goes from 0 to 450 cm/s in a second, to where the stick
    // points. The old way (no goal) is run too, to show that this is what it fixes. With
    // `way` 0 it turns the short way, as in both logged rides, after a backup that curved
    // either way: that decides which side the offset starts on, and the old way only
    // went wrong as it did in the log when both were right. The long way (1 and -1) was
    // never logged. It slides more with the goal, so only its limits are checked.
    float oldSlide = 0.0f, newSlide = 0.0f, oldLong = 0.0f, newLong = 0.0f;
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        for (const float side : {-120.0f, -78.0f, -45.0f, 45.0f, 78.0f, 106.0f}) {
            for (const int run : {0, 1, 2, 3, 4, 5, 6, 7}) {
                const float curve = run & 1 ? 1.0f : -1.0f;
                const float way = run < 4 ? 0.0f : run < 6 ? 1.0f : -1.0f;
                const float turnRate = run < 4 && run >= 2 ? 115.0f : 150.0f;
                for (const bool aim : {false, true}) {
                    const float dt = 1.0f / fps;
                    HorseHeading horse;
                    HorsePath path;
                    float root = 0.3f, turn = 0.0f, speed = 0.0f;
                    float at[2] = {-23000.0f, -677000.0f};
                    const float start = root;
                    const auto frame = [&](float rate, bool backing, bool pushing, float goal) {
                        root = Wrap(root + rate * kDeg * dt);
                        at[0] += std::cos(root) * speed * dt;
                        at[1] += std::sin(root) * speed * dt;
                        turn = horse.Update(root, true, backing, backing, pushing, dt, goal);
                        path.Update(horse.path(), true, at, Wrap(root + turn), dt);
                    };
                    for (int i = 0; i < static_cast<int>(0.2f * fps); ++i) {
                        frame(0.0f, false, false, NAN);
                    }
                    speed = 117.0f;
                    for (int i = 0; i < static_cast<int>(4.2f * fps); ++i) {
                        frame(i < static_cast<int>(1.12f * fps) ? 150.0f * curve : 0.0f, true,
                              true, NAN);
                    }
                    speed = 0.0f;
                    const float goal = Wrap(start + side * kDeg);
                    float drawn = Wrap(root + turn), fastest = 0.0f, slide = 0.0f, spun = 0.0f;
                    float was[2] = {at[0] + path.x(), at[1] + path.y()};
                    bool there = false;
                    for (int i = 0; i < static_cast<int>(3.0f * fps); ++i) {
                        speed = std::fmin(450.0f, speed + 450.0f * dt);
                        const float left = Wrap(goal - root);
                        there = there || std::fabs(left) < 3.0f * kDeg;
                        frame(there          ? 0.0f
                              : way == 0.0f ? std::copysign(turnRate, left)
                                            : turnRate * way,
                              false, true, aim ? goal : NAN);
                        const float next = Wrap(root + turn);
                        const float turned = std::fabs(Wrap(next - drawn));
                        fastest = std::fmax(fastest, turned / dt);
                        spun += turned;
                        drawn = next;
                        const float now[2] = {at[0] + path.x(), at[1] + path.y()};
                        if (turn != 0.0f) {
                            slide += std::fabs(-(now[0] - was[0]) * std::sin(drawn) +
                                               (now[1] - was[1]) * std::cos(drawn));
                        }
                        was[0] = now[0];
                        was[1] = now[1];
                    }
                    if (way == 0.0f) {
                        (aim ? newSlide : oldSlide) += slide;
                    } else {
                        (aim ? newLong : oldLong) += slide;
                    }
                    Check("a side ride-off joins the game", turn == 0.0f, turn);
                    Check("its offset stays in the limit",
                          std::hypot(path.x(), path.y()) < HorsePath::kMost + 0.5f);
                    Check("it never turns too fast", fastest < 202.0f * kDeg, fastest);
                    if (aim) {
                        Check("it turns the short way, without swinging past",
                              spun < (std::fabs(side) + 25.0f) * kDeg, spun / kDeg);
                    }
                }
            }
        }
    }
    std::printf("side ride-offs: total sideways slide %.0f cm before, %.0f cm after "
                "(the long way round, never logged: %.0f, %.0f)\n",
                oldSlide, newSlide, oldLong, newLong);
    Check("the old way slides here, as it did in the log", oldSlide > 1000.0f, oldSlide);
    Check("turning to the stick cuts the slide by half", newSlide < 0.5f * oldSlide,
          newSlide / oldSlide);

    // Straight on, the goal changes nothing.
    {
        const float dt = 1.0f / 72.0f;
        HorseHeading with, without;
        float root = 0.0f;
        for (int i = 0; i < 72 * 6; ++i) {
            const bool back = i >= 10 && i < 72 * 3;
            const float rate = i < 10 ? 0.0f : i < 10 + 86 ? 150.0f : 0.0f;
            const bool off = i >= 72 * 3 + 20;
            root = Wrap(root + (off && std::fabs(Wrap(root)) > 3.0f * kDeg ? 150.0f : rate) *
                                   kDeg * dt);
            const float a = with.Update(root, true, back, back, back || off, dt,
                                        back || off ? 10.0f * kDeg : NAN);
            const float b = without.Update(root, true, back, back, back || off, dt);
            Check("a straight ride-off is as before", a == b, a - b);
        }
    }

    std::printf("nativehorse: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
