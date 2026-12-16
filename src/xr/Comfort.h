#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

// Comfort options (docs/COMFORT.md): snap turn and the comfort vignette. Pure logic, no
// OpenXR or D3D, tested offline in tests/comfort_selftest.cpp.
//
//   turn_mode.txt        "smooth" (or no file): the right stick turns the game's camera, as
//                        before. "snap 45": a flick of the right stick turns the view by 45
//                        degrees at once, once per flick. "snap 45 fade" adds a quick fade.
//   snap_fade.txt        the quick fade at each snap, from the launcher (the same as "fade").
//   comfort_vignette.txt "off", "low", "medium" or "high" (or 0 to 3): the edges of the view
//                        darken while the sticks move or turn Jin, not when the head moves.
namespace tsv::comfort {

// --- Turn mode -----------------------------------------------------------------------------

struct TurnMode {
    bool snap = false;
    float degrees = 45.0f;  // the step of a snap
    bool fade = false;      // a quick fade to black at each snap
    bool known = true;      // false: the file said something else, and smooth turn is used
};

inline constexpr float kSnapDefault = 45.0f;
inline constexpr float kSnapLowest = 10.0f;
inline constexpr float kSnapHighest = 180.0f;

namespace detail {

inline std::string Lower(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// The next word of `text` from `at` (spaces, tabs, commas and new lines separate them).
inline std::string Word(const std::string& text, size_t* at) {
    const auto space = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',';
    };
    while (*at < text.size() && space(text[*at])) ++*at;
    const size_t start = *at;
    while (*at < text.size() && !space(text[*at])) ++*at;
    return text.substr(start, *at - start);
}

inline bool Number(const std::string& word, float* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const float value = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !std::isfinite(value)) return false;
    *out = value;
    return true;
}

}  // namespace detail

// What turn_mode.txt says. `exists` false is smooth turn, as before the option.
inline TurnMode ParseTurnMode(bool exists, const std::string& text) {
    TurnMode mode;
    if (!exists) return mode;
    const std::string lower = detail::Lower(text);
    size_t at = 0;
    const std::string first = detail::Word(lower, &at);
    float number = 0.0f;
    if (first.empty() || first == "smooth") {
        return mode;
    }
    if (first == "snap") {
        mode.snap = true;
        mode.degrees = kSnapDefault;
    } else if (detail::Number(first, &number)) {
        // A bare number is the step of a snap; 0 is smooth.
        if (number == 0.0f) return mode;
        mode.snap = true;
        mode.degrees = number;
    } else {
        mode.known = false;
        return mode;
    }
    for (std::string word = detail::Word(lower, &at); !word.empty(); word = detail::Word(lower, &at)) {
        if (word == "fade") {
            mode.fade = true;
        } else if (detail::Number(word, &number)) {
            mode.degrees = number;
        }
    }
    mode.degrees = std::fabs(mode.degrees);
    if (mode.degrees < kSnapLowest) mode.degrees = kSnapLowest;
    if (mode.degrees > kSnapHighest) mode.degrees = kSnapHighest;
    return mode;
}

inline bool Same(const TurnMode& a, const TurnMode& b) {
    return a.snap == b.snap && a.degrees == b.degrees && a.fade == b.fade && a.known == b.known;
}

// A flick of the right stick to the side, once per flick. The stick has to come back near the
// middle before the next one, and two are at least kCooldownMs apart. A push that is more
// forward or back than sideways is not a flick (the bow's and the game's own uses of Y).
class SnapTurn {
public:
    static constexpr float kPress = 0.7f;    // past this to the side, it snaps
    static constexpr float kRelease = 0.35f; // back within this, the next flick may come
    static constexpr uint64_t kCooldownMs = 250;

    // +1 a snap to the right, -1 to the left, 0 none.
    int Update(float x, float y, uint64_t nowMs) {
        const float side = std::fabs(x);
        if (std::hypot(x, y) < kRelease) {
            armed_ = true;
        }
        if (!armed_ || !(side > kPress) || !(side > std::fabs(y))) {
            return 0;
        }
        if (fired_ && nowMs - lastMs_ < kCooldownMs) {
            return 0;
        }
        armed_ = false;
        fired_ = true;
        lastMs_ = nowMs;
        return x > 0.0f ? 1 : -1;
    }

    // After a menu or a cutscene: a stick still held to the side must come back first.
    void Reset() { armed_ = false; }

