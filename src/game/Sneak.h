#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Sneaking (docs/SNEAK.md). The owner, 2026-12-04 (bout 174): "It's rough trying to sneak. I hit
// the crouch button, but I still get detected like I'm not crouching. Adjust it so it's easier
// to sneak."
//
// The game's crouch is a toggle on B (Circle) out of a fight; in a fight B is the dodge. The mod
// cannot read the game's crouch flag yet, so it is read from his hips (the game's own pose,
// before the mod's: CameraProbe.cpp PublishHeadOffset): about 95 cm over his root standing, 70
// in the crouch, 24 to 34 in a roll. Until this change the line between the two was 70 cm,
// right where the crouch sits, so the mod saw the crouch start and end several times a second
// (bout 174: "the game's crouch STARTS/ends (hips 70 cm up)") and learnt his "standing" head
// from crouched frames (131 to 137 cm, not 160). CrouchSense has a gap between the two.
//
// The keeper (Keeper) makes the crouch easier to keep:
//   - the player's own crouch (the legs' drop, NativeLegs.h; the tanto's "crouched") crouches
//     Jin too: one B when the player goes down and Jin stands, one more when the player stands
//     up again, if it was the keeper that crouched him;
//   - a crouch that a B began (the player's or the keeper's own) and that ends with no button
//     pressed (not B, A, X, Y, LB, L3, a trigger) is put back with one B: nothing the player
//     asked for stood him up. Only one B began: the hips also dip with no crouch at all (see
//     "Bout 218" at the keeper);
//   - never in a fight (B is the dodge there), never off his feet, riding, climbing or in the
//     game's moves, at most one B a second, and it gives up after 3 tries that did not take.
//
// Header only: tests/sneak_selftest.cpp.
namespace tsv::sneak {

// --- The game's crouch, from his hips -------------------------------------------------------

inline constexpr float kCrouchIn = 80.0f;   // cm over his root: at or under this, crouched
inline constexpr float kCrouchOut = 86.0f;  // over this, standing
inline constexpr float kRollUnder = 40.0f;  // under this: a roll or a landing, the state stays
inline constexpr float kSettle = 0.15f;     // s a new state must last

class CrouchSense {
public:
    // `hips`: cm over his root; `onFoot`: not riding, in the air, in a finisher, the mod has
    // control. Returns whether the game has him crouched.
    bool Update(float hips, bool onFoot, float dt) {
        if (!onFoot || !std::isfinite(hips)) {
            pending_ = 0.0f;
            known_ = known_ && onFoot;
            if (!onFoot) crouched_ = false;
            return crouched_;
        }
        if (hips < kRollUnder) {
            pending_ = 0.0f;
            return crouched_;
        }
        const bool low = hips <= kCrouchIn;
        const bool high = hips > kCrouchOut;
        if (!known_) {
            if (low || high) {
                known_ = true;
                crouched_ = low;
            }
            return crouched_;
        }
        const bool other = crouched_ ? high : low;
        if (!other) {
            pending_ = 0.0f;
            return crouched_;
        }
        pending_ += dt > 0.0f && std::isfinite(dt) ? dt : 0.0f;
        if (pending_ >= kSettle) {
            crouched_ = !crouched_;
            pending_ = 0.0f;
        }
        return crouched_;
    }
    bool crouched() const { return crouched_; }
    bool known() const { return known_; }

private:
    bool crouched_ = false;
    bool known_ = false;
    float pending_ = 0.0f;
};

// --- sneak.txt --------------------------------------------------------------------------------

struct Settings {
    bool keep = true;          // put back a crouch that ended with no button
    bool body = true;          // the player's own crouch crouches Jin
    float bodyDrop = 25.0f;    // cm the player's head is down for "crouched" (10 to 80)
    // The rate the enemies' awareness of Jin fills, times this while he is crouched (0.1 to 1;
    // 1: the game's own). SneakNotice.cpp, docs/SNEAK.md "The enemies' noticing".
    float notice = 0.5f;
};

inline float Clamp(float v, float lo, float hi) { return v >= lo ? (v <= hi ? v : hi) : lo; }

// "name number" lines ('=' or ':' allowed, '#' or ';' a comment). Unknown names are left out.
inline Settings Parse(const std::string& text) {
    Settings s;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        if (std::sscanf(line.c_str(), "%31s %f", name, &value) != 2) continue;
        if (!std::strcmp(name, "keep")) s.keep = value != 0.0f;
        else if (!std::strcmp(name, "body")) s.body = value != 0.0f;
        else if (!std::strcmp(name, "body_drop")) s.bodyDrop = value;
        else if (!std::strcmp(name, "notice")) s.notice = value;
    }
    s.bodyDrop = Clamp(s.bodyDrop, 10.0f, 80.0f);
    s.notice = Clamp(s.notice, 0.1f, 1.0f);
    return s;
}

