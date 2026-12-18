#pragma once

// Never in view (2026-12-18, docs/WORLD-SPAWNS.md). The owner: "we also need to spawn outside the
// view of the user, I verified it does spawn infront of us so we need code to make it so that
// doesn't happen but still spawns outside their view".
//
// One rule for every spawn of the open world: the mod's persons (SpawnSystem.cpp AskPerson, every
// hostile caller) and the game's own systemic groups (SpawnZonesGame.cpp, state 6 after the draw).
// A spot is hidden when it is farther than `halfDeg` from the headset's gaze (flat, both sides),
// or, inside that, when the world stands between the eyes and the spot's head height (a ray, when
// the caller can cast one). A person is never placed nearer than `nearestM` to the eyes. In VR the
// view is the headset's, wide: 100 degrees each side by default, counted generously (the head
// turns faster than a spawn settles).
//
// Pure: no game or Windows code. Tested by tests/spawn_system_selftest.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tsv::spawnview {

inline constexpr float kDefaultHalfDeg = 100.0f;
inline constexpr float kMinHalfDeg = 45.0f, kMaxHalfDeg = 170.0f;
inline constexpr float kDefaultNearestM = 10.0f;
inline constexpr float kMostNearestM = 60.0f;
// A member that waits for a hidden spot keeps its 12 s to appear plus at most this long.
inline constexpr uint64_t kMostWaitMs = 45000;
// A ray that meets the world this near the spot is the spot's own ground or wall: not a cover.
inline constexpr float kCoverGapCm = 200.0f;
// The height the ray goes to: a standing person's head.
inline constexpr float kHeadCm = 170.0f;

struct Rule {
    float halfDeg = kDefaultHalfDeg;  // 0: the rule is not used (zones.txt `view off`)
    bool los = true;                  // the world between counts as hidden (`view_los`)
    float nearestM = kDefaultNearestM;
    bool On() const { return halfDeg > 0.0f; }
};

enum class Seen : uint8_t {
    OutOfView,  // farther than halfDeg from the gaze
    Behind,     // inside the view, the world between (a ray)
    InView,     // inside the view, nothing known between
    TooNear,    // nearer than nearestM to the eyes
    NoView,     // the headset's gaze not known: not judged
    Off,        // the rule not used
    Count
};
inline constexpr int kSeens = static_cast<int>(Seen::Count);

inline const char* SeenName(Seen s) {
    switch (s) {
        case Seen::OutOfView: return "out of view";
        case Seen::Behind: return "behind the world";
        case Seen::InView: return "IN VIEW";
        case Seen::TooNear: return "too near the eyes";
        case Seen::NoView: return "the gaze not known";
        case Seen::Off: return "the rule not used";
        default: return "?";
    }
}

// Spawning there is allowed (hidden, or nothing to judge by).
inline bool Allowed(Seen s) { return s == Seen::OutOfView || s == Seen::Behind || s == Seen::NoView || s == Seen::Off; }
inline bool Hidden(Seen s) { return s == Seen::OutOfView || s == Seen::Behind; }

inline float WrapRad(float a) {
    if (!std::isfinite(a)) return a;
    a = std::fmod(a, 6.2831853f);
    if (a > 3.14159265f) a -= 6.2831853f;
    if (a < -3.14159265f) a += 6.2831853f;
    return a;
}

// The spot's flat angle from the gaze, 0..180 degrees (`yaw` radians, 0 is +X, the world Z-up,
// cm); NAN when not finite.
inline float OffGazeDeg(const float spot[3], const float eye[3], float yaw) {
    const float dx = spot[0] - eye[0], dy = spot[1] - eye[1];
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(yaw)) return NAN;
    if (dx * dx + dy * dy < 1.0f) return 0.0f;
    return std::fabs(WrapRad(std::atan2(dy, dx) - yaw)) * 57.2957795f;
}

