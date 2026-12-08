#pragma once

// The reins on the rein's own bones (R1 of the reins work, 2026-12-08; the design is
// build/housekeeping/captures/REINS-RESEARCH-2026-12-07.md section 3). The rein that is seen is
// its own skeleton job of 13 joints at the ridden horse's root (R0, ReinRopeProbe.h). Bout 229
// (rein_rope_probe.txt, 2026-12-07 17:22 and 17:29) gave its layout, in its model space (x
// forward, y left, z up):
//
//   j1 and j7    the bit rings: 0.0 cm from the horse's joints 35 and 39, 48 cm from its head
//   j4 and j10   between the bit and the hand, x 35 to 80
//   j3 and j9    the hand ends: 5.8 to 6.9 cm from his posed left and right palms (in the
//                game's one-hand pose both are in the right palm)
//   j2, j8       0.0 cm from the horse's joints 13 and 15 (the saddle front): left alone
//   j5, j6, j11, j12   lower, by the neck (horse 64, 14, 71, 16): left alone
//   no parent table at [job+0xB0]; the joints' spacing changes from image to image (j4 to j3
//   was 25 to 108 cm), so the rein stretches in the game's own pose.
//
// So each rein is a chain from its bit to its hand end: left j1 j4 j3, right j7 j10 j9 (both
// can be renamed in reins.txt until the lift bisect confirms the map). It is posed once per
// eye, after Jin's image of the same eye, so his palms of that eye are known.
//
// A grip that holds the reins (Reins.h decides that, unchanged) takes the rein nearest its
// palm at the point nearest the palm: which rein, and where along it (segment and fraction,
// so any spot, not only the joints). That spot is kept in the palm's frame as it was at the
// press (the sword's relative hold: no snap, at most `reach` cm from the palm), and so are the
// joints past it toward the hand end (the tail). Each image:
//   - the bit stays where the game put it;
//   - each grab spot goes to palm * offset; between the bit and it, and between two grab
//     spots, the chain is laid by FABRIK with the game's own spacing of this image (straight
//     and stretched when the hand is further than the rein is long);
//   - the tail is carried with the hand of the furthest grab;
//   - each moved joint is turned by the shortest arc from the game's direction to the new
//     one, so the game's twist is kept.
// A hand within `both` cm of both reins takes both (one hand on both reins). Either hand,
// either rein, two hands on one rein: one rule. Letting go hands the rein back to the game's
// pose over `blendOut` s; a take eases in over `blendIn` s.
//
// reins.txt (the reins' own numbers stay as they are; these lines start with "rope"):
//   rope on            the default while reins.txt is there
//   rope probe         log only: the takes and holds are worked out and logged, nothing written
//   rope off           nothing
//   rope left 1 4 3    the left rein's chain, bit first, hand end last (2 to 8 joints of 13)
//   rope right 7 10 9  the right's
//   rope reach 10      the most a grab spot keeps from the palm, cm (2 to 30)
// The free reins (ReinFree.h, 2026-12-08), with the rope on:
//   auto_grab off      the default: a rein no hand holds hangs from its bit to the saddle front
//                      with its own physics, and his hands are not on the reins until a grip
//                      takes them (also "rope auto_grab off")
//   auto_grab on       as before: a rein no hand holds is the game's (its end in his palm)
//   rope length auto   one rein's length, cm (30 to 300); auto: 1.2 times its bit to its rest
//   rope rest left 2   the job's joint a free rein's end hangs at (rope rest right 8)
//   rope neck auto     the neck the free reins lie on: auto, off, or its radius in cm (1 to 40)
//   rope both 2        cm: a hand about as near both reins (or between them) takes both
//   rope settle 0.5    s: a let-go rein's end goes back to the saddle over about this
//   rope fist on       the default: a held rein eases into his closed fist and runs through it
//                      along the fist's axis (off: the spot stays where it was, within `reach`)
//   rope fist x y z    the fist's middle in the right hand's frame, cm (the left mirrored)
//   rope give 1.12     the rope gives this much (1 to 1.3) before it leaves a fist pulled too far
//   rope through on    the default (with the fist): the rope runs straight through the fist on
//                      its grip axis, pinned at an entry and an exit and drawn there; off: one
//                      point and one joint in the fist (bout 234)
//   rope through 9     the same, with the entry and the exit this many cm apart (4 to 20)
// No reins.txt: off.
//
// No game code here: tested in tests/rein_rope_selftest.cpp. CameraProbe.cpp reads the rein
// job and his palms and writes the joints (ReinRopeHold).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::rope {

