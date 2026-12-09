#pragma once

// blade_wipe.txt: wiping the blood off the drawn katana with the left hand (the owner,
// 2026-12-04). No game code here, so it can be tested on its own (blade_wipe_selftest).
// docs/BLADE-WIPE.md has what the game does, what is built and the headset test.
//
// With the katana drawn in the right hand, the free hand's TRIGGER (the left; the owner,
// after bout 162) pulled with its palm on the blade (a few cm off its line, past the guard:
// not the hilt) pinches it: the hand snaps to the blade's back, on the side it came from,
// lying along the blade toward the tip, and rides on it wherever the blade goes. The latch is
// magnetic (bout 162: "I kept slipping off"): the player's palm is projected onto the blade's
// line, the shown hand sits on the line there, and it lets go only when the trigger is let go
// or the palm drifts more than Config::drift cm off the blade.
//
// The blood goes GRADUALLY (the owner): each stroke, from back near the guard to
// Config::done of the blade's length, takes some of it, more the faster it is (Removed:
// Config::rate for a fast one), and when the mod's count of it (blood()) reaches 0 the wipe is
// DONE. Bout 234 (2026-12-08, the owner: "the gesture works, but it doesn't clean the blade"):
// the katana's real blood is now taken where the hand passes. Every kStripStep cm the hand
// slides, a strip (stripZ(), stripStrength(): faster takes more) goes to the game as a spot of
// a negative amount there (Gash.h WipeStrip, the way the game's own drying and mud take blood
// off), and DONE asks for the game's own clean, SET_BLOOD_LEVEL 0 on the katana's model
// (Trigger::Clean, the default; GashGame.h QueueClean). The older triggers (the sheathe gesture,
// whose put-away starts with the blood flick: the mod draws the sword again; a tap of D-pad
// right) ask for the clean too, and Jin's arms (the sword arm by Config::right, the left by
// left; never his legs) then follow the game's move for Config::followMs, and glide back in
// kHandBack.
//
// Bout 240 (2026-12-08, the owner: "The katana cleaning gesture cleans the hilt, but it doesn't
// clean the actual blade. It's about 50% done"). The log of that bout and the ones before: every
// take ended CANCELLED ("the hand drifted off the blade", at 46% to 71% of the stroke, 41 to 57 cm
// along, the palm 10 to 15 cm off) or ENDED (the sword left the hand); no stroke ever reached
// DoneAt (62 cm), so there was no STROKE, no DONE and no clean (SET_BLOOD_LEVEL 0) in any log.
// What the hand passed was all that was wiped: the strips ran from Z 18 to 47 cm (12% to 50% of
// the blade: "from Z 21 to 44", "from Z 18 to 47"), each 7 cm wide, at the palm only; the
// katana's blood sits from Z 34 to 80 (33% to 92%), gathered at about 76% (Z 67). So the guard's
// half was wiped and the blood beyond Z 54 never was. And a finished wipe needed several strokes
// all the way to DoneAt: `rate` 0.6 over blood.txt's blade amount 2.5 is 0.24 a stroke, five fast
// ones or up to twenty slow ones.
// Now (all tested in blade_wipe_selftest):
// - A strip covers the hand, not only the palm: one at the palm and one at the fingers
//   (kFingerReach on, toward the tip), so a slide wipes the palm's and the fingers' width.
// - A hand that leaves the blade going toward the tip, past kSweepShare of the stroke, has swept
//   it off the end (the real wipe's motion): the stroke counts as if it reached DoneAt, and the
//   rest of the blade from the hand to the tip is wiped (sweepFrom(), SweepStrips).
// - `full` (the default): one stroke from the guard's half (low at most kFullFrom) to DoneAt, or
//   swept off past kSweepShare, is the whole wipe: DONE and the game's clean of the whole blade.
//   `gradual` keeps the strokes by `rate` (each also sweeping from DoneAt to the tip).
// - A strip takes at least kStripSlow of a fast one's blood, however slow.
//
// The sword's own space (joint 637): +Z goes from the hilt to the tip, its 0 is not the guard
// (HiltAnchor.h). The blade runs from Z 9 (the guard) to 85.6 (the tip: SwordBody.h).
//
// Any blade, either hand (the owner, 2026-12-08: the systems decoupled per weapon). The wipe
// is no longer the katana's in the right hand only: a Blade (its guard and tip along its own
// +Z, from its blood profile, WeaponBlood.h BloodProfile guardZ/tipZ: the katana and the tanto)
// sets every length of it, the katana's numbers below scaled by the blade's length (Scale);
// the hand's own sizes (the palm, the fingers' reach, the strips' spacing, the drift) stay as
// they are. The wiping hand is the OTHER hand, pinching with its trigger (Choose: whichever
// hand holds the blade, the other one free); Grip poses the left or the right hand (its thumb
// the mirror). The Wiper is the same for all.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::bladewipe {

