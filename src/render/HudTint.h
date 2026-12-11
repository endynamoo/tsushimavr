#pragma once

// The hit tint guard (docs/FLOATING-UI.md, "Jin hurt: the red kept off the HUD"). No D3D12 code
// here, so the logic can be tested on its own (tests/hud_tint_selftest.cpp).
//
// The owner, 2026-12-07: "When you get hit, it flashes red in the VR view, which is correct. But
// then after that, there's a slight delay and it seems to bleed into the UI." The flash itself is
// drawn before the game's UI pass (it is in the eyes, which show the world from before the UI
// pass in a fight). A few seconds after a hit that leaves Jin hurt, the UI pass gets a fourth bind
// of its target on about one image in three, for as long as he is hurt (four sessions of logs:
// build/housekeeping/captures/HUD-RED-BLEED-2026-12-07.md): the game's low-health vignette, red
// and strongest at the corners, where the HUD's quads are. It is in the copy from after the UI
// pass and not in the one from before it, so the HUD's mask took it for HUD (render/HudSplit.h).
// The wash model of bout 202 (xr/HudLayout.h FitWash) missed it: its probes are at the middle and
// the edges' middles, where a corner vignette barely shows, and it pulses.
//
// So the present thread measures it on the whole image: with each pair it copies kRows rows of
// both images to a readback buffer (render/FrameCapture.cpp), and a few images later samples every
// kStep-th pixel of them (Classify). A tint is up when at least kShare of the points changed along
// lines that meet at one coloured colour c (as FitWash, over the points that changed, then again
// over those on its lines), and most of the changed points are on them. The HUD's text and icons
// cover a few points and point elsewhere; a black veil (the letterbox, the subtitles' boxes) and a
// grey or white layer (the area banner) are not coloured, and stay as they were. Guard holds it for
// kHoldMs after the last image that had it, over the pulses and the fade; the HUD's shader then
// drops what went towards c (xr/HudLayout.h TintKeep). no_hud_tint_guard.txt turns it off.

#include <cmath>
#include <cstdint>

#include "xr/HudLayout.h"

