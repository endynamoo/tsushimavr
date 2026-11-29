// Offline checks for drawing Jin in one place for both eyes (src/game/NativeHold.h).
//
//   build\bin\native_hold_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/NativeHold.h"

using namespace tsv::nativehold;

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

// Yaw then pitch, so the rebase is tested on slopes too.
void MakeRoot(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         -cy * sp, -sy * sp, cp, 0.0f, x, y, z, 1.0f};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

// Where a joint row ends up in the world, relative to `origin`.
void World(const float* joint, int row, const float root[16], const float origin[3],
           float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = joint[row * 4] * root[i] + joint[row * 4 + 1] * root[4 + i] +
                 joint[row * 4 + 2] * root[8 + i] +
                 (row == 3 ? root[12 + i] - origin[i] : 0.0f);
    }
}

}  // namespace

int main() {
    std::vector<float> held(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = held.data() + j * 16;
        MakeRoot(0.01f * static_cast<float>(j), 0.3f, static_cast<float>(j % 60) - 30.0f,
                 static_cast<float>(j % 50) - 25.0f, static_cast<float>(j % 170), m);
        if (j >= 17 && j < 100) {  // the hidden head: collapsed to one point
            for (int i = 0; i < 12; ++i) {
                m[i] = 0.0f;
            }
        }
    }

    // World coordinates as large as the logged ones, so rounding is realistic.
    float before[16];
    MakeRoot(2.9f, 0.1f, -14411.0f, -682416.0f, 5173.5f, before);
    const float origin[3] = {before[12], before[13], before[14]};
    for (const float turn : {0.0f, 0.1f, -0.6f, 3.0f}) {
        for (const float step : {0.0f, 4.0f, 30.0f}) {
            float now[16];
            MakeRoot(2.9f + turn, 0.12f, before[12] + step, before[13] - step * 0.5f,
                     before[14] + 1.0f, now);
            std::vector<float> joints(kCount * 16, 7.0f);
            Check("accepted", Rebase(held.data(), before, now, joints.data(), kCount));
            for (uint32_t j = 0; j < kCount; ++j) {
                for (int row = 0; row < 4; ++row) {
                    float a[3], b[3];
                    World(held.data() + j * 16, row, before, origin, a);
                    World(joints.data() + j * 16, row, now, origin, b);
                    const float error = std::fabs(a[0] - b[0]) + std::fabs(a[1] - b[1]) +
                                        std::fabs(a[2] - b[2]);
                    Check("same place in the world", error < (row == 3 ? 0.15f : 1.0e-4f),
                          error);
                    Check("last column kept",
                          joints[j * 16 + row * 4 + 3] == held[j * 16 + row * 4 + 3]);
                }
            }
        }
    }

    // Anything unusable is refused and changes nothing.
    {
        std::vector<float> joints(kCount * 16, 7.0f);
        const std::vector<float> copy = joints;
        float far[16], scaled[16], bad[16];
        MakeRoot(2.9f, 0.1f, before[12] + 70.0f, before[13], before[14], far);
        MakeRoot(2.9f, 0.1f, before[12], before[13], before[14], scaled);
        scaled[0] *= 2.0f;
        scaled[1] *= 2.0f;
        MakeRoot(2.9f, 0.1f, NAN, before[13], before[14], bad);
        Check("teleport refused", !Rebase(held.data(), before, far, joints.data(), kCount));
        Check("scaled root refused", !Rebase(held.data(), before, scaled, joints.data(), kCount));
        Check("scaled held root refused",
              !Rebase(held.data(), scaled, before, joints.data(), kCount));
        Check("NaN refused", !Rebase(held.data(), before, bad, joints.data(), kCount));
        Check("refusals change nothing", joints == copy);
    }

    std::printf("nativehold: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