inline float FlatM(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

// The verdict for one spot. `los`: -1 no ray was cast, 0 the ray was clear, 1 the world between.
// `nearestM` < 0: the rule's own (the game's systemic groups pass 0: the game keeps them 110 m out).
inline Seen Judge(const float spot[3], bool viewKnown, const float eye[3], float yaw, const Rule& r, int los = -1,
                  float nearestM = -1.0f) {
    if (!r.On()) return Seen::Off;
    if (!viewKnown || !eye || !std::isfinite(eye[0]) || !std::isfinite(eye[1]) || !std::isfinite(yaw)) {
        return Seen::NoView;
    }
    const float off = OffGazeDeg(spot, eye, yaw);
    if (!std::isfinite(off)) return Seen::InView;  // not a place: never taken as hidden
    const float nearest = nearestM >= 0.0f ? nearestM : r.nearestM;
    if (FlatM(spot, eye) < nearest) return Seen::TooNear;
    if (off > r.halfDeg) return Seen::OutOfView;
    if (r.los && los == 1) return Seen::Behind;
    return Seen::InView;
}

// Whether a ray would decide it: inside the view, far enough, the rule wants rays.
inline bool WantsRay(Seen s, const Rule& r) { return s == Seen::InView && r.los; }

// What a ray's hit means: the world between when it met something farther than kCoverGapCm from
// the spot's head (not the spot's own ground).
inline int CoverOf(bool hit, const float at[3], const float to[3]) {
    if (!hit) return 0;
    const float dx = at[0] - to[0], dy = at[1] - to[1], dz = at[2] - to[2];
    return dx * dx + dy * dy + dz * dz > kCoverGapCm * kCoverGapCm ? 1 : 0;
}

// --- The person's spot -------------------------------------------------------------------------

// Spots around a donor, nearest the donor first: 8 ways (starting with "away from Jin" and turned
// by `k` so that several members spread), at 1.5, 3 and 4.5 m, a little above the donor's feet (the
// game lets the person settle). Returns how many were written (at most `most`, at most 24).
inline constexpr int kRingWays = 8;
inline constexpr float kRingCm[3] = {150.0f, 300.0f, 450.0f};
inline constexpr float kAboveCm = 10.0f;
inline constexpr int kMostCandidates = kRingWays * 3;

inline int Candidates(const float donor[3], const float jin[3], int k, float (*out)[3], int most) {
    if (!out || most <= 0 || !donor || !std::isfinite(donor[0]) || !std::isfinite(donor[1]) || !std::isfinite(donor[2])) {
        return 0;
    }
    float away = 0.0f;
    if (jin && std::isfinite(jin[0]) && std::isfinite(jin[1])) {
        const float ax = donor[0] - jin[0], ay = donor[1] - jin[1];
        if (ax * ax + ay * ay > 1.0f) away = std::atan2(ay, ax);
    }
    const float spread = 0.785398f * static_cast<float>((k < 0 ? 0 : k) % kRingWays) * 0.5f;
    int n = 0;
    for (int ring = 0; ring < 3 && n < most; ++ring) {
        for (int w = 0; w < kRingWays && n < most; ++w) {
            // 0, +45, -45, +90, -90, +135, -135, 180 degrees from "away"
            static constexpr float kOrder[kRingWays] = {0.0f, 0.785398f, -0.785398f, 1.570796f,
                                                        -1.570796f, 2.356194f, -2.356194f, 3.141593f};
            const float a = away + spread + kOrder[w];
            out[n][0] = donor[0] + std::cos(a) * kRingCm[ring];
            out[n][1] = donor[1] + std::sin(a) * kRingCm[ring];
            out[n][2] = donor[2] + kAboveCm;
            ++n;
        }
    }
    return n;
}

// --- The member's clock --------------------------------------------------------------------------

// A member's time to appear: its own `appearMs`, plus the time it waited for a hidden spot (at
// most kMostWaitMs): a member never placed in view is not counted as one that never appeared
// while it waits, but it does not wait for ever.
inline uint64_t AppearLimitMs(uint64_t appearMs, uint64_t viewWaitMs) {
    return appearMs + std::min<uint64_t>(viewWaitMs, kMostWaitMs);
}

// The time a waiting member adds this look: the time since its last look, at most 1 s (a pause
// or a load is not waiting).
inline uint64_t WaitStep(uint64_t lastLookMs, uint64_t nowMs) {
    if (!lastLookMs || nowMs <= lastLookMs) return 0;
    return std::min<uint64_t>(nowMs - lastLookMs, 1000);
}

// --- The road query's heading (SpawnZonesGame.cpp, +0x9F63E1) ------------------------------------

// The game searches the road 150 m away within 0.5 rad of a heading (the way the hero moves).
// Steered out of view: by turns straight behind the gaze, then each side just past the view and
// the chord's half width (0.5 rad), so the whole chord stays out of the view. `turn` counts the
// steered queries. Radians, 0 is +X.
inline constexpr float kRoadChordHalfRad = 0.5f;
inline float SteerHeading(float gazeRad, int turn, float halfDeg) {
    const float half = std::clamp(halfDeg, kMinHalfDeg, kMaxHalfDeg) * 0.0174532925f;
    float side = half + kRoadChordHalfRad + 0.05f;
    if (side > 3.14159265f) side = 3.14159265f;
    const int t = (turn < 0 ? -turn : turn) % 3;
    const float off = t == 0 ? 3.14159265f : (t == 1 ? side : -side);
    return WrapRad(gazeRad + off);
}

// --- The tally (each part's minute line) ---------------------------------------------------------

struct Tally {
    uint64_t seen[kSeens] = {};
    uint64_t rays = 0;
    void Note(Seen s) {
        const int i = static_cast<int>(s);
        if (i >= 0 && i < kSeens) ++seen[i];
    }
    uint64_t Of(Seen s) const {
        const int i = static_cast<int>(s);
        return i >= 0 && i < kSeens ? seen[i] : 0;
    }
};

}  // namespace tsv::spawnview