inline constexpr int kJobJoints = 13;   // the rein's skeleton job
inline constexpr int kMostLinks = 8;    // joints in one rein's chain
inline constexpr int kReins = 2;        // 0 left, 1 right
inline constexpr int kHands = 2;        // 0 left, 1 right
inline constexpr int kFabrikRounds = 16;

enum class Mode : uint8_t { Off, Probe, On };

inline const char* ModeName(Mode m) {
    return m == Mode::On ? "ON" : m == Mode::Probe ? "probe (log only)" : "off";
}

struct Config {
    Mode mode = Mode::Off;
    int chain[kReins][kMostLinks] = {{1, 4, 3}, {7, 10, 9}};
    int links[kReins] = {3, 3};
    float reach = 10.0f;     // cm: the most a grab spot keeps from the palm
    float both = 2.0f;       // cm: a hand this close to both reins' nearest spots takes both
    float blendIn = 0.15f;   // s
    float blendOut = 0.25f;  // s
    // The free reins (ReinFree.h, 2026-12-08). auto_grab off (the default): a rein no hand holds
    // hangs from its bit to the saddle front with its own physics, and his hands are not on the
    // reins until a grip takes them. auto_grab on: as before, the game's pose for a rein no hand
    // holds (its hand end in his palm).
    bool autoGrab = false;
    float length = 0.0f;           // cm, one rein from its bit to its hand end; 0: auto
    int rest[kReins] = {2, 8};     // the joint a free rein's hand end hangs at (the saddle front)
    float neck = -1.0f;            // cm, the neck the free reins lie on; -1 auto, 0 none
    float settle = 0.5f;           // s: a let-go rein's end goes back to the saddle over this
    // The fist on a held rein (2026-12-08, bout 234: "the grab anchors need to be improved for
    // the hands"). On: the grab spot eases into the middle of his closed fist (`fistAt`, the
    // right hand's palm frame in cm; the left is mirrored), the rope runs through it along the
    // fist's axis, and the rope gives up to `give` times its length before it leaves the fist.
    // Off: as before (the spot kept where it was at the press, at most `reach` cm off the palm).
    bool fist = true;
    float fistAt[3] = {-7.6f, -2.6f, -2.1f};
    float give = 1.12f;
    // The rope through the fist (bout 239, the owner: "the rope doesn't go through the hands;
    // it's pinched in some weird way"). On (with the fist): a held rein is pinned at two points,
    // `throughCm` apart, on the fist's grip axis (the axis the katana's handle runs along), so
    // the rope runs straight through the hand and slides along it; the drawn joints nearest the
    // hand go to those two points (entry and exit), the rest are spread along the rope. Off:
    // one point in the fist's middle and the rein's middle joint there (bout 234's fist).
    bool through = true;
    float throughCm = 9.0f;
};

inline bool Same(const Config& a, const Config& b) {
    return a.mode == b.mode && std::memcmp(a.chain, b.chain, sizeof(a.chain)) == 0 &&
           a.links[0] == b.links[0] && a.links[1] == b.links[1] && a.reach == b.reach &&
           a.both == b.both && a.blendIn == b.blendIn && a.blendOut == b.blendOut &&
           a.autoGrab == b.autoGrab && a.length == b.length && a.rest[0] == b.rest[0] &&
           a.rest[1] == b.rest[1] && a.neck == b.neck && a.settle == b.settle &&
           a.fist == b.fist && std::memcmp(a.fistAt, b.fistAt, sizeof(a.fistAt)) == 0 &&
           a.give == b.give && a.through == b.through && a.throughCm == b.throughCm;
}

// A number of a reins.txt word, within [lo, hi]; false when it is not one.
inline bool WordNumber(const std::string& w, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (!end || *end != '\0' || end == w.c_str() || !std::isfinite(v) || v < lo || v > hi) {
        return false;
    }
    *out = v;
    return true;
}

