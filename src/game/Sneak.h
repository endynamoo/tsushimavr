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
// What the mod does with the crouch (the one decision: wanted, believed, pressed) is
// game/Crouch.h; this file keeps the hips read, sneak.txt and the noticing.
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

// 2026-12-11 (the owner: "We need the crouch button to work"). The log of 12:27:05-12:27:13: five
// right stick taps at a run, each "the crouch pressed", then "the game's crouch STARTS (hips 76)"
// and "ends (hips 82)" 0.3 s later while he ran on at 318 to 427 cm/s with the stick at 1.00; the
// hips never went to 75 or under, so the read stayed "standing" or "not known" ("R3 tap toggles
// crouch ON/off (not known which)"), and the next tap toggled the wrong way. His hips at a run (82
// to 85) and in a crouch-walk (about 82, 12:22:45-49 at 160 to 250 cm/s) sit between the two
// lines, so the hips alone cannot tell them apart: his own speed (the game's step, before the
// mod's: RoomMove.cpp JinSpeed) can. The game's crouch never moves him at a run's speed.
//   - at or over kRunSpeed: a run or a sprint, never the crouch (a sprint's dip to 73 is no crouch);
// Between the lines (the katana's stance, 76 to 80; a walk; the crouch-walk) stays as it was,
// not firm. 2026-12-14: the crouch-walk band (75 to 86 cm at 40 to 280 cm/s read as the crouch)
// is gone: a standing walk with the katana out sits there too (hips 76 to 84 at 57 to 262 cm/s,
// 14:19:13 to 14:21:11), read "crouch ON" and "off" every second, and the keeper then put back a
// crouch that never was, in a fight (14:22:50). The crouch-walk is now believed from the press
// (Crouch.h Decision), not read.
inline constexpr float kRunSpeed = 330.0f;  // cm/s: at or over this he runs (walk tops ~280)

// What his hips and his speed say: Low the crouch, High standing, Between neither.
enum class HipsSay { Low, High, Between };

inline HipsSay ReadHips(float hips, float speed) {
    const bool known = std::isfinite(speed) && speed >= 0.0f;
    const bool run = known && speed >= kRunSpeed;
    if (run) return HipsSay::High;  // the crouch is never this fast
    if (hips <= kCrouchIn) return HipsSay::Low;
    if (hips > kCrouchOut) return HipsSay::High;
    return HipsSay::Between;
}

