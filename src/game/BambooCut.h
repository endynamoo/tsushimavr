#pragma once

// The bamboo stand's stalks cut where the blade went (docs/WALKUP-INTERACTIONS.md section 13): the
// pure part, no game code here (tests/walkup_selftest.cpp). The game side is BambooCutGame.cpp.
//
// The game has the cut already. Each stalk of a stand is a CBreakable with two break sequences
// [static, the exe and the player's own packages, 2026-12-17]: kCleanCut hides the whole stalk's
// mesh and collision, shows a stump's and drops ONE piece (the top, a CBreakableFragment with the
// game's physics, light and shadows); the other shatters it. A plain hit runs neither (the
// damage handler +0x58A1E0 only breaks what the hit's own lists name). So the mod asks the stalk for
// kCleanCut itself. The seven stalks of the pegs are each cut at one fixed height and slant;
// Plan puts that cut on the blade's plane:
//   - the stalk's origin IS its cut, on its axis; its face is the plane z = -slope * y (the high
//     side at -Y). A stalk is round, so it is turned about its axis until the face rises the way
//     the blade's plane does;
//   - the stump is stretched along the axis from its foot to the blade's height, the top from the
//     cut to the stalk's own top;
//   - the rest of the slant is a shear along the axis (the foot sinks a little so it stays seated).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::bamboocut {

// The clean cut's sequence, in each stalk's data (the game's 64-bit name hash).
inline constexpr uint64_t kCleanCut = 0x817D2D5B21CFDB29ull;

// Each stalk's data name and its cut face's slope, fitted to the stump's top ring of the player's
// own copy (82 to 111 points, at most 0.12 cm off): 23.6 to 48.2 deg.
struct Slope {
    uint64_t name;
    float slope;
};
inline constexpr Slope kSlopes[] = {
    {0x89D47E16699F8F4Eull, 0.437f}, {0x89D47E16698FD6B1ull, 0.517f}, {0x89D47E1669801E14ull, 0.683f},
    {0x89D47E1669706577ull, 0.774f}, {0x89D47E166960ACDAull, 0.910f}, {0x89D47E166950F43Dull, 0.848f},
    {0x89D47E1669413BA0ull, 1.118f},
};
inline constexpr float kSlopeUsual = 0.75f;  // a stalk not in the table
inline float SlopeOf(uint64_t name) {
    for (const Slope& s : kSlopes) {
        if (s.name == name) return s.slope;
    }
    return kSlopeUsual;
}

// walkup.txt's words for the fall, read live.
struct Fall {
    bool on = true;           // `bamboo nofall`: the stalks stay whole, as before
    float follow = 1.0f;      // `bamboo_follow`: the cut's height, 1 the blade's, 0 the game's own
    float tilt = 1.0f;        // `bamboo_tilt`: the face's slant, 1 the blade's, 0 the game's own
    float push = 0.08f;       // `bamboo_push`: of the blade's speed, along the swing
    float pushMost = 220.0f;  // `bamboo_push_most`, cm/s
    float lift = 60.0f;       // `bamboo_lift`, cm/s up
    float spin = 3.0f;        // `bamboo_spin`, rad/s, tipping over the way of the swing
    float gone = 20.0f;       // `bamboo_gone`, s: the tops taken away (0: left to the game)
    bool operator==(const Fall& o) const {
        return on == o.on && follow == o.follow && tilt == o.tilt && push == o.push && pushMost == o.pushMost &&
               lift == o.lift && spin == o.spin && gone == o.gone;
    }
    bool operator!=(const Fall& o) const { return !(*this == o); }
};
struct FallWord {
    const char* word;
    float Fall::*value;
    float least, most;
};
inline constexpr FallWord kFallWords[] = {
    {"bamboo_follow", &Fall::follow, 0.0f, 1.0f},       {"bamboo_tilt", &Fall::tilt, 0.0f, 1.0f},
    {"bamboo_push", &Fall::push, 0.0f, 1.0f},           {"bamboo_push_most", &Fall::pushMost, 0.0f, 1500.0f},
    {"bamboo_lift", &Fall::lift, 0.0f, 600.0f},         {"bamboo_spin", &Fall::spin, 0.0f, 20.0f},
    {"bamboo_gone", &Fall::gone, 0.0f, 600.0f},
};
inline const FallWord* FindFallWord(const std::string& word) {
    for (const FallWord& w : kFallWords) {
        if (word == w.word) return &w;
    }
    return nullptr;
}
// Out of range: left as it was.
inline void SetFallWord(Fall* f, const FallWord& w, float v) {
    if (std::isfinite(v) && v >= w.least && v <= w.most) f->*(w.value) = v;
}
inline void DescribeFall(const Fall& f, char* out, size_t size) {
    if (!f.on) {
        std::snprintf(out, size, "the cut stalks stay whole (`bamboo nofall`)");
        return;
    }
    std::snprintf(out, size,
                  "the cut stalks come apart: at the blade's height x%.2f (bamboo_follow), along its slant x%.2f "
                  "(bamboo_tilt); the tops pushed %.2f of the blade's speed (bamboo_push), at most %.0f cm/s "
                  "(bamboo_push_most), %.0f cm/s up (bamboo_lift), tipping %.1f rad/s (bamboo_spin), gone after "
                  "%.0f s (bamboo_gone)",
                  f.follow, f.tilt, f.push, f.pushMost, f.lift, f.spin, f.gone);
}

