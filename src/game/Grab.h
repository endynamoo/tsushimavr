#pragma once

// The grab system's core: what each hand would take, and how it holds what it takes, for any
// item and either hand alike (docs/GRAB-SYSTEM.md). No game or Windows code here, so it can be
// tested on its own (grab_selftest).
//
// The owner, 2026-12-06: "For the physical gripping system, you need to research and implement a
// system that gives modern VR equipping controls. We can't fake this system. With left hand,
// right hand magic." The design is in build/housekeeping/captures/VR-EQUIP-RESEARCH-2026-12-06.md
// (section 3); this file is its phase 1, written from that note only:
//   - Items with Handles. An item (the katana, its scabbard, the tanto, its sheath, the bow, the
//     quiver, each gadget) has a frame in Jin's model space and up to kMaxHandles handles. A
//     handle is a SEGMENT in the item's own space (a point is a segment of length 0) with a
//     radius, the ways it may be held (forward, reverse), a default way for a fist that lies
//     across it, a roll rule, a slide range, a role, a reach and a priority. Its `to` end is the
//     guard's: a thumb toward it is the forward grip.
//   - One Hand struct for both hands: the palm's centre (where a held handle's axis passes
//     through the fist), the fist's axis (from the little finger to the thumb) and the palm's
//     normal (out of the palm, toward a handle in it). The caller builds it ONCE per side from
//     that hand's own measured grip (MakeHand), so the left and right joints' different axis
//     conventions are mirrored in one place and nowhere else.
//   - Slots: where an item rides on Jin's body. A slot on a forearm cannot be reached by that
//     arm's own hand (the physical reason for "the kunai only by the right hand").
//   - The hover: each image, each free hand scores every handle it may take (nearness first, then
//     how the fist lies along it and how the palm faces it, then a priority and a context bias,
//     both data), with hysteresis: the current hover keeps it until a challenger is better by
//     `margin` for `dwellMs`, or until it leaves its reach by `exit` times; a hand moving faster
//     than `fastCmS` changes nothing. The press takes the hover (Hover::AtPress).
//   - The take: the way from the sign of the fist's axis along the handle (only a fist nearly
//     across it, within `across`, takes the handle's default way), the slide clamped to the
//     handle's range, the roll fixed by the handle or kept from the hand, and the grip offset
//     (the item in the palm's frame) from which each image's item follows the hand, or the hand
//     the item.
// Two hands, the pass, release, toss, catch and pull (phases 5 to 7) are not here yet.
//
// Space: Jin's model space, cm: +X forward, +Y to his left, +Z up. Frames as the rest of the mod
// (NativeDraw.h): X in [0..2], Y in [4..6], Z in [8..10], the place in [12..14].

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/ScabbardDef.h"

namespace tsv::grabsys {

// --- Small vector and frame maths -------------------------------------------------------------
inline float Dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline float Len3(const float a[3]) { return std::sqrt(Dot3(a, a)); }
inline void Sub3(const float a[3], const float b[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = a[k] - b[k];
    }
}
inline void Cross3(const float a[3], const float b[3], float out[3]) {
    const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                        a[0] * b[1] - a[1] * b[0]};
    std::memcpy(out, r, sizeof(r));
}
inline bool Finite3(const float a[3]) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
}
inline bool Unit3(float a[3]) {
    const float l = Len3(a);
    if (!(l > 1.0e-6f) || !std::isfinite(l)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        a[k] /= l;
    }
    return true;
}
inline void Identity(float m[16]) {
    static constexpr float kI[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::memcpy(m, kI, sizeof(kI));
}
// A rigid frame: unit, perpendicular axes, finite (as NativeSword.h's Rigid, within 0.02: the
// game's joints are not exact).
inline bool Rigid(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) {
            return false;
        }
    }
    for (int i = 0; i < 3; ++i) {
        for (int j = i; j < 3; ++j) {
            if (!(std::fabs(Dot3(m + i * 4, m + j * 4) - (i == j ? 1.0f : 0.0f)) < 0.02f)) {
                return false;
            }
        }
    }
    return true;
}
// Its axes a right-handed set (X x Y = Z).
inline bool RightHanded(const float m[16]) {
    float c[3];
    Cross3(m, m + 4, c);
    return Dot3(c, m + 8) > 0.99f;
}
// A point of the frame's own space in the space the frame is in.
inline void ToModel(const float local[3], const float m[16], float out[3]) {
    float r[3];
    for (int k = 0; k < 3; ++k) {
        r[k] = m[12 + k] + local[0] * m[k] + local[1] * m[4 + k] + local[2] * m[8 + k];
    }
    std::memcpy(out, r, sizeof(r));
}
// A direction of the frame's own space in the space the frame is in.
inline void TurnToModel(const float local[3], const float m[16], float out[3]) {
    float r[3];
    for (int k = 0; k < 3; ++k) {
        r[k] = local[0] * m[k] + local[1] * m[4 + k] + local[2] * m[8 + k];
    }
    std::memcpy(out, r, sizeof(r));
}
// A point of the outer space in the frame's own space (rigid frames).
inline void ToLocal(const float point[3], const float m[16], float out[3]) {
    const float v[3] = {point[0] - m[12], point[1] - m[13], point[2] - m[14]};
    const float r[3] = {Dot3(v, m), Dot3(v, m + 4), Dot3(v, m + 8)};
    std::memcpy(out, r, sizeof(r));
}
// `child` (in `parent`'s space) in the space `parent` is in: parent then child.
inline void Compose(const float parent[16], const float child[16], float out[16]) {
    float r[16];
    for (int col = 0; col < 3; ++col) {
        TurnToModel(child + col * 4, parent, r + col * 4);
        r[col * 4 + 3] = 0.0f;
    }
    ToModel(child + 12, parent, r + 12);
    r[15] = 1.0f;
    std::memcpy(out, r, sizeof(r));
}
// The inverse of a rigid frame.
inline void Inverse(const float m[16], float out[16]) {
    float r[16];
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            r[col * 4 + row] = m[row * 4 + col];
        }
        r[row * 4 + 3] = 0.0f;
    }
    const float t[3] = {m[12], m[13], m[14]};
    for (int k = 0; k < 3; ++k) {
        r[12 + k] = -(t[0] * r[k] + t[1] * r[4 + k] + t[2] * r[8 + k]);
    }
    r[15] = 1.0f;
    std::memcpy(out, r, sizeof(r));
}

