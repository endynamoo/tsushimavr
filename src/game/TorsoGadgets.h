#pragma once

// Gadgets and healing taken from places on Jin's body with the grips (torso_gadgets.txt,
// docs/TORSO-GADGETS.md). No game or OpenXR code here, so it is tested on its own
// (tests/torso_gadgets_selftest.cpp).
//
//   near       a hand comes within reach of a place, its grip not held: a light tick
//   take       the grip pressed there takes the thing into that hand (a firmer pulse); the
//              grip then does not reach the game (LB, RB) until it is let go
//   drink      the gourd held at the mouth for 0.5 s presses the game's heal (D-pad up)
//   throw      a kunai let go while the hand moves fast (1.8 m/s) presses RB for the game's
//              throw of its selected tool; let go slower, it is put back
//
// The sword comes first (a hand in its reach takes the hilt or the scabbard), then the
// bow (while it is held, both grips are its own; the right grip at the quiver takes an
// arrow), then these. Places are measured in Jin's model space (cm, X forward, Y left,
// Z up) by the pose thread; the hands, the head and the throw in the player's room
// (metres, OpenXR's stage space: +Y up) by the input thread.

#include <cmath>
#include <cstdint>

namespace tsv::torsogadgets {

// ---------------------------------------------------------------------------------------
// The body map.

enum class Item { Gourd, Kunai, Sticky, Powder, Smoke, Darts, Chime, None };
inline constexpr int kItems = 7;

inline const char* ItemName(Item item) {
    switch (item) {
        case Item::Gourd: return "the gourd";
        case Item::Kunai: return "a kunai";
        case Item::Sticky: return "a sticky bomb";
        case Item::Powder: return "a black powder bomb";
        case Item::Smoke: return "a smoke bomb";
        case Item::Darts: return "a dart";
        case Item::Chime: return "the wind chime";
        case Item::None: return "nothing";
    }
    return "?";
}

inline const char* Noun(Item item) {
    switch (item) {
        case Item::Gourd: return "gourd";
        case Item::Kunai: return "kunai";
        case Item::Sticky: return "sticky bomb";
        case Item::Powder: return "black powder bomb";
        case Item::Smoke: return "smoke bomb";
        case Item::Darts: return "dart";
        case Item::Chime: return "wind chime";
        case Item::None: return "nothing";
    }
    return "?";
}

// What a place is measured from.
enum class Anchor {
    Chest,  // joint 10, along its own axes (it leans and twists with him)
    Belt,   // joint 3 (his hips), along the chest's heading made level
    Wrist,  // the left wrist (the right hand takes from the left forearm)
};

struct Place {
    Item item;
    Anchor anchor;
    float offset[3];  // cm: forward, left, up from the anchor
    bool built;       // false: on the map, but the grip there still reaches the game
    const char* where;
};

// Starting points, to be moved in the headset with the "gadgets: reach" lines. Kept off the
// left hip (the scabbard and the hilt, both grips), the right hip a little back (the
// quiver), and behind the shoulders (the bow, the other quiver).
inline constexpr Place kPlaces[kItems] = {
    {Item::Gourd, Anchor::Belt, {16.0f, -9.0f, 2.0f}, true, "on the belt, right of the buckle"},
    {Item::Kunai, Anchor::Chest, {14.0f, 9.0f, -6.0f}, true,
     "on the chest strap, left of the breastbone"},
    {Item::Sticky, Anchor::Chest, {14.0f, -9.0f, -4.0f}, false, "in the chest pouch, right, high"},
    {Item::Powder, Anchor::Chest, {14.0f, -9.0f, -20.0f}, false,
     "in the chest pouch, right, low"},
    {Item::Smoke, Anchor::Belt, {-15.0f, 0.0f, 6.0f}, false, "on the belt at the back"},
    {Item::Darts, Anchor::Wrist, {-8.0f, 0.0f, 0.0f}, false, "on the left forearm"},
    {Item::Chime, Anchor::Belt, {-13.0f, 11.0f, 4.0f}, false, "on the belt, back left"},
};

inline bool Throwable(Item item) {
    return item != Item::Gourd && item != Item::None;
}

// Where the anchors are, in Jin's model space.
struct Body {
    float chest[3] = {};     // joint 10
    float hips[3] = {};      // joint 3
    float forward[3] = {1.0f, 0.0f, 0.0f};  // the chest's axes
    float left[3] = {0.0f, 1.0f, 0.0f};
    float up[3] = {0.0f, 0.0f, 1.0f};
    bool wristKnown = false;
    float wrist[3] = {};     // the left wrist
    float wristForward[3] = {1.0f, 0.0f, 0.0f};  // along the left hand's fingers
};

inline float Length(const float v[3]) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Length(d);
}