inline constexpr float kGuard = 9.0f;            // the guard, along the sword's Z
inline constexpr float kTip = 85.0f;             // the tip
inline constexpr float kFirst = kGuard + 4.0f;   // the palm must be past this: not the hilt
inline constexpr float kLast = kTip - 6.0f;      // the grip stops short of the tip
inline constexpr float kMinTravel = 12.0f;       // cm of slide a wipe needs at the least
inline constexpr float kReach = 9.0f;            // cm, the palm from the blade's line: takes it
inline constexpr float kLetGoDone = 45.0f;       // cm off, once done (the game's move swings it)
inline constexpr float kPalmAlong = 7.0f;        // the palm's middle from the wrist (SwordBody.h)
inline constexpr float kBack = 1.5f;             // the blade's back from its line (a guess)
inline constexpr float kPalmThick = 2.5f;        // and the palm's middle from that
inline constexpr float kTake = 0.12f;            // s for the hand to glide onto the blade
inline constexpr float kLeave = 0.25f;           // and off it
inline constexpr float kShareUp = 0.2f;          // s for the game's share to come in
inline constexpr float kHandBack = 0.5f;         // and for the arms to come back
inline constexpr float kBuzzLow = 0.08f;         // the light buzz while latched and still
inline constexpr float kBuzzHigh = 0.25f;        // and while sliding fast
inline constexpr float kBuzzSpeed = 40.0f;       // cm/s: fast
inline constexpr float kSpeedSmooth = 0.08f;     // s, the slide's speed smoothed
inline constexpr float kTickStrength = 0.9f;     // the crisp tick when the wipe is done
inline constexpr float kTickTime = 0.05f;        // s
inline constexpr float kStrokeTickLow = 0.15f;   // a stroke's light tick, for a little blood
inline constexpr float kStrokeTickHigh = 0.45f;  // and for a whole stroke's worth (Config::rate)
inline constexpr float kStrokeTickTime = 0.04f;  // s
inline constexpr float kFastSpeed = 120.0f;      // cm/s along the blade: a stroke takes `rate`
inline constexpr float kSlowShare = 0.2f;        // and a slow one at least this share of it
inline constexpr float kStripStep = 3.0f;        // cm the hand slides between the wipe's strips
inline constexpr float kStripSlow = 0.5f;        // a slow strip's strength (bout 240; 0.2 before)
inline constexpr float kFingerReach = 8.0f;      // cm from the palm to the fingers' strip, tipward
inline constexpr float kSweepStep = 6.0f;        // cm between the strips of a sweep to the tip
inline constexpr float kSweepShare = 0.5f;       // of a stroke: leaving tipward past it sweeps it off
inline constexpr float kFullFrom = kGuard + 0.4f * (kTip - kGuard);  // a full stroke starts below
inline constexpr int kMostStrips = 2;            // strips in one update (the palm, the fingers)

// A blade the wipe runs on: its guard and its tip along its own +Z (cm), the frame it is read in
// (the katana's joint 637, the tanto's held frame: both have Z along the blade). The default is
// the katana as the wipe was built for it (bouts 162 to 240).
struct Blade {
    float guard = kGuard;
    float tip = kTip;
};

inline constexpr float kKatanaLength = kTip - kGuard;

