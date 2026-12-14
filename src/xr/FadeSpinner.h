#pragma once

// The loading circle over the mod's own black (the owner, 2026-12-14: "When it's the black fade
// we do we should make it the loading animation circle ... so we dont ship assets and people
// know it's loading not frozen").
//
// What it is: a red arc with a tapering tail and a bright head, running clockwise around a faint
// white track, small (about 11 degrees across), 2 m ahead and a little below the eyes, fixed to
// the head. Every pixel is computed here (Paint); no asset of any kind. The image is drawn once
// into an atlas of kLevels tiles, one per strength (premultiplied), and each XR frame only picks
// the tile and turns the quad (its roll is the rotation): no GPU work per frame, so it keeps
// turning at the headset rate while the game's frames stall (xr/FadeSpinnerLayer.cpp).
//
// When: only over the mod's loading blacks (fade::ToBlack, the spirit start; the seamless boot's
// black), never the comfort fades (snap turn, cutscene eyes) or Kage-Kubi's black-out. It comes
// in once the black has been at least kShowLevel for kDelayMs, and goes as the black lifts
// below it. no_fade_spinner.txt leaves it out.
//
// Pure: no game, Windows or OpenXR code; the clock is passed in. Tested by fade_spinner_selftest.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tsv::fadespinner {

inline constexpr float kPi = 3.14159265358979f;

// --- When it shows ------------------------------------------------------------------------------

inline constexpr float kShowLevel = 0.9f;      // the black at least this (0 clear .. 1 black)
inline constexpr uint64_t kDelayMs = 300;      // ... for this long before it comes in
inline constexpr float kInSeconds = 0.5f;      // its own fade in
inline constexpr float kOutSeconds = 0.25f;    // and out, quicker: the picture is coming back
inline constexpr uint64_t kPeriodMs = 1200;    // one turn
inline constexpr uint64_t kBreathMs = 1800;    // the gentle pulse of its size
inline constexpr float kBreath = 0.035f;       // +- this much of its size
inline constexpr uint64_t kMostStepMs = 100;   // a longer gap between steps counts as this

struct Frame {
    float alpha = 0.0f;  // 0 .. 1 (0: not shown, no layer)
    float angle = 0.0f;  // the quad's roll, radians (negative: clockwise as seen)
    float scale = 1.0f;  // of its size
    bool shown = false;  // alpha > 0
    bool started = false;  // this step it came in (one log line)
    bool ended = false;    // this step it went (one log line)
    uint64_t shownMs = 0;  // with `ended`: how long it was up
};

class Spinner {
public:
    // One XR frame. `black`: the mod's loading black now (0..1); `enabled`: not left out.
    Frame Step(uint64_t nowMs, float black, bool enabled) {
        if (!(black >= 0.0f)) black = 0.0f;  // also NaN
        const bool dark = enabled && black >= kShowLevel;
        if (!dark) {
            darkSince_ = 0;
        } else if (!darkSince_) {
            darkSince_ = nowMs ? nowMs : 1;
        }
        const bool want = dark && nowMs >= darkSince_ + kDelayMs;
        uint64_t dtMs = last_ && nowMs > last_ ? nowMs - last_ : 0;
        if (dtMs > kMostStepMs) dtMs = kMostStepMs;
        last_ = nowMs;
        const float dt = static_cast<float>(dtMs) / 1000.0f;
        if (want) {
            alpha_ = std::min(1.0f, alpha_ + dt / kInSeconds);
        } else {
            alpha_ = std::max(0.0f, alpha_ - dt / kOutSeconds);
        }
        if (!enabled) alpha_ = 0.0f;  // left out: gone at once
        Frame f;
        if (want && !shown_) {
            shown_ = true;
            since_ = nowMs;
            f.started = true;
        }
        if (shown_ && !want && alpha_ <= 0.0f) {
            shown_ = false;
            f.ended = true;
            f.shownMs = nowMs >= since_ ? nowMs - since_ : 0;
        }
        f.shown = shown_ && alpha_ > 0.0f;
        f.alpha = f.shown ? alpha_ : 0.0f;
        const uint64_t t = shown_ || f.ended ? nowMs - std::min(nowMs, since_) : 0;
        f.angle = -2.0f * kPi * static_cast<float>(t % kPeriodMs) / static_cast<float>(kPeriodMs);
        f.scale = 1.0f + kBreath * std::sin(2.0f * kPi * static_cast<float>(t % kBreathMs) /
                                            static_cast<float>(kBreathMs));
        return f;
    }