    uint64_t lastMs() const { return fired_ ? lastMs_ : 0; }

private:
    bool armed_ = false;  // starts disarmed: a stick held at the start does not snap
    bool fired_ = false;
    uint64_t lastMs_ = 0;
};

// The view's heading change for a snap, in the game's radians (Z up, counter-clockwise from
// above is positive, CameraMath.h Heading): a snap to the right turns clockwise.
inline float SnapRadians(int direction, float degrees) {
    return -static_cast<float>(direction) * degrees * 0.0174532925f;
}

// The quick fade at a snap: dark at once, held while the game draws the turned view (its image
// reaches the headset a few frames later), then back. 0 to 1, `ms` since the snap.
inline constexpr float kFadeInMs = 40.0f;
inline constexpr float kFadeHoldMs = 120.0f;
inline constexpr float kFadeEndMs = 220.0f;

inline float SnapFade(float ms) {
    if (!(ms >= 0.0f) || ms >= kFadeEndMs) return 0.0f;
    if (ms < kFadeInMs) return ms / kFadeInMs;
    if (ms < kFadeHoldMs) return 1.0f;
    return 1.0f - (ms - kFadeHoldMs) / (kFadeEndMs - kFadeHoldMs);
}

// --- Vignette ------------------------------------------------------------------------------

enum class Strength { Off, Low, Medium, High };

inline const char* StrengthName(Strength strength) {
    switch (strength) {
        case Strength::Low: return "low";
        case Strength::Medium: return "medium";
        case Strength::High: return "high";
        default: return "off";
    }
}

// What comfort_vignette.txt says. No file is off; an empty file is medium.
inline Strength ParseVignette(bool exists, const std::string& text) {
    if (!exists) return Strength::Off;
    const std::string lower = detail::Lower(text);
    size_t at = 0;
    const std::string word = detail::Word(lower, &at);
    if (word.empty() || word == "medium" || word == "2") return Strength::Medium;
    if (word == "low" || word == "1") return Strength::Low;
    if (word == "high" || word == "3") return Strength::High;
    return Strength::Off;  // "off", "0" and anything else
}

// How much the sticks move and turn Jin, 0 to 1 each. Head motion is never in it.
struct Motion {
    float move = 0.0f;  // the left stick on foot, or the horse's speed
    float turn = 0.0f;  // the right stick's smooth turn, or a snap
};

inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// The left stick's push (0 to 1 its length) as motion, past a small dead zone.
inline float StickMotion(float length) { return Clamp01((length - 0.2f) / 0.7f); }

// The right stick's sideways push as a smooth turn's rate, past its dead zone (0.15, as the
// turn is counted in HeadTracking.cpp).
inline float TurnMotion(float x) { return Clamp01((std::fabs(x) - 0.15f) / 0.6f); }

// The horse's speed (cm/s) as motion: a canter and a gallop are full.
inline constexpr float kRideFull = 1200.0f;
inline float RideMotion(float speed) { return Clamp01((speed - 50.0f) / (kRideFull - 50.0f)); }

// A snap counts as a full turn for this long.
inline constexpr float kSnapTurnMs = 200.0f;

// The vignette's amount (0 to 1), smoothed: it closes quickly when the motion starts, and
// opens slowly after, so that it does not flicker with the stick.
class VignetteAmount {
public:
    static constexpr float kCloseSeconds = 0.08f;
    static constexpr float kOpenSeconds = 0.35f;

    float Update(const Motion& motion, float dt) {
        const float target = Clamp01(std::fmax(motion.move, motion.turn));
        if (!(dt > 0.0f)) return amount_;
        if (dt > 0.25f) dt = 0.25f;
        const float tau = target > amount_ ? kCloseSeconds : kOpenSeconds;
        amount_ += (target - amount_) * (1.0f - std::exp(-dt / tau));
        if (amount_ < 0.002f && target == 0.0f) amount_ = 0.0f;
        return amount_;
    }
    void Reset() { amount_ = 0.0f; }
    float amount() const { return amount_; }

private:
    float amount_ = 0.0f;
};

// The clear middle of the view and where the edge is fully dark, as half-angles from straight
// ahead (degrees), at a full amount for each strength. A headset shows about 45 to 55 degrees
// to each side, so with no amount the ring is outside the view.
struct Aperture {
    float inner = 0.0f;  // clear inside this
    float outer = 0.0f;  // dark (by `dark`) from this out
};

inline constexpr float kOpenInner = 80.0f;
inline constexpr float kOpenOuter = 88.0f;

