#pragma once

#include <cmath>
#include <cstdlib>
#include <string>

#include "game/CalibrationPrompt.h"
#include "game/CameraMath.h"

// The in-headset VR menu, v1 (docs/VR-MENU.md): a panel in front of the player with the motion
// controls guide (the launcher's Controls page, render/VrMenuImage.h made from
// launcher/ControlsTable.h) and a "Settings (coming)" page.
//
// The gesture, the owner's "prayer clap" (2026-12-04): both grips and both triggers pressed, the
// two controllers together (palms facing, side by side) in front of the chest, no sword in the
// hand, no bow up, no gadget or reins held, not in a standoff or a cutscene skip, in play; held
// for 0.3 s, so a grab, a block or a two-handed grip never opens it. Since the hand signs
// (2026-12-07, game/HandSigns.h) the clap is the seal stance's and no longer opens the menu
// (Input::clapOpens, false in the game); while the menu is open the same clap still closes it,
// and B. While it is open the game gets a neutral pad (the menu button still pauses the game);
// see Output.
//
// Pointing: while it is open, either hand's index finger casts a ray (its aim pose); a dot
// where it meets the panel, the tab or Close button under it lit, and that hand's trigger
// clicks it (let go first: the clap's own pull never clicks). The right stick and B still work.
//
// no_vr_menu.txt turns it off (the launcher's "Motion controls guide in game").
//
// The first opening (docs/FIRST-RUN-PLAN.md step 2): on a game start whose
// tsushimavr_state.txt has no guide_seen=1, the guide opens by itself on the Movement tab once
// the prologue is behind the player (20 minutes of play in all, kept across starts: FirstOpen)
// and after 5 s of continuous play in this start, with a strip over the panel: "This guide opens
// by itself once. The launcher's Controls page has it any time." and an "Understood" button
// (don't show it again; one word a button, InGameMenu.h OneWord). Closed without it, it opens again at the next game start; clicked, guide_seen=1 is
// saved and it never opens by itself again. A sign (hand_signs.txt's "guide" spell) can open it
// on the player's ask (Input::openAsk).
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

// --- Pointing (the owner, 2026-12-04: "let me point from the index finger with either hand,
// so someone can click a button or close it more easily") ------------------------------------

// A box in the panel's uv (0 to 1 across and down), from the image's pixels.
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

inline bool Inside(const TabBox& box, float u, float v) {
    return u >= box.u0 && u <= box.u1 && v >= box.v0 && v <= box.v1;
}

// What can be clicked on the panel: the tabs and the Close button (render/VrMenuImage.h's
// boxes; vrmenupanel::MakeLayout). Empty boxes: nothing.
struct Layout {
    TabBox tabs[kTabs];
    TabBox close;
    TabBox dontShow;  // on the first opening's strip (BannerOf), in the strip's uv
};

// From the image's pixel boxes: kTabs lefts and rights, one top and bottom; the Close box.
inline Layout MakeLayout(const int* tabLeft, const int* tabRight, int tabTop, int tabBottom,
                         int closeLeft, int closeRight, int closeTop, int closeBottom, int width,
                         int height) {
    Layout layout;
    for (int i = 0; i < kTabs; ++i) {
        layout.tabs[i] = TabUv(tabLeft[i], tabRight[i], tabTop, tabBottom, width, height);
    }
    layout.close = TabUv(closeLeft, closeRight, closeTop, closeBottom, width, height);
    return layout;
}

// The pointer's ray: from the index fingertip, along the pointing direction (OpenXR space).
struct Ray {
    bool valid = false;
    float origin[3] = {};
    float dir[3] = {0.0f, 0.0f, -1.0f};  // unit length
};

// The fingertip ahead of the pose's origin along its -Z. The aim pose's origin is at the
// controller's front (about where the index's middle joint is when pointing); the grip pose's
// is the middle of the fist, about 10 cm behind the tip of a straight index.
inline constexpr float kAimTip = 0.04f;
inline constexpr float kGripTip = 0.10f;
inline constexpr float kRayMost = 3.0f;  // the panel further than this along a ray: no hit

