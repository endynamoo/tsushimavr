#pragma once

// The game's interacts by hand (hand_interact.txt, off without it; the beta's "a more physical
// world, a more physical Jin"). The research: build/housekeeping/captures/
// HAND-INTERACT-RESEARCH-2026-12-08.md; the plan before it: docs/VR-INTERACTIONS-PLAN.md.
//
// The game keeps one CInteract (class 0xCE, 0x620 bytes) per thing that can be used: loot,
// supplies, doors, shrines, bodies. Its state (+0x5E0) is -1 when off, 0 when active near Jin,
// and 1 for the ONE the game would use now: the prompt on the screen. Y (the game's Triangle)
// then takes it through approach (2), 3, begin (4) and complete (7), or cancel (6).
// HandInteractGame.cpp follows every interact's state change (a log-only hook on the game's
// own notifier) and measures, each image, how far each hand is from each active one.
//
// This file decides what the hands do with that, and nothing else (no game or XR code here:
// tests/hand_interact_selftest.cpp):
//
//   grab   a grip pressed with that hand within `reach` of the game's current interact (and
//          nearer it than any other active one, and nearer it than his own hilt, scabbard or a
//          gadget) presses the game's button (Y) and holds it while the grip is held (hold
//          prompts: loot, pray, honor), at most `most` seconds. The grip goes to the game as
//          nothing (no LB/RB) until it is let go.
//   push   an open hand (no grip, no trigger) moving forward faster than `speed` within
//          `pushreach` of the current interact, when that interact is a door's, taps the
//          button (kPushMs). `pushall`: any current interact.
//   pray   both hands open, together and side by side at the chest (the VR menu's clap shape
//          without its four buttons), held `prayhold` s with a current interact within
//          `prayreach` of Jin: the button is held while the hands stay together.
//   touch  a hand with no grip (open, or the index pointing) within `touchreach` of the current
//          interact for `touchhold` s: fingertips on the fox (Inari), a hand on a pillar
//          (docs/WALKUP-INTERACTIONS.md section 4). A tap.
//   water  a hand reached down `waterdepth` cm under the head for `waterhold` s with a current
//          interact within `waterreach` of Jin: a hand into a hot spring's water (the water's
//          surface is not read: the hand is low, beside the prompt). A tap.
//
// Each gesture STARTS the prompt the way the mod's walk-up does (2026-12-15, live): the game's
// own SetState(interact, 2) on the game's thread (HandInteractGame.cpp RequestSetState), and the
// button only when SetState is not there or with `pad`. walkup.txt's text-id table (Walkup.h)
// says which gestures a known prompt takes; a prompt no row names takes all of them.
//
// Never while the sword is drawn or moving, the bow is up, he rides, a fight is on (Y is the
// heavy attack then), or a menu, the hand signs' stance or a cutscene has the hands. Never
// without a current interact: no Y reaches the game that the game would not take as its
// prompt's. The buttons keep working: nothing here takes Y from the player.
//
// hand_interact.txt (any order, case does not matter):
//   probe              log the interacts near Jin and what a grip would do; presses nothing
//                      unless `press` is there too
//   press              with probe: press as well
//   off                nothing (as with no file)
//   nograb nopush nopray notouch nowater   leave that gesture out
//   pad                the button instead of the game's SetState
//   pushall            push works on any current interact, not only doors
//   Y | B | A | X | RT the game's button (Y)
//   reach <cm>         5 to 100 (35)          pushreach <cm>   5 to 150 (45)
//   speed <cm/s>       20 to 500 (80)         prayreach <cm>   50 to 2000 (400)
//   prayhold <s>       0.1 to 3 (0.5)         most <s>         0.5 to 20 (8)
//   touchreach <cm>    5 to 60 (20)           touchhold <s>    0.1 to 2 (0.3)
//   waterdepth <cm>    40 to 180 (95)         waterreach <cm>  50 to 1000 (300)
//   waterhold <s>      0.1 to 3 (0.4)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "game/AutoTraverse.h"