namespace tsv::hudtint {

// The rows sampled, as parts of the image's height: dense at the top and the bottom, where a
// vignette is strongest and the HUD's quads are.
inline constexpr int kRows = 13;
inline constexpr float kRowV[kRows] = {0.010f, 0.040f, 0.080f, 0.140f, 0.220f, 0.320f, 0.500f,
                                       0.680f, 0.780f, 0.860f, 0.920f, 0.960f, 0.990f};
inline constexpr int kStep = 16;  // every 16th pixel of a row: 160 of 2560

// A point changed when one of its channels moved this much (hud.txt's mask, by default).
inline constexpr float kChange = 0.03f;
// A changed point is on the tint's line when what is left of its change, off the line from its
// colour before towards c, is under kOffLine of the change.
inline constexpr float kOffLine = 0.35f;
// A tint: kShare of all points on its lines, and kCoherent of those that changed.
inline constexpr float kShare = 0.10f;
inline constexpr float kCoherent = 0.6f;
// c must be coloured: its brightest channel at least kBright, and its brightest less its darkest
// at least kChroma. Not black (kDarkUiFull: the letterbox), not grey or white (the area banner).
inline constexpr float kBright = 0.15f;
inline constexpr float kChroma = 0.15f;
inline constexpr int kLeast = 64;  // fewer points than that say nothing
inline constexpr int kRefits = 8;  // Meet again around its last estimate (Classify)

struct Sample {
    float pre[3];   // the UI target from before the UI pass, 0 to 1
    float post[3];  // and from after it
};

struct Verdict {
    bool tint = false;
    float share = 0.0f;     // of all points, on the tint's lines (the screen it covers)
    float changed = 0.0f;   // of all points, changed at all
    float coherent = 0.0f;  // of the changed points, on the lines
    float colour[3] = {};   // c
    int points = 0;
};

namespace detail {

// A line's distance from `around` counts as at least this much (Meet's weights).
inline constexpr float kNear = 0.02f;
// How much c leans on the mean colour the points went to, where the lines are nearly one (as
// hud::kWashRidge, but far less: the lines of a vignette over a scene of similar colours are
// nearly parallel, and FitWash's lean put c half way between the scene and the red, so the
// points the vignette took farthest went past it and were not on its lines).
inline constexpr float kRidge = 1.0e-4f;

// Where the lines from each changed point's pre along its change meet (as hud::FitWash, least
// squares): only the points with use[i] set. Each line has one vote, and, with `around` (the last
// estimate), weighs 1 / (its distance from it + kNear)^2, so the lines that miss it (the HUD's)
// count for little. Weighed as FitWash weighs its probes (by the change squared), the HUD's white
// text, a few points that changed a lot, pulled c off the vignette's lines, most in a weak pulse
// (the selftest: c (0.49, 0.28, 0.11) for a red of (0.55, 0.03, 0.02)). False when there were none.
inline bool Meet(const Sample* s, int n, const bool* use, const float* around, float colour[3]) {
    float m[9] = {}, r[3] = {}, prior[3] = {}, weights = 0.0f;
    for (int p = 0; p < n; ++p) {
        if (!use[p]) continue;
        float d[3], dd = 0.0f;
        for (int c = 0; c < 3; ++c) {
            d[c] = s[p].post[c] - s[p].pre[c];
            dd += d[c] * d[c];
        }
        const float length = std::sqrt(dd);
        if (!(length > 1.0e-6f)) continue;
        float u[3], up = 0.0f;
        for (int c = 0; c < 3; ++c) {
            u[c] = d[c] / length;
            up += u[c] * s[p].pre[c];
        }
        float w = 1.0f;
        if (around) {
            // The distance from `around` to the line: what is left of (around - pre) off u.
            float along = 0.0f, off = 0.0f;
            for (int c = 0; c < 3; ++c) along += (around[c] - s[p].pre[c]) * u[c];
            for (int c = 0; c < 3; ++c) {
                const float e = around[c] - s[p].pre[c] - along * u[c];
                off += e * e;
            }
            const float miss = std::sqrt(off) + kNear;
            w = 1.0f / (miss * miss);
        }
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[3 * i + j] += w * ((i == j ? 1.0f : 0.0f) - u[i] * u[j]);
            r[i] += w * (s[p].pre[i] - u[i] * up);
            prior[i] += w * s[p].post[i];
        }
        weights += w;
    }
    if (!(weights > 1.0e-9f)) return false;
    const float ridge = kRidge * weights + 1.0e-6f;
    for (int i = 0; i < 3; ++i) {
        prior[i] /= weights;
        m[4 * i] += ridge;
        r[i] += ridge * prior[i];
    }
    float x[3] = {prior[0], prior[1], prior[2]};
    hud::Solve3(m, r, x);
    for (int i = 0; i < 3; ++i) colour[i] = hud::Clamp(x[i], 0.0f, 1.0f);
    return true;
}

// Whether a point's change goes along its line from pre towards c.
inline bool OnLine(const Sample& s, const float c[3]) {
    float toward = 0.0f, length = 0.0f, dd = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float to = c[i] - s.pre[i];
        const float d = s.post[i] - s.pre[i];
        toward += d * to;
        length += to * to;
        dd += d * d;
    }
    if (!(toward > 0.0f) || !(length > 1.0e-6f)) return false;
    const float a = hud::Clamp(toward / length, 0.0f, 1.0f);
    float off = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float e = s.post[i] - s.pre[i] - a * (c[i] - s.pre[i]);
        off += e * e;
    }
    return std::sqrt(off) <= kOffLine * std::sqrt(dd);
}

}  // namespace detail