// A ray from a pose whose -Z points where the index points (OpenXR's aim pose, and its grip
// pose: "-Z: parallel to the index finger pointing forward"), its origin moved `tip` ahead.
inline Ray RayFromPose(const float position[3], const float orientation[4], float tip) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    Ray ray;
    const float qq = orientation[0] * orientation[0] + orientation[1] * orientation[1] +
                     orientation[2] * orientation[2] + orientation[3] * orientation[3];
    if (!(qq > 0.25f) || !(qq < 4.0f)) {
        return Ray();  // not a turn
    }
    const float qs = 1.0f / std::sqrt(qq);
    const float q[4] = {orientation[0] * qs, orientation[1] * qs, orientation[2] * qs,
                        orientation[3] * qs};
    cameramath::Rotate(q, kForward, ray.dir);
    const float length = std::sqrt(Dot3(ray.dir, ray.dir));
    if (!(length > 1.0e-4f)) {
        return Ray();
    }
    for (int i = 0; i < 3; ++i) {
        ray.dir[i] /= length;
        ray.origin[i] = position[i] + ray.dir[i] * tip;
    }
    ray.valid = true;
    return ray;
}

// Where `ray` meets the panel's plane, in the panel's uv (u across from its left, v down from
// its top), and how far along the ray. False if it misses: parallel, behind the fingertip,
// past kRayMost, or outside the panel.
inline bool HitPanel(const prompt::Panel& panel, const Ray& ray, float* u, float* v,
                     float* distance) {
    if (!ray.valid) return false;
    const float* r = panel.right;
    const float* w = panel.up;
    const float n[3] = {r[1] * w[2] - r[2] * w[1], r[2] * w[0] - r[0] * w[2],
                        r[0] * w[1] - r[1] * w[0]};
    const float facing = Dot3(ray.dir, n);
    if (!(std::fabs(facing) > 1.0e-8f)) return false;
    float toCentre[3];
    for (int i = 0; i < 3; ++i) toCentre[i] = panel.centre[i] - ray.origin[i];
    const float t = Dot3(toCentre, n) / facing;
    if (!(t >= 0.0f) || !(t <= kRayMost)) return false;
    float local[3];
    for (int i = 0; i < 3; ++i) local[i] = ray.origin[i] + ray.dir[i] * t - panel.centre[i];
    const float rr = Dot3(r, r), ww = Dot3(w, w);
    if (!(rr > 0.0f) || !(ww > 0.0f)) return false;
    const float across = Dot3(local, r) / rr;  // -1 left edge, +1 right edge
    const float upward = Dot3(local, w) / ww;  // +1 top edge, -1 bottom edge
    if (!(std::fabs(across) <= 1.0f) || !(std::fabs(upward) <= 1.0f)) return false;
    if (u) *u = 0.5f * (across + 1.0f);
    if (v) *v = 0.5f * (1.0f - upward);
    if (distance) *distance = t;
    return true;
}

// A pointer's ray drawn as a thin strip from the fingertip to `length` along it, turned to
// face `eye`: a Panel whose top edge is at the far end (the dot) and bottom at the fingertip.
inline constexpr float kRayWidth = 0.004f;
inline bool RayStrip(const Ray& ray, float length, const float eye[3], prompt::Panel* strip) {
    if (!ray.valid || !(length > 0.0f) || !strip) return false;
    float middle[3], toEye[3];
    for (int i = 0; i < 3; ++i) {
        middle[i] = ray.origin[i] + ray.dir[i] * (0.5f * length);
        toEye[i] = eye[i] - middle[i];
    }
    const float* d = ray.dir;
    float side[3] = {d[1] * toEye[2] - d[2] * toEye[1], d[2] * toEye[0] - d[0] * toEye[2],
                     d[0] * toEye[1] - d[1] * toEye[0]};
    const float size = std::sqrt(Dot3(side, side));
    if (!(size > 1.0e-6f)) return false;  // looking straight down the ray
    for (int i = 0; i < 3; ++i) {
        strip->centre[i] = middle[i];
        strip->right[i] = side[i] / size * (0.5f * kRayWidth);
        strip->up[i] = d[i] * (0.5f * length);
    }
    return true;
}

