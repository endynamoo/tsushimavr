#pragma once

// The gadget belt on the armour (the owner, 2026-12-14: "Gadget belt items should sit on the
// normal of Jin's armour mesh with some padding, so you can reach them while running"). The
// gourd and the two bombs on the belt (TorsoGadgets.h kPlaces, Anchor::Belt) no longer hang at a
// fixed offset from the hips joint, which sank into thick armour or floated off thin: each image a
// level ray from the hips, at the gadget's own height and toward its own place, finds where it
// leaves his armoured body (SwordBody.h's capsules: the torso's two tubes and the skirt's plates
// round each hip, which swing with the thighs as he runs), and the gadget sits there, out along
// the surface's normal by its own half depth and a padding. The grab places follow (the reach is
// measured to where it is drawn), and widen while he runs (RunScale), so a reach mid-stride
// catches it.
//
// No game or Windows code here (backslot_selftest's belt checks).

#include <cmath>
#include <cstring>

namespace tsv::beltsurface {

struct Capsule {
    float a[3] = {};
    float b[3] = {};
    float radius = 0.0f;
};

inline constexpr float kPad = 2.5f;      // cm between the armour and the gadget's back
inline constexpr float kRayMost = 60.0f;  // cm: the ray's length from the hips
inline constexpr float kStep = 0.5f;      // cm between the ray's samples
inline constexpr float kSmoothS = 0.05f;  // s: the place eases (the stride's swing, no jitter)
inline constexpr float kJumpCm = 15.0f;   // a change this big in one image: taken at once

inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// The point of the capsule's axis nearest `p`.
inline void Nearest(const float p[3], const Capsule& c, float out[3]) {
    const float ab[3] = {c.b[0] - c.a[0], c.b[1] - c.a[1], c.b[2] - c.a[2]};
    const float ap[3] = {p[0] - c.a[0], p[1] - c.a[1], p[2] - c.a[2]};
    const float len2 = Dot3(ab, ab);
    float t = len2 > 1.0e-6f ? Dot3(ap, ab) / len2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    for (int k = 0; k < 3; ++k) out[k] = c.a[k] + ab[k] * t;
}

inline bool Inside(const float p[3], const Capsule& c) {
    float q[3];
    Nearest(p, c, q);
    const float d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
    return Dot3(d, d) <= c.radius * c.radius;
}

inline bool Usable(const Capsule& c) {
    return c.radius > 0.0f && std::isfinite(c.a[0] + c.a[1] + c.a[2] + c.b[0] + c.b[1] + c.b[2] + c.radius);
}

// Where a ray from `from` along the unit `way` last leaves the capsules (the outer surface): the
// point, the surface's outward normal there, how far along the ray (cm) and which capsule. False
// when the ray meets none of them.
struct Hit {
    bool ok = false;
    float at[3] = {};
    float normal[3] = {};
    float along = 0.0f;
    int capsule = -1;
};
inline Hit Surface(const float from[3], const float way[3], const Capsule* caps, int count) {
    Hit h;
    if (!from || !way || !caps || !std::isfinite(from[0] + from[1] + from[2] + way[0] + way[1] + way[2])) return h;
    for (int c = 0; c < count; ++c) {
        if (!Usable(caps[c])) continue;
        // The last sample inside this capsule, then the edge found between it and the next.
        float last = -1.0f;
        for (float t = 0.0f; t <= kRayMost; t += kStep) {
            const float p[3] = {from[0] + way[0] * t, from[1] + way[1] * t, from[2] + way[2] * t};
            if (Inside(p, caps[c])) last = t;
        }
        if (last < 0.0f) continue;
        float in = last, out = last + kStep;
        for (int i = 0; i < 8; ++i) {
            const float m = 0.5f * (in + out);
            const float p[3] = {from[0] + way[0] * m, from[1] + way[1] * m, from[2] + way[2] * m};
            (Inside(p, caps[c]) ? in : out) = m;
        }
        const float t = 0.5f * (in + out);
        if (h.ok && t <= h.along) continue;
        h.ok = true;
        h.along = t;
        h.capsule = c;
        for (int k = 0; k < 3; ++k) h.at[k] = from[k] + way[k] * t;
    }
    if (!h.ok) return h;
    float q[3];
    Nearest(h.at, caps[h.capsule], q);
    float n[3] = {h.at[0] - q[0], h.at[1] - q[1], h.at[2] - q[2]};
    const float len = std::sqrt(Dot3(n, n));
    if (len > 1.0e-3f) {
        for (int k = 0; k < 3; ++k) h.normal[k] = n[k] / len;
    } else {
        std::memcpy(h.normal, way, sizeof(h.normal));
    }
    return h;
}

// The gadget's place on the armour: the surface out along its normal by `depth` (its own half
// depth) and kPad, the normal made level (it hangs upright on the belt).
inline bool PlaceOn(const Hit& h, float depth, float out[3], float outward[3]) {
    if (!h.ok) return false;
    float n[3] = {h.normal[0], h.normal[1], 0.0f};
    const float len = std::sqrt(n[0] * n[0] + n[1] * n[1]);
    if (!(len > 0.2f)) return false;  // a normal straight up or down: no side to sit on
    n[0] /= len;
    n[1] /= len;
    for (int k = 0; k < 3; ++k) {
        out[k] = h.at[k] + n[k] * (depth + kPad);
        outward[k] = n[k];
    }
    return std::isfinite(out[0] + out[1] + out[2]);
}

// Each gadget's half depth (cm): how far its middle stands out of its back.
inline float HalfDepth(bool gourd) { return gourd ? 4.5f : 3.0f; }

// The place eased over kSmoothS, a big jump taken at once (a load, a teleport, the first image).
struct Smooth {
    bool known = false;
    float at[3] = {};
    void Update(const float target[3], float dt, float out[3]) {
        const float d[3] = {target[0] - at[0], target[1] - at[1], target[2] - at[2]};
        if (!known || !(dt >= 0.0f) || std::sqrt(Dot3(d, d)) > kJumpCm) {
            std::memcpy(at, target, sizeof(at));
            known = true;
        } else {
            const float a = 1.0f - std::exp(-dt / kSmoothS);
            for (int k = 0; k < 3; ++k) at[k] += d[k] * a;
        }
        std::memcpy(out, at, sizeof(at));
    }
    void Reset() { known = false; }
};

// How much wider the belt's reach is while he moves (cm/s of his root over the ground): none
// walking (up to kRunFrom), up to kRunMost more at kRunFull and faster.
inline constexpr float kRunFrom = 200.0f;
inline constexpr float kRunFull = 500.0f;
inline constexpr float kRunMost = 0.4f;
inline float RunScale(float speed) {
    if (!std::isfinite(speed) || speed <= kRunFrom) return 1.0f;
    const float t = std::fmin(1.0f, (speed - kRunFrom) / (kRunFull - kRunFrom));
    return 1.0f + kRunMost * t;
}

}  // namespace tsv::beltsurface