// --- The plan ------------------------------------------------------------------------------------

struct Frame {  // a stalk in the world: its unit axes and its origin (cm, Z along the stalk)
    float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1}, at[3] = {};
};
struct Shape {  // in its own axes
    float low = 0.0f;   // its foot (below 0: the origin is the game's cut)
    float high = 0.0f;  // its top
    float slope = kSlopeUsual;
};
struct Blade {  // where it met a stalk
    float at[3] = {}, move[3] = {}, edge[3] = {};  // edge: hilt to tip
    float speed = 0.0f;                            // cm/s
};

inline constexpr float kRadius = 5.0f;      // cm
inline constexpr float kStumpLeast = 12.0f;  // cm of stump left, and
inline constexpr float kTopLeast = 12.0f;    // of top taken, at least
inline constexpr float kSteepest = 1.2f;    // the face's slope at most (50 deg)
inline constexpr float kShearMost = 0.9f;
inline constexpr float kSinkMost = 4.0f;    // cm
inline constexpr float kSpinVary[] = {1.0f, 0.8f, 1.25f, 0.9f, 1.1f};  // stalk by stalk

struct Cut {
    bool ok = false;
    const char* why = "";
    Frame frame;              // the stalk turned and moved: its origin at the new cut
    float height = 0.0f;      // cm from the foot to the cut
    float wanted = 0.0f;      // the same before it was kept on the stalk
    float slope = 0.0f;       // the face's slope as shown
    float bladeSlope = 0.0f;  // the blade's plane's
    float stump = 1.0f;       // stretch along the axis
    float top = 1.0f;
    float shear = 0.0f;       // along Z for each cm of Y
    float velocity[3] = {};   // the top's, cm/s
    float spin[3] = {};       // rad/s
};

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    for (int k = 0; k < 3; ++k) out[k] = r[k];
}
inline bool Unit(float v[3]) {
    const float n = std::sqrt(Dot(v, v));
    if (!(n > 1e-4f) || !std::isfinite(n)) return false;
    for (int k = 0; k < 3; ++k) v[k] /= n;
    return true;
}