// --- The data model ---------------------------------------------------------------------------
enum class Way : uint8_t { Forward, Reverse };
enum class Roll : uint8_t { Free, Fixed };
// Primary: moves the item. Secondary: a second hand that steadies and aims (phase 5). Pinch: a
// pinch (an arrow's nock, the blade's back). Action: pulled, not held (the bowstring).
enum class Role : uint8_t { Primary, Secondary, Pinch, Action };
// Where a slot rides on Jin's body.
enum class Body : uint8_t { None, Hips, Belt, Chest, Back, LeftForearm, RightForearm };
// Absent: not there to take (none left, not known). InSlot: on the body. Held: in a hand.
// Loose: lying or flying (a pick-up within reach). Pulling: on its way to a hand. Consumed: thrown.
enum class State : uint8_t { Absent, InSlot, Held, Loose, Pulling, Consumed };

inline const char* WayName(Way w) { return w == Way::Reverse ? "reverse" : "forward"; }
inline const char* SideName(int side) { return side == 0 ? "left" : "right"; }

inline constexpr uint8_t kLeftHand = 1, kRightHand = 2, kEitherHand = 3;
inline constexpr uint8_t HandBit(int side) { return side == 0 ? kLeftHand : kRightHand; }

struct Handle {
    const char* name = "";
    float from[3] = {};  // the item's own space, cm; `to` is the guard's end
    float to[3] = {};
    float radius = 1.5f;      // cm: a palm this near its axis is on it
    bool forward = true;      // the ways it may be held
    bool reverse = true;
    Way defaultWay = Way::Forward;  // only for a fist that lies across it (Weights::across)
    Roll roll = Roll::Free;
    float rollAngle = 0.0f;   // rad, for Roll::Fixed: the item's X from the palm's normal
    float slideLow = 0.0f;    // cm along it from `from` where a hand may be (TakeSlide)
    float slideHigh = 0.0f;
    Role role = Role::Primary;
    float reach = 15.0f;      // cm from the palm's centre to its surface
    float priority = 0.0f;    // 0 to 1: a tie-breaker only
    float bias = 0.0f;        // a context bonus (score), data: while `biasOn`
    bool biasOn = false;
    // A standing preference (score), data: a weapon's handle over its scabbard (+), a scabbard
    // under the weapon in it (-) (ScabbardDef.h GrabBias; the owner, 2026-12-08: "harder to grab
    // the scabbard and easier to grab the tanto"). 0 for the katana and its scabbard.
    float prefer = 0.0f;
    // Either facing counts (the katana's hilt): a palm turned away is a reverse grip on the way,
    // not a miss (the take snaps the grip forward or reverse by `along` anyway). The owner,
    // 2026-12-10: "it's almost impossible to grab the katana out with my left hand to hold it in
    // reverse grip".
    bool anyFacing = false;
    // A palm that lies within the handle's own span (its projection between `from` and `to`)
    // gets Weights::onHandle off its score: on the hilt, not past its guard on the scabbard's
    // mouth (the two lie end to end at the hip).
    bool onSpan = false;
    uint8_t hands = kEitherHand;  // a declared ENGINE limit (the bow), never a preference
};

inline constexpr int kMaxHandles = 3;