// A chain of 2 to kMostLinks distinct joints of the job.
inline bool ValidChain(const int* joints, int n) {
    if (n < 2 || n > kMostLinks) {
        return false;
    }
    for (int i = 0; i < n; ++i) {
        if (joints[i] < 0 || joints[i] >= kJobJoints) {
            return false;
        }
        for (int k = 0; k < i; ++k) {
            if (joints[k] == joints[i]) {
                return false;
            }
        }
    }
    return true;
}

// reins.txt's "rope" lines; every other line is the reins' own numbers. `bad` counts the rope
// lines not understood (each keeps the default).
inline Config Parse(bool exists, const std::string& text, int* bad = nullptr) {
    Config c;
    int wrong = 0;
    c.mode = exists ? Mode::On : Mode::Off;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        for (char& ch : line) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        std::istringstream in(line);
        std::vector<std::string> w;
        for (std::string word; in >> word;) {
            w.push_back(word);
        }
        if (w.empty()) {
            continue;
        }
        // "auto_grab on|off" (also "rope auto_grab ..."): the game's hands on a free rein, or not.
        if (w[0] == "auto_grab" || (w[0] == "rope" && w.size() >= 2 && w[1] == "auto_grab")) {
            const size_t at = w[0] == "auto_grab" ? 1 : 2;
            if (w.size() == at + 1 && (w[at] == "on" || w[at] == "off")) {
                c.autoGrab = w[at] == "on";
            } else {
                ++wrong;
            }
            continue;
        }
        if (w[0] != "rope") {
            continue;
        }
        if (w.size() == 3 && w[1] == "length") {
            float v = 0.0f;
            if (w[2] == "auto") {
                c.length = 0.0f;
            } else if (WordNumber(w[2], 30.0f, 300.0f, &v)) {
                c.length = v;
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 3 && w[1] == "neck") {
            float v = 0.0f;
            if (w[2] == "auto") {
                c.neck = -1.0f;
            } else if (w[2] == "off") {
                c.neck = 0.0f;
            } else if (WordNumber(w[2], 1.0f, 40.0f, &v)) {
                c.neck = v;
            } else {
                ++wrong;
            }
            continue;
        }
        // "rope fist on|off", "rope fist <x> <y> <z>" (the right hand's palm frame, cm, each
        // -15 to 15; the left mirrored), "rope give <1 to 1.3>".
        if (w.size() == 3 && w[1] == "fist" && (w[2] == "on" || w[2] == "off")) {
            c.fist = w[2] == "on";
            continue;
        }
        if (w.size() == 5 && w[1] == "fist") {
            float v[3] = {};
            if (WordNumber(w[2], -15.0f, 15.0f, &v[0]) && WordNumber(w[3], -15.0f, 15.0f, &v[1]) &&
                WordNumber(w[4], -15.0f, 15.0f, &v[2])) {
                std::memcpy(c.fistAt, v, sizeof(v));
                c.fist = true;
            } else {
                ++wrong;
            }
            continue;
        }
        // "rope through on|off", "rope through <cm>" (the fist's width the rope runs through,
        // 4 to 20 cm).
        if (w.size() == 3 && w[1] == "through") {
            float v = 0.0f;
            if (w[2] == "on" || w[2] == "off") {
                c.through = w[2] == "on";
            } else if (WordNumber(w[2], 4.0f, 20.0f, &v)) {
                c.through = true;
                c.throughCm = v;
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 3 && w[1] == "give") {
            float v = 0.0f;
            if (WordNumber(w[2], 1.0f, 1.3f, &v)) {
                c.give = v;
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 3 && (w[1] == "both" || w[1] == "settle")) {
            float v = 0.0f;
            if (w[1] == "both" && WordNumber(w[2], 0.0f, 20.0f, &v)) {
                c.both = v;
            } else if (w[1] == "settle" && WordNumber(w[2], 0.05f, 5.0f, &v)) {
                c.settle = v;
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 4 && w[1] == "rest" && (w[2] == "left" || w[2] == "right")) {
            float v = 0.0f;
            if (WordNumber(w[3], 0.0f, static_cast<float>(kJobJoints - 1), &v) &&
                v == std::floor(v)) {
                c.rest[w[2] == "left" ? 0 : 1] = static_cast<int>(v);
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 2 && (w[1] == "on" || w[1] == "off" || w[1] == "probe")) {
            if (exists) {
                c.mode = w[1] == "on" ? Mode::On : w[1] == "off" ? Mode::Off : Mode::Probe;
            }
            continue;
        }
        if (w.size() >= 2 && (w[1] == "left" || w[1] == "right")) {
            int joints[kMostLinks] = {};
            int n = 0;
            bool ok = w.size() - 2 <= static_cast<size_t>(kMostLinks);
            for (size_t i = 2; ok && i < w.size(); ++i) {
                char* end = nullptr;
                const long j = std::strtol(w[i].c_str(), &end, 10);
                ok = end && *end == '\0' && end != w[i].c_str();
                joints[n++] = static_cast<int>(j);
            }
            if (ok && ValidChain(joints, n)) {
                const int r = w[1] == "left" ? 0 : 1;
                std::memcpy(c.chain[r], joints, sizeof(joints));
                c.links[r] = n;
            } else {
                ++wrong;
            }
            continue;
        }
        if (w.size() == 3 && w[1] == "reach") {
            char* end = nullptr;
            const float v = std::strtof(w[2].c_str(), &end);
            if (end && *end == '\0' && std::isfinite(v) && v >= 2.0f && v <= 30.0f) {
                c.reach = v;
            } else {
                ++wrong;
            }
            continue;
        }
        ++wrong;
    }
    if (bad) {
        *bad = wrong;
    }
    return c;
}

inline std::string ChainText(const Config& c, int rein) {
    std::string s;
    for (int i = 0; i < c.links[rein]; ++i) {
        s += (i ? " j" : "j") + std::to_string(c.chain[rein][i]);
    }
    return s;
}

// ---------------------------------------------------------------------------------------
// Small math. Matrices are the game's: rows X, Y, Z axes, then the position (row vectors:
// p' = p * M).

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                        a[0] * b[1] - a[1] * b[0]};
    std::memcpy(out, r, sizeof(r));
}
inline float Len(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Len(d);
}
inline bool Finite3(const float a[3]) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
}
inline bool Finite16(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) {
            return false;
        }
    }
    return true;
}
inline void Lerp3(const float a[3], const float b[3], float t, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = a[k] + (b[k] - a[k]) * t;
    }
}

