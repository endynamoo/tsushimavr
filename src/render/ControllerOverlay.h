#pragma once

// The controller overlay (controller_overlay.txt, docs/CONTROLLER-OVERLAY.md): for recordings,
// a Touch controller in each lower corner of the game's window, with what the player presses
// on it filled in (the thumb rest too, which viewers cannot see otherwise). Only in the
// window's image, never in the headset: render/FrameCapture.cpp draws it after the image was
// copied for the eyes, with shaders/controller_overlay.hlsl.
//
// Header only, the pure parts, so that controller_overlay_selftest checks them:
// - Inputs and Pack/Unpack: what the XR thread read (xr/HeadTracking.cpp), in one 64-bit
//   word, so that the game's present thread takes it from an atomic whole.
// - Place: where the two controllers go in an image of any size, out of the eye tag's corner.
// - Build: the shapes of one controller for its inputs, in pixels, and Shade, a pixel of one
//   shape on the CPU, as the shader computes it.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tsv::controlleroverlay {

// The eye tag's square in the window's top left corner (eye_tag.txt, FrameCapture.cpp), in
// pixels. The overlay never covers it, so a recording is still cut per eye by it.
inline constexpr int kEyeTagPx = 16;

// One controller's parts. On the left: primary is X, secondary Y, and menu the menu button.
// On the right: primary is A, secondary B (its menu is the system button, which no app reads).
struct Hand {
    bool primary = false;
    bool secondary = false;
    bool menu = false;
    bool stickClick = false;
    bool stickTouch = false;
    bool restTouch = false;  // the thumb rest
    float trigger = 0.0f;    // 0 to 1
    float grip = 0.0f;       // 0 to 1
    float stickX = 0.0f;     // -1 to 1, right
    float stickY = 0.0f;     // -1 to 1, forward
};

struct Inputs {
    bool valid = false;  // read from the controllers at all
    Hand hands[2];       // 0 left, 1 right
};

// --- One word ---------------------------------------------------------------------------
// bits 0-5 the left hand's buttons (primary, secondary, menu, stick click, stick touch, rest
// touch), 6-11 the right's, 12 valid; 16-21 and 22-27 the triggers (0 to 63), 28-33 and 34-39
// the grips, then the sticks' x and y, left then right, 6 bits each with a sign (-31 to 31).
// 0 is "nothing read".

inline constexpr int kAnalogSteps = 63;
inline constexpr int kStickSteps = 31;

inline uint64_t QuantizeAmount(float v) {
    if (!(v > 0.0f)) return 0;  // NaN too
    return static_cast<uint64_t>(std::lround(std::min(v, 1.0f) * kAnalogSteps));
}

inline uint64_t QuantizeStick(float v) {
    if (!(v == v)) v = 0.0f;
    const long q = std::lround(std::clamp(v, -1.0f, 1.0f) * kStickSteps);
    return static_cast<uint64_t>(q) & 63u;
}

inline float StickFrom(uint64_t bits) {
    const int q = static_cast<int>(bits & 63u);
    return static_cast<float>(q >= 32 ? q - 64 : q) / kStickSteps;
}

inline uint64_t Pack(const Inputs& in) {
    if (!in.valid) return 0;
    uint64_t word = 1ull << 12;
    for (int h = 0; h < 2; ++h) {
        const Hand& hand = in.hands[h];
        const bool flags[6] = {hand.primary,    hand.secondary,  hand.menu,
                               hand.stickClick, hand.stickTouch, hand.restTouch};
        for (int i = 0; i < 6; ++i) {
            if (flags[i]) word |= 1ull << (h * 6 + i);
        }
        word |= QuantizeAmount(hand.trigger) << (16 + h * 6);
        word |= QuantizeAmount(hand.grip) << (28 + h * 6);
        word |= QuantizeStick(hand.stickX) << (40 + h * 12);
        word |= QuantizeStick(hand.stickY) << (46 + h * 12);
    }
    return word;
}

inline Inputs Unpack(uint64_t word) {
    Inputs in;
    in.valid = (word >> 12) & 1u;
    if (!in.valid) return in;
    for (int h = 0; h < 2; ++h) {
        Hand& hand = in.hands[h];
        const auto bit = [&](int i) { return ((word >> (h * 6 + i)) & 1u) != 0; };
        hand.primary = bit(0);
        hand.secondary = bit(1);
        hand.menu = bit(2);
        hand.stickClick = bit(3);
        hand.stickTouch = bit(4);
        hand.restTouch = bit(5);
        hand.trigger = static_cast<float>((word >> (16 + h * 6)) & 63u) / kAnalogSteps;
        hand.grip = static_cast<float>((word >> (28 + h * 6)) & 63u) / kAnalogSteps;
        hand.stickX = StickFrom(word >> (40 + h * 12));
        hand.stickY = StickFrom(word >> (46 + h * 12));
    }
    return in;
}

// --- Where ------------------------------------------------------------------------------
// One controller is drawn in a box of kUnitsW x kUnitsH units, kHeightAt1080 pixels tall in a
// 1080 line image and in proportion in others, kMarginAt1080 from the window's edges.