struct Item {
    int id = -1;
    const char* name = "";
    State state = State::Absent;
    float frame[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Body body = Body::None;  // the body part its slot rides on (while InSlot)
    int heldBy = -1;         // the hand that holds it as primary, -1 none
    bool twoHanded = false;  // a second hand may hold it too (phase 5)
    // A scabbard or sheath: the weapon rests in it. Held in one hand, the other hand never
    // hovers it (there is no pass of a scabbard between hands), so that hand's hover goes to
    // the weapon in it: a weapon and its scabbard in the two hands together (DrawSheathe.h
    // HolderAllows; bout 234: the left hand hovered the sheath in the right, and took nothing).
    bool holder = false;
    Handle handles[kMaxHandles];
    int handleCount = 0;
};

// One hand, either side, the same struct. Built by MakeHand.
struct Hand {
    int side = 1;
    bool tracked = false;
    float at[3] = {};      // the palm's centre: where a held handle's axis passes through the fist
    float axis[3] = {};    // the fist's axis: from the little finger to the thumb (unit)
    float normal[3] = {};  // out of the palm, toward a handle in it (unit)
    float speed = 0.0f;    // cm/s
    int holding = -1;      // the item it holds as primary, -1 none
};

// A hand from its fist's centre and axis (that hand's own measured grip: DualWield.h GripFrame
// gives both) and its wrist: the palm's normal is the way from the wrist to the fist's axis,
// across it. No side-specific constant: the mirror lives in the caller's grip calibration.
inline bool MakeHand(int side, const float fist[3], const float axis[3], const float wrist[3],
                     Hand* out) {
    Hand h;
    h.side = side;
    std::memcpy(h.at, fist, sizeof(h.at));
    std::memcpy(h.axis, axis, sizeof(h.axis));
    if (!Finite3(fist) || !Finite3(wrist) || !Unit3(h.axis)) {
        *out = h;
        return false;
    }
    float to[3];
    Sub3(fist, wrist, to);
    const float along = Dot3(to, h.axis);
    for (int k = 0; k < 3; ++k) {
        h.normal[k] = to[k] - h.axis[k] * along;
    }
    h.tracked = Unit3(h.normal);
    *out = h;
    return h.tracked;
}

// A slot (holster) on Jin's body: which items it accepts and how they go in (phase 6 uses the
// entry and the return radius; the hover uses the body part).
enum class Entry : uint8_t { Snap, Rail };
struct Slot {
    const char* name = "";
    Body body = Body::None;
    uint32_t accepts = 0;  // bit (1 << item id)
    Entry entry = Entry::Snap;
    float returnRadius = 35.0f;  // cm: let go this near, it goes back (Snap)
    bool dispenser = false;      // makes a new item in the hand from a count (gadgets, arrows)
};
inline bool Accepts(const Slot& s, int itemId) {
    return itemId >= 0 && itemId < 32 && (s.accepts >> itemId & 1u) != 0;
}
// A slot on a forearm is out of that arm's own hand's reach.
inline bool Reachable(Body body, int side) {
    return !(body == Body::LeftForearm && side == 0) && !(body == Body::RightForearm && side == 1);
}

// --- grab_system.txt ----------------------------------------------------------------------------
// Shadow mode (phase 2) runs whatever the file says, unless `noshadow`. The file there turns the
// SELECTION on (phase 3): the press takes only the hovered handle; `off` keeps it off. Words, in
// any order, a number after those that take one (out of range keeps the default):
//   off | on          the selection by this core (on while the file is there)
//   noshadow          no shadow lines in the log
//   distance <x> along <x> facing <x> priority <x>   the score's weights (0 to 5)
//   margin <x>        a challenger must be better by this (0 to 2; 0.15)
//   exit <x>          the hover lets go beyond this times its reach (1 to 3; 1.2)
//   dwell <ms>        a challenger must stay best this long (0 to 1000; 100)
//   fast <cm/s>       a hand faster than this changes nothing (20 to 1000; 100)
//   across <cos>      a fist more across a handle than this takes its default way (0 to 1; 0.2)
//   onhandle <x>      a palm within the hilt's span: this off its score (0 to 2; 0.3)
//   <handle> <cm>     a handle's reach: hilt, mouth, tanto, sheath, bow, quiver, gadget (2 to 100)
struct Weights {
    float distance = 1.0f;
    float along = 0.5f;
    float facing = 0.5f;
    float priority = 0.1f;
    float margin = 0.15f;
    float exit = 1.2f;
    uint32_t dwellMs = 100;
    float fastCmS = 100.0f;
    float across = 0.2f;
    float onHandle = 0.3f;
};

// Each handle's reach (cm from the palm's centre to its surface). The old code measured from the
// WRIST (or the controller's grip, for the gadgets) to one place; from the palm's centre to a
// segment these are a little shorter. Tuned by the shadow's lines (docs/GRAB-SYSTEM.md).
struct Reaches {
    float hilt = 16.0f;    // the old 19.8 from the wrist (NativeDraw.h kReach[1])
    float mouth = 18.0f;   // the old 24.2 from the wrist (kReach[0])
    float tanto = 9.0f;    // the old 12 from the wrist (tanto.txt reach)
    float sheath = 9.0f;   // the old 14 from the wrist (Scabbard.h kSheathReach)
    // The old 45 from the wrist (bow_grips.txt); 40 took the left hand's hip grabs from 34 cm
    // (2026-12-10, the hilt with a saber in the right hand): 35, the palm a little past the wrist.
    float bow = 35.0f;
    float quiver = 26.0f;  // the old 30 from the wrist
    float gadget = 12.0f;  // as the old (torso_gadgets.txt reach, from the controller's grip)
};

struct Config {
    bool exists = false;
    bool select = false;  // phase 3: the press takes only the hovered handle
    bool shadow = true;   // phase 2: log where this core and the old choosers differ
    Weights weights;
    Reaches reaches;
};

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.exists = exists;
    c.select = exists;
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        Weights& g = c.weights;
        Reaches& r = c.reaches;
        if (w == "off") {
            c.select = false;
        } else if (w == "on") {
            c.select = true;
        } else if (w == "noshadow") {
            c.shadow = false;
        } else if (w == "distance") {
            number(i + 1, 0.0f, 5.0f, &g.distance);
        } else if (w == "along") {
            number(i + 1, 0.0f, 5.0f, &g.along);
        } else if (w == "facing") {
            number(i + 1, 0.0f, 5.0f, &g.facing);
        } else if (w == "priority") {
            number(i + 1, 0.0f, 5.0f, &g.priority);
        } else if (w == "margin") {
            number(i + 1, 0.0f, 2.0f, &g.margin);
        } else if (w == "exit") {
            number(i + 1, 1.0f, 3.0f, &g.exit);
        } else if (w == "dwell") {
            float ms = static_cast<float>(g.dwellMs);
            number(i + 1, 0.0f, 1000.0f, &ms);
            g.dwellMs = static_cast<uint32_t>(ms);
        } else if (w == "fast") {
            number(i + 1, 20.0f, 1000.0f, &g.fastCmS);
        } else if (w == "across") {
            number(i + 1, 0.0f, 1.0f, &g.across);
        } else if (w == "onhandle") {
            number(i + 1, 0.0f, 2.0f, &g.onHandle);
        } else {
            float* to = w == "hilt" ? &r.hilt : w == "mouth" ? &r.mouth : w == "tanto" ? &r.tanto
                      : w == "sheath" ? &r.sheath : w == "bow" ? &r.bow : w == "quiver" ? &r.quiver
                      : w == "gadget" ? &r.gadget : nullptr;
            if (to) {
                number(i + 1, 2.0f, 100.0f, to);
            }
        }
    }
    return c;
}

// --- Measuring a handle from a hand -------------------------------------------------------------
struct Measure {
    bool ok = false;
    float distance = -1.0f;  // cm from the palm's centre to the handle's surface
    float t = 0.0f;          // cm along it from `from` to the nearest point
    float point[3] = {};     // the nearest point on its axis (model space)
    float dir[3] = {};       // from `from` to `to` (unit), zero for a point
    bool hasAxis = false;
    float along = 0.0f;      // the fist's axis . dir: +1 thumb toward the guard, -1 toward the pommel
    float facing = 1.0f;     // the palm's normal . the way to the point: 1 facing it
    bool inside = false;     // the palm's projection lies within the segment (not past an end)
};