// p * m.
inline void Transform(const float m[16], const float p[3], float out[3]) {
    float r[3];
    for (int k = 0; k < 3; ++k) {
        r[k] = p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k] + m[12 + k];
    }
    std::memcpy(out, r, sizeof(r));
}

// a * b (a first, then b).
inline void Mul(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float v = 0.0f;
            for (int k = 0; k < 4; ++k) {
                v += a[row * 4 + k] * b[k * 4 + col];
            }
            r[row * 4 + col] = v;
        }
    }
    std::memcpy(out, r, sizeof(r));
}

// The inverse of an affine matrix (any invertible 3x3 part). False when it has none.
inline bool Inverse(const float m[16], float out[16]) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9],
                i = m[10];
    const float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const float det = a * A + b * B + c * C;
    if (!std::isfinite(det) || std::fabs(det) < 1.0e-8f) {
        return false;
    }
    const float s = 1.0f / det;
    float r[16] = {};
    r[0] = A * s;
    r[1] = -(b * i - c * h) * s;
    r[2] = (b * f - c * e) * s;
    r[4] = B * s;
    r[5] = (a * i - c * g) * s;
    r[6] = -(a * f - c * d) * s;
    r[8] = C * s;
    r[9] = -(a * h - b * g) * s;
    r[10] = (a * e - b * d) * s;
    for (int k = 0; k < 3; ++k) {
        r[12 + k] = -(m[12] * r[k] + m[13] * r[4 + k] + m[14] * r[8 + k]);
    }
    r[15] = 1.0f;
    std::memcpy(out, r, sizeof(r));
    return true;
}