inline constexpr float kUnitsW = 110.0f;
inline constexpr float kUnitsH = 140.0f;
inline constexpr float kHeightAt1080 = 180.0f;
inline constexpr float kMarginAt1080 = 24.0f;
inline constexpr float kSmallest = 0.25f;  // pixels a unit: smaller is not drawn

struct Box {
    float x = 0.0f;  // top left, pixels
    float y = 0.0f;
    float scale = 0.0f;  // pixels a unit
    float width() const { return kUnitsW * scale; }
    float height() const { return kUnitsH * scale; }
};

struct Placement {
    bool draw = false;
    Box boxes[2];  // left in the lower left corner, right in the lower right
};

// The same for every image of one size, so both eyes' images (AER) have it in one place.
inline Placement Place(uint32_t width, uint32_t height) {
    Placement out;
    if (width == 0 || height == 0) return out;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float margin = kMarginAt1080 * h / 1080.0f;
    float scale = kHeightAt1080 / kUnitsH * h / 1080.0f;
    // Two boxes and three margins across; a box, the eye tag's corner and three margins down.
    scale = std::min(scale, (w - 3.0f * margin) / (2.0f * kUnitsW));
    scale = std::min(scale, (h - kEyeTagPx - 3.0f * margin) / kUnitsH);
    if (!(scale >= kSmallest)) return out;
    out.draw = true;
    out.boxes[0].scale = out.boxes[1].scale = scale;
    out.boxes[0].x = std::round(margin);  // whole pixels: the same edges on every image
    out.boxes[1].x = std::round(w - margin - kUnitsW * scale);
    out.boxes[0].y = out.boxes[1].y = std::round(h - margin - kUnitsH * scale);
    return out;
}

// --- What ---------------------------------------------------------------------------------

// A rounded box, rotated, in pixels; the shader's constants. A circle has half = radius.
struct Shape {
    float cx = 0.0f, cy = 0.0f;  // centre
    float hx = 0.0f, hy = 0.0f;  // half size, the radius included
    float radius = 0.0f;
    float angle = 0.0f;          // radians; positive turns its bottom to the left
    float stroke = 0.0f;         // outline width
    float level = 1.0f;          // the fill from the bottom, 0 to 1
    float fill[4] = {};          // colour and alpha
    float line[4] = {};
};

inline constexpr float kWhite[3] = {1.0f, 1.0f, 1.0f};
inline constexpr float kBackingAlpha = 0.45f;  // the dark panel behind each controller
inline constexpr float kBodyAlpha = 1.0f;      // the controller's dark body, over the handle's top
inline constexpr float kLineAlpha = 0.95f;
inline constexpr float kStaleLineAlpha = 0.45f;  // no input read: outlines only, dimmer
inline constexpr float kPressedAlpha = 0.95f;
inline constexpr float kTouchedAlpha = 0.35f;
inline constexpr float kAnalogDeadZone = 0.02f;
inline constexpr float kStickDotShown = 0.1f;  // the deflection's dot, from this far

// A button's fill: pressed is full, only touched is light, else none.
inline float PartFill(bool pressed, bool touched) {
    return pressed ? kPressedAlpha : touched ? kTouchedAlpha : 0.0f;
}

// A trigger's or grip's fill level: none in the dead zone, else as pressed, at most 1.
inline float AnalogLevel(float value) {
    if (!(value > kAnalogDeadZone)) return 0.0f;
    return std::min(value, 1.0f);
}

inline constexpr int kMaxShapes = 16;  // a controller's