namespace tsv::handinteract {

inline constexpr const char* kName = "hand interact";
inline constexpr int kMostTargets = 16;
inline constexpr uint64_t kMinPressMs = 150;   // a quick grip still presses this long
inline constexpr uint64_t kPushMs = 250;       // a push's tap
inline constexpr uint64_t kCooldownMs = 400;   // after a release, before the next press
inline constexpr uint64_t kPushCooldownMs = 1500;

// What the research found in build v1053.9.1110.1020 (static; HandInteractGame.cpp uses these,
// hand_interact_selftest checks them against the exe).
namespace game {
// The notifier: CInteract's vtable slot 62 (+0x1F0), OnStateChanged(interact, old state). It
// reads the new state at +0x5E0 and posts InteractActivate..Complete (events 0x6F..0x75).
inline constexpr uint32_t kNotifierRva = 0x6AE4A0;
inline constexpr const char* kNotifierPattern =
    "48 89 5C 24 08 48 89 7C 24 10 55 48 8D 6C 24 A9 48 81 EC C0 00 00 00 33 FF 48 8B D9 83 FA "
    "FF 75";
inline constexpr uint32_t kStateReadAt = 0x71;  // in it: mov eax, [rbx+0x5E0]
inline constexpr uint8_t kStateRead[] = {0x8B, 0x83, 0xE0, 0x05, 0x00, 0x00};
// SetState(interact, state): every change goes through it, then the notifier.
inline constexpr uint32_t kSetStateRva = 0x6B02F0;
inline constexpr uint32_t kInteractVtable = 0x11405C8;  // CInteract's
inline constexpr uintptr_t kState = 0x5E0;
inline constexpr uintptr_t kSize = 0x620;     // a CInteract's size (its class record)
inline constexpr uintptr_t kMatrix = 0x150;   // the world matrix (rows, then the place at +0x30)
inline constexpr uintptr_t kLocal = 0x120;    // the place, when not attached
inline constexpr uintptr_t kParent = 0x38;    // what it is attached to
inline constexpr uintptr_t kUser = 0x5B0;     // the pawn using it (approach and after)
// Class ids: each class's vtable slot 8 is `mov eax, id; ret`. Names: the array at
// +0x17BCBC0, entry id + 0x11C.
inline constexpr int kInteractClass = 0xCE;
inline constexpr int kPromptSiteClass = 0xCD;
inline constexpr int kDoorClass = 0x16;
inline constexpr uint32_t kClassNames = 0x17BCBC0;
inline constexpr int kNameShift = 0x11C;
}  // namespace game

// The game's interact states (CInteract +0x5E0; SetState +0x6B02F0, the notifier +0x6AE4A0).
// 0, 3 and 5 post no event of their own; their names are guesses from where they fall.
inline const char* StateName(int state) {
    switch (state) {
        case -1: return "off";
        case 0: return "active";
        case 1: return "CURRENT";
        case 2: return "approach";
        case 3: return "ready";
        case 4: return "begin";
        case 5: return "in use";
        case 6: return "cancel";
        case 7: return "complete";
        default: return "?";
    }
}

enum class Button : uint8_t { Y, B, A, X, RT };

inline const char* ButtonName(Button b) {
    switch (b) {
        case Button::Y: return "Y";
        case Button::B: return "B";
        case Button::A: return "A";
        case Button::X: return "X";
        case Button::RT: return "RT";
    }
    return "?";
}

struct Config {
    bool on = false;      // the file is there and not "off"
    bool probe = false;   // log the targets and what a grip would do
    bool press = true;    // false: decide and log, press nothing (probe without `press`)
    bool grab = true;
    bool push = true;
    bool pray = true;
    bool pushAll = false;
    bool touch = true;
    bool water = true;
    bool direct = true;   // the game's SetState (false: `pad`, the button)
    Button button = Button::RT;  // the game's `Use` (Interaction.h PromptRules)
    float reach = 35.0f;       // cm, hand to the target, for the grab
    float pushReach = 45.0f;   // cm, for the push
    float speed = 80.0f;       // cm/s forward, for the push
    float prayReach = 400.0f;  // cm, Jin to the current interact, for the prayer
    float prayHold = 0.5f;     // s with the palms together
    float most = 8.0f;         // s, the longest hold
    float touchReach = 20.0f;  // cm, the hand to the target, for the touch
    float touchHold = 0.3f;    // s
    float waterDepth = 95.0f;  // cm under the head, for the water
    float waterReach = 300.0f; // cm, Jin to the current interact
    float waterHold = 0.4f;    // s