// The katana's blade from guard to tip (76 cm), or a blade of at least 8 cm.
inline bool Valid(const Blade& b) {
    return std::isfinite(b.guard) && std::isfinite(b.tip) && b.tip - b.guard >= 8.0f;
}
inline float Length(const Blade& b) { return b.tip - b.guard; }
// How long it is against the katana (1 the katana, about 0.34 the tanto): the blade's lengths
// (where the hilt ends for the palm, where the grip stops short of the tip, the least slide of
// a stroke) go by it; the hand's sizes do not.
inline float Scale(const Blade& b) {
    return Valid(b) ? std::fmax(0.1f, std::fmin(1.5f, Length(b) / kKatanaLength)) : 1.0f;
}
inline float FirstOf(const Blade& b) { return b.guard + (kFirst - kGuard) * Scale(b); }
inline float LastOf(const Blade& b) { return b.tip - (kTip - kLast) * Scale(b); }
inline float MinTravelOf(const Blade& b) { return kMinTravel * Scale(b); }
inline float FullFromOf(const Blade& b) { return b.guard + 0.4f * Length(b); }

// Which blade the free hand wipes, and which hand: a blade (0 the katana, 1 the tanto: the
// order of WeaponBlood.h BladeId) held in one hand (`side` 0 left, 1 right, -1 none), the
// other hand free (no blade, nothing else in it). The katana first when both could be.
struct Choice {
    int blade = -1;   // BladeId's number, -1 none
    int holder = -1;  // the hand that holds it
    int wiper = -1;   // the other hand, whose trigger pinches it
};

inline Choice Choose(int katanaSide, int tantoSide, const bool handFree[2]) {
    Choice c;
    const auto take = [&](int blade, int side) {
        if (c.blade >= 0 || side < 0 || side > 1) return;
        const int other = 1 - side;
        if (!handFree[other] || other == katanaSide || other == tantoSide) return;
        c.blade = blade;
        c.holder = side;
        c.wiper = other;
    };
    take(0, katanaSide);
    take(1, tantoSide);
    return c;
}

// How the game's clean is asked for, when the wipe is done.
enum class Trigger {
    None,     // no clean at the end: the latch, the slide and its strips only
    Clean,    // the game's SET_BLOOD_LEVEL 0 on the katana (bout 234), no game move: the default
    Stow,     // a tap of D-pad right (the first build: on the Xbox pad that only opens the
              // gesture menu, so the game never put the sword away in bout 162)
    Gesture,  // the sheathe gesture: D-pad right held, the right stick pushed right (the
              // game's sheathe on the Xbox pad; after a fight its put-away starts with the flick)
              // and the clean
};

// Whether DONE asks for the game's clean (all but None), and whether a game move follows.
inline bool Cleans(Trigger t) { return t != Trigger::None; }
inline bool Moves(Trigger t) { return t == Trigger::Gesture || t == Trigger::Stow; }

struct Config {
    bool on = false;
    Trigger trigger = Trigger::Clean;  // the sheathe gesture until bout 234
    // Bout 234: every take let go at 10.3 to 10.9 cm off ("the hand drifted off the blade")
    // before a stroke ended, so the wipe never finished: 14 (10 before).
    float drift = 14.0f;       // cm the palm may drift off the blade before it lets go
    float done = 0.7f;         // of the blade's length from the guard: a stroke ends there
    float rate = 0.6f;         // of the blood a fast stroke takes (a slow one kSlowShare of it)
    uint32_t holdMs = 450;     // Gesture: D-pad right held this long
    uint32_t stickMs = 150;    // and the right stick pushed right from this, to the end
    uint32_t followMs = 1200;  // the arms follow the game's move for at most this long
    float right = 0.85f;       // the most of the sword arm that the game's move gets
    float left = 0.0f;         // and of the left arm (0: it stays on the blade)
    bool probe = false;        // logs Jin's action and the sword 10 times a second
    // How much blood a bloody blade carries (blood.txt's `blade`, by default its factor: 2.5):
    // a stroke takes rate / amount of it, so more blood takes more strokes. Not in this file.
    float amount = 1.0f;
    // Bout 240: one full stroke (from the guard's half to DoneAt, or swept off past
    // kSweepShare) cleans the whole blade. `gradual`: by `rate`, stroke by stroke (bout 234).
    bool full = true;
};

inline float Clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }  // NAN: 0