// A place in Jin's model space. False if its anchor is not known.
inline bool PlacePoint(const Body& body, const Place& place, float out[3]) {
    const float* o = place.offset;
    switch (place.anchor) {
        case Anchor::Chest:
            for (int i = 0; i < 3; ++i) {
                out[i] = body.chest[i] + o[0] * body.forward[i] + o[1] * body.left[i] +
                         o[2] * body.up[i];
            }
            return true;
        case Anchor::Belt: {
            // The chest's heading, level: the belt turns with him but does not lean.
            float f[3] = {body.forward[0], body.forward[1], 0.0f};
            float size = Length(f);
            if (!(size > 0.2f)) {  // bent far over: the chest's up, level, points forward
                f[0] = body.up[0];
                f[1] = body.up[1];
                size = Length(f);
                if (!(size > 0.2f)) {
                    f[0] = 1.0f;
                    f[1] = 0.0f;
                    size = 1.0f;
                }
            }
            f[0] /= size;
            f[1] /= size;
            const float l[3] = {-f[1], f[0], 0.0f};
            for (int i = 0; i < 3; ++i) {
                out[i] = body.hips[i] + o[0] * f[i] + o[1] * l[i] + (i == 2 ? o[2] : 0.0f);
            }
            return true;
        }
        case Anchor::Wrist:
            if (!body.wristKnown) {
                return false;
            }
            for (int i = 0; i < 3; ++i) {
                out[i] = body.wrist[i] + o[0] * body.wristForward[i];
            }
            return true;
    }
    return false;
}

// What the pose thread measured, read by the input thread.
struct Reaches {
    bool known = false;
    float distance[2][kItems] = {};  // cm from each hand's grip to each place, -1 not known
    bool busy[2] = {};               // the hand is in the sword's reach: the grip is its own
};

inline void Unknown(Reaches* reach) {
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < kItems; ++i) {
            reach->distance[side][i] = -1.0f;
        }
    }
}

// ---------------------------------------------------------------------------------------
// The settings.

enum class HealButton { Up = 0, Down = 1, Left = 2, Right = 3 };

inline const char* HealButtonName(HealButton button) {
    switch (button) {
        case HealButton::Up: return "D-pad up";
        case HealButton::Down: return "D-pad down";
        case HealButton::Left: return "D-pad left";
        case HealButton::Right: return "D-pad right";
    }
    return "?";
}

struct Config {
    bool on = false;
    float reach = 12.0f;        // cm from the hand's grip to a place
    float throwSpeed = 1.8f;    // m/s the hand must move at to throw
    float drinkSeconds = 0.5f;  // at the mouth
    HealButton heal = HealButton::Up;
    float mouthRadius = 14.0f;  // cm from the mouth
    uint64_t pressMs = 90;      // how long RB is pressed for a throw
    uint64_t healMs = 150;      // how long the heal button is pressed
    uint64_t healGapMs = 2000;  // at least this between two heals
};

// torso_gadgets.txt, off when it is not there: "<reach cm> <throw m/s> <drink s> <heal 0 up
// / 1 down / 2 left / 3 right> <mouth cm>", all optional. Out-of-range numbers keep the
// default.
inline Config Parse(bool exists, const float* numbers, int count) {
    Config config;
    config.on = exists;
    if (count > 0 && numbers[0] >= 4.0f && numbers[0] <= 40.0f) {
        config.reach = numbers[0];
    }
    if (count > 1 && numbers[1] >= 0.5f && numbers[1] <= 8.0f) {
        config.throwSpeed = numbers[1];
    }
    if (count > 2 && numbers[2] >= 0.0f && numbers[2] <= 3.0f) {
        config.drinkSeconds = numbers[2];
    }
    if (count > 3 && numbers[3] >= 0.0f && numbers[3] <= 3.0f) {
        config.heal = static_cast<HealButton>(static_cast<int>(numbers[3]));
    }
    if (count > 4 && numbers[4] >= 5.0f && numbers[4] <= 40.0f) {
        config.mouthRadius = numbers[4];
    }
    return config;
}

