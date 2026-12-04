#pragma once

#include <cmath>

#include "game/CalibrationPrompt.h"
#include "game/CameraMath.h"

// The in-headset VR menu, v1 (docs/VR-MENU.md): the owner's "prayer clap" (2026-12-04) opens a
// panel in front of the player with the motion controls guide (the launcher's Controls page,
// render/VrMenuImage.h made from launcher/ControlsTable.h) and a "Settings (coming)" page.
//
// The gesture: both grips and both triggers pressed, the two controllers together (palms
// facing, side by side) in front of the chest, no sword in the hand, no bow up, no gadget or
// reins held, not in a standoff or a cutscene skip, in play; held for 0.3 s, so a grab, a block
// or a two-handed grip never opens it. The same clap closes it, and B. While it is open the
// game gets a neutral pad (the menu button still pauses the game); see Output.
//
// no_vr_menu.txt turns it off (the launcher's "Motion controls guide in game").
//
// Pure: the gesture, the menu's states and tabs, and where the panel goes. xr/HeadTracking.cpp
// runs it on the XR thread and render/VrMenuPanel.cpp draws it. Tested in
// tests/vr_menu_selftest.cpp.
namespace tsv::vrmenu {

// --- The gesture -------------------------------------------------------------------------
//
// Everything in the OpenXR space (metres, Y up, the head looks down -Z): the raw controller
// poses (not reach-scaled) and the head between the eyes.
inline constexpr float kPress = 0.5f;       // a grip or trigger at least this far: pressed
inline constexpr float kRelease = 0.3f;     // all under this: let go (after a clap)
inline constexpr float kApart = 0.12f;      // the controllers at most this far apart
inline constexpr float kSideMin = 0.04f;    // side by side: the right one this much right of the left
inline constexpr float kSideShare = 0.6f;   // and most of their gap across, not up or forward
inline constexpr float kChestDown = 0.30f;  // the chest's middle below the eyes
inline constexpr float kChestUp = 0.15f;    // the hands this far above it at most
inline constexpr float kChestBelow = 0.20f; // and this far below it
inline constexpr float kChestAhead = 0.30f; // in front of the eyes' plane (about 25 cm from the chest)
inline constexpr float kChestBehind = 0.05f;
inline constexpr float kChestSide = 0.15f;  // across from the body's middle
inline constexpr float kHoldS = 0.30f;      // held this long
inline constexpr float kFadeS = 0.15f;      // the panel fades in and out
inline constexpr float kStickFlick = 0.6f;  // the right stick: a tab
inline constexpr float kStickRest = 0.3f;   // back under this before the next

struct Hands {
    bool valid[2] = {false, false};         // left, right
    float at[2][3] = {};                    // the controllers
    bool headValid = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float grip[2] = {};                     // 0 to 1
    float trigger[2] = {};                  // 0 to 1
};

// What makes the hands busy: a clap then is no clap.
struct Busy {
    bool sword = false;     // the katana in the hand, or on its way out or in
    bool bow = false;       // the bow up or drawn
    bool gadget = false;    // a gadget in a hand
    bool reins = false;     // a hand on the reins
    bool standoff = false;  // the game's standoff runs
    bool skip = false;      // a cutscene skip's ring is up
};

// Why there is no clap now (the log says it once when a clap was nearly made).
enum class Why {
    Clap,        // there is one
    Buttons,     // not all four pressed
    Tracking,    // a controller or the head is not tracked
    Apart,       // the controllers too far apart
    Stacked,     // one over or in front of the other (a two-handed grip), not side by side
    NotAtChest,  // not in front of the chest
    Sword,
    Bow,
    Gadget,
    Reins,
    Standoff,
    Skip,
};

inline const char* WhyName(Why why) {
    switch (why) {
        case Why::Clap: return "clap";
        case Why::Buttons: return "not all four pressed";
        case Why::Tracking: return "not tracked";
        case Why::Apart: return "hands apart";
        case Why::Stacked: return "hands stacked, not side by side";
        case Why::NotAtChest: return "not at the chest";
        case Why::Sword: return "sword in hand";
        case Why::Bow: return "bow up";
        case Why::Gadget: return "gadget in hand";
        case Why::Reins: return "on the reins";
        case Why::Standoff: return "standoff";
        case Why::Skip: return "cutscene skip";
        default: return "";
    }
}

inline bool AllPressed(const Hands& h) {
    return h.grip[0] >= kPress && h.grip[1] >= kPress && h.trigger[0] >= kPress &&
           h.trigger[1] >= kPress;
}

inline bool AnyPressed(const Hands& h) {
    return h.grip[0] >= kRelease || h.grip[1] >= kRelease || h.trigger[0] >= kRelease ||
           h.trigger[1] >= kRelease;
}

// The head's level forward and right.
inline void Level(const float headQ[4], float forward[3], float right[3]) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    cameramath::Rotate(headQ, kForward, f);
    float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (!(length > 1.0e-3f)) {  // straight up or down: ahead is -Z
        f[0] = 0.0f;
        f[2] = -1.0f;
        length = 1.0f;
    }
    forward[0] = f[0] / length;
    forward[1] = 0.0f;
    forward[2] = f[2] / length;
    // Right of a forward (x, 0, z) is (-z, 0, x).
    right[0] = -forward[2];
    right[1] = 0.0f;
    right[2] = forward[0];
}