// The shapes of one controller (side 0 left, 1 right), back to front, into `out` (at least
// kMaxShapes). The right is the left mirrored. `fresh` false: outlines only.
inline int Build(const Hand& hand, int side, const Box& box, bool fresh, Shape* out) {
    int n = 0;
    const float s = box.scale;
    const bool mirror = side == 1;
    const float lineAlpha = fresh ? kLineAlpha : kStaleLineAlpha;
    const auto live = [fresh](float alpha) { return fresh ? alpha : 0.0f; };  // the parts' fills
    const auto add = [&](float x, float y, float hx, float hy, float r, float angle, float stroke,
                         float fillAlpha, float level, const float* fillColor) -> Shape& {
        Shape& shape = out[n++];
        shape.cx = box.x + (mirror ? kUnitsW - x : x) * s;
        shape.cy = box.y + y * s;
        shape.hx = hx * s;
        shape.hy = hy * s;
        shape.radius = std::min(r, std::min(hx, hy)) * s;
        shape.angle = mirror ? -angle : angle;
        shape.stroke = stroke * s;
        shape.level = level;
        for (int i = 0; i < 3; ++i) {
            shape.fill[i] = fillColor[i];
            shape.line[i] = kWhite[i];
        }
        shape.fill[3] = fillAlpha;
        shape.line[3] = stroke > 0.0f ? lineAlpha : 0.0f;
        return shape;
    };
    static constexpr float kBlack[3] = {0.0f, 0.0f, 0.0f};
    static constexpr float kBody[3] = {0.06f, 0.06f, 0.07f};
    static constexpr float kAmber[3] = {1.0f, 0.72f, 0.2f};
    constexpr float kOutline = 1.7f;  // units
    constexpr float kPart = 1.3f;
    constexpr float kHandleAngle = -0.22f;  // its bottom toward the other hand

    // The panel, the handle and its grip, the trigger, then the face over the handle's top.
    add(kUnitsW * 0.5f, kUnitsH * 0.5f, kUnitsW * 0.5f, kUnitsH * 0.5f, 14.0f, 0.0f, 0.0f,
        kBackingAlpha, 1.0f, kBlack);
    add(60.0f, 99.0f, 14.0f, 30.0f, 13.0f, kHandleAngle, kOutline, kBodyAlpha, 1.0f, kBody);
    add(81.0f, 104.0f, 5.0f, 19.0f, 5.0f, kHandleAngle, kPart, live(kPressedAlpha),
        AnalogLevel(hand.grip), kWhite);
    add(98.0f, 44.0f, 6.0f, 13.0f, 6.0f, 0.0f, kPart, live(kPressedAlpha), AnalogLevel(hand.trigger),
        kWhite);
    add(52.0f, 50.0f, 38.0f, 36.0f, 34.0f, 0.0f, kOutline, kBodyAlpha, 1.0f, kBody);

    // The stick toward the other hand: its well, its cap moved as it is pushed (light when
    // touched, full when clicked), and a dot at where it points.
    constexpr float stickX = 68.0f, stickY = 40.0f;
    const float dx = (mirror ? -hand.stickX : hand.stickX);
    const float dy = -hand.stickY;
    add(stickX, stickY, 14.0f, 14.0f, 14.0f, 0.0f, kPart, 0.0f, 1.0f, kWhite);
    add(stickX + dx * 5.0f, stickY + dy * 5.0f, 9.0f, 9.0f, 9.0f, 0.0f, kPart,
        live(PartFill(hand.stickClick, hand.stickTouch)), 1.0f, kWhite);
    const bool pushed = hand.stickX * hand.stickX + hand.stickY * hand.stickY >=
                        kStickDotShown * kStickDotShown;
    add(stickX + dx * 12.0f, stickY + dy * 12.0f, 2.6f, 2.6f, 2.6f, 0.0f, 0.0f,
        fresh && pushed ? 1.0f : 0.0f, 1.0f, kAmber);

    // The two buttons on the outer side (Y over X, B over A), the thumb rest beyond them, and
    // the menu button below the stick (the left only).
    const auto button = [&](float x, float y, float r, bool pressed) {
        add(x, y, r, r, r, 0.0f, kPart, live(PartFill(pressed, false)), 1.0f, kWhite);
    };
    button(42.0f, 27.0f, 7.5f, hand.secondary);
    button(35.0f, 46.0f, 7.5f, hand.primary);
    // The owner (bout 151): the thumb rest and the menu button swapped, the rest turned 90 degrees.
    add(56.0f, 68.0f, 9.0f, 5.0f, 5.0f, 0.5f + 1.5707963f, kPart,
        live(PartFill(false, hand.restTouch)), 1.0f, kWhite);
    if (!mirror) {
        button(31.0f, 66.0f, 4.5f, hand.menu);
    }
    return n;
}

// One pixel (its centre at px, py) of one shape, premultiplied, as the shader computes it.
inline void Shade(const Shape& shape, float px, float py, float out[4]) {
    const float c = std::cos(shape.angle), sn = std::sin(shape.angle);
    const float x = px - shape.cx, y = py - shape.cy;
    const float lx = c * x + sn * y, ly = -sn * x + c * y;
    const float qx = std::fabs(lx) - (shape.hx - shape.radius);
    const float qy = std::fabs(ly) - (shape.hy - shape.radius);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    const float d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - shape.radius;
    const auto sat = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    const float inside = sat(0.5f - d);
    const float edge = sat(shape.stroke * 0.5f + 0.5f - std::fabs(d));
    const float rise = sat(ly - (shape.hy - 2.0f * shape.hy * shape.level) + 0.5f) *
                       sat(shape.level * 1000.0f);
    const float fa = inside * rise * shape.fill[3];
    const float sa = edge * shape.line[3];
    for (int i = 0; i < 3; ++i) out[i] = shape.line[i] * sa + shape.fill[i] * fa * (1.0f - sa);
    out[3] = sa + fa * (1.0f - sa);
}

// `under` (straight colour, 0 to 1) with the shapes blended over it, as the pipeline blends.
inline void Composite(const Shape* shapes, int count, float px, float py, float rgb[3]) {
    for (int i = 0; i < count; ++i) {
        float p[4];
        Shade(shapes[i], px, py, p);
        for (int k = 0; k < 3; ++k) rgb[k] = p[k] + rgb[k] * (1.0f - p[3]);
    }
}

}  // namespace tsv::controlleroverlay