enum class Target { None, Tab, Close, DontShow };

// What one hand points at.
struct Aim {
    bool onPanel = false;  // the ray meets the panel: a dot there
    float u = 0.0f, v = 0.0f;
    float distance = 0.0f;  // along the ray, m
    Target target = Target::None;
    int tab = -1;  // Target::Tab: which
    bool banner = false;  // u, v are on the first opening's strip, not the panel
};

// --- The first opening's strip ----------------------------------------------------------
//
// A band of the image (render/VrMenuImage.h kBannerTop, kBannerHeight) drawn as its own quad
// just over the panel's top edge, the panel's width, while the first opening is up.
inline constexpr float kPageRows = 896.0f;   // the page's height in the image, px
inline constexpr float kBannerRows = 96.0f;  // the strip's
inline constexpr float kBannerGapRows = 12.0f;

inline prompt::Panel BannerOf(const prompt::Panel& panel) {
    prompt::Panel strip;
    const float half = kBannerRows / kPageRows;  // its half height, in the panel's
    const float lift = 1.0f + 2.0f * kBannerGapRows / kPageRows + half;
    for (int i = 0; i < 3; ++i) {
        strip.centre[i] = panel.centre[i] + panel.up[i] * lift;
        strip.right[i] = panel.right[i];
        strip.up[i] = panel.up[i] * half;
    }
    return strip;
}

inline bool SameTarget(const Aim& a, const Aim& b) {
    return a.target == b.target && (a.target != Target::Tab || a.tab == b.tab);
}

// The tab or button at (u, v), if any.
inline Target TargetAt(const Layout& layout, float u, float v, int* tab) {
    if (tab) *tab = -1;
    if (Inside(layout.close, u, v)) return Target::Close;
    for (int i = 0; i < kTabs; ++i) {
        if (Inside(layout.tabs[i], u, v)) {
            if (tab) *tab = i;
            return Target::Tab;
        }
    }
    return Target::None;
}

inline Aim AimAt(const prompt::Panel& panel, const Layout& layout, const Ray& ray) {
    Aim aim;
    aim.onPanel = HitPanel(panel, ray, &aim.u, &aim.v, &aim.distance);
    if (aim.onPanel) aim.target = TargetAt(layout, aim.u, aim.v, &aim.tab);
    return aim;
}

// A hand's trigger as a click: it has to be let go (under kRelease) before a pull (kPress or
// more) clicks, so the triggers held in the clap that opened the menu never click, nor does
// a trigger held on.
class Click {
public:
    bool Update(float trigger) {
        if (trigger < kRelease) {
            armed_ = true;
            return false;
        }
        if (armed_ && trigger >= kPress) {
            armed_ = false;
            return true;
        }
        return false;
    }
    // Not armed until the trigger is let go (the menu opens with it pulled).
    void Disarm() { armed_ = false; }
    bool armed() const { return armed_; }

private:
    bool armed_ = false;
};

enum class Event { None, Opened, Closed, Tab };

// What closed it, for the log.
enum class CloseBy { None, Clap, B, Off, LeftPlay, Pointer, DontShow };