// ---------------------------------------------------------------------------------------
// The room: the mouth, from the head.

// `v` turned by the unit quaternion `q` (x, y, z, w).
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]),
                        2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

// The mouth from the head's pose (between the eyes, OpenXR: -Z forward, +Y up): 9 cm down
// and 7 cm forward, where a hand holding a gourd to the lips is.
inline constexpr float kMouth[3] = {0.0f, -0.09f, -0.07f};

inline void MouthPoint(const float head[3], const float q[4], float out[3]) {
    float turned[3];
    Rotate(q, kMouth, turned);
    for (int i = 0; i < 3; ++i) {
        out[i] = head[i] + turned[i];
    }
}

// How a throw's line lies against where the head looks: degrees to the right of it
// (level), and up.
inline void ThrowAngles(const float dir[3], const float viewForward[3], float* right,
                        float* up) {
    const float level = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    *up = std::atan2(dir[1], level) * 57.2957795f;
    const float throwYaw = std::atan2(dir[0], -dir[2]);
    const float viewYaw = std::atan2(viewForward[0], -viewForward[2]);
    float d = (throwYaw - viewYaw) * 57.2957795f;
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    *right = d;
}

// The hand's speed: the fastest in the last 0.12 s, from samples 40 ms or more apart, as
// a throw is often slowing at the moment of letting go.
class Motion {
public:
    static constexpr int kSamples = 24;
    static constexpr uint64_t kSpan = 40;    // ms over which a speed is measured
    static constexpr uint64_t kWindow = 120; // ms in which the fastest counts

    void Reset() { count_ = 0; }

    void Add(const float position[3], uint64_t now) {
        const int at = (start_ + count_) % kSamples;
        if (count_ == kSamples) {
            start_ = (start_ + 1) % kSamples;
        } else {
            ++count_;
        }
        for (int i = 0; i < 3; ++i) {
            p_[at][i] = position[i];
            v_[at][i] = 0.0f;
        }
        t_[at] = now;
        speed_[at] = 0.0f;
        // The speed now: from the newest sample at least kSpan old (none if the hand was
        // lost for a while: that is not a throw).
        for (int k = count_ - 2; k >= 0; --k) {
            const int j = (start_ + k) % kSamples;
            const uint64_t dt = now - t_[j];
            if (dt >= kSpan) {
                if (dt <= 4 * kSpan) {
                    for (int i = 0; i < 3; ++i) {
                        v_[at][i] = (position[i] - p_[j][i]) * 1000.0f / static_cast<float>(dt);
                    }
                    speed_[at] = Length(v_[at]);
                }
                break;
            }
        }
    }

    // The fastest in the window before `now`, and its direction; 0 if none.
    float Peak(uint64_t now, float dir[3]) const {
        float best = 0.0f;
        dir[0] = dir[1] = dir[2] = 0.0f;
        for (int k = 0; k < count_; ++k) {
            const int j = (start_ + k) % kSamples;
            if (now >= t_[j] && now - t_[j] <= kWindow && speed_[j] > best) {
                best = speed_[j];
                for (int i = 0; i < 3; ++i) {
                    dir[i] = v_[j][i] / best;
                }
            }
        }
        return best;
    }

private:
    float p_[kSamples][3] = {};
    float v_[kSamples][3] = {};
    float speed_[kSamples] = {};
    uint64_t t_[kSamples] = {};
    int start_ = 0;
    int count_ = 0;
};

// ---------------------------------------------------------------------------------------
// The hands.

enum class Event {
    None,
    Near,       // the hand came within reach of a place (grip not held)
    Took,       // the grip took the thing
    Dry,        // the grip at a place with none left: taken, but empty
    AtMouth,    // the gourd came to the mouth
    LeftMouth,  // and went away before it was drunk
    Drank,      // held there long enough: the heal is pressed (or too soon after the last)
    Thrown,     // let go fast: RB pressed for the game's throw
    PutBack,    // let go slowly, or a gourd already drunk
};