inline Aperture FullAperture(Strength strength) {
    switch (strength) {
        case Strength::Low: return {48.0f, 70.0f};
        case Strength::Medium: return {36.0f, 58.0f};
        case Strength::High: return {26.0f, 46.0f};
        default: return {kOpenInner, kOpenOuter};
    }
}

// The aperture for this amount: from open (nothing seen) at 0 to the strength's own at 1.
inline Aperture ApertureFor(Strength strength, float amount) {
    const Aperture full = FullAperture(strength);
    const float a = strength == Strength::Off ? 0.0f : Clamp01(amount);
    return {kOpenInner + (full.inner - kOpenInner) * a, kOpenOuter + (full.outer - kOpenOuter) * a};
}

// What the shader is given (render/Vignette.h): the tangents of the ring's edges, and the
// darkness. Nothing to draw when `draw` is false.
struct Shape {
    bool draw = false;
    float innerTan = 0.0f;
    float outerTan = 0.0f;
    float fade = 0.0f;  // the whole view darkened (a snap's fade), 0 to 1
    // The combat sting (CombatFx.h): a ring of its own, toward `tint` by `sting` at its edge.
    float stingInnerTan = 0.0f;
    float stingOuterTan = 0.0f;
    float sting = 0.0f;
    float tint[3] = {0.0f, 0.0f, 0.0f};
    // The peripheral cues (xr/PeripheralCues.h Apply): up to four lobes on a ring of their own,
    // each its direction on the rim (x right, y up), the cosine of its half width, its alpha,
    // its colour and the blood's seed (0 none); each lobe's ring moved inward by `cueInset`
    // (tangent); and the low-health band's amount and edges. All 0: nothing drawn.
    float cueInnerTan = 0.0f;
    float cueOuterTan = 0.0f;
    float cue[4][8] = {};
    float cueInset[4] = {};
    float low = 0.0f;
    float lowInnerTan = 0.0f;
    float lowOuterTan = 0.0f;
};

inline Shape ShapeFor(Strength strength, float amount, float fade) {
    Shape shape;
    const Aperture aperture = ApertureFor(strength, amount);
    shape.innerTan = std::tan(aperture.inner * 0.0174532925f);
    shape.outerTan = std::tan(aperture.outer * 0.0174532925f);
    shape.fade = Clamp01(fade);
    shape.draw = (strength != Strength::Off && amount > 0.01f) || shape.fade > 0.0f;
    return shape;
}

// The combat sting over a shape: its ring (half-angles in degrees, clear inside `innerDeg`),
// `amount` (0 to 1) toward `tint` at its edge. Nothing more is drawn at 0.
inline Shape WithSting(Shape shape, float innerDeg, float outerDeg, float amount,
                       const float tint[3]) {
    shape.sting = Clamp01(amount);
    if (shape.sting <= 0.002f) {
        shape.sting = 0.0f;
        return shape;
    }
    shape.stingInnerTan = std::tan(innerDeg * 0.0174532925f);
    shape.stingOuterTan = std::tan(outerDeg * 0.0174532925f);
    for (int i = 0; i < 3; ++i) shape.tint[i] = Clamp01(tint[i]);
    shape.draw = true;
    return shape;
}

// The sting's share at a point (0 to 1): a smooth step from its inner edge to its outer, by
// its amount.
inline float StingAt(const Shape& shape, float x, float y) {
    const float r = std::sqrt(x * x + y * y);
    const float span = std::fmax(shape.stingOuterTan - shape.stingInnerTan, 1e-4f);
    const float t = Clamp01((r - shape.stingInnerTan) / span);
    return Clamp01(t * t * (3.0f - 2.0f * t) * shape.sting);
}

// The darkness at a point of the view whose tangents from straight ahead are (x, y), as the
// shader computes it (shaders/vignette.hlsl), for the self-test: a smooth step from the inner
// edge to the outer, or the fade if that is darker; then the sting over it.
inline float DarknessAt(const Shape& shape, float x, float y) {
    const float r = std::sqrt(x * x + y * y);
    const float span = std::fmax(shape.outerTan - shape.innerTan, 1e-4f);
    const float t = Clamp01((r - shape.innerTan) / span);
    const float ring = t * t * (3.0f - 2.0f * t);
    const float dark = Clamp01(std::fmax(ring, shape.fade));
    return 1.0f - (1.0f - dark) * (1.0f - StingAt(shape, x, y));
}

}  // namespace tsv::comfort