// `v` turned by the shortest arc that takes the direction `from` to `to` (neither need be
// unit). Unchanged when either is too short.
inline void TurnByArc(const float from[3], const float to[3], const float v[3], float out[3]) {
    const float lf = Len(from), lt = Len(to);
    if (!(lf > 1.0e-4f) || !(lt > 1.0e-4f)) {
        std::memcpy(out, v, 3 * sizeof(float));
        return;
    }
    const float a[3] = {from[0] / lf, from[1] / lf, from[2] / lf};
    const float b[3] = {to[0] / lt, to[1] / lt, to[2] / lt};
    const float c = Dot(a, b);
    if (c < -0.9999f) {
        // Half a turn about any axis square to `a`.
        float axis[3];
        const float x[3] = {1.0f, 0.0f, 0.0f}, y[3] = {0.0f, 1.0f, 0.0f};
        Cross(a, std::fabs(a[0]) < 0.9f ? x : y, axis);
        const float l = Len(axis);
        for (float& k : axis) {
            k /= l;
        }
        const float d = Dot(axis, v);
        for (int k = 0; k < 3; ++k) {
            out[k] = 2.0f * d * axis[k] - v[k];
        }
        return;
    }
    // R = I + [w]x + [w]x^2 / (1 + c), w = a x b.
    float w[3], wv[3], wwv[3];
    Cross(a, b, w);
    Cross(w, v, wv);
    Cross(w, wv, wwv);
    for (int k = 0; k < 3; ++k) {
        out[k] = v[k] + wv[k] + wwv[k] / (1.0f + c);
    }
}

// ---------------------------------------------------------------------------------------
// A rein as a polyline: `n` points, bit first.

inline float ChainLength(const float pts[][3], int n) {
    float s = 0.0f;
    for (int i = 0; i + 1 < n; ++i) {
        s += Apart(pts[i], pts[i + 1]);
    }
    return s;
}

// A spot on a chain: on segment `seg` (from point seg to seg + 1), `t` of the way.
struct Spot {
    int seg = -1;
    float t = 0.0f;
    float cm = 0.0f;     // from the query point
    float arc = 0.0f;    // cm from the bit along the chain
    float at[3] = {};    // the spot
};

// The spot of the chain nearest `p`; seg -1 when the chain is not finite or too short.
inline Spot Closest(const float pts[][3], int n, const float p[3]) {
    Spot best;
    float arc = 0.0f;
    for (int i = 0; i + 1 < n; ++i) {
        const float* a = pts[i];
        const float* b = pts[i + 1];
        if (!Finite3(a) || !Finite3(b)) {
            return Spot{};
        }
        const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
        const float l2 = Dot(ab, ab);
        float t = l2 > 1.0e-8f ? Dot(ap, ab) / l2 : 0.0f;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        float q[3];
        Lerp3(a, b, t, q);
        const float d = Apart(q, p);
        if (best.seg < 0 || d < best.cm) {
            best.seg = i;
            best.t = t;
            best.cm = d;
            best.arc = arc + std::sqrt(l2) * t;
            std::memcpy(best.at, q, sizeof(q));
        }
        arc += std::sqrt(l2);
    }
    if (best.seg >= 0 && !std::isfinite(best.cm)) {
        return Spot{};
    }
    return best;
}

// The spot's place along the chain as one number: seg + t, from 0 (the bit) to n - 1.
inline float Param(const Spot& s) { return static_cast<float>(s.seg) + s.t; }

inline void PointAt(const float pts[][3], int n, float u, float out[3]) {
    if (n < 2) {
        std::memcpy(out, pts[0], 3 * sizeof(float));
        return;
    }
    const float top = static_cast<float>(n - 1);
    u = u < 0.0f ? 0.0f : u > top ? top : u;
    int seg = static_cast<int>(std::floor(u));
    if (seg >= n - 1) {
        seg = n - 2;
    }
    Lerp3(pts[seg], pts[seg + 1], u - static_cast<float>(seg), out);
}