// Where along the sword's Z the wipe is done.
inline float DoneAt(const Config& c, const Blade& b = Blade()) {
    return std::fmin(LastOf(b), b.guard + Length(b) * c.done);
}

// blade_wipe.txt: words on any line, each optional: "clean" (the default), "none", "stow" or
// "gesture" (the trigger), "drift <cm>" (4 to 25, default 14), "done <0-1>" (0.4 to 0.9), "rate <x>" (0.05 to 1),
// "hold <ms>" (150 to 2000),
// "stick <ms>" (0 to hold - 50), "follow <ms>" (200 to 5000), "right <0-1>", "left <0-1>",
// "probe". An empty file is the defaults.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    const auto word = [&text, &at](std::string* out) {
        while (at < text.size() && std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        const size_t from = at;
        while (at < text.size() && !std::strchr(" \t\r\n,;", text[at])) {
            ++at;
        }
        *out = text.substr(from, at - from);
        return !out->empty();
    };
    const auto number = [&word](float* out) {
        std::string w;
        if (!word(&w)) {
            return false;
        }
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (end == w.c_str() || !std::isfinite(v)) {
            return false;
        }
        *out = v;
        return true;
    };
    const auto limit = [](float v, float lo, float hi) { return std::fmax(lo, std::fmin(hi, v)); };
    std::string w;
    while (word(&w)) {
        float v = 0.0f;
        if (w == "none") {
            c.trigger = Trigger::None;
        } else if (w == "clean") {
            c.trigger = Trigger::Clean;
        } else if (w == "stow") {
            c.trigger = Trigger::Stow;
        } else if (w == "gesture") {
            c.trigger = Trigger::Gesture;
        } else if (w == "probe") {
            c.probe = true;
        } else if (w == "gradual") {
            c.full = false;
        } else if (w == "full") {
            c.full = true;
        } else if (w == "drift" && number(&v)) {
            c.drift = limit(v, 4.0f, 25.0f);
        } else if (w == "done" && number(&v)) {
            c.done = limit(v, 0.4f, 0.9f);
        } else if (w == "rate" && number(&v)) {
            c.rate = limit(v, 0.05f, 1.0f);
        } else if (w == "hold" && number(&v)) {
            c.holdMs = static_cast<uint32_t>(limit(v, 150.0f, 2000.0f));
        } else if (w == "stick" && number(&v)) {
            c.stickMs = static_cast<uint32_t>(limit(v, 0.0f, 1950.0f));
        } else if (w == "follow" && number(&v)) {
            c.followMs = static_cast<uint32_t>(limit(v, 200.0f, 5000.0f));
        } else if (w == "right" && number(&v)) {
            c.right = Clamp01(v);
        } else if (w == "left" && number(&v)) {
            c.left = Clamp01(v);
        }
    }
    if (c.stickMs + 50 > c.holdMs) {
        c.stickMs = c.holdMs - 50;  // the stick is pushed while D-pad right is still held
    }
    return c;
}

inline const char* TriggerName(Trigger t) {
    return t == Trigger::Gesture ? "the sheathe gesture (D-pad right held, right stick right) and "
                                   "SET_BLOOD_LEVEL 0 on the katana"
           : t == Trigger::Stow  ? "a tap of D-pad right and SET_BLOOD_LEVEL 0 on the katana"
           : t == Trigger::Clean ? "SET_BLOOD_LEVEL 0 on the katana (no game move)"
                                 : "none (the strips only)";
}

// A strip's strength (0 to 1) by the hand's speed along the blade (cm/s): 1 at kFastSpeed or
// faster, down to kStripSlow for a slow slide (bout 240: where the hand passes, it wipes).
inline float StripStrength(float speed) {
    if (!std::isfinite(speed) || speed <= 0.0f) return kStripSlow;
    return std::fmax(kStripSlow, std::fmin(1.0f, speed / kFastSpeed));
}

// The strips of a sweep from `from` along the sword's Z to the tip, every kSweepStep cm, the
// last at the tip (bout 240): `out` gets at most `most`. None for a NAN `from` or one past it.
inline int SweepStrips(float from, float* out, int most, const Blade& b = Blade()) {
    if (!std::isfinite(from) || from > b.tip || most <= 0) return 0;
    int n = 0;
    float z = std::fmax(from, b.guard);
    for (; z < b.tip && n < most; z += kSweepStep) out[n++] = z;
    if (n < most && (n == 0 || out[n - 1] < b.tip - 1.0e-3f)) out[n++] = b.tip;
    return n;
}