    bool operator==(const Config& o) const {
        return on == o.on && probe == o.probe && press == o.press && grab == o.grab &&
               push == o.push && pray == o.pray && pushAll == o.pushAll && touch == o.touch &&
               water == o.water && direct == o.direct && button == o.button &&
               reach == o.reach && pushReach == o.pushReach && speed == o.speed &&
               prayReach == o.prayReach && prayHold == o.prayHold && most == o.most &&
               touchReach == o.touchReach && touchHold == o.touchHold &&
               waterDepth == o.waterDepth && waterReach == o.waterReach && waterHold == o.waterHold;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// hand_interact.txt's text. An unknown word is skipped; a number out of range keeps the default.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) return c;
    c.on = true;
    bool pressWord = false;
    std::istringstream in(text);
    std::string word;
    const auto number = [&](float lo, float hi, float* out) {
        std::streampos at = in.tellg();
        std::string next;
        if (!(in >> next)) return;
        char* end = nullptr;
        const float v = std::strtof(next.c_str(), &end);
        if (end == next.c_str() || *end != '\0') {
            in.clear();
            in.seekg(at);  // not a number: the next word
            return;
        }
        if (std::isfinite(v) && v >= lo && v <= hi) *out = v;
    };
    while (in >> word) {
        const std::string w = Lower(word);
        if (w == "off") c.on = false;
        else if (w == "probe") c.probe = true;
        else if (w == "press") pressWord = true;
        else if (w == "nograb") c.grab = false;
        else if (w == "nopush") c.push = false;
        else if (w == "nopray") c.pray = false;
        else if (w == "pushall") c.pushAll = true;
        else if (w == "notouch") c.touch = false;
        else if (w == "nowater") c.water = false;
        else if (w == "pad") c.direct = false;
        else if (w == "touchreach") number(5.0f, 60.0f, &c.touchReach);
        else if (w == "touchhold") number(0.1f, 2.0f, &c.touchHold);
        else if (w == "waterdepth") number(40.0f, 180.0f, &c.waterDepth);
        else if (w == "waterreach") number(50.0f, 1000.0f, &c.waterReach);
        else if (w == "waterhold") number(0.1f, 3.0f, &c.waterHold);
        else if (w == "y") c.button = Button::Y;
        else if (w == "b") c.button = Button::B;
        else if (w == "a") c.button = Button::A;
        else if (w == "x") c.button = Button::X;
        else if (w == "rt") c.button = Button::RT;
        else if (w == "reach") number(5.0f, 100.0f, &c.reach);
        else if (w == "pushreach") number(5.0f, 150.0f, &c.pushReach);
        else if (w == "speed") number(20.0f, 500.0f, &c.speed);
        else if (w == "prayreach") number(50.0f, 2000.0f, &c.prayReach);
        else if (w == "prayhold") number(0.1f, 3.0f, &c.prayHold);
        else if (w == "most") number(0.5f, 20.0f, &c.most);
    }
    c.press = !c.probe || pressWord;
    if (!c.on) c.probe = false;
    return c;
}

inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        std::snprintf(out, size, "off: the game's buttons only");
        return;
    }
    std::snprintf(out, size,
                  "ON%s%s: %s; grab %s (%.0f cm), push %s (%.0f cm, %.0f cm/s, %s), pray %s "
                  "(%.0f cm from Jin, %.1f s), touch %s (%.0f cm, %.1f s), water %s (%.0f cm "
                  "down, %.0f cm from Jin, %.1f s); held at most %.1f s",
                  c.probe ? ", probe" : "", c.press ? "" : " (logs only: presses nothing)",
                  c.direct ? "the game's SetState, else the button" : ButtonName(c.button),
                  c.grab ? "on" : "off", c.reach, c.push ? "on" : "off",
                  c.pushReach, c.speed, c.pushAll ? "any interact" : "doors", c.pray ? "on" : "off",
                  c.prayReach, c.prayHold, c.touch ? "on" : "off", c.touchReach, c.touchHold,
                  c.water ? "on" : "off", c.waterDepth, c.waterReach, c.waterHold, c.most);
}

