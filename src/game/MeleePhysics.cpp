// Swept blade collision scaffolding. This is the math the sword layer will use
// once controller poses are stable: a blade segment swept against a target
// capsule, with closest-point distance and impact speed.

#include "game/MeleePhysics.h"

#include <cmath>

#include "common/Log.h"

namespace tsv::melee {
namespace {

struct Vec3 {
    float x;
    float y;
    float z;
};

Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 operator*(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
float Length(const Vec3& a) {
    return std::sqrt(Dot(a, a));
}
Vec3 ClosestOnSegment(const Vec3& point, const Vec3& a, const Vec3& b) {
    const Vec3 ab = b - a;
    const float lengthSq = Dot(ab, ab);
    if (lengthSq < 1e-8f) {
        return a;
    }
    float t = Dot(point - a, ab) / lengthSq;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return a + ab * t;
}

// Distance between two segments (blade and target axis).
float SegmentDistance(const Vec3& a0, const Vec3& a1, const Vec3& b0, const Vec3& b1,
                      Vec3* closestBlade) {
    constexpr int kSteps = 8;
    float best = 1e9f;
    Vec3 bestPoint = a0;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        const Vec3 blade = a0 + (a1 - a0) * t;
        const Vec3 target = ClosestOnSegment(blade, b0, b1);
        const float distance = Length(blade - target);
        if (distance < best) {
            best = distance;
            bestPoint = blade;
        }
    }
    if (closestBlade) {
        *closestBlade = bestPoint;
    }
    return best;
}

}  // namespace

SweepHit SweepBlade(const float prevA[3], const float prevB[3], const float curA[3],
                    const float curB[3], const float targetA[3], const float targetB[3],
                    float targetRadius, float seconds) {
    const Vec3 fromA{prevA[0], prevA[1], prevA[2]};
    const Vec3 fromB{prevB[0], prevB[1], prevB[2]};
    const Vec3 endA{curA[0], curA[1], curA[2]};
    const Vec3 endB{curB[0], curB[1], curB[2]};
    const Vec3 capsuleA{targetA[0], targetA[1], targetA[2]};
    const Vec3 capsuleB{targetB[0], targetB[1], targetB[2]};

    SweepHit result{};
    result.distance = 1e9f;
    constexpr int kSteps = 8;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        const Vec3 bladeA = fromA + (endA - fromA) * t;
        const Vec3 bladeB = fromB + (endB - fromB) * t;
        Vec3 point{};
        const float distance =
            SegmentDistance(bladeA, bladeB, capsuleA, capsuleB, &point);
        if (distance < result.distance) {
            result.distance = distance;
            result.point[0] = point.x;
            result.point[1] = point.y;
            result.point[2] = point.z;
        }
    }
    result.hit = result.distance <= 0.015f + targetRadius;
    const Vec3 midFrom = (fromA + fromB) * 0.5f;
    const Vec3 midTo = (endA + endB) * 0.5f;
    result.speed = seconds > 1e-5f ? Length(midTo - midFrom) / seconds : 0.0f;
    return result;
}

bool SelfTest() {
    const Vec3 bladeStart{-0.60f, -0.10f, -1.10f};
    const Vec3 bladeEnd{0.60f, -0.10f, -1.10f};
    const Vec3 targetBottom{0.0f, -0.35f, -1.20f};
    const Vec3 targetTop{0.0f, 0.35f, -1.20f};
    constexpr float kBladeRadius = 0.015f;
    constexpr float kTargetRadius = 0.10f;

    Vec3 hitPoint{};
    const float distance =
        SegmentDistance(bladeStart, bladeEnd, targetBottom, targetTop, &hitPoint);
    const float speed = Length(bladeEnd - bladeStart);  // metres per test sweep
    const bool hit = distance <= kBladeRadius + kTargetRadius;
    Log("melee: selftest hit=%d distance=%.4f speed=%.3f point=(%.2f,%.2f,%.2f)", hit ? 1 : 0,
        distance, speed, hitPoint.x, hitPoint.y, hitPoint.z);

    // A blade passing behind the target must not report a hit.
    const Vec3 missStart{-0.60f, -0.10f, -1.60f};
    const Vec3 missEnd{0.60f, -0.10f, -1.60f};
    const float missDistance =
        SegmentDistance(missStart, missEnd, targetBottom, targetTop, nullptr);
    const bool miss = missDistance > kBladeRadius + kTargetRadius;
    Log("melee: selftest miss=%d distance=%.4f", miss ? 1 : 0, missDistance);
    return hit && miss;
}

}  // namespace tsv::melee