// The middle of a palm, from its hand (model space): kPalmAlong along the fingers.
inline void PalmOf(const nativearms::HandTarget& hand, float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = hand.wrist[k] + hand.fingers[k] * kPalmAlong;
    }
}

// Where the palm's middle sits on the blade, in the sword's space: on its back, on `side`
// (+1 the sword's +Y, -1 its -Y), `slide` along it.
inline void PalmPlace(float slide, float side, float out[3]) {
    out[0] = 0.0f;
    out[1] = (side < 0.0f ? -1.0f : 1.0f) * (kBack + kPalmThick);
    out[2] = slide;
}

// The free hand pinching the blade, in the same space as `sword`: its palm on the blade's
// back (on `side`), its fingers along the blade toward the tip and curled a little over it,
// the thumb on the far flat. `right`: the right hand (its thumb is +Z where the left's is -Z,
// BONE-MAP.md: the mirror). False for a sword that is not rigid.
inline bool Grip(const float sword[16], float slide, float side, nativearms::HandTarget* out,
                 bool right = false) {
    if (!nativesword::Rigid(sword) || !std::isfinite(slide) || !std::isfinite(side)) {
        return false;
    }
    const float s = side < 0.0f ? -1.0f : 1.0f;
    float fingers[3] = {0.0f, -s * 0.3f, 0.954f};
    float palm[3] = {0.0f, -s, 0.0f};  // the way the palm faces: onto the back
    if (!nativearms::Normalize(fingers)) {
        return false;
    }
    const float along = nativearms::Dot(palm, fingers);
    for (int k = 0; k < 3; ++k) {
        palm[k] -= fingers[k] * along;
    }
    if (!nativearms::Normalize(palm)) {
        return false;
    }
    // The left hand's joint: X the fingers, Y the palm, and its thumb is -Z (BONE-MAP.md).
    // The right's: -X the fingers, -Y the palm, its thumb +Z: the same Z, the other way.
    float z[3], thumb[3];
    nativearms::Cross(fingers, palm, z);
    for (int k = 0; k < 3; ++k) {
        thumb[k] = right ? z[k] : -z[k];
    }
    float place[3], wrist[3];
    PalmPlace(slide, s, place);
    for (int k = 0; k < 3; ++k) {
        wrist[k] = place[k] - fingers[k] * kPalmAlong;
    }
    nativedraw::ToModel(wrist, sword, out->wrist);
    for (int k = 0; k < 3; ++k) {
        out->fingers[k] = fingers[0] * sword[k] + fingers[1] * sword[4 + k] +
                          fingers[2] * sword[8 + k];
        out->thumb[k] = thumb[0] * sword[k] + thumb[1] * sword[4 + k] + thumb[2] * sword[8 + k];
    }
    return nativearms::Normalize(out->fingers) && nativearms::Normalize(out->thumb);
}

// How much of an arm the player keeps: `control` (the climbs', rolls' and finishers') less
// the wipe's share of it.
inline float ArmControl(float control, float share) {
    return std::fmax(0.0f, std::fmin(1.0f, control)) * (1.0f - Clamp01(share));
}

// The palm projected onto the blade: how far it is off the blade (cm), its distance from the
// blade's line and how far it is past either end of the blade together. NAN palm: huge.
inline float OffBlade(const float palm[3], const Blade& b = Blade()) {
    if (!std::isfinite(palm[0]) || !std::isfinite(palm[1]) || !std::isfinite(palm[2])) {
        return 1.0e9f;
    }
    const float past = std::fmax(0.0f, std::fmax(b.guard - palm[2], palm[2] - b.tip));
    return std::hypot(palm[0], palm[1], past);
}

// Where the palm's projection lands on the part of the blade the hand may hold.
inline float Project(const float palm[3], const Blade& b = Blade()) {
    return std::fmax(FirstOf(b), std::fmin(LastOf(b), palm[2]));
}