struct Input {
    float dt = 0.0f;
    bool enabled = true;   // no_vr_menu.txt is not there
    bool inPlay = false;   // the headset shows the game from Jin's eyes
    Hands hands;
    Busy busy;
    bool b = false;        // B held
    float stickX = 0.0f;   // the right stick
    Ray ray[2];            // each hand's pointer (left, right); the triggers are hands.trigger
    bool openGuide = false;  // open it by itself now, the first opening (FirstOpen fired)
    bool openAsk = false;    // open it now on the player's ask (a hand sign), no strip
    // The clap opens it (the menu's first gesture). False in the game since the hand signs
    // (the clap is the seal stance's); while open, the clap still closes it.
    bool clapOpens = false;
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
    // Pointing: a hand that pulled its trigger on the panel now (-1: none), and a hand whose
    // ray just came onto a tab or button it was not on (a light tick).
    int clickHand = -1;
    bool hoverTick[2] = {false, false};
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
        // Closed, the clap counts only if it may open the menu; it is not the menu's then, and
        // the hands are not kept from the game (the seal stance keeps them itself).
        const bool counts = open_ || in.clapOpens;
        const bool fired = clap_.Update(allowed && counts && out.why == Why::Clap, any, dt);
        const bool bPress = in.b && !bWas_;
        bWas_ = in.b;
        if (!open_) {
            if (fired) {
                Open(in);
                out.event = Event::Opened;
            } else if (in.openGuide && allowed) {
                Open(in);
                tab_ = 0;  // Movement (on foot)
                first_ = true;
                out.event = Event::Opened;
            } else if (in.openAsk && allowed) {
                Open(in);
                out.event = Event::Opened;
                handsHeldAfter_ = any;  // the sign's grips are not the game's until let go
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
            Point(in, &out);
        }
        if (!open_) {
            aim_[0] = aim_[1] = Aim();
        }
        bHeldAfter_ = bHeldAfter_ && in.b;
        handsHeldAfter_ = handsHeldAfter_ && any;
        const float step = kFadeS > 0.0f ? dt / kFadeS : 1.0f;
        fade_ = open_ ? std::fmin(1.0f, fade_ + step) : std::fmax(0.0f, fade_ - step);
        out.blockPad = open_;
        out.blockHands = open_ || clap_.Building() || clap_.Latched() || handsHeldAfter_;
        out.blockB = open_ || bHeldAfter_;
        return out;
    }

    bool open() const { return open_; }
    int tab() const { return tab_; }
    // 0 to 1: the panel is drawn while above 0 (it fades out after closing).
    float alpha() const { return fade_; }
    const prompt::Panel& panel() const { return panel_; }
    const Clap& clap() const { return clap_; }
    // What each hand points at (nothing while closed).
    const Aim& aim(int hand) const { return aim_[hand & 1]; }
    // The first opening (by itself): its strip is drawn over the panel, with Understood (don't show again).
    // It stays set while the panel fades out, until the next opening.
    bool first() const { return first_; }
    // The tabs' and Close's boxes (render/VrMenuImage.h); until set, nothing can be clicked.
    void SetLayout(const Layout& layout) { layout_ = layout; }
    const Layout& layout() const { return layout_; }

private:
    void Open(const Input& in) {
        open_ = true;
        first_ = false;
        stickArmed_ = std::fabs(in.stickX) < kStickRest;
        panel_ = Place(in.hands.head, in.hands.headQ, distance_);
        // The clap's triggers are still pulled: no click until each is let go.
        click_[0].Disarm();
        click_[1].Disarm();
        aim_[0] = aim_[1] = Aim();
    }