// FABRIK between two fixed ends: pts[0] goes to `start`, pts[k] to `end`, keeping the spacing
// `lens` (k of them). Too far apart: laid straight, stretched evenly. Returns how much the
// span is stretched (1: not at all).
inline float Fabrik(float pts[][3], int k, const float lens[], const float start[3],
                    const float end[3]) {
    float total = 0.0f;
    for (int i = 0; i < k; ++i) {
        total += lens[i];
    }
    std::memcpy(pts[0], start, 3 * sizeof(float));
    const float d = Apart(start, end);
    if (k <= 0) {
        return 1.0f;
    }
    if (k == 1 || !(total > 1.0e-3f) || d >= total) {
        float run = 0.0f;
        for (int i = 1; i <= k; ++i) {
            run += lens[i - 1];
            const float t = total > 1.0e-3f ? run / total : static_cast<float>(i) / k;
            Lerp3(start, end, t, pts[i]);
        }
        return total > 1.0e-3f ? d / total : 1.0f;
    }
    const float span[3] = {end[0] - start[0], end[1] - start[1], end[2] - start[2]};
    const auto place = [&](float* moved, const float* fixed, float len) {
        float dir[3] = {moved[0] - fixed[0], moved[1] - fixed[1], moved[2] - fixed[2]};
        float l = Len(dir);
        if (!(l > 1.0e-5f)) {
            std::memcpy(dir, span, sizeof(dir));
            l = Len(dir);
        }
        for (int c = 0; c < 3; ++c) {
            moved[c] = fixed[c] + dir[c] / l * len;
        }
    };
    for (int round = 0; round < kFabrikRounds; ++round) {
        std::memcpy(pts[k], end, 3 * sizeof(float));
        for (int i = k - 1; i >= 1; --i) {
            place(pts[i], pts[i + 1], lens[i]);
        }
        for (int i = 1; i <= k; ++i) {
            place(pts[i], pts[i - 1], lens[i - 1]);
        }
        if (Apart(pts[k], end) < 0.02f) {
            break;
        }
    }
    std::memcpy(pts[k], end, 3 * sizeof(float));
    return 1.0f;
}

// ---------------------------------------------------------------------------------------
// Holding.

// One hand's hold on one rein, in that hand's palm frame as it was at the press.
struct ReinGrip {
    bool on = false;
    float u = 0.0f;                   // the spot: seg + t along the chain
    float local[3] = {};              // the spot in the palm frame
    float tail[kMostLinks][3] = {};   // every joint past the spot (index > u), in the palm frame
    float cm = 0.0f;                  // the spot's distance from the palm at the press
};

struct Hold {
    bool held = false;  // the grip holds it now
    bool kept = false;  // let go, while its reins ease back to the game's pose
    ReinGrip rein[kReins];
};

inline constexpr float kNearBit = 0.05f;  // a spot never sits on the bit: it stays the horse's

// The press of a hand whose palm (in the rein's model space) is `palm`, on the reins whose
// chains are `pts` (game pose of this image). Not held when no chain is usable.
inline Hold Take(const Config& c, const float pts[kReins][kMostLinks][3],
                 const int links[kReins], const float palm[16]) {
    Hold h;
    float inverse[16];
    if (!Finite16(palm) || !Inverse(palm, inverse)) {
        return h;
    }
    const float at[3] = {palm[12], palm[13], palm[14]};
    Spot spots[kReins];
    float best = -1.0f;
    for (int r = 0; r < kReins; ++r) {
        spots[r] = Closest(pts[r], links[r], at);
        if (spots[r].seg >= 0 && (best < 0.0f || spots[r].cm < best)) {
            best = spots[r].cm;
        }
    }
    if (best < 0.0f) {
        return h;
    }
    for (int r = 0; r < kReins; ++r) {
        const Spot& s = spots[r];
        if (s.seg < 0 || s.cm > best + c.both) {
            continue;
        }
        ReinGrip& g = h.rein[r];
        g.on = true;
        g.u = Param(s);
        if (g.u < kNearBit) {
            g.u = kNearBit;
        }
        float spot[3];
        PointAt(pts[r], links[r], g.u, spot);
        g.cm = Apart(spot, at);
        Transform(inverse, spot, g.local);
        // At most `reach` from the palm: the spot comes nearer, and the tail with it.
        float shift[3] = {0.0f, 0.0f, 0.0f};
        const float l = Len(g.local);
        if (l > c.reach && l > 1.0e-4f) {
            for (int k = 0; k < 3; ++k) {
                shift[k] = g.local[k] * (c.reach / l) - g.local[k];
                g.local[k] += shift[k];
            }
        }
        for (int j = 0; j < links[r]; ++j) {
            Transform(inverse, pts[r][j], g.tail[j]);
            for (int k = 0; k < 3; ++k) {
                g.tail[j][k] += shift[k];
            }
        }
        h.held = true;
    }
    return h;
}

// One grab on a rein this image: its spot, where it goes, and its hand's palm.
struct Grab {
    float u = 0.0f;
    float target[3] = {};
    const ReinGrip* grip = nullptr;
    const float* palm = nullptr;  // 16
};