// --- What the hands are near ------------------------------------------------------------------

struct Target {
    uintptr_t id = 0;     // the CInteract
    int state = -1;
    bool door = false;    // a CDoor in its owner chain
    float hand[2] = {-1.0f, -1.0f};  // cm from each hand (its nearest point), -1 not known
    float jin = -1.0f;    // cm from Jin, -1 when no place of it could be read
    float toward[2] = {0.0f, 0.0f};  // the way from Jin to it (level, unit), with jin >= 0
    autotraverse::Facts facts;       // what it is (auto_traverse.txt)
};

struct Scene {
    bool known = false;
    int count = 0;
    Target t[kMostTargets];  // the placed ones nearest Jin first, then the ones with no place
    // Jin, from his root between camera updates (auto_traverse.txt).
    bool jinKnown = false;
    float facing[2] = {1.0f, 0.0f};   // his forward (level, unit)
    float velocity[2] = {0.0f, 0.0f}; // cm/s, level: his own step and the room walk
};

// The game's current one (state 1); with several, the nearest to Jin. -1 none.
inline int Current(const Scene& s) {
    int best = -1;
    for (int i = 0; i < s.count && i < kMostTargets; ++i) {
        if (s.t[i].state != 1) continue;
        if (best < 0 || (s.t[i].jin >= 0.0f && (s.t[best].jin < 0.0f || s.t[i].jin < s.t[best].jin))) {
            best = i;
        }
    }
    return best;
}

// The target nearest that hand (any state but off), -1 none known.
inline int NearestTo(const Scene& s, int side) {
    int best = -1;
    for (int i = 0; i < s.count && i < kMostTargets; ++i) {
        const float d = s.t[i].hand[side];
        if (s.t[i].state < 0 || !(d >= 0.0f)) continue;
        if (best < 0 || d < s.t[best].hand[side]) best = i;
    }
    return best;
}

struct Input {
    uint64_t now = 0;  // ms
    Scene scene;
    bool grip[2] = {false, false};   // the player's own grip, pressed
    bool open[2] = {false, false};   // grip and trigger let go
    bool busy[2] = {false, false};   // the hand holds the sword, a gadget, the bow, the reins
    float other[2] = {-1.0f, -1.0f}; // cm to his own nearest thing the grip would take, -1 none
    float forward[2] = {0.0f, 0.0f}; // cm/s, the hand away from the head (level)
    bool palms = false;              // together at the chest, nothing pressed
    float low[2] = {-1.0f, -1.0f};   // cm the hand is under the head (-1 not known)
    uint8_t allowed = 0x1F;          // the gestures the current prompt takes (walkup::kPray..)
    bool swordOut = false;           // drawn or moving
    bool bowUp = false;
    bool riding = false;
    bool fight = false;
    bool blocked = false;            // a menu, the hand signs' stance, a cutscene
};