inline Measure MeasureHandle(const Hand& h, const Item& it, const Handle& hd) {
    Measure m;
    float a[3], b[3];
    ToModel(hd.from, it.frame, a);
    ToModel(hd.to, it.frame, b);
    if (!Finite3(a) || !Finite3(b) || !Finite3(h.at)) {
        return m;
    }
    float ab[3], ah[3];
    Sub3(b, a, ab);
    Sub3(h.at, a, ah);
    const float len = Len3(ab);
    if (len > 1.0e-3f) {
        for (int k = 0; k < 3; ++k) {
            m.dir[k] = ab[k] / len;
        }
        m.hasAxis = true;
        const float raw = Dot3(ah, m.dir);
        m.inside = raw >= 0.0f && raw <= len;
        m.t = std::fmax(0.0f, std::fmin(len, raw));
        m.along = Dot3(h.axis, m.dir);
    }
    for (int k = 0; k < 3; ++k) {
        m.point[k] = a[k] + m.dir[k] * m.t;
    }
    float to[3];
    Sub3(m.point, h.at, to);
    const float d = Len3(to);
    m.distance = std::fmax(0.0f, d - hd.radius);
    if (d > hd.radius + 1.0f) {
        for (int k = 0; k < 3; ++k) {
            to[k] /= d;
        }
        m.facing = Dot3(h.normal, to);
    }
    m.ok = std::isfinite(m.distance);
    return m;
}

// The score (lower is better): how far into its reach the palm is, how much the fist lies
// across the handle (a point has no axis: no term), how much the palm faces away, minus the
// handle's priority and its context bias while on. A handle held either way (`anyFacing`)
// counts a palm turned away as one facing it; a palm within a handle's span (`onSpan`) gets
// `w.onHandle` off. Both rules are the handle's data, the same for either hand.
inline float Score(const Measure& m, const Handle& hd, const Weights& w) {
    const float alongTerm = m.hasAxis ? 1.0f - std::fabs(m.along) : 0.0f;
    const float facing = std::fmax(-1.0f, std::fmin(1.0f, m.facing));
    const float faceTerm = 0.5f * (1.0f - (hd.anyFacing ? std::fabs(facing) : facing));
    const float on = hd.onSpan && m.hasAxis && m.inside ? w.onHandle : 0.0f;
    return m.distance / std::fmax(hd.reach, 0.1f) * w.distance + alongTerm * w.along +
           faceTerm * w.facing - hd.priority * w.priority - (hd.biasOn ? hd.bias : 0.0f) - hd.prefer -
           on;
}

// Whether a hand may hover a handle of an item at all (not its reach). `secondary` gets whether
// it would be the item's second hand (the other hand holds it and it is two-handed).
inline bool MayHover(const Hand& h, const Item& it, const Handle& hd, bool* secondary = nullptr) {
    if (secondary) {
        *secondary = false;
    }
    if (!h.tracked || h.holding >= 0 || (hd.hands & HandBit(h.side)) == 0) {
        return false;
    }
    switch (it.state) {
        case State::InSlot:
            if (!Reachable(it.body, h.side)) {
                return false;
            }
            break;
        case State::Loose:
            break;
        case State::Held:
            if (it.heldBy == h.side) {
                return false;  // in this hand already
            }
            if (it.holder && !it.twoHanded) {
                return false;  // a scabbard in the other hand: its weapon is the one to take
            }
            if (secondary) {
                *secondary = it.twoHanded;  // else the hand takes it over (one-handed)
            }
            break;
        default:
            return false;  // Absent, Pulling, Consumed
    }
    // An action handle (the bowstring) is only for a hand while the other holds the item.
    return hd.role != Role::Action || it.state == State::Held;
}

struct Candidate {
    int item = -1;    // index into the items given
    int handle = -1;  // index into that item's handles
    float score = 0.0f;
    bool secondary = false;
    Measure m;
    bool valid() const { return item >= 0 && handle >= 0; }
};

inline bool Same(const Candidate& a, const Candidate& b) {
    return a.item == b.item && a.handle == b.handle;
}

struct Ranking {
    Candidate best, second;
    Candidate current;  // the given current one, re-measured (invalid: gone or out of reach)
    int count = 0;      // how many handles are within reach
};

// Every handle a hand may take now, scored; the best two. The `current` (a hover) is gated by
// its reach times `w.exit`, every other one by its reach.
inline Ranking Rank(const Hand& h, const Item* items, int n, const Weights& w,
                    const Candidate& current = Candidate{}) {
    Ranking r;
    for (int i = 0; i < n; ++i) {
        const Item& it = items[i];
        for (int j = 0; j < it.handleCount && j < kMaxHandles; ++j) {
            const Handle& hd = it.handles[j];
            bool secondary = false;
            if (!MayHover(h, it, hd, &secondary)) {
                continue;
            }
            Candidate c;
            c.item = i;
            c.handle = j;
            c.secondary = secondary;
            c.m = MeasureHandle(h, it, hd);
            if (!c.m.ok) {
                continue;
            }
            const bool isCurrent = current.item == i && current.handle == j;
            const float reach = hd.reach * (isCurrent ? std::fmax(1.0f, w.exit) : 1.0f);
            if (!(c.m.distance <= reach)) {
                continue;
            }
            c.score = Score(c.m, hd, w);
            if (isCurrent) {
                r.current = c;
            }
            ++r.count;
            if (!r.best.valid() || c.score < r.best.score) {
                r.second = r.best;
                r.best = c;
            } else if (!r.second.valid() || c.score < r.second.score) {
                r.second = c;
            }
        }
    }
    return r;
}