class CrouchSense {
public:
    // `hips`: cm over his root; `onFoot`: not riding, in the air, in a finisher, the mod has
    // control; `speed`: his own speed in cm/s (NAN or < 0 not known: the hips alone, as before).
    // Returns whether the game has him crouched.
    bool Update(float hips, bool onFoot, float dt, float speed = NAN) {
        if (!onFoot || !std::isfinite(hips)) {
            pending_ = 0.0f;
            known_ = known_ && onFoot;
            if (!onFoot) crouched_ = false;
            return crouched_;
        }
        if (hips < kRollUnder) {
            pending_ = 0.0f;
            last_ = hips;
            say_ = HipsSay::Between;
            return crouched_;
        }
        last_ = hips;
        say_ = ReadHips(hips, speed);
        const bool low = say_ == HipsSay::Low;
        const bool high = say_ == HipsSay::High;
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
    // With the speed (ReadHips): a run is plainly standing.
    bool firm() const {
        return known_ && std::isfinite(last_) &&
               (crouched_ ? say_ == HipsSay::Low : say_ == HipsSay::High);
    }
    float last() const { return last_; }

private:
    bool crouched_ = false;
    bool known_ = false;
    float pending_ = 0.0f;
    float last_ = NAN;
    HipsSay say_ = HipsSay::Between;
};

// --- sneak.txt --------------------------------------------------------------------------------

struct Settings {
    bool keep = true;          // put back a crouch the game ended with no button (Crouch.h)
    bool body = true;          // the player's own crouch crouches Jin
    float bodyDrop = 25.0f;    // cm the player's head is down for "crouched" (10 to 80)
    // The rate the enemies' awareness of Jin fills, times this while he is crouched (0.1 to 1;
    // 1: the game's own). SneakNotice.cpp, docs/SNEAK.md "The enemies' noticing".
    // 2026-12-11, the owner: "the enemies, they basically auto-detect you. So we need to tune
    // that way down so we can actually sneak around." Lowered from 0.5, and the same fill is now
    // scaled standing too (`notice_stand`) and at a run (`notice_run`, the run is loud).
    float notice = 0.3f;
    float noticeStand = 0.5f;  // standing or walking (0.1 to 1)
    float noticeRun = 0.8f;    // at a run or a sprint (kRunSpeed and over; 0.1 to 1)
    // A crouch tap at a run first lets go of the move stick to end the game's run, then
    // crouches (Crouch.h Presser, bout 230). `run_crouch 0`: the press goes at once.
    bool runCrouch = true;
    // The player's own crouch by their height (2026-12-11, the owner: "to actually be able to
    // physically crouch"): the head at or under this share of the player's standing eye height
    // is "crouched" (0.5 to 0.95; 0 uses body_drop's cm alone). BodyDropFor below.
    float bodyRatio = 0.8f;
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
        else if (!std::strcmp(name, "notice_stand")) s.noticeStand = value;
        else if (!std::strcmp(name, "notice_run")) s.noticeRun = value;
        else if (!std::strcmp(name, "body_ratio")) s.bodyRatio = value;
    }
    s.bodyDrop = Clamp(s.bodyDrop, 10.0f, 80.0f);
    s.notice = Clamp(s.notice, 0.1f, 1.0f);
    s.noticeStand = Clamp(s.noticeStand, 0.1f, 1.0f);
    s.noticeRun = Clamp(s.noticeRun, 0.1f, 1.0f);
    s.bodyRatio = s.bodyRatio <= 0.0f ? 0.0f : Clamp(s.bodyRatio, 0.5f, 0.95f);
    return s;
}

// The cm the player's head must be down for "crouched": (1 - body_ratio) of their standing eye
// height (cm over the floor), within 15 to 80 cm; body_drop when the ratio is 0 or the height is
// not known (not 100 to 230 cm). A 160 cm eye at 0.8: 32 cm down.
inline float BodyDropFor(const Settings& s, float standingEyeCm) {
    if (!(s.bodyRatio > 0.0f) || !std::isfinite(standingEyeCm) || standingEyeCm < 100.0f ||
        standingEyeCm > 230.0f) {
        return s.bodyDrop;
    }
    return Clamp((1.0f - s.bodyRatio) * standingEyeCm, 15.0f, 80.0f);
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

// The multiplier on the rate an onlooker's awareness of Jin fills (SneakNotice.cpp): crouched
// `notice`, at a run `notice_run`, else `notice_stand`. `speed` his own (cm/s, NAN not known: not a
// run). Each within 0.1 to 1 (a bad one is 1: the game's own).
inline float NoticeScale(const Settings& s, bool crouched, float speed) {
    const float n = crouched ? s.notice
                    : (std::isfinite(speed) && speed >= kRunSpeed) ? s.noticeRun
                                                                    : s.noticeStand;
    return std::isfinite(n) ? Clamp(n, 0.1f, 1.0f) : 1.0f;
}

// A detection event for the log: the meter (0 to 1) crosses `line` with this fill.
inline bool Crosses(float meter, float add, float line) {
    return std::isfinite(meter) && std::isfinite(add) && add > 0.0f && meter < line &&
           meter + add >= line;
}

// The keeper's crouch is published each pose of Jin; older than this, it is not trusted (the
// pose stopped: a load, a menu, the view off).
inline constexpr uint64_t kCrouchFreshMs = 500;

inline bool CrouchFresh(bool crouched, uint64_t publishedMs, uint64_t nowMs) {
    return crouched && publishedMs != 0 && nowMs >= publishedMs &&
           nowMs - publishedMs <= kCrouchFreshMs;
}

}  // namespace tsv::sneak