// --- The enemies' noticing -------------------------------------------------------------------

// The rate (per second) an onlooker's awareness meter of one target fills (the larger of the
// game's sight rate +0x94EAE0 and its other sense's +0x94F0D0, before dt; SneakNotice.cpp),
// scaled by `notice` when the target is Jin and he is crouched. Only a fill: a rate that is
// not above 0 is left alone, and the meter's decay is another path the mod does not touch.
inline float NoticeRate(float rate, float notice, bool crouched, bool jin) {
    if (!crouched || !jin || !std::isfinite(rate) || !(rate > 0.0f)) return rate;
    const float n = std::isfinite(notice) ? Clamp(notice, 0.1f, 1.0f) : 1.0f;
    return rate * n;
}

// The keeper's crouch is published each pose of Jin; older than this, it is not trusted (the
// pose stopped: a load, a menu, the view off).
inline constexpr uint64_t kCrouchFreshMs = 500;

inline bool CrouchFresh(bool crouched, uint64_t publishedMs, uint64_t nowMs) {
    return crouched && publishedMs != 0 && nowMs >= publishedMs &&
           nowMs - publishedMs <= kCrouchFreshMs;
}

// --- The keeper -------------------------------------------------------------------------------

struct Input {
    bool known = false;      // on foot and the crouch read (CrouchSense::known)
    bool crouched = false;   // the game's crouch (CrouchSense)
    float drop = 0.0f;       // cm the player's head is down (the legs' drop)
    bool fight = false;      // the game's fight flag
    float sinceButton = 1e9f;  // s since the last button that may stand him up (B, A, X, Y,
                               // LB, L3, a trigger), whoever pressed it
    float sinceCrouchButton = 1e9f;  // s since B (the game's crouch toggle) last went down for
                                     // the game, whoever pressed it
    float dt = 0.0f;
};

enum class Why { None, Body, BodyUp, Restore };

inline const char* WhyName(Why why) {
    switch (why) {
        case Why::Body: return "the player crouches: Jin crouches too";
        case Why::BodyUp: return "the player stands up: Jin stands too";
        case Why::Restore: return "his crouch ended with no button: put back";
        default: return "nothing";
    }
}

inline constexpr float kButtonQuiet = 0.8f;  // s after a button before the keeper acts
inline constexpr float kBodyHold = 0.3f;     // s the player stays down (or up) before a B
inline constexpr float kRestoreWait = 0.25f; // s standing before a crouch is put back
inline constexpr float kCooldown = 1.0f;     // s between the keeper's B presses
inline constexpr int kMostTries = 3;         // B presses that did not take, then it stops
inline constexpr float kTriesForget = 10.0f; // s of a crouch that held: the tries start again
inline constexpr float kOwnPress = 1.5f;     // s a crouch's end is the keeper's own B
inline constexpr float kCrouchStart = 1.0f;  // s from a B to the crouch read, for "B began it"

// Bout 218, 2026-12-06. The owner: "I was trying to walk and it looked like Jin started dodging
// or crouching and sliding." The keeper did it. Clicking L3 (the sprint) dips his hips to 73 to
// 80 cm, under the crouch line, for one to four seconds while he runs at 500 to 600 cm/s; the
// hips read that as the game's crouch (20:27:26.4, 0.18 s after L3, "crouch ON (hips 73 cm up)").
// When the sprint settled, his hips rose over 86 more than 0.8 s after the L3 click, so the
// crouch "ended with no button", and 0.25 s later the keeper pressed B at a run (20:27:28.585,
// "his crouch ended with no button: put back"): a real crouch at a run, hips 51 to 68. Seven
// such B presses in three minutes; six followed a "crouch" that no B had begun: four sprints
// (read 0.12 to 1.1 s after an L3), a landing (20:27:59.6, hips 57) and his getting up after he
// died (20:28:25.9). The game's crouch is a toggle on B, so a crouch read that no B began is his
// pose (a sprint, a landing, getting up, a slope), not the toggle, and there is nothing to put
// back. In bout 218 a B began each real crouch 0.15 to 0.6 s before it was read (kCrouchStart).