// What one hand hovers, image by image, with hysteresis (enter at the reach, let go beyond
// `exit` times it; a challenger better by `margin` for `dwellMs`; a fast hand changes nothing).
class Hover {
public:
    // `now` in ms. Returns the hover after this image (invalid: none).
    const Candidate& Update(const Hand& h, const Item* items, int n, const Weights& w,
                            uint64_t now) {
        const Ranking r = Rank(h, items, n, w, current_);
        best_ = r.best;
        second_ = r.second;
        const bool slow = std::isfinite(h.speed) && h.speed <= w.fastCmS;
        changed_ = false;
        if (!r.current.valid()) {
            // None, or the last one left its exit reach: the best, unless the hand sweeps past.
            const Candidate next = slow ? r.best : Candidate{};
            changed_ = !Same(next, current_);
            current_ = next;
            pending_ = Candidate{};
            return current_;
        }
        current_ = r.current;  // re-measured
        if (Same(r.best, current_) || !slow || !(r.best.score + w.margin <= current_.score)) {
            pending_ = Candidate{};
            return current_;
        }
        if (!Same(pending_, r.best)) {
            pending_ = r.best;
            since_ = now;
        }
        if (now - since_ >= w.dwellMs) {
            current_ = r.best;
            pending_ = Candidate{};
            changed_ = true;
        }
        return current_;
    }

    // What a press now takes: the hover; with none (the hand still too fast, or just arrived),
    // the best within reach. Nothing else: one owner per press.
    Candidate AtPress() const { return current_.valid() ? current_ : best_; }

    const Candidate& current() const { return current_; }
    const Candidate& best() const { return best_; }
    const Candidate& second() const { return second_; }
    bool changed() const { return changed_; }
    void Reset() { *this = Hover{}; }

private:
    Candidate current_, pending_, best_, second_;
    uint64_t since_ = 0;
    bool changed_ = false;
};

// --- The take ------------------------------------------------------------------------------------
// The way a hand takes a handle: by the sign of its fist's axis along it (`along`, Measure's):
// the thumb toward the guard is forward, toward the pommel reverse; only a fist that lies across
// it (|along| below `across`) takes the handle's default. A handle that allows one way: that way.
// `byDefault` gets whether the default decided.
inline Way TakeWay(float along, const Handle& hd, float across, bool* byDefault = nullptr) {
    if (byDefault) {
        *byDefault = false;
    }
    if (hd.forward != hd.reverse) {
        return hd.forward ? Way::Forward : Way::Reverse;
    }
    if (!hd.forward || !std::isfinite(along) || std::fabs(along) < across) {
        if (byDefault) {
            *byDefault = true;
        }
        return hd.defaultWay;
    }
    return along > 0.0f ? Way::Forward : Way::Reverse;
}

// Where along a handle (cm from `from`) the hand holds: where it met it, kept to its range.
inline float TakeSlide(const Handle& hd, float t) {
    const float low = std::fmin(hd.slideLow, hd.slideHigh);
    const float high = std::fmax(hd.slideLow, hd.slideHigh);
    return std::isfinite(t) ? std::fmax(low, std::fmin(high, t)) : low;
}

// The palm's frame: Z the fist's axis, X the palm's normal (made square to it), Y = Z x X, the
// place the palm's centre.
inline bool PalmFrame(const Hand& h, float out[16]) {
    float z[3] = {h.axis[0], h.axis[1], h.axis[2]};
    float x[3] = {h.normal[0], h.normal[1], h.normal[2]};
    if (!Unit3(z)) {
        return false;
    }
    const float d = Dot3(x, z);
    for (int k = 0; k < 3; ++k) {
        x[k] -= z[k] * d;
    }
    if (!Unit3(x)) {
        return false;
    }
    float y[3];
    Cross3(z, x, y);
    Identity(out);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = h.at[k];
    }
    return true;
}

// The grip offset (the item in the palm's frame) of a hand taking a handle `way`, `slide` cm
// along it: the handle's axis on the fist's (forward: its `to` toward the thumb), the point
// `slide` along it in the palm's centre, the item's roll about the handle fixed by the handle
// (Roll::Fixed: its X at `rollAngle` from the palm's normal) or kept as it was in the hand at the
// take (Roll::Free). The handle's axis must be the item's Z or any straight line; the item's
// frame comes along rigidly. False for a point handle (no axis to line up: the caller keeps the
// item's place in the palm, GripKeep).
inline bool GripOffset(const Hand& h, const Item& it, const Handle& hd, Way way, float slide,
                       float out[16]) {
    float palm[16];
    float dirLocal[3];
    Sub3(hd.to, hd.from, dirLocal);
    const float len = Len3(dirLocal);
    if (!PalmFrame(h, palm) || !(len > 1.0e-3f) || !Rigid(it.frame)) {
        return false;
    }
    for (float& v : dirLocal) {
        v /= len;
    }
    // The item in the palm's space now, and its handle's axis there.
    float inv[16], now[16];
    Inverse(palm, inv);
    Compose(inv, it.frame, now);
    float dirNow[3];
    TurnToModel(dirLocal, now, dirNow);
    // Wanted: the handle's axis along +Z (forward) or -Z (reverse).
    const float want[3] = {0.0f, 0.0f, way == Way::Forward ? 1.0f : -1.0f};
    // The turn that takes dirNow to want (shortest), applied to the item's axes.
    float axis[3];
    Cross3(dirNow, want, axis);
    const float s = Len3(axis);
    const float c = Dot3(dirNow, want);
    float turned[16];
    std::memcpy(turned, now, sizeof(turned));
    const auto rotate = [](const float v[3], const float k[3], float cs, float sn, float r[3]) {
        // Rodrigues, k unit.
        float kxv[3];
        Cross3(k, v, kxv);
        const float kv = Dot3(k, v);
        for (int i = 0; i < 3; ++i) {
            r[i] = v[i] * cs + kxv[i] * sn + k[i] * kv * (1.0f - cs);
        }
    };
    if (s > 1.0e-6f) {
        for (float& v : axis) {
            v /= s;
        }
        for (int col = 0; col < 3; ++col) {
            float r[3];
            rotate(now + col * 4, axis, c, s, r);
            std::memcpy(turned + col * 4, r, sizeof(r));
        }
    } else if (c < 0.0f) {
        // Half a turn about any axis square to the handle: the palm's X.
        for (int col = 0; col < 3; ++col) {
            const float* v = now + col * 4;
            turned[col * 4] = v[0];
            turned[col * 4 + 1] = -v[1];
            turned[col * 4 + 2] = -v[2];
        }
    }
    // The roll about the handle (the palm's Z).
    if (hd.roll == Roll::Fixed) {
        // The item's X, square to the handle, at rollAngle from the palm's X (its normal).
        float x[3] = {turned[0], turned[1], 0.0f};
        if (Unit3(x)) {
            const float have = std::atan2(x[1], x[0]);
            const float turn = hd.rollAngle - have;
            const float k[3] = {0.0f, 0.0f, 1.0f};
            for (int col = 0; col < 3; ++col) {
                float r[3];
                rotate(turned + col * 4, k, std::cos(turn), std::sin(turn), r);
                std::memcpy(turned + col * 4, r, sizeof(r));
            }
        }
    }
    // The place: the handle's point `slide` along it on the palm's centre (its axis then lies
    // on the palm's Z by the turn above, so only the point needs moving).
    float point[3];
    for (int k = 0; k < 3; ++k) {
        point[k] = hd.from[k] + dirLocal[k] * slide;
    }
    turned[12] = turned[13] = turned[14] = 0.0f;
    float p[3];
    ToModel(point, turned, p);
    for (int k = 0; k < 3; ++k) {
        turned[12 + k] = -p[k];
    }
    turned[3] = turned[7] = turned[11] = 0.0f;
    turned[15] = 1.0f;
    std::memcpy(out, turned, sizeof(turned));
    return Rigid(out);
}

