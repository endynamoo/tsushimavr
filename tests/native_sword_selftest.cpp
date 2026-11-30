// Offline checks for what Jin holds in his hands (src/game/NativeSword.h).

#include "game/NativeSword.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

using namespace tsv::nativesword;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}

// Turned by three angles, at a place.
void Make(float* m, float yaw, float pitch, float roll, float x, float y, float z) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const float r[9] = {cy * cp, sy * cp, -sp,
                        cy * sp * sr - sy * cr, sy * sp * sr + cy * cr, cp * sr,
                        cy * sp * cr + sy * sr, sy * sp * cr - cy * sr, cp * cr};
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            m[i * 4 + k] = r[i * 3 + k];
        }
        m[i * 4 + 3] = 0.0f;
    }
    m[12] = x;
    m[13] = y;
    m[14] = z;
    m[15] = 1.0f;
}

// Where a point of the object is in the hand's frame.
void InHand(const float* prop, const float* hand, const float point[3], float out[3]) {
    float p[3];
    for (int k = 0; k < 3; ++k) {
        p[k] = point[0] * prop[k] + point[1] * prop[4 + k] + point[2] * prop[8 + k] +
               prop[12 + k] - hand[12 + k];
    }
    for (int axis = 0; axis < 3; ++axis) {
        out[axis] = p[0] * hand[axis * 4] + p[1] * hand[axis * 4 + 1] + p[2] * hand[axis * 4 + 2];
    }
}
}  // namespace

int main() {
    int n = 0;
    for (float yaw = -3.0f; yaw < 3.1f; yaw += 0.75f) {
        for (float pitch = -1.4f; pitch < 1.5f; pitch += 0.7f) {
            float prop[16], from[16], to[16], out[16];
            const float roll = 0.37f * static_cast<float>(++n);
            Make(from, yaw, pitch, roll, -4.0f, -60.0f, 110.0f);
            Make(to, pitch * 2.0f, yaw * 0.4f, -roll, 55.0f, 12.0f, 140.0f);
            Make(prop, roll, yaw * 0.3f, pitch, 2.0f, -52.0f, 105.0f);
            Check("carried", Carry(prop, from, to, out));
            Check("still rigid", Rigid(out));
            Check("same distance from the hand",
                  std::fabs(Distance(out, to) - Distance(prop, from)) < 1e-3f);
            // The hilt, the tip and one side all keep their place in the hand.
            for (const auto& point : {std::vector<float>{0, 0, 0}, {75, 0, 0}, {0, 5, -9}}) {
                float a[3], b[3];
                InHand(prop, from, point.data(), a);
                InHand(out, to, point.data(), b);
                Check("every part keeps its place",
                      std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) < 2e-3f);
            }
            Check("the last column is kept",
                  out[3] == 0.0f && out[7] == 0.0f && out[11] == 0.0f && out[15] == 1.0f);
            Check("an unmoved hand changes nothing", Carry(prop, from, from, out));
            for (int i = 0; i < 16; ++i) {
                Check("within rounding", std::fabs(out[i] - prop[i]) < 1e-4f * 110.0f);
            }
            float inPlace[16];
            std::memcpy(inPlace, prop, sizeof(prop));
            Carry(prop, from, to, out);
            Check("in place is the same", Carry(inPlace, from, to, inPlace) &&
                                              std::memcmp(inPlace, out, sizeof(out)) == 0);
        }
    }

    // Bad matrices: nothing is written.
    {
        float good[16], bad[16], out[16], keep[16];
        Make(good, 0.4f, 0.2f, 0.1f, 1.0f, 2.0f, 3.0f);
        Make(keep, 0.0f, 0.0f, 0.0f, 9.0f, 9.0f, 9.0f);
        for (int kind = 0; kind < 4; ++kind) {
            std::memcpy(bad, good, sizeof(bad));
            if (kind == 0) {
                bad[5] = NAN;
            } else if (kind == 1) {
                bad[13] = INFINITY;
            } else if (kind == 2) {  // shrunk, like his hidden head
                for (int i = 0; i < 11; ++i) {
                    bad[i] *= 0.001f;
                }
            } else {
                std::memset(bad, 0, sizeof(bad));
            }
            Check("bad is not rigid", !Rigid(bad));
            for (int which = 0; which < 3; ++which) {
                std::memcpy(out, keep, sizeof(out));
                Check("bad is refused", !Carry(which == 0 ? bad : good, which == 1 ? bad : good,
                                               which == 2 ? bad : good, out));
                Check("and nothing is written", std::memcmp(out, keep, sizeof(out)) == 0);
            }
        }
    }

    // Which hand it is in.
    {
        std::vector<float> joints(655 * 16, 0.0f);
        const auto at = [&](uint32_t joint) { return joints.data() + joint * 16; };
        Make(at(kHands[0]), 0.1f, 0.2f, 0.3f, 20.0f, 30.0f, 100.0f);
        Make(at(kHands[1]), 0.3f, 0.2f, 0.1f, 20.0f, -30.0f, 100.0f);
        Make(at(kProps[1]), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        HoldGate gate;
        const auto place = [&](float y) {  // along the line between the hands
            Make(at(kProps[0]), 0.5f, 0.0f, 0.0f, 20.0f, y, 100.0f);
            gate.Update(Remember(joints.data()));
            return gate.hand(0);
        };
        Make(at(kProps[0]), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        gate.Update(Remember(joints.data()));
        Check("at rest at his feet, neither is held", gate.hand(0) == -1 && gate.hand(1) == -1);
        Check("too far to take", place(-61.0f) == -1);
        Check("taken by the right hand", place(-59.0f) == 1);
        Check("kept a little further out", place(-74.0f) == 1);
        Check("then let go", place(-76.0f) == -1);
        Check("and not taken back at once", place(-61.0f) == -1);
        Check("taken again", place(-31.0f) == 1);
        Check("kept when the other hand is nearer", place(14.0f) == 1);
        Check("but not for ever", place(16.0f) == 0);
        Check("the left hand takes it", place(31.0f) == 0);
        Check("the other object is never taken", gate.hand(1) == -1);
        at(kProps[0])[12] = NAN;
        gate.Update(Remember(joints.data()));
        Check("a bad place lets go", gate.hand(0) == -1);
        Check("and it can be taken again", place(-31.0f) == 1);
        gate.Update(Before{});
        Check("no pose lets go", gate.hand(0) == -1);
        Check("taken once more", place(-31.0f) == 1);
        at(kHands[1])[13] = NAN;
        gate.Update(Remember(joints.data()));
        Check("a bad hand lets go", gate.hand(0) == -1);
    }

    std::printf("nativesword: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