inline const char* EventName(Event event) {
    switch (event) {
        case Event::None: return "none";
        case Event::Near: return "near";
        case Event::Took: return "took";
        case Event::Dry: return "dry";
        case Event::AtMouth: return "at the mouth";
        case Event::LeftMouth: return "left the mouth";
        case Event::Drank: return "drank";
        case Event::Thrown: return "thrown";
        case Event::PutBack: return "put back";
    }
    return "?";
}

struct HandInput {
    bool grip = false;        // the player's own grip
    bool tracked = false;
    float position[3] = {};   // metres, the room
};

struct Input {
    HandInput hand[2];
    Reaches reach;            // fresh, or `known` false
    bool bowHeld = false;     // the bow is in the left hand: both grips are its own
    bool bowPlace[2] = {};    // the hand is in reach of the bow (left) or the quiver (right)
    bool mouthKnown = false;
    float mouth[3] = {};      // metres, the room
    float viewForward[3] = {0.0f, 0.0f, -1.0f};
    int count[kItems] = {-1, -1, -1, -1, -1, -1, -1};  // how many he has, -1 not known
    uint64_t now = 0;         // ms
};

struct HandOutput {
    Event event = Event::None;
    Item item = Item::None;   // what the event is about
    Item held = Item::None;   // what the hand holds after this update
    bool take = false;        // the grip does not reach the game
    float distance = -1.0f;   // with Near, Took, Dry: cm to the place
    float speed = 0.0f;       // with Thrown, PutBack: m/s (the fastest just before)
    float right = 0.0f;       // with Thrown: degrees right of the view, and up
    float up = 0.0f;
    float mouth = -1.0f;      // cm from the mouth, while the gourd is held
    float drink = 0.0f;       // 0 to 1, how far through the drink
    bool pressed = false;     // with Drank: the heal was pressed (false: too soon)
    uint64_t sinceHeal = 0;   // with Drank: ms since the last heal press
};

struct Output {
    HandOutput hand[2];
    bool rb = false;          // the game's RB, for a throw
    bool heal = false;        // the heal button (Config::heal)
};

class Gadgets {
public:
    Output Update(const Config& config, const Input& in) {
        Output out;
        for (int side = 0; side < 2; ++side) {
            if (in.hand[side].tracked) {
                motion_[side].Add(in.hand[side].position, in.now);
            } else {
                motion_[side].Reset();
            }
        }
        for (int side = 0; side < 2; ++side) {
            UpdateHand(config, in, side, &out.hand[side]);
        }
        // RB for the throws: one press at a time, the next after a gap.
        if (in.now >= rbUntil_ + kGap && rbQueued_ > 0) {
            --rbQueued_;
            rbUntil_ = in.now + config.pressMs;
        }
        out.rb = in.now < rbUntil_;
        out.heal = in.now < healUntil_;
        return out;
    }

    Item held(int side) const { return held_[side]; }
    bool taken(int side) const { return taken_[side]; }  // the grip took one (or found it dry)

private:
    static constexpr uint64_t kGap = 60;  // ms between two presses of RB

    // The nearest built place in reach of a hand, or None.
    static Item Nearest(const Config& config, const Reaches& reach, int side, float* cm) {
        Item best = Item::None;
        *cm = -1.0f;
        if (!reach.known) {
            return best;
        }
        for (int i = 0; i < kItems; ++i) {
            const float d = reach.distance[side][i];
            if (kPlaces[i].built && d >= 0.0f && d <= config.reach && (*cm < 0.0f || d < *cm)) {
                best = kPlaces[i].item;
                *cm = d;
            }
        }
        return best;
    }

    void RequestRB(uint64_t now, uint64_t pressMs) {
        if (now >= rbUntil_ + kGap && rbQueued_ == 0) {
            rbUntil_ = now + pressMs;
        } else if (rbQueued_ < 2) {
            ++rbQueued_;
        }
    }