// The item where it is in the palm now (a point handle, or a grab where it was touched).
inline bool GripKeep(const Hand& h, const Item& it, float out[16]) {
    float palm[16], inv[16];
    if (!PalmFrame(h, palm) || !Rigid(it.frame)) {
        return false;
    }
    Inverse(palm, inv);
    Compose(inv, it.frame, out);
    return true;
}

// Each image: the item from the palm (the item follows the hand) ...
inline void ItemFromPalm(const float palm[16], const float offset[16], float out[16]) {
    Compose(palm, offset, out);
}
// ... or the palm from the item (the hand follows an item on a rail, in a slot).
inline void PalmFromItem(const float item[16], const float offset[16], float out[16]) {
    float inv[16];
    Inverse(offset, inv);
    Compose(item, inv, out);
}

// --- Jin's items (the catalogue) -------------------------------------------------------------------
// The handles of each thing he carries, in its own space, as data. Ids are stable (the log and
// the slots' accept bits use them).
enum ItemId : int {
    kKatana = 0,
    kScabbard,
    kTanto,
    kSheath,
    kBow,
    kQuiver,
    kGourd,
    kKunai,
    kSticky,
    kSmoke,
    kItemCount
};
// Hand::holding for a thing this core does not model (an enemy's weapon in the hand): busy.
inline constexpr int kHoldsForeign = 100;

inline const char* ItemName(int id) {
    switch (id) {
        case kKatana: return "katana";
        case kScabbard: return "scabbard";
        case kTanto: return "tanto";
        case kSheath: return "sheath";
        case kBow: return "bow";
        case kQuiver: return "quiver";
        case kGourd: return "gourd";
        case kKunai: return "kunai";
        case kSticky: return "sticky";
        case kSmoke: return "smoke";
        default: return "nothing";
    }
}

// The katana, in its own space (joint 637's, as in its scabbard: +Z to its tip, the guard at 9,
// the hilt's end at -20; HiltAnchor.h, DualWield.h kHiltGuard). The hilt: the palm's centre from
// near its end to just under the guard; both ways, forward by default (the right hand's way);
// its roll fixed (the oval hilt: the edge always on the knuckles' side); the old order put it
// first (priority 1).
inline Item Katana(const float frame[16], State state, const Reaches& r) {
    Item it;
    it.id = kKatana;
    it.name = "katana";
    it.state = state;
    std::memcpy(it.frame, frame, sizeof(it.frame));
    it.body = Body::Hips;
    it.twoHanded = true;
    Handle& h = it.handles[it.handleCount++];
    h.name = "hilt";
    h.from[2] = -18.0f;
    h.to[2] = 7.0f;
    h.radius = 1.5f;
    h.defaultWay = Way::Forward;
    h.roll = Roll::Fixed;
    h.slideLow = 0.0f;
    h.slideHigh = 25.0f;
    h.reach = r.hilt;
    h.priority = 1.0f;
    h.anyFacing = true;  // forward or reverse: the take snaps it either way
    h.onSpan = true;     // a palm along the hilt is the hilt's, not the scabbard mouth's
    return it;
}

// Its scabbard, in its own space (joint 592's: the sword lies in it along +Z, the mouth at about
// the guard's 9). The mouth: where the left hand held it for the draw (the koiguchi), past the
// guard, both ways.
inline Item Scabbard(const float frame[16], State state, const Reaches& r) {
    Item it;
    it.id = kScabbard;
    it.name = "scabbard";
    it.state = state;
    std::memcpy(it.frame, frame, sizeof(it.frame));
    it.body = Body::Hips;
    Handle& h = it.handles[it.handleCount++];
    h.name = "mouth";
    h.from[2] = 26.0f;
    h.to[2] = 10.0f;
    h.radius = 2.6f;
    h.reach = r.mouth;
    h.priority = 1.0f;
    return it;
}