// The chain `game` (`n` joints, the game's pose of this image) with the grabs (any order) put
// in place: `out` gets every joint. Returns the most any span is stretched (1: none).
inline float Solve(const float game[][3], int n, Grab grabs[], int count, float out[][3]) {
    for (int i = 0; i < n; ++i) {
        std::memcpy(out[i], game[i], 3 * sizeof(float));
    }
    if (n < 2 || count <= 0) {
        return 1.0f;
    }
    // By their place along the rein, bit first.
    for (int i = 1; i < count; ++i) {
        for (int k = i; k > 0 && grabs[k].u < grabs[k - 1].u; --k) {
            const Grab t = grabs[k];
            grabs[k] = grabs[k - 1];
            grabs[k - 1] = t;
        }
    }
    // The nodes: every joint, and each grab between them (on a joint when it is one).
    constexpr int kMostNodes = kMostLinks + 2 * kHands * kReins;
    float pos[kMostNodes][3];
    int joint[kMostNodes];     // the joint of a node, or -1
    int pinned[kMostNodes];    // the grab that pins it, or -1 (the bit: -2)
    int nodes = 0;
    int next = 0;
    for (int i = 0; i < n; ++i) {
        const float ui = static_cast<float>(i);
        while (next < count && grabs[next].u < ui - 1.0e-3f && nodes < kMostNodes) {
            PointAt(game, n, grabs[next].u, pos[nodes]);
            joint[nodes] = -1;
            pinned[nodes] = next;
            ++nodes;
            ++next;
        }
        if (nodes >= kMostNodes) {
            break;
        }
        std::memcpy(pos[nodes], game[i], sizeof(pos[nodes]));
        joint[nodes] = i;
        pinned[nodes] = i == 0 ? -2 : -1;
        if (i > 0 && next < count && std::fabs(grabs[next].u - ui) <= 1.0e-3f) {
            pinned[nodes] = next++;
            // Two grabs on one joint: the later one is a node of its own, on the same spot.
            while (next < count && std::fabs(grabs[next].u - ui) <= 1.0e-3f &&
                   nodes + 1 < kMostNodes) {
                ++nodes;
                std::memcpy(pos[nodes], game[i], sizeof(pos[nodes]));
                        joint[nodes] = -1;
                pinned[nodes] = next++;
            }
        }
        ++nodes;
    }
    float lens[kMostNodes];
    for (int i = 0; i + 1 < nodes; ++i) {
        lens[i] = Apart(pos[i], pos[i + 1]);
    }
    // Span by span, from each pin to the next.
    float stretch = 1.0f;
    int from = 0;
    int last = -1;  // the last grab placed
    for (int i = 1; i < nodes; ++i) {
        if (pinned[i] < 0) {
            continue;
        }
        const float* target = grabs[pinned[i]].target;
        float start[3];
        std::memcpy(start, pos[from], sizeof(start));
        const float s = Fabrik(pos + from, i - from, lens + from, start, target);
        stretch = s > stretch ? s : stretch;
        from = i;
        last = pinned[i];
    }
    // Past the furthest grab: carried with its hand, as held at the press.
    if (last >= 0) {
        const Grab& g = grabs[last];
        for (int i = from + 1; i < nodes; ++i) {
            if (joint[i] >= 0) {
                Transform(g.palm, g.grip->tail[joint[i]], pos[i]);
            }
        }
    }
    for (int i = 0; i < nodes; ++i) {
        if (joint[i] >= 0) {
            std::memcpy(out[joint[i]], pos[i], 3 * sizeof(float));
        }
    }
    return stretch;
}

// A joint's new matrix: the game's (`m`), turned by the shortest arc from its direction along
// the chain in the game's pose to the one in the new pose, at `at`.
inline void Aim(const float m[16], const float gameDir[3], const float newDir[3],
                const float at[3], float out[16]) {
    float r[16];
    std::memcpy(r, m, sizeof(r));
    for (int row = 0; row < 3; ++row) {
        TurnByArc(gameDir, newDir, m + row * 4, r + row * 4);
    }
    r[12] = at[0];
    r[13] = at[1];
    r[14] = at[2];
    std::memcpy(out, r, sizeof(r));
}