    // Each hand's ray: the dot, the tab or button under it, and its trigger's click.
    void Point(const Input& in, Output* out) {
        for (int hand = 0; hand < 2 && open_; ++hand) {
            Aim aim = AimAt(panel_, layout_, in.ray[hand]);
            if (!aim.onPanel && first_) {  // the first opening's strip, over the panel
                Aim strip;
                strip.onPanel =
                    HitPanel(BannerOf(panel_), in.ray[hand], &strip.u, &strip.v, &strip.distance);
                if (strip.onPanel) {
                    strip.banner = true;
                    if (Inside(layout_.dontShow, strip.u, strip.v)) strip.target = Target::DontShow;
                    aim = strip;
                }
            }
            out->hoverTick[hand] = aim.target != Target::None && !SameTarget(aim, aim_[hand]);
            aim_[hand] = aim;
            const bool pulled = click_[hand].Update(in.hands.trigger[hand]);
            if (!pulled || aim.target == Target::None) {
                continue;  // a pull on the page's text, or off the panel: nothing
            }
            out->clickHand = hand;
            if (aim.target == Target::Close || aim.target == Target::DontShow) {
                Close();
                out->event = Event::Closed;
                out->closedBy = aim.target == Target::Close ? CloseBy::Pointer : CloseBy::DontShow;
                handsHeldAfter_ = true;  // the trigger that closed it is not the game's
            } else if (aim.target == Target::Tab && aim.tab >= 0 && aim.tab < kTabs &&
                       aim.tab != tab_) {
                tab_ = aim.tab;
                out->event = Event::Tab;
            }
        }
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
        return Place(head, headQ, kDistance);
    }
    // `distance` m ahead (vr_ui.txt guide_distance, the VR UI rework's R8: 1.1 m, nearer than 1 m
    // strains the eyes), its size and drop under the eyes grown with it, so it fills the same
    // angle as at kDistance; the lasers and the tabs' boxes follow (they are the panel's uv).
    static prompt::Panel Place(const float head[3], const float headQ[4], float distance) {
        if (!(distance >= 0.3f && distance <= 3.0f)) distance = kDistance;
        const float k = distance / kDistance;
        float forward[3], right[3];
        Level(headQ, forward, right);
        prompt::Panel p;
        for (int i = 0; i < 3; ++i) {
            p.centre[i] = head[i] + forward[i] * distance;
            p.right[i] = right[i] * kWidth * k * 0.5f;
            p.up[i] = 0.0f;
        }
        p.centre[1] = head[1] - kBelow * k;
        p.up[1] = kHeight * k * 0.5f;
        return p;
    }
    // The distance the next opening uses (an open panel stays where it is).
    void SetDistance(float distance) { distance_ = distance; }
    float distance() const { return distance_; }

private:
    Clap clap_;
    bool open_ = false;
    bool first_ = false;
    int tab_ = 0;
    bool stickArmed_ = true;
    bool bWas_ = false;
    bool bHeldAfter_ = false;
    bool handsHeldAfter_ = false;
    float fade_ = 0.0f;
    float distance_ = kDistance;
    prompt::Panel panel_;
    Layout layout_;
    Aim aim_[2];
    Click click_[2];
};

// --- The first opening -------------------------------------------------------------------
//
// Once a game start, while tsushimavr_state.txt (the game folder) has no guide_seen=1: once
// the player is past the prologue, and after kFirstWaitS of continuous play in this start (in
// Jin's eyes, no cutscene, no loading or menu camera, no standoff or skip ring), the guide
// opens by itself as soon as the hands are free and the menu is closed. An opening by clap
// first counts too (Shown).
//
// Past the prologue (2026-12-04, the owner: "it should pop up after the whole tutorial"): the
// mod reads no mission, quest or save state of the game, and the game saves during the
// prologue too, so the sign is kPrologueS of play in all (the same play as above, cutscenes
// not counted), added up over game starts in tsushimavr_state.txt (played_s=, kPlayedKey).
// The intro mission (Komoda beach to the duel with Khotun Khan and Jin's waking) is about
// 10 to 15 minutes of such play; 20 minutes is past it for a new player.
inline constexpr float kFirstWaitS = 5.0f;
inline constexpr float kPrologueS = 20.0f * 60.0f;
inline constexpr float kSaveEveryS = 60.0f;  // the play so far is saved this often