inline float Dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// The hands' shape alone: pressed, tracked, together, side by side, at the chest.
inline Why Shape(const Hands& h) {
    if (!AllPressed(h)) return Why::Buttons;
    if (!h.valid[0] || !h.valid[1] || !h.headValid) return Why::Tracking;
    float gap[3];
    for (int i = 0; i < 3; ++i) gap[i] = h.at[1][i] - h.at[0][i];
    const float apart = std::sqrt(Dot3(gap, gap));
    if (!(apart <= kApart)) return Why::Apart;
    float forward[3], right[3];
    Level(h.headQ, forward, right);
    const float across = Dot3(gap, right);  // the right controller's way right of the left
    if (!(across >= kSideMin) || !(across >= kSideShare * apart)) return Why::Stacked;
    float d[3];
    for (int i = 0; i < 3; ++i) {
        const float middle = 0.5f * (h.at[0][i] + h.at[1][i]);
        d[i] = middle - h.head[i];
    }
    d[1] += kChestDown;  // from the chest's middle
    const float ahead = Dot3(d, forward);
    const float side = Dot3(d, right);
    if (!(ahead <= kChestAhead) || !(ahead >= -kChestBehind) || !(std::fabs(side) <= kChestSide) ||
        !(d[1] <= kChestUp) || !(d[1] >= -kChestBelow)) {
        return Why::NotAtChest;
    }
    return Why::Clap;
}

// The shape, and nothing in the hands.
inline Why Check(const Hands& h, const Busy& busy) {
    const Why shape = Shape(h);
    if (shape != Why::Clap) return shape;
    if (busy.sword) return Why::Sword;
    if (busy.bow) return Why::Bow;
    if (busy.gadget) return Why::Gadget;
    if (busy.reins) return Why::Reins;
    if (busy.standoff) return Why::Standoff;
    if (busy.skip) return Why::Skip;
    return Why::Clap;
}

// The hold: fires once after kHoldS of a clap, then waits until every grip and trigger is
// let go before it can fire again.
class Clap {
public:
    // `ok`: a clap now. `any`: any grip or trigger still pressed. Returns true once it fires.
    bool Update(bool ok, bool any, float dt) {
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;  // a hitch is not a hold
        if (latched_) {
            latched_ = any;
            held_ = 0.0f;
            return false;
        }
        if (!ok) {
            held_ = 0.0f;
            return false;
        }
        held_ += dt;
        if (held_ >= kHoldS) {
            latched_ = true;
            held_ = 0.0f;
            return true;
        }
        return false;
    }
    // Being held, not yet fired.
    bool Building() const { return held_ > 0.0f; }
    // Fired, the hands not let go yet.
    bool Latched() const { return latched_; }
    float held() const { return held_; }
    void Reset() {
        held_ = 0.0f;
        latched_ = false;
    }

private:
    float held_ = 0.0f;
    bool latched_ = false;
};

// --- The menu ----------------------------------------------------------------------------

// The pages: one tab per context of the controls table, then Settings.
inline constexpr int kGuideTabs = 5;  // controls::Context::Count
inline constexpr int kSettingsTab = kGuideTabs;
inline constexpr int kTabs = kGuideTabs + 1;

enum class Event { None, Opened, Closed, Tab };

// What closed it, for the log.
enum class CloseBy { None, Clap, B, Off, LeftPlay };

struct Input {
    float dt = 0.0f;
    bool enabled = true;   // no_vr_menu.txt is not there
    bool inPlay = false;   // the headset shows the game from Jin's eyes
    Hands hands;
    Busy busy;
    bool b = false;        // B held
    float stickX = 0.0f;   // the right stick
};

struct Output {
    Event event = Event::None;
    CloseBy closedBy = CloseBy::None;
    // The game gets a neutral pad (sticks centred, no buttons but the menu button).
    bool blockPad = false;
    // The game gets no grips and no triggers (a clap being made, or not let go yet).
    bool blockHands = false;
    // The game gets no B (it closed the menu, and is still held).
    bool blockB = false;
    Why why = Why::Buttons;  // of the gesture now
};