// The direction of joint i along a chain: to the next one, or from the one before for the last.
inline void ChainDir(const float pts[][3], int n, int i, float out[3]) {
    const int a = i + 1 < n ? i : i - 1;
    const int b = a + 1;
    if (a < 0 || b >= n) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = pts[b][k] - pts[a][k];
    }
}

// Both hands and both reins, image by image.
class Rope {
public:
    struct Input {
        float pts[kReins][kMostLinks][3] = {};  // the game's pose, the rein's model space
        int links[kReins] = {0, 0};
        float palm[kHands][16] = {};            // his posed palms, the rein's model space
        bool palmOk[kHands] = {false, false};
        bool held[kHands] = {false, false};     // the grip holds the reins (Reins.h)
        float dt = 0.0f;                        // s since the last image
    };
    struct Output {
        bool write[kReins] = {false, false};    // pts differ from the game's
        float pts[kReins][kMostLinks][3] = {};
        float weight[kReins] = {0.0f, 0.0f};
        float stretch[kReins] = {1.0f, 1.0f};
        int grabs[kReins] = {0, 0};
        bool took[kHands] = {false, false};
        bool letGo[kHands] = {false, false};
    };

    void Reset() { *this = Rope{}; }
    const Hold& hold(int hand) const { return holds_[hand]; }

    Output Update(const Config& c, const Input& in) {
        Output out;
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? (in.dt < 0.1f ? in.dt : 0.1f)
                                                              : 0.0f;
        for (int h = 0; h < kHands; ++h) {
            Hold& hold = holds_[h];
            if (in.held[h] && !hold.held && in.palmOk[h]) {
                const Hold taken = Take(c, in.pts, in.links, in.palm[h]);
                if (taken.held) {
                    hold = taken;
                    out.took[h] = true;
                }
            } else if (!in.held[h] && hold.held) {
                hold.held = false;
                hold.kept = true;
                out.letGo[h] = true;
            }
        }
        for (int r = 0; r < kReins; ++r) {
            bool held = false;
            for (const Hold& hold : holds_) {
                held = held || (hold.held && hold.rein[r].on);
            }
            float& w = weight_[r];
            if (held) {
                w = c.blendIn > 0.0f ? std::fmin(1.0f, w + dt / c.blendIn) : 1.0f;
            } else {
                w = c.blendOut > 0.0f ? std::fmax(0.0f, w - dt / c.blendOut) : 0.0f;
            }
            if (!held && w <= 0.0f) {
                for (Hold& hold : holds_) {
                    if (!hold.held) {
                        hold.rein[r].on = false;
                    }
                }
            }
            out.weight[r] = w;
            for (int j = 0; j < in.links[r]; ++j) {
                std::memcpy(out.pts[r][j], in.pts[r][j], 3 * sizeof(float));
            }
            if (w <= 0.0f || in.links[r] < 2) {
                continue;
            }
            Grab grabs[kHands];
            int count = 0;
            for (int h = 0; h < kHands; ++h) {
                const Hold& hold = holds_[h];
                if ((hold.held || hold.kept) && hold.rein[r].on && in.palmOk[h]) {
                    Grab& g = grabs[count++];
                    g.u = hold.rein[r].u;
                    g.grip = &hold.rein[r];
                    g.palm = in.palm[h];
                    Transform(in.palm[h], hold.rein[r].local, g.target);
                }
            }
            out.grabs[r] = count;
            if (count == 0) {
                continue;
            }
            float solved[kMostLinks][3];
            out.stretch[r] = Solve(in.pts[r], in.links[r], grabs, count, solved);
            bool finite = true;
            for (int j = 0; j < in.links[r]; ++j) {
                Lerp3(in.pts[r][j], solved[j], w, out.pts[r][j]);
                finite = finite && Finite3(out.pts[r][j]);
            }
            if (!finite) {
                for (int j = 0; j < in.links[r]; ++j) {
                    std::memcpy(out.pts[r][j], in.pts[r][j], 3 * sizeof(float));
                }
                continue;
            }
            out.write[r] = true;
        }
        for (Hold& hold : holds_) {
            if (hold.kept && !hold.rein[0].on && !hold.rein[1].on) {
                hold.kept = false;
            }
        }
        return out;
    }

private:
    Hold holds_[kHands];
    float weight_[kReins] = {0.0f, 0.0f};
};

}  // namespace tsv::rope