// Why a grip with that hand would (not) press.
enum class Why {
    Press,
    NoTarget,    // no interact within reach
    GrabOff,
    Busy,
    Elsewhere,   // nearer the hilt, the scabbard or a gadget
    SwordOut,
    BowUp,
    Riding,
    Fight,
    Blocked,
    NotCurrent,  // the one in reach is not the game's prompt
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Press: return "presses";
        case Why::NoTarget: return "no interact in reach";
        case Why::GrabOff: return "nograb";
        case Why::Busy: return "the hand holds something";
        case Why::Elsewhere: return "nearer his own hilt, scabbard or a gadget";
        case Why::SwordOut: return "the sword is out (Y is the heavy attack)";
        case Why::BowUp: return "the bow is up";
        case Why::Riding: return "riding";
        case Why::Fight: return "a fight is on";
        case Why::Blocked: return "a menu, the stance or a cutscene has the hands";
        case Why::NotCurrent: return "not the game's current interact (no prompt for it)";
    }
    return "";
}

// The gates every gesture shares. Why::Press when none holds.
inline Why Gates(const Input& in) {
    if (in.blocked) return Why::Blocked;
    if (in.swordOut) return Why::SwordOut;
    if (in.bowUp) return Why::BowUp;
    if (in.riding) return Why::Riding;
    if (in.fight) return Why::Fight;
    return Why::Press;
}

// What a grip with `side` would do now; *target and *distance the interact in reach.
inline Why GrabWould(const Config& c, const Input& in, int side, int* target, float* distance) {
    *target = -1;
    *distance = -1.0f;
    const int closest = NearestTo(in.scene, side);
    if (closest < 0 || !(in.scene.t[closest].hand[side] <= c.reach)) return Why::NoTarget;
    *target = closest;
    *distance = in.scene.t[closest].hand[side];
    if (!c.grab) return Why::GrabOff;
    if (in.busy[side]) return Why::Busy;
    if (in.other[side] >= 0.0f && in.other[side] < *distance) return Why::Elsewhere;
    const Why gate = Gates(in);
    if (gate != Why::Press) return gate;
    if (Current(in.scene) != closest) return Why::NotCurrent;
    return Why::Press;
}

enum class Gesture { None, Grab, Push, Pray, Touch, Water };

inline const char* GestureName(Gesture g) {
    switch (g) {
        case Gesture::None: return "none";
        case Gesture::Grab: return "grab";
        case Gesture::Push: return "push";
        case Gesture::Pray: return "prayer";
        case Gesture::Touch: return "touch";
        case Gesture::Water: return "hand in the water";
    }
    return "";
}

// The bits of walkup::Row::gestures (Walkup.h kPray, kTouch, kGrab, kWater, kPush).
inline constexpr uint8_t kAllowPray = 1, kAllowTouch = 2, kAllowGrab = 4, kAllowWater = 8,
                         kAllowPush = 16;

enum class Event {
    None,
    Press,     // the button goes down
    Release,   // and up (Output::held s)
    Refused,   // a grip at an interact that is not pressed (Output::why)
    Dry,       // would press, but `probe` without `press`
};

struct Output {
    bool press = false;      // the button down this update
    Button button = Button::RT;  // the game's `Use` (Interaction.h PromptRules)
    Gesture gesture = Gesture::None;
    Event event = Event::None;
    int side = -1;           // the hand (-1 both: the prayer)
    uintptr_t target = 0;
    float distance = -1.0f;
    Why why = Why::Press;
    float held = 0.0f;       // s, with Release
    bool takeGrip[2] = {false, false};  // the grip goes to the game as nothing
    bool inReach[2] = {false, false};   // the hand just came within reach of the current one
    bool direct = false;     // with Press: start it by the game's SetState (the button only if not there)
};

