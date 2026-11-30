// Offline checks for the room scale steps (NativeStep.h). Run:
//   build\bin\native_step_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "game/NativeStep.h"

using namespace tsv::nativestep;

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

// A body with its ankles 24 cm apart. It faces `heading`, and its left is +90 degrees.
struct Body {
    Stepper step;
    float x = -31000.0f, y = -656000.0f, z = 4700.0f, heading = 0.0f;
    float home[2][3] = {}, out[2][3] = {}, last[2][3] = {};
    bool known = false, placed = false;
    float slid = 0.0f;      // the most that a foot on the ground has moved, in one image
    float fastest = 0.0f;   // the most that any foot has moved, in one image
    float lifted = 0.0f;    // the highest a foot has been
    float least = 1.0e9f;   // how far the left foot is to the left of the right one
    float furthest = 0.0f;  // the most that a foot was from home
    bool bothUp = false;

    void Update(bool active, float dt) {
        const float side[2] = {-std::sin(heading), std::cos(heading)};
        for (int i = 0; i < 2; ++i) {
            const float s = i == 0 ? 12.0f : -12.0f;
            home[i][0] = x + side[0] * s;
            home[i][1] = y + side[1] * s;
            home[i][2] = z;
        }
        const int before = step.stepping();
        placed = step.Update(home, active, dt, out);
        for (int i = 0; i < 2; ++i) {
            const float move = std::hypot(out[i][0] - last[i][0], out[i][1] - last[i][1]);
            if (known) {
                fastest = std::fmax(fastest, move);
                if (before != i && step.stepping() != i && step.weight() >= 1.0f && full) {
                    slid = std::fmax(slid, move);
                }
            }
            lifted = std::fmax(lifted, out[i][2] - z);
            furthest = std::fmax(furthest, std::hypot(out[i][0] - home[i][0],
                                                      out[i][1] - home[i][1]));
            for (int k = 0; k < 3; ++k) {
                last[i][k] = out[i][k];
            }
        }
        full = step.weight() >= 1.0f;
        bothUp = bothUp || (out[0][2] > z + 0.01f && out[1][2] > z + 0.01f);
        least = std::fmin(least, (out[0][0] - out[1][0]) * side[0] +
                                     (out[0][1] - out[1][1]) * side[1]);
        known = true;
    }
    bool full = false;

    float Off() const {
        return std::fmax(std::hypot(out[0][0] - home[0][0], out[0][1] - home[0][1]),
                         std::hypot(out[1][0] - home[1][0], out[1][1] - home[1][1]));
    }
};

void Rest(Body& body, float rate, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * rate); ++i) {
        body.Update(true, 1.0f / rate);
    }
}

void TestMove() {
    for (const float rate : {60.0f, 72.0f, 144.0f}) {
        for (const float distance : {10.0f, 30.0f, 60.0f, 100.0f}) {
            for (const float speed : {30.0f, 80.0f, 140.0f}) {
                for (int way = 0; way < 8; ++way) {
                    const float angle = 0.7853982f * static_cast<float>(way);
                    Body body;
                    Rest(body, rate, 0.5f);
                    const float x = body.x, y = body.y;
                    const int count = std::max(1, static_cast<int>(distance / speed * rate));
                    for (int i = 1; i <= count; ++i) {
                        const float d = distance * static_cast<float>(i) / count;
                        body.x = x + d * std::cos(angle);
                        body.y = y + d * std::sin(angle);
                        body.Update(true, 1.0f / rate);
                    }
                    Rest(body, rate, 1.5f);
                    Check("move: he steps", body.step.steps() >= 2);
                    Check("move: not too often",
                          body.step.steps() <= 4u + static_cast<unsigned>(distance / 7.0f));
                    Check("move: a foot on the ground does not slide", body.slid < 0.1f);
                    Check("move: one foot at a time", !body.bothUp);
                    Check("move: his feet come home", body.Off() <= kSettle + 0.01f);
                    Check("move: and stay on the ground there",
                          body.step.stepping() < 0 && body.out[0][2] == body.z &&
                              body.out[1][2] == body.z);
                    Check("move: a foot lifts, but not too high",
                          body.lifted > 1.5f && body.lifted <= kLift + 0.01f);
                    Check("move: his legs do not cross", body.least > 2.0f);
                    Check("move: no foot jumps", body.fastest * rate < 900.0f);
                    Check("move: within reach", body.furthest <= kMostApart + 0.01f);
                }
            }
        }
    }

    // Straight ahead, the feet take turns.
    Body walk;
    Rest(walk, 72.0f, 0.5f);
    int lastFoot = -1, repeats = 0, taken = 0;
    unsigned seen = 0;
    for (int i = 0; i < 144; ++i) {
        walk.x += 80.0f / 72.0f;
        walk.Update(true, 1.0f / 72.0f);
        if (walk.step.steps() != seen && walk.step.stepping() >= 0) {
            seen = walk.step.steps();
            repeats += walk.step.stepping() == lastFoot;
            lastFoot = walk.step.stepping();
            ++taken;
        }
    }
    Check("move: straight ahead, they take turns", taken >= 4 && repeats == 0);
}