class Keeper {
public:
    // Returns why B should be pressed now, or Why::None.
    Why Update(const Settings& s, const Input& in) {
        const float dt = in.dt > 0.0f && std::isfinite(in.dt) ? in.dt : 0.0f;
        cooldown_ = cooldown_ > dt ? cooldown_ - dt : 0.0f;
        sincePress_ += dt;
        const bool down = std::isfinite(in.drop) && in.drop >= s.bodyDrop;
        const bool up = !(std::isfinite(in.drop) && in.drop >= s.bodyDrop * 0.6f);
        downFor_ = down ? downFor_ + dt : 0.0f;
        upFor_ = up ? upFor_ + dt : 0.0f;
        if (up) veto_ = false;  // the player stood up: the body rule may act again
        if (upFor_ >= kTriesForget * 0.2f) tries_ = 0;  // 2 s up: the tries start again
        if (!in.known || in.fight) {
            // Not ours to touch: forget what the keeper did, keep nothing armed.
            bodyHeld_ = false;
            standingFor_ = 0.0f;
            was_ = in.known && in.crouched;
            if (!was_) byButton_ = false;
            return Why::None;
        }
        // A crouch read begins: did a B begin it (the pad's, or the keeper's own a moment ago)?
        if (in.crouched && !was_) {
            const float sinceB = in.sinceCrouchButton < sincePress_ ? in.sinceCrouchButton
                                                                     : sincePress_;
            byButton_ = sinceB >= 0.0f && sinceB <= kCrouchStart;
        }
        const bool quiet = in.sinceButton >= kButtonQuiet;
        // A button stood him up while the player is down: the player's choice wins until they
        // stand up themselves.
        if (was_ && !in.crouched && !quiet) {
            veto_ = down;
            bodyHeld_ = false;
            restoreArmed_ = false;
        }
        // Ended with no button, and not by the keeper's own B (its stand-up a moment ago). Only
        // a crouch a B began (bout 218: a sprint's dip is no crouch to put back).
        if (was_ && !in.crouched && quiet && s.keep && sincePress_ >= kOwnPress && byButton_) {
            restoreArmed_ = true;
        }
        if (in.crouched) {
            restoreArmed_ = false;
            heldFor_ += dt;
            if (heldFor_ >= kTriesForget) tries_ = 0;
        } else {
            heldFor_ = 0.0f;
        }
        standingFor_ = in.crouched ? 0.0f : standingFor_ + dt;
        was_ = in.crouched;
        if (cooldown_ > 0.0f || !quiet || tries_ >= kMostTries) {
            return Why::None;
        }
        Why why = Why::None;
        if (!in.crouched && s.body && !veto_ && downFor_ >= kBodyHold) {
            why = Why::Body;
            bodyHeld_ = true;
        } else if (in.crouched && bodyHeld_ && upFor_ >= kBodyHold) {
            why = Why::BodyUp;
            bodyHeld_ = false;
        } else if (!in.crouched && restoreArmed_ && standingFor_ >= kRestoreWait) {
            why = Why::Restore;
            restoreArmed_ = false;
        }
        if (why != Why::None) {
            cooldown_ = kCooldown;
            sincePress_ = 0.0f;
            if (why != Why::BodyUp) ++tries_;
        }
        return why;
    }

    int tries() const { return tries_; }
    bool bodyHeld() const { return bodyHeld_; }
    bool gaveUp() const { return tries_ >= kMostTries; }
    bool byButton() const { return byButton_; }  // the crouch read now (or last) began with a B

private:
    bool was_ = false;
    bool bodyHeld_ = false;
    bool veto_ = false;
    bool restoreArmed_ = false;
    bool byButton_ = false;
    float downFor_ = 0.0f;
    float upFor_ = 0.0f;
    float standingFor_ = 0.0f;
    float heldFor_ = 0.0f;
    float cooldown_ = 0.0f;
    float sincePress_ = 1e9f;
    int tries_ = 0;
};

}  // namespace tsv::sneak
