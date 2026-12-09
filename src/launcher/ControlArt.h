#pragma once

// The picture of a control: the recordings' controller overlay (render/ControllerOverlay.h, the
// same shapes and the same CPU copy of its shader) with the parts the control uses lit, for the
// launcher's Controls page (Launcher.cpp, drawn into a bitmap) and the headset's guide
// (tools/vr_menu_image.py bakes it from `controls_guide_selftest --art`), so the three match.
// The owner (2026-12-04): "The controller overlays are very good. They should be the same ones
// used in our Controls section and the VR menu's guide, to show left hand and right hand."
//
// Always both controllers, the left on the left (its letter L under it, R under the right);
// the hand a control does not use is drawn dim, outlines only. A part pressed or held is filled
// white with an amber ring round it; a part let go of (Motion::Drop) is an amber outline, not
// filled, with an amber arrow pointing up beside it. A control done with the body alone (no
// button) is a figure instead, its moving part in amber, with no controller at all.
//
// Under or beside the picture, small tags tell look-alike cards apart: where on the body
// (SpotTag: "scabbard", "hip", "back", "chest") and what to do (ActionTag: "swing", "let go").
//
// Pure, no Windows code: tests/controls_guide_selftest.cpp checks each row's lit parts, the
// let-go mark, both hands and the layout.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "launcher/ControlsTable.h"
#include "render/ControllerOverlay.h"