    bool Up() const { return shown_; }

private:
    uint64_t darkSince_ = 0, last_ = 0, since_ = 0;
    float alpha_ = 0.0f;
    bool shown_ = false;
};

// --- Where ---------------------------------------------------------------------------------------

inline constexpr float kDistance = 2.0f;          // metres ahead
inline constexpr float kBelowDegrees = 6.0f;      // below the eye line
inline constexpr float kQuadMetres = 0.48f;       // the tile's side (the ring is 0.8 of it: ~11 degrees)

// The quad's pose in the head's (VIEW) space: position and orientation (x, y, z, w), facing the
// eyes, rolled by `angle`.
inline void Pose(float angle, float position[3], float orientation[4]) {
    const float below = kBelowDegrees * kPi / 180.0f;
    position[0] = 0.0f;
    position[1] = -kDistance * std::tan(below);
    position[2] = -kDistance;
    // Tilted about x so its face (+z) looks up at the eyes (a turn of -below), then rolled about
    // its own z.
    const float px = -std::sin(below * 0.5f), pw = std::cos(below * 0.5f);
    const float rz = std::sin(angle * 0.5f), rw = std::cos(angle * 0.5f);
    // q = pitch * roll, pitch = (px, 0, 0, pw), roll = (0, 0, rz, rw)
    orientation[0] = px * rw;
    orientation[1] = -px * rz;
    orientation[2] = pw * rz;
    orientation[3] = pw * rw;
}

// --- The image -----------------------------------------------------------------------------------

inline constexpr int kTile = 256;              // pixels a side
inline constexpr int kLevels = 16;             // strengths, one tile each
inline constexpr int kColumns = 4;             // tiles a row in the atlas
inline constexpr int kAtlas = kTile * kColumns;  // 1024 x 1024
static_assert(kColumns * kColumns == kLevels, "the atlas is square");

// The tile for `alpha` (1 .. kLevels), 0: none (too faint to show).
inline int LevelFor(float alpha) {
    if (!(alpha > 0.0f)) return 0;
    const int k = static_cast<int>(alpha * kLevels + 0.5f);
    return std::clamp(k, 0, kLevels);
}
inline float LevelAlpha(int level) { return static_cast<float>(level) / kLevels; }
// The tile's top-left pixel in the atlas.
inline void TileAt(int level, int* x, int* y) {
    const int i = std::clamp(level, 1, kLevels) - 1;
    *x = (i % kColumns) * kTile;
    *y = (i / kColumns) * kTile;
}

// Its shape, in tile pixels.
inline constexpr float kRadius = 0.40f * kTile;      // the ring's middle
inline constexpr float kTrackWidth = 0.022f * kTile;  // the faint track
inline constexpr float kArcWidth = 0.055f * kTile;    // the arc at its head
inline constexpr float kSpan = 0.62f * 2.0f * kPi;    // the arc and its tail (about 223 degrees)
inline constexpr float kTrackAlpha = 0.20f;
inline constexpr float kGlowAlpha = 0.30f;

struct Rgba {
    float r = 0, g = 0, b = 0, a = 0;  // premultiplied, linear
};

inline float Coverage(float halfWidth, float distance) {
    return std::clamp(halfWidth - distance + 0.5f, 0.0f, 1.0f);  // one pixel's soft edge
}

inline Rgba Over(const Rgba& top, const Rgba& under) {
    const float k = 1.0f - top.a;
    return {top.r + under.r * k, top.g + under.g * k, top.b + under.b * k, top.a + under.a * k};
}