void TestTurn() {
    for (const float angle : {0.5f, -1.5707963f, 3.0f}) {
        Body body;
        Rest(body, 72.0f, 0.5f);
        for (int i = 1; i <= 72; ++i) {
            body.heading = angle * static_cast<float>(i) / 72.0f;
            body.Update(true, 1.0f / 72.0f);
        }
        Rest(body, 72.0f, 2.0f);
        Check("turn: he steps round", body.step.steps() >= 2);
        Check("turn: a foot on the ground does not slide", body.slid < 0.1f);
        Check("turn: his feet come home", body.Off() <= kSettle + 0.01f);
    }
}

void TestIdle() {
    Body body;
    for (int i = 0; i < 720; ++i) {  // he breathes: his feet move by 1 cm
        body.x = -31000.0f + std::sin(static_cast<float>(i) * 0.05f);
        body.Update(true, 1.0f / 72.0f);
    }
    Check("idle: no steps", body.step.steps() == 0);
    Check("idle: his feet stay still", body.slid < 0.01f);
}

void TestOff() {
    Body never;
    for (int i = 0; i < 144; ++i) {
        never.x += 3.0f;
        never.Update(false, 1.0f / 72.0f);
        if (never.placed || never.Off() != 0.0f) {
            Check("off: the feet are the game's", false);
        }
    }
    Check("off: no steps", never.step.steps() == 0);

    // Taken over and given back while a foot is off the ground and away from home.
    Body body;
    Rest(body, 72.0f, 0.5f);
    for (int i = 0; i < 14; ++i) {
        body.x += 1.5f;
        body.Update(true, 1.0f / 72.0f);
    }
    Check("off: was away from home", body.Off() > 5.0f);
    body.fastest = 0.0f;
    for (int i = 0; i < 30; ++i) {
        body.Update(false, 1.0f / 72.0f);
    }
    Check("off: given back", !body.placed && body.Off() == 0.0f);
    Check("off: without a jump", body.fastest < 8.0f);
    body.fastest = 0.0f;
    Rest(body, 72.0f, 1.0f);
    Check("off: taken over again without a jump", body.fastest < 0.01f);
}

void TestBad() {
    Body body;
    Rest(body, 72.0f, 0.5f);
    body.x += 30.0f;
    body.Update(true, 1.0f / 72.0f);
    body.x += 5000.0f;
    body.Update(true, 1.0f / 72.0f);
    Check("bad: a teleport puts the feet at home", body.Off() == 0.0f);
    Rest(body, 72.0f, 0.5f);
    Check("bad: and does not make him step", body.Off() == 0.0f &&
                                                 body.step.stepping() < 0);
    body.x += 10.0f;
    body.Update(true, 3.0f);
    Check("bad: a long pause puts them at home", body.Off() == 0.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    body.Update(true, nan);
    Check("bad: an unreadable time does nothing", !body.placed && body.Off() == 0.0f);
    Rest(body, 72.0f, 0.5f);
    float home[2][3] = {{nan, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}}, out[2][3];
    Check("bad: an unreadable place is left alone",
          !body.step.Update(home, true, 0.01f, out));

    // Too fast to keep up with: still within reach.
    Body fast;
    Rest(fast, 72.0f, 0.5f);
    for (int i = 0; i < 72; ++i) {
        fast.x += 400.0f / 72.0f;
        fast.Update(true, 1.0f / 72.0f);
    }
    Check("bad: very fast is still within reach", fast.furthest <= kMostApart + 0.01f);
}

}  // namespace

int main() {
    TestMove();
    TestTurn();
    TestIdle();
    TestOff();
    TestBad();
    std::printf("native_step: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
