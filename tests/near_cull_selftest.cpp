// Offline checks for hiding what comes close to the eye in the saddle
// (src/game/NearCull.h).
//
//   build\bin\near_cull_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/NearCull.h"

using namespace tsv::nearcull;

namespace {

constexpr uint32_t kCount = 655;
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

// Every joint 1 m from the eye, with unit axes.
std::vector<float> Far() {
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = 100.0f;
    }
    return joints;
}

void Place(std::vector<float>& joints, uint32_t joint, float distance) {
    joints[joint * 16 + 12] = distance;
}

bool Shrunk(const std::vector<float>& joints, uint32_t joint) {
    return std::fabs(joints[joint * 16]) < 1.0e-3f;
}

}  // namespace

// Bout 26: in the game's moves his sleeves filled the view. Then the arms may go, never
// the hands.
void TestMoveArms() {
    using namespace tsv::nearcull;
    Check("ride: the arms are kept", Kept(499) && Kept(546) && Kept(520) && Kept(570));
    Check("move: the arms may be hidden", !Kept(499, false) && !Kept(546, false) &&
                                              !Kept(505, false) && !Kept(553, false));
    Check("move: never the hands", Kept(520, false) && Kept(570, false) && Kept(513, false) &&
                                       Kept(585, false));
    Check("move: nor the chest or the head block", Kept(10, false) && Kept(17, false));
    std::vector<float> joints(16 * (kLast + 1), 0.0f);
    for (uint32_t j = 0; j <= kLast; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = 500.0f;  // far away
    }
    joints[499 * 16 + 12] = 5.0f;  // the upper arm by the eye
    joints[520 * 16 + 12] = 5.0f;  // and a hand
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    Cull ride;
    ride.Apply(joints.data(), kLast + 1, eye, kRadius);
    Check("ride: an arm by the eye stays", !ride.hidden(499));
    Cull move;
    move.Apply(joints.data(), kLast + 1, eye, kMoveRadius, false);
    Check("move: an arm by the eye is hidden", move.hidden(499) && joints[499 * 16] < 0.01f);
    Check("move: a hand by the eye is not", !move.hidden(520) && joints[520 * 16] == 1.0f);
}

int main() {
    TestMoveArms();
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    Cull cull;

    // A collar piece 10 cm from the eye goes; its position stays, so nothing else moves.
    std::vector<float> joints = Far();
    Place(joints, 494, 10.0f);
    Check("applies", cull.Apply(joints.data(), kCount, eye, kRadius));
    Check("close armour is hidden", Shrunk(joints, 494) && cull.hidden(494));
    Check("where it was", joints[494 * 16 + 12] == 10.0f);
    Check("one joint", cull.count() == 1, static_cast<float>(cull.count()));
    Check("far joints stay", !Shrunk(joints, 600 - 50) && !Shrunk(joints, 300 + 200));

    // The chest, the arm bones, the hands and the head block are never hidden here.
    for (const uint32_t kept : {10u, 498u, 499u, 505u, 513u, 537u, 545u, 546u, 553u, 561u,
                                585u, 17u, 200u, 493u}) {
        std::vector<float> near = Far();
        Place(near, kept, 2.0f);
        Cull fresh;
        fresh.Apply(near.data(), kCount, eye, kRadius);
        Check("kept joint stays", !Shrunk(near, kept), static_cast<float>(kept));
    }
    // Nor anything outside the upper body: hips, legs, 591-594.
    for (const uint32_t outside : {3u, 4u, 7u, 591u, 600u, 654u}) {
        std::vector<float> near = Far();
        Place(near, outside, 2.0f);
        Cull fresh;
        fresh.Apply(near.data(), kCount, eye, kRadius);
        Check("outside the upper body stays", !Shrunk(near, outside),
              static_cast<float>(outside));
    }

    // Hysteresis: hidden under 18 cm, shown again only past 21.
    Cull steady;
    for (const float d : {17.0f, 19.0f, 20.5f}) {
        std::vector<float> step = Far();
        Place(step, 540, d);
        steady.Apply(step.data(), kCount, eye, kRadius);
        Check("stays hidden until 3 cm further", Shrunk(step, 540), d);
    }
    {
        std::vector<float> step = Far();
        Place(step, 540, 21.5f);
        steady.Apply(step.data(), kCount, eye, kRadius);
        Check("then shows", !Shrunk(step, 540));
        Place(step, 540, 19.0f);
        std::vector<float> again = step;
        steady.Apply(again.data(), kCount, eye, kRadius);
        Check("and is not hidden again between 18 and 21", !Shrunk(again, 540));
    }

    // Off, or bad input: nothing is hidden and the state is cleared.
    {
        std::vector<float> off = Far();
        Place(off, 494, 5.0f);
        Cull none;
        Check("radius 0 does nothing", !none.Apply(off.data(), kCount, eye, 0.0f) &&
                                           !Shrunk(off, 494));
        const float bad[3] = {NAN, 0.0f, 0.0f};
        Check("a bad eye does nothing", !none.Apply(off.data(), kCount, bad, kRadius) &&
                                            !Shrunk(off, 494));
        Check("needs the whole skeleton", !none.Apply(off.data(), 590, eye, kRadius));
        Check("valid radius", ValidRadius(0.0f) && ValidRadius(25.0f) && !ValidRadius(-1.0f) &&
                                  !ValidRadius(NAN));
    }

    std::printf("near_cull: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