// The tanto, in its sheath's space while it is in it (Tanto.h: its handle toward -Z, the guard
// near 0; `handle` the handle's middle, negative). Reverse by default: the owner's "tanto
// reverse", as DATA on the handle (the logs have no left-hand tanto take to show it falls out).
// The crouch bias (Tanto.h `crouch`, the owner's 2026-12-04 wish) is data too: `crouched`.
// `holderHeld`: its sheath is in a hand. Then the other hand draws it as the right draws the
// katana from the scabbard in the left: within the katana's hilt reach (bout 240, 18:51:09 to
// 18:51:13: the left hand at the tanto held up in the right pointed and opened for four
// seconds and never hovered it within the belt's 9 cm).
inline Item Tanto(const float frame[16], State state, float handle, bool crouched,
                  const Reaches& r, bool holderHeld = false) {
    Item it;
    it.id = kTanto;
    it.name = "tanto";
    it.state = state;
    std::memcpy(it.frame, frame, sizeof(it.frame));
    it.body = Body::Belt;
    it.twoHanded = true;
    Handle& h = it.handles[it.handleCount++];
    const float middle = std::isfinite(handle) && handle < -1.0f ? handle : -4.7f;
    h.name = "handle";
    h.from[2] = 2.0f * middle;
    h.to[2] = 0.0f;
    h.radius = 1.3f;
    h.defaultWay = Way::Reverse;
    h.roll = Roll::Fixed;
    h.slideLow = 0.0f;
    h.slideHigh = -2.0f * middle;
    h.reach = holderHeld ? std::fmax(r.tanto, r.hilt) : r.tanto;
    h.priority = 0.0f;
    h.bias = 0.3f;  // grab_prefer.txt's crouch
    h.biasOn = crouched;
    h.prefer = weapon::kTantoGrabPrefer;  // over its sheath (ScabbardDef.h GrabBias)
    return it;
}

// Its sheath, in its own space (the same frame: its mouth at 0, along +Z for `length`).
inline Item Sheath(const float frame[16], State state, float length, const Reaches& r) {
    Item it;
    it.id = kSheath;
    it.name = "sheath";
    it.state = state;
    it.holder = true;
    std::memcpy(it.frame, frame, sizeof(it.frame));
    it.body = Body::Belt;
    Handle& h = it.handles[it.handleCount++];
    const float l = std::isfinite(length) && length > 8.0f && length < 60.0f ? length : 26.0f;
    h.name = "body";
    h.from[2] = l;
    // Its body only from below the tanto's handle (ScabbardDef.h GrabBias): a fist at the mouth
    // or round the handle is the tanto's; down on the sheath's grip spot, the sheath's.
    h.to[2] = weapon::kTantoSheathGrabFrom;
    h.radius = 2.0f;
    h.reach = r.sheath;
    h.priority = 2.0f / 3.0f;
    h.prefer = -weapon::kTantoSheathGrabPenalty;
    return it;
}

// A thing taken at one place (the bow on his back, the quiver, a gadget): a point handle at the
// frame's place, or a segment `from` to `to` in the frame's space (the kunai along the forearm).
inline Item AtPlace(int id, const float frame[16], State state, Body body, float reach,
                    float priority, uint8_t hands = kEitherHand, const float* from = nullptr,
                    const float* to = nullptr) {
    Item it;
    it.id = id;
    it.name = ItemName(id);
    it.state = state;
    std::memcpy(it.frame, frame, sizeof(it.frame));
    it.body = body;
    Handle& h = it.handles[it.handleCount++];
    h.name = id == kBow ? "grip" : id == kQuiver ? "arrows" : "body";
    if (from && to) {
        std::memcpy(h.from, from, sizeof(h.from));
        std::memcpy(h.to, to, sizeof(h.to));
    }
    h.radius = 0.0f;
    h.forward = id == kBow ? true : h.forward;
    h.reverse = id == kBow ? false : h.reverse;
    // The quiver's arrows across the lower back (QuiverPlace.h) are reached behind the hip with
    // the palm any way round: in the 2026-12-16 12:19 reaches it faced away from the mouth
    // (facing -0.71 to -0.98), costing up to half a point of score. Either facing counts.
    h.anyFacing = id == kQuiver ? true : h.anyFacing;
    h.reach = reach;
    h.priority = priority;
    h.hands = hands;
    return it;
}

// --- Shadow mode (phase 2): this core beside the old choosers ------------------------------------------
// One hand's presses: at the press, what this core would take (the hover, Hover::AtPress) and a
// copy of the hand and the items; then what the old code took with that hand within `windowMs`
// (the first thing it holds that it did not hold at the press), or nothing by the time the grip
// is let go or the window ends. One report per press. A press the old code answered with a thing
// this core does not model yet (lying on the ground or flying: pick-ups, catches and pulls are
// phase 7), or made while the hand already held something, is reported as not compared.
struct PressRecord {
    uint64_t at = 0;
    int before = -1;     // what the old code had in the hand at the press (item id), -1 nothing
    Hand hand;
    Item items[kItemCount];
    int count = 0;
    Candidate pick;      // the core's (index into items)
    Candidate runnerUp;  // the next best
};

struct PressReport {
    int side = 1;
    int oldTook = -1;    // item id, -1 nothing
    int newTook = -1;    // item id, -1 nothing
    bool compared = true;
    const char* why = "";  // when not compared
    PressRecord rec;
    bool agree() const { return newTook == oldTook; }
};