class FirstOpen {
public:
    // The play of earlier starts (played_s= in tsushimavr_state.txt).
    void Start(float playedBefore) {
        total_ = playedBefore >= 0.0f && playedBefore < 1.0e7f ? playedBefore : 0.0f;
        saved_ = total_;
    }
    // `seen`: guide_seen=1. `gameplay`: play now (see above). `free`: nothing in the hands and
    // the menu closed. True once, when it should open.
    bool Update(bool seen, bool gameplay, bool free, float dt) {
        if (seen || done_) return false;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;  // a hitch is not play
        if (!gameplay) {
            played_ = 0.0f;
            return false;
        }
        played_ += dt;
        total_ += dt;
        if (total_ < kPrologueS || played_ < kFirstWaitS || !free) return false;
        done_ = true;
        return true;
    }
    // The guide was opened this start (by the clap): it does not open by itself as well.
    void Shown() { done_ = true; }
    // The play in all to save now (kSaveEveryS more since the last save, or it is due to
    // open), else a negative number. Once it is opened the count no longer matters.
    float ToSave() {
        if (total_ - saved_ < kSaveEveryS && !(done_ && total_ > saved_)) return -1.0f;
        saved_ = total_;
        return total_;
    }
    bool done() const { return done_; }
    float played() const { return played_; }
    float total() const { return total_; }
    bool pastPrologue() const { return total_ >= kPrologueS; }

private:
    float played_ = 0.0f;  // continuous, this start
    float total_ = 0.0f;   // in all, over starts
    float saved_ = 0.0f;
    bool done_ = false;
};

// The mod's own state file in the game folder: key=value lines (the uninstaller removes it).
inline constexpr const wchar_t* kStateFile = L"tsushimavr_state.txt";
inline constexpr const char* kGuideSeenKey = "guide_seen";
inline constexpr const char* kPlayedKey = "played_s";  // s of play in all (FirstOpen)

// One line of `text` from `start` (moved past it), without its '\r'.
inline std::string NextLine(const std::string& text, size_t* start) {
    size_t end = text.find('\n', *start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(*start, end - *start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    *start = end + 1;
    return line;
}

// guide_seen=1 on a line of `text`.
inline bool GuideSeenFromText(const std::string& text) {
    const std::string seen = std::string(kGuideSeenKey) + "=1";
    for (size_t at = 0; at < text.size();) {
        if (NextLine(text, &at) == seen) return true;
    }
    return false;
}

// `text` with key=value: any other line of that key dropped, the other lines kept.
inline std::string WithValue(const std::string& text, const char* key, const std::string& value) {
    const std::string prefix = std::string(key) + "=";
    std::string out;
    for (size_t at = 0; at < text.size();) {
        const std::string line = NextLine(text, &at);
        if (!line.empty() && line.compare(0, prefix.size(), prefix) != 0) out += line + "\n";
    }
    return out + prefix + value + "\n";
}

// `text` with guide_seen=1: any other guide_seen line dropped, the other lines kept.
inline std::string WithGuideSeen(const std::string& text) {
    return WithValue(text, kGuideSeenKey, "1");
}

// played_s= of `text`: the s of play in all, 0 when there is none or it is not a number.
inline float PlayedFromText(const std::string& text) {
    const std::string prefix = std::string(kPlayedKey) + "=";
    float played = 0.0f;
    for (size_t at = 0; at < text.size();) {
        const std::string line = NextLine(text, &at);
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        char* end = nullptr;
        const float value = std::strtof(line.c_str() + prefix.size(), &end);
        played = end != line.c_str() + prefix.size() && *end == '\0' && value >= 0.0f &&
                         value < 1.0e7f
                     ? value
                     : 0.0f;
    }
    return played;
}

// `text` with played_s= the whole seconds of `seconds`.
inline std::string WithPlayed(const std::string& text, float seconds) {
    const long whole = seconds > 0.0f && seconds < 1.0e7f ? static_cast<long>(seconds) : 0;
    return WithValue(text, kPlayedKey, std::to_string(whole));
}

}  // namespace tsv::vrmenu