class Machine {
public:
    Output Update(const Config& c, const Input& in) {
        Output out;
        out.button = c.button;
        const bool enabled = c.on;
        const int current = Current(in.scene);
        // The tick: a hand that comes within reach of the current one.
        for (int side = 0; side < 2; ++side) {
            const bool inReach = enabled && current >= 0 &&
                                 in.scene.t[current].hand[side] >= 0.0f &&
                                 in.scene.t[current].hand[side] <= c.reach;
            out.inReach[side] = inReach && !inReach_[side];
            inReach_[side] = inReach;
        }
        // The grips taken for a grab stay taken until let go.
        for (int side = 0; side < 2; ++side) {
            if (!in.grip[side]) gripTaken_[side] = false;
        }
        if (!enabled) {
            if (gesture_ != Gesture::None) out = Finish(in.now, out);
            Remember(c, in);
            return out;
        }
        if (gesture_ != Gesture::None) {
            bool keep = false;
            const uint64_t heldMs = in.now - start_;
            const bool withinMost = static_cast<float>(heldMs) < c.most * 1000.0f;
            const bool gates = Gates(in) == Why::Press;
            switch (gesture_) {
                case Gesture::Grab:
                    keep = withinMost && (in.grip[side_] || heldMs < kMinPressMs) &&
                           (gates || heldMs < kMinPressMs);
                    break;
                case Gesture::Push:
                case Gesture::Touch:
                case Gesture::Water: keep = heldMs < kPushMs; break;
                case Gesture::Pray: keep = withinMost && in.palms && gates; break;
                case Gesture::None: break;
            }
            if (keep) {
                out.press = true;
                out.gesture = gesture_;
                out.side = side_;
                out.target = target_;
            } else {
                out = Finish(in.now, out);
            }
        } else {
            out = Start(c, in, out, current);
        }
        for (int side = 0; side < 2; ++side) out.takeGrip[side] = gripTaken_[side];
        Remember(c, in);
        return out;
    }

    Gesture gesture() const { return gesture_; }

private:
    Output Finish(uint64_t now, Output out) {
        out.event = Event::Release;
        out.gesture = gesture_;
        out.side = side_;
        out.target = target_;
        out.held = static_cast<float>(now - start_) / 1000.0f;
        out.press = false;
        gesture_ = Gesture::None;
        quietUntil_ = now + (out.gesture == Gesture::Grab || out.gesture == Gesture::Pray
                                 ? kCooldownMs
                                 : kPushCooldownMs);
        return out;
    }

    Output Begin(const Config& c, const Input& in, Output out, Gesture g, int side, int target,
                 float distance) {
        out.gesture = g;
        out.side = side;
        out.target = in.scene.t[target].id;
        out.distance = distance;
        if (!c.press) {
            out.event = Event::Dry;
            quietUntil_ = in.now + (g == Gesture::Grab || g == Gesture::Pray ? kCooldownMs
                                                                             : kPushCooldownMs);
            return out;
        }
        out.event = Event::Press;
        out.press = true;
        gesture_ = g;
        side_ = side;
        target_ = out.target;
        start_ = in.now;
        if (g == Gesture::Grab) gripTaken_[side] = true;
        out.direct = c.direct;
        return out;
    }