class Menu {
public:
    Output Update(const Input& in) {
        Output out;
        float dt = in.dt;
        if (!(dt > 0.0f) || dt > 0.5f) dt = 0.0f;
        const bool any = AnyPressed(in.hands);
        // Open, nothing in the hands can be busy: the pad is neutral. Only the shape counts.
        out.why = open_ ? Shape(in.hands) : Check(in.hands, in.busy);
        const bool allowed = in.enabled && in.inPlay;
        const bool fired = clap_.Update(allowed && out.why == Why::Clap, any, dt);
        const bool bPress = in.b && !bWas_;
        bWas_ = in.b;
        if (!open_) {
            if (fired) {
                Open(in);
                out.event = Event::Opened;
            }
        } else if (!in.enabled || !in.inPlay) {
            Close();
            out.event = Event::Closed;
            out.closedBy = !in.enabled ? CloseBy::Off : CloseBy::LeftPlay;
        } else if (fired) {
            Close();
            out.event = Event::Closed;
            out.closedBy = CloseBy::Clap;
        } else if (bPress) {
            Close();
            out.event = Event::Closed;
            out.closedBy = CloseBy::B;
            bHeldAfter_ = true;
        } else {
            // The right stick: a flick changes the tab, round and round.
            if (stickArmed_ && std::fabs(in.stickX) >= kStickFlick) {
                tab_ = (tab_ + (in.stickX > 0.0f ? 1 : kTabs - 1)) % kTabs;
                stickArmed_ = false;
                out.event = Event::Tab;
            } else if (std::fabs(in.stickX) < kStickRest) {
                stickArmed_ = true;
            }
        }
        bHeldAfter_ = bHeldAfter_ && in.b;
        const float step = kFadeS > 0.0f ? dt / kFadeS : 1.0f;
        fade_ = open_ ? std::fmin(1.0f, fade_ + step) : std::fmax(0.0f, fade_ - step);
        out.blockPad = open_;
        out.blockHands = open_ || clap_.Building() || clap_.Latched();
        out.blockB = open_ || bHeldAfter_;
        return out;
    }

    bool open() const { return open_; }
    int tab() const { return tab_; }
    // 0 to 1: the panel is drawn while above 0 (it fades out after closing).
    float alpha() const { return fade_; }
    const prompt::Panel& panel() const { return panel_; }
    const Clap& clap() const { return clap_; }

private:
    void Open(const Input& in) {
        open_ = true;
        stickArmed_ = std::fabs(in.stickX) < kStickRest;
        panel_ = Place(in.hands.head, in.hands.headQ);
    }
    void Close() { open_ = false; }

public:
    // The panel: world-fixed where it was opened, kDistance ahead of the head (level), its
    // middle kBelow under the eyes, facing the head.
    static constexpr float kDistance = 0.80f;
    static constexpr float kBelow = 0.05f;
    static constexpr float kWidth = 0.68f;
    static constexpr float kHeight = kWidth * 896.0f / 1024.0f;  // the pages' shape (VrMenuImage.h)

    static prompt::Panel Place(const float head[3], const float headQ[4]) {
        float forward[3], right[3];
        Level(headQ, forward, right);
        prompt::Panel p;
        for (int i = 0; i < 3; ++i) {
            p.centre[i] = head[i] + forward[i] * kDistance;
            p.right[i] = right[i] * kWidth * 0.5f;
            p.up[i] = 0.0f;
        }
        p.centre[1] = head[1] - kBelow;
        p.up[1] = kHeight * 0.5f;
        return p;
    }

private:
    Clap clap_;
    bool open_ = false;
    int tab_ = 0;
    bool stickArmed_ = true;
    bool bWas_ = false;
    bool bHeldAfter_ = false;
    float fade_ = 0.0f;
    prompt::Panel panel_;
};

// --- The panel's tabs on the image ---------------------------------------------------------

// The chosen tab's box in the panel's uv (0 to 1 across and down), from the image's pixels.
struct TabBox {
    float u0 = 0.0f, u1 = 0.0f, v0 = 0.0f, v1 = 0.0f;
};

inline TabBox TabUv(int left, int right, int top, int bottom, int width, int height) {
    TabBox box;
    box.u0 = static_cast<float>(left) / static_cast<float>(width);
    box.u1 = static_cast<float>(right) / static_cast<float>(width);
    box.v0 = static_cast<float>(top) / static_cast<float>(height);
    box.v1 = static_cast<float>(bottom) / static_cast<float>(height);
    return box;
}

}  // namespace tsv::vrmenu