// How much blood one stroke takes (0 to rate), by its speed along the blade (cm/s): `rate`
// for a stroke of kFastSpeed or faster, down to kSlowShare of it for a slow one. So with the
// default rate 0.6 a fast wipe cleans in two strokes, a slow one in four to seven.
// With more blood on the blade (Config::amount above 1) a stroke takes that much less of it.
inline float Removed(float speed, float rate, float amount = 1.0f) {
    const float r = Clamp01(rate) / (std::isfinite(amount) && amount > 1.0f ? amount : 1.0f);
    if (!std::isfinite(speed) || speed <= 0.0f) {
        return r * kSlowShare;
    }
    return r * std::fmax(kSlowShare, std::fmin(1.0f, speed / kFastSpeed));
}

enum class State { Idle, Latched, Done };
// Stroke: a stroke took some blood (stroke()); Finished: the last of it, the wipe is DONE.
enum class Event { None, Took, Stroke, Finished, Cancelled };

inline const char* StateName(State s) {
    switch (s) {
        case State::Idle: return "idle";
        case State::Latched: return "latched";
        case State::Done: return "done";
    }
    return "?";
}

struct Input {
    bool allowed = false;  // a blade drawn in one hand, the other free, no game move, no standoff
    bool pinch = false;    // the free hand's trigger
    float palm[3] = {NAN, NAN, NAN};  // the player's free palm, in the blade's space
    float dt = 0.0f;
    Blade blade;           // the blade's guard and tip (the katana by default)
};

class Wiper {
public:
    Event Update(const Input& in, const Config& config) {
        const bool pressed = in.pinch && !was_;
        was_ = in.pinch;
        const float dt = in.dt > 0.0f && in.dt < 0.5f ? in.dt : 0.0f;  // not NAN
        if (Valid(in.blade)) blade_ = in.blade;
        const Blade& b = blade_;
        const float off = OffBlade(in.palm, b);
        const float doneAt = DoneAt(config, b);
        Event event = Event::None;
        why_ = nullptr;
        stripZ_ = NAN;
        stripCount_ = 0;
        sweepFrom_ = NAN;
        tick_ = std::fmax(0.0f, tick_ - dt);
        if (!in.allowed || !config.on) {
            if (state_ == State::Latched) {
                event = Event::Cancelled;
                why_ = !config.on ? "switched off" : "no longer allowed";
            }
            Leave();
        } else if (state_ == State::Idle) {
            if (pressed && off <= kReach && in.palm[2] >= FirstOf(b) &&
                in.palm[2] <= doneAt - MinTravelOf(b)) {
                state_ = State::Latched;
                side_ = in.palm[1] < 0.0f ? -1.0f : 1.0f;
                slide_ = low_ = in.palm[2];
                stripFrom_ = slide_;
                armed_ = true;
                strokeTime_ = 0.0f;
                speed_ = 0.0f;
                elapsed_ = 0.0f;
                away_ = off;
                lastMove_ = 0.0f;
                fullStroke_ = false;
                event = Event::Took;
            }
        } else {
            away_ = off;
            const float limit =
                state_ == State::Done ? std::fmax(config.drift, kLetGoDone) : config.drift;
            if (!in.pinch || away_ > limit) {
                // Bout 240: off the blade toward the tip, past kSweepShare of the stroke: it
                // swept the blood off the end (the stroke counts), else a cancel.
                const bool tracked = std::isfinite(in.palm[0] + in.palm[1] + in.palm[2]);
                if (state_ == State::Latched && tracked && armed_ && lastMove_ > 0.0f &&
                    slide_ - low_ >= MinTravelOf(b) && progress(config) >= kSweepShare) {
                    sweepFrom_ = slide_;
                    event = EndStroke(config, slide_);
                    why_ = !in.pinch ? "let go sweeping off the tip"
                                     : "swept off the blade toward the tip";
                } else if (state_ == State::Latched) {
                    event = Event::Cancelled;
                    why_ = !in.pinch ? "let go" : "the hand drifted off the blade";
                }
                Leave();
            } else if (state_ == State::Latched) {
                // Magnetic: the hand sits where the palm projects onto the blade, whatever
                // its drift (up to the limit), both ways along it.
                const float to = Project(in.palm, b);
                if (dt > 0.0f) {
                    const float speed = std::fabs(to - slide_) / dt;
                    speed_ += (speed - speed_) * (1.0f - std::exp(-dt / kSpeedSmooth));
                }
                if (std::fabs(to - slide_) > 1.0e-3f) lastMove_ = to - slide_;
                slide_ = to;
                elapsed_ += dt;
                // Bout 234: a strip of the real blood every kStripStep cm the hand slides,
                // either way along the blade.
                // Bout 240: one at the palm and one at the fingers (tipward).
                if (std::fabs(to - stripFrom_) >= kStripStep) {
                    stripZ_ = to;
                    stripZs_[0] = to;
                    stripZs_[1] = std::fmin(b.tip, to + kFingerReach);
                    stripCount_ = kMostStrips;
                    stripStrength_ = StripStrength(speed_);
                    stripFrom_ = to;
                    ++strips_;
                }
                // A stroke: from its lowest point, back near the guard, to doneAt.
                if (!armed_ && to <= doneAt - MinTravelOf(b)) {
                    armed_ = true;
                    low_ = to;
                    strokeTime_ = 0.0f;
                }
                if (armed_) {
                    if (to < low_) {
                        low_ = to;  // still going back: the stroke starts lower
                        strokeTime_ = 0.0f;
                    } else {
                        strokeTime_ += dt;
                    }
                    if (to >= doneAt) {
                        sweepFrom_ = to;  // the fingers carry it on to the tip
                        event = EndStroke(config, to);
                        if (event == Event::Finished) {
                            why_ = config.full && fullStroke_ ? "a full stroke"
                                                              : "the last of the blood";
                        }
                    }
                }
            } else {
                // Done: the hand stays on the blade (where the palm projects) until it lets
                // go, and takes nothing again before that.
                slide_ = Project(in.palm, b);
                elapsed_ += dt;
            }
        }
        if (state_ != State::Latched) {
            speed_ = 0.0f;
        }
        if (state_ != State::Done ||
            elapsed_ * 1000.0f >= static_cast<float>(config.followMs)) {
            following_ = false;
        }
        const bool on = state_ != State::Idle;
        weight_ = on ? std::fmin(1.0f, weight_ + dt / kTake) : std::fmax(0.0f, weight_ - dt / kLeave);
        if (in.dt > 0.5f) {
            weight_ = on ? 1.0f : 0.0f;  // a gap (menu, load): nothing glides
        }
        const float goal = following_ ? 1.0f : 0.0f;
        share_ = goal > share_ ? std::fmin(goal, share_ + dt / kShareUp)
                               : std::fmax(goal, share_ - dt / kHandBack);
        if (in.dt > 0.5f) {
            share_ = goal;
        }
        return event;
    }