namespace tsv::controlart {

namespace co = controlleroverlay;

// The parts a hand uses, as bits.
enum PartBit : uint16_t {
    kGrip = 1 << 0,
    kTrigger = 1 << 1,
    kStick = 1 << 2,       // pushed (the overlay's dot shows where)
    kStickClick = 1 << 3,  // pressed in
    kRest = 1 << 4,        // the thumb rest, touched
    kPrimary = 1 << 5,     // A on the right, X on the left
    kSecondary = 1 << 6,   // B on the right, Y on the left
    kMenu = 1 << 7,        // the left's menu button
};

struct HandArt {
    bool used = false;
    uint16_t parts = 0;
    float stickX = 0.0f, stickY = 0.0f;  // where a pushed stick points
};

struct Art {
    bool body = false;   // the body alone: a figure, no controllers
    bool letGo = false;  // the action is letting go: outlines and an arrow, not a fill
    HandArt hands[2];    // 0 left, 1 right
    controls::Motion motion = controls::Motion::None;
    const wchar_t* spotTag = nullptr;    // where on the body, or nullptr
    const wchar_t* actionTag = nullptr;  // what to do, 1 to 3 words
};

// Where on the body, in a word: what tells "grip at the hip" from "grip at the back".
inline const wchar_t* SpotTag(controls::Spot s) {
    using controls::Spot;
    switch (s) {
        case Spot::Mouth: return L"mouth";
        case Spot::Hilt: return L"hilt";
        case Spot::LeftHip: return L"scabbard";
        case Spot::RightHip: return L"hip";
        case Spot::LeftShoulder: return L"back";
        case Spot::RightShoulder: return L"shoulder";
        case Spot::LeftForearm: return L"forearm";
        case Spot::RightForearm: return L"arm";
        case Spot::RightChest: return L"chest";
        case Spot::Blade: return L"blade";
        case Spot::Reins: return L"reins";
        case Spot::Waist: return L"waist";
        default: return nullptr;
    }
}

// What to do, in a word or three: the motion's, else the part's.
inline const wchar_t* ActionTag(const controls::Control& c) {
    using controls::Motion;
    using controls::Part;
    switch (c.motion) {
        case Motion::Pull: return L"pull";
        case Motion::Push: return L"push";
        case Motion::Back: return L"pull back";
        case Motion::Side: return L"to a side";
        case Motion::Swing: return L"swing";
        case Motion::Thrust: return L"thrust";
        case Motion::Throw: return L"throw";
        case Motion::Still: return L"hold still";
        case Motion::Slide: return L"slide";
        case Motion::TPose: return L"T pose";
        case Motion::Walk: return L"step";
        case Motion::Crouch: return L"crouch";
        case Motion::Look: return L"turn head";
        case Motion::Drop: return L"let go";
        default: break;
    }
    switch (c.part) {
        case Part::Grip: return L"grip";
        case Part::Trigger: return L"trigger";
        case Part::Stick: return L"tilt stick";
        case Part::StickClick: return L"press stick in";
        case Part::ThumbRest: return L"thumb on rest";
        case Part::A: return L"press A";
        case Part::B: return L"press B";
        case Part::X: return L"press X";
        case Part::Y: return L"press Y";
        case Part::XY: return L"press X, Y";
        case Part::Menu: return L"press menu";
        case Part::DPad: return L"both sticks";
        case Part::GripTrigger: return L"grips, triggers";
        default: return nullptr;
    }
}

inline Art ArtOf(const controls::Control& c) {
    using controls::Hand;
    using controls::Motion;
    using controls::Part;
    Art a;
    a.motion = c.motion;
    a.spotTag = SpotTag(c.spot);
    a.actionTag = ActionTag(c);
    if (c.hand == Hand::None || c.part == Part::None) {
        a.body = true;
        return a;
    }
    a.letGo = c.motion == Motion::Drop;
    const bool sides[2] = {c.hand == Hand::Left || c.hand == Hand::Both || c.hand == Hand::Either,
                           c.hand == Hand::Right || c.hand == Hand::Both || c.hand == Hand::Either};
    // A pushed stick points as the motion goes: back, to a side, else forward.
    const float sx = c.motion == Motion::Side ? 1.0f : 0.0f;
    const float sy = c.motion == Motion::Back ? -1.0f : c.motion == Motion::Side ? 0.0f : 1.0f;
    for (int h = 0; h < 2; ++h) {
        if (!sides[h]) continue;
        HandArt& hand = a.hands[h];
        hand.used = true;
        switch (c.part) {
            case Part::Grip: hand.parts = kGrip; break;
            case Part::Trigger: hand.parts = kTrigger; break;
            case Part::GripTrigger: hand.parts = kGrip | kTrigger; break;
            case Part::Stick: hand.parts = kStick; break;
            case Part::StickClick: hand.parts = kStickClick; break;
            case Part::ThumbRest: hand.parts = kRest; break;
            case Part::A:
            case Part::X: hand.parts = kPrimary; break;
            case Part::B:
            case Part::Y: hand.parts = kSecondary; break;
            case Part::XY: hand.parts = kPrimary | kSecondary; break;
            case Part::Menu: hand.parts = h == 0 ? kMenu : 0; break;
            // The game's D-pad: the right stick held in, the left stick pushed.
            case Part::DPad: hand.parts = h == 0 ? kStick : kStickClick; break;
            default: break;
        }
        if (hand.parts & kStick) {
            hand.stickX = sx;
            hand.stickY = sy;
        }
        hand.used = hand.parts != 0;
    }
    return a;
}

// --- Where ----------------------------------------------------------------------------------

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

inline bool Inside(const Rect& in, const Rect& out) {
    return in.x >= out.x - 0.5f && in.y >= out.y - 0.5f && in.right() <= out.right() + 0.5f &&
           in.bottom() <= out.bottom() + 0.5f;
}

inline bool Overlap(const Rect& a, const Rect& b) {
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

inline Rect BoxRect(const co::Box& b) { return {b.x, b.y, b.width(), b.height()}; }

inline constexpr float kHandGap = 0.18f;  // between the two controllers, of one's width

struct ArtPlace {
    bool draw = false;
    bool beside = false;  // the tags right of the picture (a wide strip), else under it
    co::Box boxes[2];     // the controllers, left then right
    Rect figure;          // the body's figure (Art::body)
    Rect letters[2];      // L and R, under their controller
    Rect tags;            // where the tags go, one per line beside, side by side under
};

// The picture in `area` (pixels): the two controllers (or the figure) as large as fit with
// their letters (`letterH` tall) and the tags (`tagH` a line, `tagW` at least wide when beside).
// A strip much wider than tall has the tags beside the picture, else under it.
inline ArtPlace PlaceArt(bool body, Rect area, float letterH, float tagH, float tagW) {
    ArtPlace p;
    if (!(area.w > 0 && area.h > 0)) return p;
    const float pad = std::max(2.0f, area.h * 0.04f);
    p.beside = area.w >= 2.6f * area.h;
    const float pairUnits = co::kUnitsW * (2.0f + kHandGap);
    if (p.beside) {
        const float h = area.h - letterH - 2.0f * pad;
        const float wide = area.w - tagW - 3.0f * pad;
        float scale = std::min(h / co::kUnitsH, wide / pairUnits);
        if (body) scale = std::min(h, wide) / co::kUnitsH;
        if (!(scale > 0.0f)) return p;
        const float picW = body ? co::kUnitsH * scale : pairUnits * scale;
        const float x0 = area.x + pad;
        const float y0 = area.y + pad;
        if (body) {
            p.figure = {x0, y0 + (h + letterH - picW) * 0.5f, picW, picW};
        }
        for (int s = 0; s < 2; ++s) {
            p.boxes[s].scale = scale;
            p.boxes[s].x = x0 + s * co::kUnitsW * (1.0f + kHandGap) * scale;
            p.boxes[s].y = y0;
            p.letters[s] = {p.boxes[s].x, y0 + co::kUnitsH * scale, co::kUnitsW * scale, letterH};
        }
        p.tags = {x0 + picW + pad, area.y + pad, area.right() - (x0 + picW + pad) - pad, area.h - 2.0f * pad};
    } else {
        const float h = area.h - letterH - tagH - 3.0f * pad;
        const float wide = area.w - 2.0f * pad;
        float scale = std::min(h / co::kUnitsH, wide / pairUnits);
        if (body) scale = std::min(h, wide) / co::kUnitsH;
        if (!(scale > 0.0f)) return p;
        const float picW = body ? co::kUnitsH * scale : pairUnits * scale;
        const float x0 = area.x + (area.w - picW) * 0.5f;
        const float y0 = area.y + pad;
        if (body) p.figure = {x0, y0, picW, co::kUnitsH * scale + letterH};
        for (int s = 0; s < 2; ++s) {
            p.boxes[s].scale = scale;
            p.boxes[s].x = x0 + s * co::kUnitsW * (1.0f + kHandGap) * scale;
            p.boxes[s].y = y0;
            p.letters[s] = {p.boxes[s].x, y0 + co::kUnitsH * scale, co::kUnitsW * scale, letterH};
        }
        const float top = y0 + co::kUnitsH * scale + letterH + pad;
        p.tags = {area.x + pad, top, area.w - 2.0f * pad, tagH};
    }
    p.draw = true;
    return p;
}

// --- What -----------------------------------------------------------------------------------

inline constexpr float kAmber[3] = {1.0f, 0.72f, 0.2f};  // the overlay's stick dot
inline constexpr float kHaloGap = 3.2f;                     // units, round a lit part
inline constexpr float kHaloStroke = 1.6f;
inline constexpr float kLetGoStroke = 2.4f;
inline constexpr float kMenuGrow = 1.6f;  // the menu button, lit: this much bigger, and ringed
inline constexpr int kMaxShapes = 2 * co::kMaxShapes + 24;

// Build's shapes of one controller, in order (ControllerOverlay.h Build): the selftest checks
// that it still makes them so.
enum BuiltShape : int {
    kPanel, kHandle, kGripShape, kTriggerShape, kFace, kWell, kCap, kDot, kSecondaryShape, kPrimaryShape,
    kRestShape, kMenuShape, kBuiltLeft  // the left has 12, the right 11 (no menu)
};

// The overlay's inputs for one hand of the picture.
inline co::Hand InputsOf(const HandArt& h, bool letGo) {
    co::Hand in;
    if (!h.used || letGo) return in;  // let go: nothing held, the outline says which
    in.grip = (h.parts & kGrip) ? 1.0f : 0.0f;
    in.trigger = (h.parts & kTrigger) ? 1.0f : 0.0f;
    in.primary = (h.parts & kPrimary) != 0;
    in.secondary = (h.parts & kSecondary) != 0;
    in.menu = (h.parts & kMenu) != 0;
    in.stickClick = (h.parts & kStickClick) != 0;
    in.stickTouch = (h.parts & (kStick | kStickClick)) != 0;
    in.restTouch = (h.parts & kRest) != 0;
    in.stickX = h.stickX;
    in.stickY = h.stickY;
    return in;
}

// The index of a part's shape among Build's, or -1.
inline int ShapeOf(uint16_t bit) {
    switch (bit) {
        case kGrip: return kGripShape;
        case kTrigger: return kTriggerShape;
        case kStick: return kWell;
        case kStickClick: return kCap;
        case kRest: return kRestShape;
        case kPrimary: return kPrimaryShape;
        case kSecondary: return kSecondaryShape;
        case kMenu: return kMenuShape;
        default: return -1;
    }
}

// A thin bar from (x1, y1) to (x2, y2), in pixels.
inline co::Shape Bar(float x1, float y1, float x2, float y2, float width, const float* color, float alpha) {
    co::Shape s;
    const float dx = x2 - x1, dy = y2 - y1;
    const float length = std::sqrt(dx * dx + dy * dy);
    s.cx = (x1 + x2) * 0.5f;
    s.cy = (y1 + y2) * 0.5f;
    s.hx = width * 0.5f;
    s.hy = length * 0.5f + width * 0.5f;
    s.radius = width * 0.5f;
    s.angle = std::atan2(-dx, dy);  // its long side along the bar (Shade's turn)
    for (int i = 0; i < 3; ++i) s.fill[i] = color[i];
    s.fill[3] = alpha;
    return s;
}

// The figure of a body motion in `r`, white lines, the moving part amber.
inline int BuildFigure(controls::Motion motion, const Rect& r, co::Shape* out) {
    using controls::Motion;
    int n = 0;
    const float s = std::min(r.w, r.h);
    const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
    const float w = std::max(1.5f, s * 0.045f);
    const auto P = [&](float x, float y, float* px, float* py) {
        *px = cx + x * s;
        *py = cy + y * s;
    };
    const auto line = [&](float x1, float y1, float x2, float y2, bool lit) {
        float a, b, c, d;
        P(x1, y1, &a, &b);
        P(x2, y2, &c, &d);
        out[n++] = Bar(a, b, c, d, w, lit ? kAmber : co::kWhite, co::kLineAlpha);
    };
    const bool crouch = motion == Motion::Crouch, walk = motion == Motion::Walk;
    const float top = crouch ? -0.22f : -0.40f, hip = crouch ? 0.14f : 0.08f;
    // The head: a ring (amber when the head is what moves).
    {
        co::Shape head;
        P(0.0f, top + 0.06f, &head.cx, &head.cy);
        head.hx = head.hy = head.radius = s * 0.08f;
        head.stroke = w;
        const float* c = motion == Motion::Look ? kAmber : co::kWhite;
        for (int i = 0; i < 3; ++i) head.line[i] = c[i];
        head.line[3] = co::kLineAlpha;
        out[n++] = head;
    }
    line(0.0f, top + 0.16f, 0.0f, hip, false);
    if (motion == Motion::TPose) {
        line(-0.42f, top + 0.22f, 0.42f, top + 0.22f, true);
    } else {
        line(0.0f, top + 0.22f, -0.15f, hip, false);
        line(0.0f, top + 0.22f, 0.15f, hip, false);
    }
    if (crouch) {
        line(0.0f, hip, -0.16f, 0.30f, true);
        line(-0.16f, 0.30f, -0.12f, 0.44f, true);
        line(0.0f, hip, 0.16f, 0.30f, true);
        line(0.16f, 0.30f, 0.12f, 0.44f, true);
    } else {
        line(0.0f, hip, walk ? -0.20f : -0.08f, 0.44f, walk);
        line(0.0f, hip, walk ? 0.18f : 0.08f, 0.44f, walk);
    }
    if (motion == Motion::Look) {  // arrows to both sides of the head
        for (const float side : {-1.0f, 1.0f}) {
            const float y = top + 0.06f;
            line(side * 0.15f, y, side * 0.30f, y, true);
            line(side * 0.30f, y, side * 0.24f, y - 0.05f, true);
            line(side * 0.30f, y, side * 0.24f, y + 0.05f, true);
        }
    }
    return n;
}

// The shapes of a control's picture placed by `p`, back to front, into `out` (at least
// kMaxShapes). Composite them over the card's colour (ControllerOverlay.h).
inline int BuildArt(const Art& a, const ArtPlace& p, co::Shape* out) {
    if (!p.draw) return 0;
    if (a.body) return BuildFigure(a.motion, p.figure, out);
    int n = 0;
    for (int side = 0; side < 2; ++side) {
        const HandArt& hand = a.hands[side];
        const co::Box& box = p.boxes[side];
        co::Shape* first = out + n;
        const int built = co::Build(InputsOf(hand, a.letGo), side, box, hand.used, first);
        n += built;
        if (!hand.used) continue;
        const float s = box.scale;
        for (uint16_t bit = 1; bit <= kMenu; bit = static_cast<uint16_t>(bit << 1)) {
            if (!(hand.parts & bit)) continue;
            const int index = ShapeOf(bit);
            if (index < 0 || index >= built) continue;
            co::Shape& part = first[index];
            if (bit == kMenu) {  // small: lit, it is drawn bigger
                part.hx *= kMenuGrow;
                part.hy *= kMenuGrow;
                part.radius *= kMenuGrow;
            }
            if (a.letGo) {
                // An amber outline, no fill, and an arrow up beside it: let go.
                part.fill[3] = 0.0f;
                part.stroke = kLetGoStroke * s;
                for (int i = 0; i < 3; ++i) part.line[i] = kAmber[i];
                part.line[3] = 1.0f;
                // Beside the part, on the side of the controller with room (mirrored on the right).
                const float x = side == 0 ? std::min(part.cx + 19.0f * s, box.x + box.width() - 4.0f * s)
                                          : std::max(part.cx - 19.0f * s, box.x + 4.0f * s);
                const float tip = part.cy - 14.0f * s, foot = part.cy + 12.0f * s;
                out[n++] = Bar(x, foot, x, tip, 2.6f * s, kAmber, 1.0f);
                out[n++] = Bar(x, tip, x - 6.0f * s, tip + 7.0f * s, 2.6f * s, kAmber, 1.0f);
                out[n++] = Bar(x, tip, x + 6.0f * s, tip + 7.0f * s, 2.6f * s, kAmber, 1.0f);
            } else {
                // Pressed: the overlay's fill, and an amber ring round it.
                co::Shape halo = part;
                const float gap = (bit == kMenu ? 2.0f * kHaloGap : kHaloGap) * s;
                halo.hx += gap;
                halo.hy += gap;
                halo.radius += gap;
                halo.level = 1.0f;
                halo.stroke = kHaloStroke * s;
                halo.fill[3] = 0.0f;
                for (int i = 0; i < 3; ++i) halo.line[i] = kAmber[i];
                halo.line[3] = 1.0f;
                out[n++] = halo;
            }
        }
    }
    return n;
}

// The picture's pixels over `under` (straight colour, 0 to 1): `rgb` gets w * h * 3 floats.
// Only the shapes' bounding boxes are shaded.
inline void Rasterize(const co::Shape* shapes, int count, int w, int h, const float under[3], float* rgb) {
    for (int i = 0; i < w * h; ++i) {
        for (int k = 0; k < 3; ++k) rgb[i * 3 + k] = under[k];
    }
    for (int i = 0; i < count; ++i) {
        const co::Shape& s = shapes[i];
        const float reach = std::sqrt(s.hx * s.hx + s.hy * s.hy) + s.stroke + 2.0f;
        const int x0 = std::max(0, static_cast<int>(std::floor(s.cx - reach)));
        const int x1 = std::min(w - 1, static_cast<int>(std::ceil(s.cx + reach)));
        const int y0 = std::max(0, static_cast<int>(std::floor(s.cy - reach)));
        const int y1 = std::min(h - 1, static_cast<int>(std::ceil(s.cy + reach)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                float p[4];
                co::Shade(s, x + 0.5f, y + 0.5f, p);
                if (p[3] <= 0.0f) continue;
                float* c = rgb + (static_cast<size_t>(y) * w + x) * 3;
                for (int k = 0; k < 3; ++k) c[k] = p[k] + c[k] * (1.0f - p[3]);
            }
        }
    }
}

}  // namespace tsv::controlart