// The full-strength colour at a pixel's centre (x, y from the tile's top left).
inline Rgba Pixel(float x, float y) {
    const float c = kTile * 0.5f;
    const float dx = x - c, dy = c - y;  // y up
    const float r = std::sqrt(dx * dx + dy * dy);
    Rgba out;
    // The track: white, faint.
    const float track = Coverage(kTrackWidth * 0.5f, std::fabs(r - kRadius)) * kTrackAlpha;
    out = Over({0.85f * track, 0.85f * track, 0.85f * track, track}, out);
    // The arc: its head at the top, its tail behind it counter-clockwise (it turns clockwise).
    float phi = std::atan2(dy, dx) - kPi * 0.5f;  // 0 at the head, growing counter-clockwise
    while (phi < 0.0f) phi += 2.0f * kPi;
    while (phi >= 2.0f * kPi) phi -= 2.0f * kPi;
    float along = 0.0f;  // 1 at the head .. 0 at the tail's end
    if (phi <= kSpan) along = 1.0f - phi / kSpan;
    const float tail = along * along;  // fades toward the end
    // The glow under it: a soft band, red.
    if (along > 0.0f) {
        const float d = (r - kRadius) / (kArcWidth * 0.8f);  // ~0 by the tile's edge
        const float glow = kGlowAlpha * tail * std::exp(-d * d);
        out = Over({0.55f * glow, 0.02f * glow, 0.03f * glow, glow}, out);
    }
    float arc = 0.0f;
    if (along > 0.0f) {
        const float half = kArcWidth * 0.5f * (0.45f + 0.55f * along);  // tapering
        arc = Coverage(half, std::fabs(r - kRadius)) * std::min(1.0f, tail * 1.4f);
    }
    // The round head: a disc at the top of the ring.
    const float hx = dx, hy = dy - kRadius;
    const float head = Coverage(kArcWidth * 0.5f, std::sqrt(hx * hx + hy * hy));
    const float a = std::max(arc, head);
    if (a > 0.0f) {
        const float hot = std::max(head, std::pow(along, 8.0f));  // white-hot near the head
        const float rr = 0.80f + 0.20f * hot, gg = 0.05f + 0.85f * hot, bb = 0.07f + 0.80f * hot;
        out = Over({rr * a, gg * a, bb * a, a}, out);
    }
    out.r = std::min(out.r, out.a);
    out.g = std::min(out.g, out.a);
    out.b = std::min(out.b, out.a);
    return out;
}

inline float SrgbEncode(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

inline uint8_t Byte(float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

// The whole atlas into `out` (4 bytes a pixel, `rowPitch` bytes a row, kAtlas rows): every
// level's tile at its strength, premultiplied. `srgb`: the format stores sRGB (the colour is
// encoded, the alpha is not); `bgra`: blue first.
inline void PaintAtlas(uint8_t* out, size_t rowPitch, bool srgb, bool bgra) {
    static_assert(kTile % 2 == 0, "a whole centre");
    // One full-strength tile, then each level scaled from it.
    static Rgba full[kTile][kTile];
    for (int y = 0; y < kTile; ++y) {
        for (int x = 0; x < kTile; ++x) full[y][x] = Pixel(x + 0.5f, y + 0.5f);
    }
    for (int level = 1; level <= kLevels; ++level) {
        const float s = LevelAlpha(level);
        int tx = 0, ty = 0;
        TileAt(level, &tx, &ty);
        for (int y = 0; y < kTile; ++y) {
            uint8_t* row = out + static_cast<size_t>(ty + y) * rowPitch + static_cast<size_t>(tx) * 4;
            for (int x = 0; x < kTile; ++x) {
                const Rgba& p = full[y][x];
                float r = p.r * s, g = p.g * s, b = p.b * s;
                if (srgb) r = SrgbEncode(r), g = SrgbEncode(g), b = SrgbEncode(b);
                uint8_t* px = row + static_cast<size_t>(x) * 4;
                px[0] = Byte(bgra ? b : r);
                px[1] = Byte(g);
                px[2] = Byte(bgra ? r : b);
                px[3] = Byte(p.a * s);
            }
        }
    }
}

}  // namespace tsv::fadespinner