    void UpdateHand(const Config& config, const Input& in, int side, HandOutput* out) {
        const bool grip = in.hand[side].grip;
        const bool pressed = grip && !was_[side];
        const bool released = !grip && was_[side];
        was_[side] = grip;
        const bool busy = in.bowHeld || in.reach.busy[side] || in.bowPlace[side];

        if (pressed && held_[side] == Item::None && !taken_[side] && !busy) {
            float cm = -1.0f;
            const Item item = Nearest(config, in.reach, side, &cm);
            if (item != Item::None) {
                taken_[side] = true;
                out->distance = cm;
                out->item = item;
                if (in.count[static_cast<int>(item)] == 0) {
                    out->event = Event::Dry;
                } else {
                    held_[side] = item;
                    drunk_[side] = false;
                    mouthSince_[side] = 0;
                    atMouth_[side] = false;
                    out->event = Event::Took;
                }
            }
        }

        if (released && taken_[side]) {
            taken_[side] = false;
            const Item item = held_[side];
            held_[side] = Item::None;
            near_[side] = Item::None;  // a new tick when it comes back
            if (item != Item::None) {
                float dir[3];
                const float speed = motion_[side].Peak(in.now, dir);
                out->item = item;
                out->speed = speed;
                if (Throwable(item) && in.hand[side].tracked && speed >= config.throwSpeed) {
                    out->event = Event::Thrown;
                    ThrowAngles(dir, in.viewForward, &out->right, &out->up);
                    RequestRB(in.now, config.pressMs);
                } else {
                    out->event = Event::PutBack;
                }
            }
        }

        // The gourd at the mouth.
        if (held_[side] == Item::Gourd && out->event == Event::None) {
            if (in.mouthKnown && in.hand[side].tracked) {
                out->mouth = 100.0f * Distance(in.hand[side].position, in.mouth);
            }
            const bool at = out->mouth >= 0.0f &&
                            out->mouth <= config.mouthRadius + (atMouth_[side] ? 3.0f : 0.0f);
            if (at && !atMouth_[side] && !drunk_[side]) {
                atMouth_[side] = true;
                mouthSince_[side] = in.now;
                out->event = Event::AtMouth;
                out->item = Item::Gourd;
            } else if (!at && atMouth_[side]) {
                atMouth_[side] = false;
                if (!drunk_[side]) {
                    out->event = Event::LeftMouth;
                    out->item = Item::Gourd;
                }
            }
            if (atMouth_[side] && !drunk_[side]) {
                const float need = config.drinkSeconds * 1000.0f;
                const float heldMs = static_cast<float>(in.now - mouthSince_[side]);
                out->drink = need > 0.0f ? std::fmin(1.0f, heldMs / need) : 1.0f;
                if (heldMs >= need && out->event == Event::None) {
                    drunk_[side] = true;
                    out->event = Event::Drank;
                    out->item = Item::Gourd;
                    out->sinceHeal = lastHeal_ ? in.now - lastHeal_ : 0;
                    out->pressed = !lastHeal_ || in.now - lastHeal_ >= config.healGapMs;
                    if (out->pressed) {
                        lastHeal_ = in.now;
                        healUntil_ = in.now + config.healMs;
                    }
                }
            }
        }

        // A light tick on coming within reach, with the hand empty and its grip open.
        if (!grip && held_[side] == Item::None && !busy) {
            float cm = -1.0f;
            const Item item = Nearest(config, in.reach, side, &cm);
            if (item != near_[side]) {
                near_[side] = item;
                if (item != Item::None && out->event == Event::None) {
                    out->event = Event::Near;
                    out->item = item;
                    out->distance = cm;
                }
            }
        } else if (held_[side] == Item::None && !grip) {
            near_[side] = Item::None;
        }

        out->held = held_[side];
        out->take = taken_[side];
    }

    Motion motion_[2];
    bool was_[2] = {};
    bool taken_[2] = {};
    Item held_[2] = {Item::None, Item::None};
    Item near_[2] = {Item::None, Item::None};
    bool drunk_[2] = {};
    bool atMouth_[2] = {};
    uint64_t mouthSince_[2] = {};
    uint64_t lastHeal_ = 0;
    uint64_t healUntil_ = 0;
    uint64_t rbUntil_ = 0;
    int rbQueued_ = 0;
};

}  // namespace tsv::torsogadgets