// `use` is scratch of n bools (the caller's: no allocation here).
inline Verdict Classify(const Sample* s, int n, bool* use, float change = kChange) {
    Verdict v;
    v.points = n;
    if (!s || !use || n < kLeast) return v;
    int changed = 0;
    for (int p = 0; p < n; ++p) {
        float most = 0.0f;
        for (int c = 0; c < 3; ++c) most = std::fmax(most, std::fabs(s[p].post[c] - s[p].pre[c]));
        use[p] = most >= change;
        changed += use[p] ? 1 : 0;
    }
    v.changed = static_cast<float>(changed) / static_cast<float>(n);
    if (!changed || !detail::Meet(s, n, use, nullptr, v.colour)) return v;
    // Again, the lines far from the estimate weighing less each time (the HUD's own changes).
    for (int k = 0; k < kRefits; ++k) {
        float next[3];
        if (!detail::Meet(s, n, use, v.colour, next)) break;
        for (int c = 0; c < 3; ++c) v.colour[c] = next[c];
    }
    // And over the points on those lines only.
    int on = 0;
    for (int p = 0; p < n; ++p) {
        if (use[p]) {
            use[p] = detail::OnLine(s[p], v.colour);
            on += use[p] ? 1 : 0;
        }
    }
    if (!on) return v;
    float refit[3];
    if (detail::Meet(s, n, use, v.colour, refit)) {
        for (int c = 0; c < 3; ++c) v.colour[c] = refit[c];
    }
    on = 0;
    for (int p = 0; p < n; ++p) {
        float most = 0.0f;
        for (int c = 0; c < 3; ++c) most = std::fmax(most, std::fabs(s[p].post[c] - s[p].pre[c]));
        on += most >= change && detail::OnLine(s[p], v.colour) ? 1 : 0;
    }
    v.share = static_cast<float>(on) / static_cast<float>(n);
    v.coherent = static_cast<float>(on) / static_cast<float>(changed);
    const float bright = std::fmax(v.colour[0], std::fmax(v.colour[1], v.colour[2]));
    const float dark = std::fmin(v.colour[0], std::fmin(v.colour[1], v.colour[2]));
    v.tint = v.share >= kShare && v.coherent >= kCoherent && bright >= kBright &&
             bright - dark >= kChroma;
    return v;
}

// One 8-bit pixel (R8G8B8A8 or, with bgra, B8G8R8A8) as 0 to 1.
inline void Decode(const uint8_t* px, bool bgra, float out[3]) {
    out[0] = px[bgra ? 2 : 0] / 255.0f;
    out[1] = px[1] / 255.0f;
    out[2] = px[bgra ? 0 : 2] / 255.0f;
}

// DXGI formats the rows can be read in (8 bits a channel): R8G8B8A8_UNORM(_SRGB) and
// B8G8R8A8_UNORM(_SRGB). bgra says which order.
inline bool Readable(uint32_t format, bool* bgra) {
    const bool rgba = format == 28 || format == 29;
    const bool swapped = format == 87 || format == 91;
    if (bgra) *bgra = swapped;
    return rgba || swapped;
}

// The row of the image (0 to height - 1) for kRowV[i].
inline uint32_t RowY(int i, uint32_t height) {
    if (!height || i < 0 || i >= kRows) return 0;
    const float y = kRowV[i] * static_cast<float>(height);
    const uint32_t row = static_cast<uint32_t>(y);
    return row < height ? row : height - 1;
}

// --- A red world under the HUD (2026-12-10: the hit's flash on the HUD's panels) ---
//
// Which image the red of a hit is in, for the log (FrameCapture.cpp ReadTints): the image from
// before the UI pass (the world: the flash; then the guard above has nothing to see, and the red
// reached the quads through a see-through grey UI, xr/HudLayout.h NeutralUi), or only the one
// from after it (a tint drawn in the UI pass: the guard's). A point is red when its red leads
// its green and blue by kRedLead and is at least kRedBright.
inline constexpr float kRedLead = 0.12f;
inline constexpr float kRedBright = 0.20f;
// A reading says so when at least kRedShare of its points are red in either image.
inline constexpr float kRedShare = 0.15f;

inline bool Red(const float c[3]) {
    return c[0] >= kRedBright && c[0] - std::fmax(c[1], c[2]) >= kRedLead;
}