inline Cut Plan(const Frame& f, const Shape& s, const Blade& b, const Fall& c, int index) {
    Cut r;
    r.frame = f;
    if (!(s.low < -1.0f) || !(s.high > 1.0f) || !(s.high - s.low > kStumpLeast + kTopLeast) || !(s.slope > 0.0f)) {
        r.why = "its shape is not a stalk's";
        return r;
    }
    float n[3];
    Cross(b.edge, b.move, n);
    if (!Unit(n)) {
        r.why = "the blade's plane is not known";
        return r;
    }
    float nz = Dot(n, f.z);
    if (nz < 0.0f) {
        nz = -nz;
        for (float& v : n) v = -v;
    }
    nz = std::max(nz, 0.05f);
    float side[3], to[3];  // the plane's normal across the stalk: the face falls this way
    for (int k = 0; k < 3; ++k) {
        side[k] = n[k] - f.z[k] * Dot(n, f.z);
        to[k] = b.at[k] - f.at[k];
    }
    const float across = std::sqrt(Dot(side, side));
    r.bladeSlope = across / nz;
    const float met = Dot(n, to) / nz;  // where the plane crosses the axis
    if (!std::isfinite(met)) {
        r.why = "the blade's place is not known";
        return r;
    }
    const float h = std::clamp(c.follow * met, s.low + kStumpLeast, s.high - kTopLeast);
    r.wanted = met - s.low;
    r.height = h - s.low;
    r.top = (s.high - h) / s.high;
    // The face: turned to fall the blade's way, then sheared to its slope.
    if (r.bladeSlope > 0.03f && Unit(side)) {
        for (int k = 0; k < 3; ++k) r.frame.y[k] = side[k];
        Cross(r.frame.y, f.z, r.frame.x);
    }
    const float want = std::min(r.bladeSlope, kSteepest);
    const auto shear = [&](float stretch) {
        return std::clamp(c.tilt * (s.slope * stretch - want), -kShearMost, kShearMost);
    };
    const float first = (h - s.low) / -s.low;
    const float sink = std::min(std::fabs(shear(first)) * kRadius, kSinkMost);
    r.stump = (h - s.low + sink) / -s.low;
    r.shear = shear(r.stump);
    r.slope = s.slope * r.stump - r.shear;
    for (int k = 0; k < 3; ++k) r.frame.at[k] = f.at[k] + f.z[k] * h;
    // The top: along the swing (level), a little up, tipping over that way.
    float way[3] = {b.move[0], b.move[1], 0.0f};
    if (!Unit(way)) {
        for (int k = 0; k < 3; ++k) way[k] = r.frame.y[k];
    }
    const float speed = std::isfinite(b.speed) ? std::max(0.0f, b.speed) : 0.0f;
    const float push = std::min(c.push * speed, c.pushMost);
    const float vary = kSpinVary[static_cast<unsigned>(index) % (sizeof(kSpinVary) / sizeof(kSpinVary[0]))];
    for (int k = 0; k < 3; ++k) r.velocity[k] = way[k] * push + (k == 2 ? c.lift : 0.0f);
    r.spin[0] = -way[1] * c.spin * vary;
    r.spin[1] = way[0] * c.spin * vary;
    r.ok = true;
    return r;
}

// The stump's world matrix (16 floats: the rows x, y, z, then the place), with its stretch and shear.
inline void StumpRows(const Cut& c, float out[16]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = c.frame.x[k];
        out[4 + k] = c.frame.y[k] + c.shear * c.frame.z[k];
        out[8 + k] = c.frame.z[k] * c.stump;
        out[12 + k] = c.frame.at[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}
// A frame's own matrix.
inline void FrameRows(const Frame& f, float out[16]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = f.x[k];
        out[4 + k] = f.y[k];
        out[8 + k] = f.z[k];
        out[12 + k] = f.at[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}
// The frame in the game's matrix (its rows may carry a little rounding); false when it is scaled or
// is no frame: such a stalk is cut the game's own way, where it stands.
inline bool FrameOf(const float m[16], Frame* f) {
    for (int k = 0; k < 3; ++k) {
        f->x[k] = m[k];
        f->y[k] = m[4 + k];
        f->z[k] = m[8 + k];
        f->at[k] = m[12 + k];
    }
    for (float* row : {f->x, f->y, f->z}) {
        const float n = std::sqrt(Dot(row, row));
        if (!(std::fabs(n - 1.0f) < 0.03f) || !Unit(row)) return false;
    }
    return std::fabs(Dot(f->x, f->y)) < 0.01f && std::fabs(Dot(f->x, f->z)) < 0.01f &&
           std::fabs(Dot(f->y, f->z)) < 0.01f && std::isfinite(f->at[0] + f->at[1] + f->at[2]);
}

}  // namespace tsv::bamboocut