    State state() const { return state_; }
    bool holds() const { return state_ != State::Idle; }
    // The blade it last ran on (the katana until an Update with another).
    const Blade& blade() const { return blade_; }
    float slide() const { return slide_; }
    float side() const { return side_; }
    // The blood left on the blade (mod-side, 1 to 0: no blood level of the katana is known).
    float blood() const { return blood_; }
    // The last stroke: how much it took, how fast it was (cm/s), and how many so far.
    float stroke() const { return stroke_; }
    float strokeSpeed() const { return strokeSpeed_; }
    int strokes() const { return strokes_; }
    // This update's strip (bout 234): where along the sword (NAN: none) and how strong (0 to 1),
    // and how many since the take.
    float stripZ() const { return stripZ_; }
    // Bout 240: this update's strips (the palm's and the fingers'), and a sweep from here to the
    // tip (NAN: none; SweepStrips) when a stroke reached DoneAt or swept off the end.
    int stripCount() const { return stripCount_; }
    float stripAt(int i) const { return i >= 0 && i < stripCount_ ? stripZs_[i] : NAN; }
    float sweepFrom() const { return sweepFrom_; }
    // Whether the last stroke was a full one (from the guard's half).
    bool fullStroke() const { return fullStroke_; }
    float stripStrength() const { return stripStrength_; }
    int strips() const { return strips_; }
    // How far this stroke is from its start toward doneAt (0 to 1; 1 once done).
    float progress(const Config& c) const {
        if (state_ == State::Done) {
            return 1.0f;
        }
        if (!armed_) {
            return 0.0f;
        }
        const float span = std::fmax(1.0f, DoneAt(c, blade_) - low_);
        return Clamp01((slide_ - low_) / span);
    }
    float elapsed() const { return elapsed_; }
    float away() const { return away_; }
    float speed() const { return speed_; }
    // How far the hand is on the blade's grip (0 to 1), eased.
    float weight() const { return nativedraw::SmoothStep(0.0f, 1.0f, weight_); }
    // The free hand's controller: a light buzz while latched, stronger the faster it slides.
    float buzz() const {
        return state_ == State::Latched
                   ? kBuzzLow + (kBuzzHigh - kBuzzLow) *
                                    nativedraw::SmoothStep(0.0f, kBuzzSpeed, speed_)
                   : 0.0f;
    }
    // A tick: light for a stroke (by the blood it took), crisp when the wipe is done.
    float tick() const { return tick_ > 0.0f ? tickStrength_ : 0.0f; }
    // How much of the arms the game's move has, before Config::right and left (0 to 1).
    float share() const { return nativedraw::SmoothStep(0.0f, 1.0f, share_); }
    // With no game move (Trigger::None) the arms stay the player's.
    float rightShare(const Config& c) const {
        return Moves(c.trigger) ? share() * Clamp01(c.right) : 0.0f;
    }
    float leftShare(const Config& c) const {
        return Moves(c.trigger) ? share() * Clamp01(c.left) : 0.0f;
    }
    const char* why() const { return why_ ? why_ : ""; }

private:
    // A stroke ends at `to` (DoneAt, or swept off the end): what it took, and DONE when that was
    // the last of the blood, or (`full`) when it was a full one.
    Event EndStroke(const Config& config, float to) {
        armed_ = false;
        strokeSpeed_ = (to - low_) / std::fmax(strokeTime_, 1.0f / 90.0f);
        fullStroke_ = low_ <= FullFromOf(blade_);
        stroke_ = config.full && fullStroke_
                      ? blood_
                      : std::fmin(blood_, Removed(strokeSpeed_, config.rate, config.amount));
        blood_ = std::fmax(0.0f, blood_ - stroke_);
        ++strokes_;
        if (blood_ <= 1.0e-4f) {
            blood_ = 0.0f;
            state_ = State::Done;
            elapsed_ = 0.0f;
            speed_ = 0.0f;
            tick_ = kTickTime;
            tickStrength_ = kTickStrength;
            following_ = true;
            return Event::Finished;
        }
        tick_ = kStrokeTickTime;
        tickStrength_ = kStrokeTickLow + (kStrokeTickHigh - kStrokeTickLow) *
                                             Clamp01(stroke_ / std::fmax(0.05f, config.rate));
        return Event::Stroke;
    }