struct RedWorld {
    float pre = 0.0f;   // of all points, red before the UI pass
    float post = 0.0f;  // and after it
    // Of all points, changed (kChange) and a fit see-through grey UI over a coloured world
    // (hud::FitNeutral, weight at least 0.5, alpha under 0.9): where the quads took the world's
    // colour before NeutralUi.
    float seeThrough = 0.0f;
    // The most red MaskPixel alone put on those points (its colour's red over its green and
    // blue), and what NeutralUi leaves there.
    float redBefore = 0.0f;
    float redAfter = 0.0f;
    int points = 0;
    bool red() const { return pre >= kRedShare || post >= kRedShare; }
};

inline RedWorld Survey(const Sample* s, int n, float change = kChange) {
    RedWorld r;
    r.points = n;
    if (!s || n <= 0) return r;
    int pre = 0, post = 0, see = 0;
    for (int p = 0; p < n; ++p) {
        pre += Red(s[p].pre) ? 1 : 0;
        post += Red(s[p].post) ? 1 : 0;
        float most = 0.0f;
        for (int c = 0; c < 3; ++c) most = std::fmax(most, std::fabs(s[p].post[c] - s[p].pre[c]));
        if (most < change) continue;
        const hud::Neutral fit = hud::FitNeutral(s[p].post, s[p].pre);
        if (fit.weight < 0.5f || fit.alpha >= 0.9f) continue;
        ++see;
        float out[3];
        const float a = hud::MaskPixel(s[p].post, s[p].pre, change, out);
        r.redBefore = std::fmax(r.redBefore, out[0] - std::fmax(out[1], out[2]));
        hud::NeutralUi(s[p].post, s[p].pre, a, out);
        r.redAfter = std::fmax(r.redAfter, out[0] - std::fmax(out[1], out[2]));
    }
    r.pre = static_cast<float>(pre) / static_cast<float>(n);
    r.post = static_cast<float>(post) / static_cast<float>(n);
    r.seeThrough = static_cast<float>(see) / static_cast<float>(n);
    return r;
}

// The guard: on with the first image that has a tint, held kHoldMs after the last one.
inline constexpr uint64_t kHoldMs = 750;
// The log's line for a tint at most this often (Guard::Report).
inline constexpr uint64_t kLogGapMs = 5000;

enum class Change { None, Started, Ended };

class Guard {
public:
    // The colour is the reading's that covered the most of the screen in this tint: a weak pulse's
    // lines are short, and their c less sure.
    Change Update(const Verdict& v, uint64_t nowMs) {
        if (v.tint) {
            last_ = nowMs;
            if (!on_ || v.share >= best_) {
                for (int c = 0; c < 3; ++c) colour_[c] = v.colour[c];
                best_ = v.share;
            }
            if (!on_) {
                on_ = true;
                since_ = nowMs;
                return Change::Started;
            }
            return Change::None;
        }
        return Tick(nowMs);
    }

    // Time passes without a reading (no pair, a copy not yet back).
    Change Tick(uint64_t nowMs) {
        if (on_ && nowMs - last_ > kHoldMs) {
            on_ = false;
            held_ = last_ - since_;
            return Change::Ended;
        }
        return Change::None;
    }

    // Whether a Started may be logged now (at most every kLogGapMs).
    bool Report(uint64_t nowMs) {
        if (logged_ && nowMs - lastLog_ < kLogGapMs) return false;
        logged_ = true;
        lastLog_ = nowMs;
        return true;
    }

    bool on() const { return on_; }
    const float* colour() const { return colour_; }
    uint64_t heldMs() const { return held_; }  // the last tint's time, first to last image

private:
    bool on_ = false;
    float colour_[3] = {};
    float best_ = 0.0f;  // the share of the reading colour_ is from
    uint64_t last_ = 0;
    uint64_t since_ = 0;
    uint64_t held_ = 0;
    bool logged_ = false;
    uint64_t lastLog_ = 0;
};

}  // namespace tsv::hudtint
