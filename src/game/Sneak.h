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

// Bout 237, 2026-12-08 ("crouch is still broken"). Two things that are not the crouch were read
// as the crouch at 80 cm and 0.15 s:
//   - the game's drawn katana: his stance holds his hips at 76 to 80 with no B at all
//     (12:55:06, the katana drawn, "crouch ON (hips 79)"; 16:29:42 and 16:33:28 "hips 78");
//   - the B's quick dip, 75 -> 68 -> 83 in 0.25 to 0.4 s (16:34:11.6-11.9 with no fight; the
//     same as the dodge in a fight, 16:38:39.3-39.6), which the keeper then "stood up" with one
//     more B (16:34:12.49), which dipped him again.
// The game's crouch holds his hips at 66 to 72 (bouts 174 and 218), so the line is 75 and a crouch
// must last kSettleIn; standing up is still read at kSettle.
inline constexpr float kCrouchIn = 75.0f;   // cm over his root: at or under this, crouched
inline constexpr float kCrouchOut = 86.0f;  // over this, standing
inline constexpr float kRollUnder = 40.0f;  // under this: a roll or a landing, the state stays
inline constexpr float kSettle = 0.15f;     // s standing must last
inline constexpr float kSettleIn = 0.45f;   // s the crouch must last (a dip is 0.25 to 0.4)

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
            last_ = hips;
            return crouched_;
        }
        last_ = hips;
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
        if (pending_ >= (crouched_ ? kSettle : kSettleIn)) {
            crouched_ = !crouched_;
            pending_ = 0.0f;
        }
        return crouched_;
    }
    bool crouched() const { return crouched_; }
    bool known() const { return known_; }
    // The last height says the state plainly: crouched and at or under kCrouchIn, or standing
    // and over kCrouchOut. Between the two (a run's 82 to 85, the katana's stance) the state is
    // only what it was: no B is pressed on it (bout 237: the keeper's "stand up" B at hips 85,
    // 16:34:12.49, crouched him again).
    bool firm() const {
        return known_ && std::isfinite(last_) &&
               (crouched_ ? last_ <= kCrouchIn : last_ > kCrouchOut);
    }
    float last() const { return last_; }

private:
    bool crouched_ = false;
    bool known_ = false;
    float pending_ = 0.0f;
    float last_ = NAN;
};

// --- sneak.txt --------------------------------------------------------------------------------