    void Leave() {
        if (state_ == State::Done) {
            blood_ = 1.0f;  // cleaned: the next fight's blood is a whole one again
            strokes_ = 0;
        }
        state_ = State::Idle;
        strips_ = 0;
    }

    State state_ = State::Idle;
    Blade blade_;
    bool was_ = true;  // a trigger already held takes nothing
    bool armed_ = false;
    bool following_ = false;
    float side_ = 1.0f;
    float slide_ = 0.0f;
    float low_ = 0.0f;
    float strokeTime_ = 0.0f;
    float strokeSpeed_ = 0.0f;
    float stroke_ = 0.0f;
    float stripFrom_ = 0.0f;
    float stripZ_ = NAN;
    float stripZs_[kMostStrips] = {NAN, NAN};
    int stripCount_ = 0;
    float sweepFrom_ = NAN;
    float lastMove_ = 0.0f;
    bool fullStroke_ = false;
    float stripStrength_ = 0.0f;
    int strips_ = 0;
    float blood_ = 1.0f;
    int strokes_ = 0;
    float speed_ = 0.0f;
    float elapsed_ = 0.0f;
    float away_ = 0.0f;
    float weight_ = 0.0f;
    float share_ = 0.0f;
    float tick_ = 0.0f;
    float tickStrength_ = 0.0f;
    const char* why_ = nullptr;
};

}  // namespace tsv::bladewipe