class PressWatch {
public:
    // Each image. `holdsNow`: what the old code has in this hand now (item id, -1 nothing).
    // `items` indexed by id (index == id). True when `out` has a report.
    bool Update(bool grip, int holdsNow, const Hand& hand, const Item* items, int n,
                const Hover& hover, uint64_t now, uint32_t windowMs, PressReport* out) {
        const bool pressed = grip && !was_;
        was_ = grip;
        if (pressed) {
            active_ = true;
            rec_ = PressRecord{};
            rec_.at = now;
            rec_.before = holdsNow;
            rec_.hand = hand;
            rec_.count = n < kItemCount ? n : kItemCount;
            for (int i = 0; i < rec_.count; ++i) {
                rec_.items[i] = items[i];
            }
            rec_.pick = hover.AtPress();
            rec_.runnerUp = Same(rec_.pick, hover.best()) ? hover.second() : hover.best();
            return false;
        }
        if (!active_) {
            return false;
        }
        const bool took = holdsNow >= 0 && holdsNow != rec_.before;
        if (!took && grip && now - rec_.at < windowMs) {
            return false;
        }
        active_ = false;
        PressReport r;
        r.side = hand.side;
        r.rec = rec_;
        r.oldTook = took ? holdsNow : -1;
        r.newTook = rec_.pick.valid() && rec_.pick.item < rec_.count
                        ? rec_.items[rec_.pick.item].id
                        : -1;
        if (rec_.before >= 0) {
            r.compared = false;
            r.why = "the hand held something at the press";
        } else if (r.oldTook >= 0 && r.oldTook < rec_.count &&
                   rec_.items[r.oldTook].state == State::Absent) {
            r.compared = false;
            r.why = "taken from the ground or the air (phase 7)";
        }
        *out = r;
        return true;
    }

private:
    bool was_ = false;
    bool active_ = false;
    PressRecord rec_;
};

// The old code's thing as this core saw it at the press: its best handle's measure and score
// (whatever its reach), -1 score when it was not there or not for this hand.
inline bool MeasureOld(const PressReport& r, Measure* m, float* score, int* handle) {
    *score = -1.0f;
    *handle = -1;
    if (r.oldTook < 0 || r.oldTook >= r.rec.count) {
        return false;
    }
    const Item& it = r.rec.items[r.oldTook];
    Weights w;
    bool any = false;
    for (int j = 0; j < it.handleCount; ++j) {
        const Measure mj = MeasureHandle(r.rec.hand, it, it.handles[j]);
        if (!mj.ok) {
            continue;
        }
        const float s = Score(mj, it.handles[j], w);
        if (!any || s < *score) {
            *m = mj;
            *score = s;
            *handle = j;
            any = true;
        }
    }
    return any;
}

// One line for the log: "agree: the left hand: old took scabbard, new would take scabbard
// (score 0.31; ...)" or "DISAGREE: ...", or "not compared: ...". `weights` as the hover's.
inline void Describe(const PressReport& r, const Weights& weights, char* out, size_t size) {
    const char* verdict = !r.compared ? "not compared" : r.agree() ? "agree" : "DISAGREE";
    const Candidate& p = r.rec.pick;
    const Candidate& q = r.rec.runnerUp;
    const char* second = q.valid() && q.item < r.rec.count ? ItemName(r.rec.items[q.item].id)
                                                           : "nothing";
    char oldPart[160] = "";
    if (r.oldTook >= 0 && r.oldTook != r.newTook) {
        Measure m;
        float s = -1.0f;
        int h = -1;
        if (MeasureOld(r, &m, &s, &h)) {
            const Handle& hd = r.rec.items[r.oldTook].handles[h];
            std::snprintf(oldPart, sizeof(oldPart),
                          "; the old one's %s %.0f cm (reach %.0f), along %.2f, facing %.2f, "
                          "score %.2f",
                          hd.name, m.distance, hd.reach, m.along, m.facing,
                          Score(m, hd, weights));
        }
    }
    const Hand& h = r.rec.hand;
    std::snprintf(out, size,
                  "%s: the %s hand: old took %s, new would take %s (score %.2f, %.0f cm, along "
                  "%.2f, facing %.2f; runner-up %s %.2f%s; the palm at (%.1f %.1f %.1f) axis "
                  "(%.2f %.2f %.2f) normal (%.2f %.2f %.2f), %.0f cm/s)%s%s",
                  verdict, SideName(r.side), ItemName(r.oldTook), ItemName(r.newTook),
                  p.valid() ? p.score : 0.0f, p.valid() ? p.m.distance : -1.0f,
                  p.valid() ? p.m.along : 0.0f, p.valid() ? p.m.facing : 0.0f, second,
                  q.valid() ? q.score : 0.0f, oldPart, h.at[0], h.at[1], h.at[2], h.axis[0],
                  h.axis[1], h.axis[2], h.normal[0], h.normal[1], h.normal[2], h.speed,
                  r.compared ? "" : ": ", r.compared ? "" : r.why);
}

// --- Mirroring (the selftest's "no hand magic") -------------------------------------------------------
// Jin's Y negated: a frame's X and Z mirror, its Y mirrors and flips (so it stays right-handed),
// its place mirrors; a point in an item's own space mirrors too.
inline void MirrorPoint(float p[3]) { p[1] = -p[1]; }
inline void MirrorFrame(float m[16]) {
    m[1] = -m[1];
    m[4] = -m[4];
    m[6] = -m[6];
    m[9] = -m[9];
    m[13] = -m[13];
}
inline Body MirrorBody(Body b) {
    return b == Body::LeftForearm ? Body::RightForearm
           : b == Body::RightForearm ? Body::LeftForearm
                                     : b;
}
inline uint8_t MirrorHands(uint8_t hands) {
    return static_cast<uint8_t>(((hands & kLeftHand) ? kRightHand : 0) |
                                ((hands & kRightHand) ? kLeftHand : 0));
}
inline Hand Mirrored(const Hand& h) {
    Hand m = h;
    m.side = 1 - h.side;
    MirrorPoint(m.at);
    MirrorPoint(m.axis);
    MirrorPoint(m.normal);
    return m;
}
inline Item Mirrored(const Item& it) {
    Item m = it;
    MirrorFrame(m.frame);
    m.body = MirrorBody(it.body);
    m.heldBy = it.heldBy >= 0 ? 1 - it.heldBy : -1;
    for (int j = 0; j < m.handleCount; ++j) {
        MirrorPoint(m.handles[j].from);
        MirrorPoint(m.handles[j].to);
        m.handles[j].hands = MirrorHands(it.handles[j].hands);
    }
    return m;
}

}  // namespace tsv::grabsys