struct Settings {
    bool keep = true;          // put back a crouch that ended with no button
    bool body = true;          // the player's own crouch crouches Jin
    float bodyDrop = 25.0f;    // cm the player's head is down for "crouched" (10 to 80)
    // The rate the enemies' awareness of Jin fills, times this while he is crouched (0.1 to 1;
    // 1: the game's own). SneakNotice.cpp, docs/SNEAK.md "The enemies' noticing".
    float notice = 0.5f;
    // A crouch tap at a run first lets go of the move stick to end the game's run, then
    // crouches (RunCrouch below, bout 230). `run_crouch 0`: the tap crouches at once, as before.
    bool runCrouch = true;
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
        else if (!std::strcmp(name, "run_crouch")) s.runCrouch = value != 0.0f;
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
    bool firm = true;        // CrouchSense::firm: the hips say it plainly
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
inline constexpr float kBodyHold = 0.3f;     // s the player stays down before a B
inline constexpr float kBodyUpHold = 0.6f;   // s the player stays up before the stand-up B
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
        // A toggle pressed on a reading that is not plain would do the opposite of what it is
        // for (bout 237): wait until the hips say it.
        if (cooldown_ > 0.0f || !quiet || tries_ >= kMostTries || !in.firm) {
            return Why::None;
        }
        Why why = Why::None;
        if (!in.crouched && s.body && !veto_ && downFor_ >= kBodyHold) {
            why = Why::Body;
            bodyHeld_ = true;
        } else if (in.crouched && bodyHeld_ && upFor_ >= kBodyUpHold) {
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

// --- The crouch at a run --------------------------------------------------------------------

// Bout 230, 2026-12-08, 12:08:57-12:09:01. The owner tapped the right stick click (the crouch)
// three times at full stick, running at 436 to 464 cm/s (the game's run, L3). Each time the game
// took the press (the pad object's crouch bit, 4 frames), and 5 to 12 ms later it announced a
// move of Jin's own ("incoming: JIN announces an attack, kind 0"): his hips went to 72 cm for
// 0.28 s and back to 82-91, and he ran on at the same speed ("pace: ... 464 cm/s"). No B from the
// keeper, no other button. At a walk the same press is the crouch, and it holds (2026-12-06).
// So at a run the game makes the crouch press a quick dip of its run and runs on: the run, kept
// while the stick stays out, wins over the crouch. A run ends when the stick is let go.
//
// RunCrouch: a crouch-ON tap at a run lets go of the move stick (only the mod's copy sent to the
// game) until his speed falls to a walk (at least kStopLeast, at most kStopMost), then presses
// the crouch; the stick comes back and the game crouch-walks him. It then watches the crouch
// for kWatch s: held, popped (the game stood him up while he was still fast: one more try with a
// longer stop), or never read. A tap while it waits cancels it (nothing pressed).
//
// Bout 237 (16:34:24.5-27.6): five taps standing still, each taken by the game (Jin's abilities
// asked with reason 117 10 ms later, as for the keeper's B) and none crouched him: "no crouch
// read". A press that left his hips standing the whole watch (over kCrouchOut, so not a crouch
// the hips could not read) is pressed once more, as the keeper's longer B (Retry). Never after a
// read between the lines: that may be a crouch, and a second toggle would stand him up.

inline constexpr float kRunSpeed = 330.0f;   // cm/s: at or over this he runs (walk tops ~280)
inline constexpr float kWalkSpeed = 240.0f;  // cm/s: the run has ended at or under this
inline constexpr float kStopLeast = 0.10f;   // s the stick is let go at least
inline constexpr float kStopMost = 0.40f;    // s at most (the second try: twice)
inline constexpr float kWatch = 1.2f;        // s the crouch is watched after the press

enum class RunCrouchEvent {
    None,
    PressNow,     // press the crouch now (a walk, a toggle off, or off): no stop
    Stopping,     // at a run: the stick let go, the press waits
    PressStopped, // the run has ended (or the stop timed out): press the crouch now
    Held,         // the crouch has held kWatch s
    Popped,       // the game stood him up again while he was fast: pressed again after a stop
    PoppedAgain,  // it popped on the second try too: left as it is
    Ended,        // the crouch ended within kWatch s while he was slow (a button, or the game)
    NotSeen,      // no crouch read within kWatch s
    Cancelled,    // a tap while it waited: nothing pressed
    Retry,        // no crouch, his hips stayed standing: pressed once more, the longer B press
};

inline const char* RunCrouchName(RunCrouchEvent e) {
    switch (e) {
        case RunCrouchEvent::PressNow: return "pressed at once";
        case RunCrouchEvent::Stopping: return "at a run: the stick let go to end the run first";
        case RunCrouchEvent::PressStopped: return "the run ended: the crouch pressed";
        case RunCrouchEvent::Held: return "the crouch HELD";
        case RunCrouchEvent::Popped:
            return "the game stood him up again while he was fast: once more, with a longer stop";
        case RunCrouchEvent::PoppedAgain:
            return "the game stood him up again on the second try too: left as it is";
        case RunCrouchEvent::Ended: return "the crouch ended at a walk (a button, or the game)";
        case RunCrouchEvent::NotSeen: return "no crouch read after the press";
        case RunCrouchEvent::Cancelled: return "a second tap while it waited: nothing pressed";
        case RunCrouchEvent::Retry:
            return "no crouch and his hips stayed standing: once more, as the keeper's B";
        default: return "nothing";
    }
}

class RunCrouch {
public:
    // A crouch tap. `speed`: his speed (cm/s, < 0 not known); `crouched`: CrouchRead (1, 0, -1).
    RunCrouchEvent Tap(bool on, float speed, int crouched) {
        if (step_ == Step::Stopping) {
            step_ = Step::Idle;
            return RunCrouchEvent::Cancelled;
        }
        step_ = Step::Idle;
        again_ = false;
        const bool fast = std::isfinite(speed) && speed >= kRunSpeed;
        if (on && fast && crouched != 1) {
            Begin(kStopMost, false);
            return RunCrouchEvent::Stopping;
        }
        if (crouched == 0) Watch(false);  // a crouch asked: watched for the log
        return RunCrouchEvent::PressNow;
    }

    // Each input update. `blockMove`: the mod's move stick sent as zero now.
    // `hips`: cm over his root (NAN not known), for Retry.
    RunCrouchEvent Update(float dt, float speed, int crouched, bool* blockMove,
                          float hips = NAN) {
        if (blockMove) *blockMove = false;
        dt = dt > 0.0f && std::isfinite(dt) ? dt : 0.0f;
        const bool fast = std::isfinite(speed) && speed >= kRunSpeed;
        if (step_ == Step::Stopping) {
            time_ += dt;
            const bool slow = std::isfinite(speed) && speed >= 0.0f && speed <= kWalkSpeed;
            if ((time_ >= kStopLeast && slow) || time_ >= most_) {
                stopped_ = time_;
                Watch(retried_);
                return RunCrouchEvent::PressStopped;
            }
            if (blockMove) *blockMove = true;
            return RunCrouchEvent::None;
        }
        if (step_ != Step::Watching) return RunCrouchEvent::None;
        time_ += dt;
        at_ = time_;
        standing_ = standing_ && std::isfinite(hips) && hips > kCrouchOut;
        if (crouched == 1) {
            seen_ = true;
            if (time_ >= kWatch) {
                step_ = Step::Idle;
                return RunCrouchEvent::Held;
            }
            return RunCrouchEvent::None;
        }
        if (seen_ && crouched == 0) {
            if (fast && !retried_) {
                Begin(kStopMost * 2.0f, true);
                if (blockMove) *blockMove = true;
                return RunCrouchEvent::Popped;
            }
            step_ = Step::Idle;
            return fast ? RunCrouchEvent::PoppedAgain : RunCrouchEvent::Ended;
        }
        if (time_ >= kWatch) {
            if (!seen_ && standing_ && !again_) {
                const bool retried = retried_;
                Watch(retried);
                again_ = true;
                return RunCrouchEvent::Retry;
            }
            step_ = Step::Idle;
            return RunCrouchEvent::NotSeen;
        }
        return RunCrouchEvent::None;
    }

    bool stopping() const { return step_ == Step::Stopping; }
    bool watching() const { return step_ == Step::Watching; }
    float stopped() const { return stopped_; }  // s the stick was let go before the last press
    float at() const { return at_; }  // s from the press to the last watched event
    bool retried() const { return retried_; }
    bool again() const { return again_; }  // this ask was pressed once more (Retry)

private:
    enum class Step { Idle, Stopping, Watching };
    void Begin(float most, bool retry) {
        step_ = Step::Stopping;
        time_ = 0.0f;
        most_ = most;
        retried_ = retry;
        seen_ = false;
        if (!retry) again_ = false;
    }
    void Watch(bool retried) {
        step_ = Step::Watching;
        time_ = 0.0f;
        seen_ = false;
        retried_ = retried;
        standing_ = true;
    }
    Step step_ = Step::Idle;
    float time_ = 0.0f;
    float most_ = kStopMost;
    float stopped_ = 0.0f;
    float at_ = 0.0f;
    bool retried_ = false;
    bool seen_ = false;
    bool standing_ = true;  // his hips over kCrouchOut all this watch
    bool again_ = false;    // Retry used for this ask
};

}  // namespace tsv::sneak