    Output Start(const Config& c, const Input& in, Output out, int current) {
        const bool quiet = in.now < quietUntil_;
        // The grab, on a grip's press.
        for (int side = 0; side < 2; ++side) {
            if (!in.grip[side] || wasGrip_[side]) continue;
            int target = -1;
            float distance = -1.0f;
            const Why why = GrabWould(c, in, side, &target, &distance);
            if (why == Why::NoTarget || why == Why::GrabOff) continue;
            if (why == Why::Press && !(in.allowed & kAllowGrab)) continue;
            if (why != Why::Press) {
                out.event = Event::Refused;
                out.gesture = Gesture::Grab;
                out.side = side;
                out.target = in.scene.t[target].id;
                out.distance = distance;
                out.why = why;
                return out;
            }
            if (quiet) continue;
            return Begin(c, in, out, Gesture::Grab, side, target, distance);
        }
        const bool gates = Gates(in) == Why::Press;
        // The push: an open hand speeding forward at a door's current interact.
        if (c.push && gates && current >= 0 && (in.allowed & kAllowPush) &&
            (in.scene.t[current].door || c.pushAll) && in.now >= quietUntil_) {
            for (int side = 0; side < 2; ++side) {
                const float d = in.scene.t[current].hand[side];
                const bool fast = in.forward[side] >= c.speed;
                const bool rising = fast && !wasFast_[side];
                if (in.open[side] && !in.busy[side] && rising && d >= 0.0f && d <= c.pushReach) {
                    return Begin(c, in, out, Gesture::Push, side, current, d);
                }
            }
        }
        // The prayer: palms together, held.
        const bool prayNow = c.pray && gates && in.palms && current >= 0 &&
                             (in.allowed & kAllowPray) &&
                             in.scene.t[current].jin >= 0.0f &&
                             in.scene.t[current].jin <= c.prayReach && !in.busy[0] && !in.busy[1];
        if (!prayNow) {
            palmsSince_ = 0;
        } else {
            if (palmsSince_ == 0) palmsSince_ = in.now;
            if (!quiet && static_cast<float>(in.now - palmsSince_) >= c.prayHold * 1000.0f &&
                !prayedThisClasp_) {
                prayedThisClasp_ = true;
                return Begin(c, in, out, Gesture::Pray, -1, current, in.scene.t[current].jin);
            }
        }
        // The touch: a hand with no grip held on the current one.
        for (int side = 0; side < 2; ++side) {
            const float d = current >= 0 ? in.scene.t[current].hand[side] : -1.0f;
            const bool touching = c.touch && gates && current >= 0 && (in.allowed & kAllowTouch) &&
                                  !in.grip[side] && !in.busy[side] && d >= 0.0f && d <= c.touchReach;
            if (!touching) {
                touchSince_[side] = 0;
                touched_[side] = false;
                continue;
            }
            if (touchSince_[side] == 0) touchSince_[side] = in.now;
            if (!quiet && in.now >= quietUntil_ && !touched_[side] &&
                static_cast<float>(in.now - touchSince_[side]) >= c.touchHold * 1000.0f) {
                touched_[side] = true;
                return Begin(c, in, out, Gesture::Touch, side, current, d);
            }
        }
        // The water: a hand reached down beside the current one.
        for (int side = 0; side < 2; ++side) {
            const bool dipping = c.water && gates && current >= 0 && (in.allowed & kAllowWater) &&
                                 !in.busy[side] && in.low[side] >= c.waterDepth &&
                                 in.scene.t[current].jin >= 0.0f &&
                                 in.scene.t[current].jin <= c.waterReach;
            if (!dipping) {
                waterSince_[side] = 0;
                dipped_[side] = false;
                continue;
            }
            if (waterSince_[side] == 0) waterSince_[side] = in.now;
            if (!quiet && in.now >= quietUntil_ && !dipped_[side] &&
                static_cast<float>(in.now - waterSince_[side]) >= c.waterHold * 1000.0f) {
                dipped_[side] = true;
                return Begin(c, in, out, Gesture::Water, side, current, in.scene.t[current].jin);
            }
        }
        return out;
    }

    void Remember(const Config& c, const Input& in) {
        for (int side = 0; side < 2; ++side) {
            wasGrip_[side] = in.grip[side];
            wasFast_[side] = in.forward[side] >= c.speed;  // a push needs the hand to slow first
        }
        if (!in.palms) prayedThisClasp_ = false;
    }

    Gesture gesture_ = Gesture::None;
    int side_ = -1;
    uintptr_t target_ = 0;
    uint64_t start_ = 0;
    uint64_t quietUntil_ = 0;
    uint64_t palmsSince_ = 0;
    bool prayedThisClasp_ = false;
    bool wasGrip_[2] = {false, false};
    bool wasFast_[2] = {false, false};
    bool gripTaken_[2] = {false, false};
    bool inReach_[2] = {false, false};
    uint64_t touchSince_[2] = {0, 0};
    bool touched_[2] = {false, false};
    uint64_t waterSince_[2] = {0, 0};
    bool dipped_[2] = {false, false};
};

}  // namespace tsv::handinteract
