#pragma once

#include <atomic>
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
    bool keep = true;          // put back the player's own body crouch (still down) the game
                               // ended with no button; a tap's crouch never (Crouch.h)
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

    // --- The sneaking rebuild for VR (2026-12-16, docs/SNEAK.md "Sneaking in VR") -----------
    // The owner, 2026-12-14: "Rebuild sneaking: detection while crouched, moving quietly, and
    // assassinations from cover." Each multiplies the noticing above (NoticeScaleFor).
    // Quiet movement: standing at a creep (under kCreepSpeed: a slow real walk or a stick creep)
    // counts as sneaking; a sprint (kSprintSpeed and over) is loud.
    float noticeCreep = 0.4f;   // standing at a creep (0.1 to 1)
    float noticeSprint = 1.0f;  // at a sprint (0.1 to 1; 1: the game's own)
    // The player's own body: crouched in the game and the head down by at least `duck_share` of
    // their standing height (kneeling, or flat behind cover), times `notice_duck`.
    float noticeDuck = 0.7f;    // 0.1 to 1
    float duckShare = 0.4f;     // 0.2 to 0.8 of their standing eye height
    // Cover: the game's own hidden stance (its stealthy stance other than the crouch, stance 1:
    // tall grass expected), times `notice_cover`.
    float noticeCover = 0.5f;   // 0.1 to 1
    // The tell: a short, light buzz in both hands when an enemy's awareness of the samurai
    // first passes `tell_at` (0 to 1 of his meter), at most once every kTellGapMs. Out of a
    // fight only. `tell 0`: none.
    bool tell = true;
    float tellAt = 0.25f;       // 0.05 to 0.9
    float tellStrength = 0.25f; // 0.05 to 1
    // Assassinations from cover (the tanto's neck touch, RealHit.cpp TantoLook): armed by the
    // game's crouch or its hidden stance too, not only the player's own 20 cm drop
    // (`cover_assassinate 0`: the player's drop alone, as before), and from behind (Jin within
    // kBehindCone of the middle of his back) the neck may be `behind_reach` cm further.
    bool coverAssassinate = true;
    float behindReach = 10.0f;  // cm, 0 to 30

    // --- The skill tree's stealth skills (2026-12-16, SkillTree.h; docs/JUTSU-TREE.md 3) ------
    // Words of their own so the tree can move them (Kagebashiri, Mimi, Kasumi); the defaults are
    // the numbers before the tree.
    float creepSpeed = 150.0f;  // cm/s: under this a creep (kCreepSpeed; 100 to 250)
    float crouchRun = 1.0f;     // a crouched run's noticing: notice_stand times this (0.5 to 1)
    float tellGapS = 4.0f;      // s at least between two tells (kTellGapMs; 1 to 10)
    // A grace: each enemy's meter for the samurai fills at `grace_scale` for his first `grace` s of
    // noticing (0: none; 0 to 3 s; the scale 0.1 to 1). GraceBook below.
    float graceS = 0.0f;
    float graceScale = 0.5f;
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
        else if (!std::strcmp(name, "notice_creep")) s.noticeCreep = value;
        else if (!std::strcmp(name, "notice_sprint")) s.noticeSprint = value;
        else if (!std::strcmp(name, "notice_duck")) s.noticeDuck = value;
        else if (!std::strcmp(name, "duck_share")) s.duckShare = value;
        else if (!std::strcmp(name, "notice_cover")) s.noticeCover = value;
        else if (!std::strcmp(name, "tell")) s.tell = value != 0.0f;
        else if (!std::strcmp(name, "tell_at")) s.tellAt = value;
        else if (!std::strcmp(name, "tell_strength")) s.tellStrength = value;
        else if (!std::strcmp(name, "cover_assassinate")) s.coverAssassinate = value != 0.0f;
        else if (!std::strcmp(name, "behind_reach")) s.behindReach = value;
        else if (!std::strcmp(name, "creep_speed")) s.creepSpeed = value;
        else if (!std::strcmp(name, "crouch_run")) s.crouchRun = value;
        else if (!std::strcmp(name, "tell_gap")) s.tellGapS = value;
        else if (!std::strcmp(name, "grace")) s.graceS = value;
        else if (!std::strcmp(name, "grace_scale")) s.graceScale = value;
    }
    s.bodyDrop = Clamp(s.bodyDrop, 10.0f, 80.0f);
    s.notice = Clamp(s.notice, 0.1f, 1.0f);
    s.noticeStand = Clamp(s.noticeStand, 0.1f, 1.0f);
    s.noticeRun = Clamp(s.noticeRun, 0.1f, 1.0f);
    s.bodyRatio = s.bodyRatio <= 0.0f ? 0.0f : Clamp(s.bodyRatio, 0.5f, 0.95f);
    s.noticeCreep = Clamp(s.noticeCreep, 0.1f, 1.0f);
    s.noticeSprint = Clamp(s.noticeSprint, 0.1f, 1.0f);
    s.noticeDuck = Clamp(s.noticeDuck, 0.1f, 1.0f);
    s.duckShare = Clamp(s.duckShare, 0.2f, 0.8f);
    s.noticeCover = Clamp(s.noticeCover, 0.1f, 1.0f);
    s.tellAt = Clamp(s.tellAt, 0.05f, 0.9f);
    s.tellStrength = Clamp(s.tellStrength, 0.05f, 1.0f);
    s.behindReach = Clamp(s.behindReach, 0.0f, 30.0f);
    s.creepSpeed = std::isfinite(s.creepSpeed) ? Clamp(s.creepSpeed, 100.0f, 250.0f) : 150.0f;
    s.crouchRun = std::isfinite(s.crouchRun) ? Clamp(s.crouchRun, 0.5f, 1.0f) : 1.0f;
    s.tellGapS = std::isfinite(s.tellGapS) ? Clamp(s.tellGapS, 1.0f, 10.0f) : 4.0f;
    s.graceS = std::isfinite(s.graceS) ? Clamp(s.graceS, 0.0f, 3.0f) : 0.0f;
    s.graceScale = std::isfinite(s.graceScale) ? Clamp(s.graceScale, 0.1f, 1.0f) : 0.5f;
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

// --- Sneaking in VR (2026-12-16): posture, gait and cover --------------------------------------

// His gait from his own speed (the game's step, which follows both the stick and the player's
// real walking: RoomMove.cpp JinSpeed). The game's walk tops out near 280 cm/s, its run is 425,
// its sprint 600 (the crouch probe's speeds, 2026-12-15 logs).
inline constexpr float kCreepSpeed = 150.0f;   // cm/s: under this, a creep (quiet)
inline constexpr float kSprintSpeed = 500.0f;  // cm/s: at or over this, a sprint (loud)

enum class Gait : uint8_t { Unknown, Creep, Walk, Run, Sprint };

// `creep`: sneak.txt's creep_speed (the tree's Kagebashiri raises it).
inline Gait GaitOf(float speed, float creep = kCreepSpeed) {
    if (!std::isfinite(speed) || speed < 0.0f) return Gait::Unknown;
    if (!std::isfinite(creep) || creep <= 0.0f) creep = kCreepSpeed;
    if (speed < creep) return Gait::Creep;
    if (speed < kRunSpeed) return Gait::Walk;
    if (speed < kSprintSpeed) return Gait::Run;
    return Gait::Sprint;
}

inline const char* GaitName(Gait g) {
    switch (g) {
        case Gait::Unknown: return "speed not known";
        case Gait::Creep: return "creeping";
        case Gait::Walk: return "walking";
        case Gait::Run: return "running";
        case Gait::Sprint: return "sprinting";
    }
    return "?";
}

// What the noticing is scaled by, for one image of the samurai.
struct Posture {
    bool crouched = false;  // the game's crouch (Crouch.h Decision's belief)
    bool cover = false;     // the game's hidden stance (Stance below: stance 1)
    float duck = NAN;       // the player's head under their standing height, as a share (0 to 1)
    float speed = NAN;      // his own speed, cm/s
};

struct NoticeWhy {
    float scale = 1.0f;  // the multiplier on the fill (0.05 to 1)
    float base = 1.0f;   // from the posture and the gait alone
    Gait gait = Gait::Unknown;
    bool duck = false;   // notice_duck applied
    bool cover = false;  // notice_cover applied
    float quiet = 1.0f;  // the worn gear's Quiet perk (GearQuiet), applied when under 1
};

inline constexpr float kLeastScale = 0.05f;  // the product never goes under this

// Equipment v2 (perks.txt; docs/MACRO-LOOP.md 4.3): the worn gear's Quiet perk as one multiplier on
// the noticing (Gear.h QuietScale: 1 - the pieces' Quiet, 0.5 to 1), set by the gear's side
// (GearGame.cpp) when the worn pieces change; 1 with no Quiet worn. Any thread.
inline std::atomic<float>& GearQuiet() {
    static std::atomic<float> scale{1.0f};
    return scale;
}

// The noticing's multiplier (SneakNotice.cpp OnRate):
//   crouched: `notice` at a creep or a walk; a crouch-run is as loud as standing (`notice_stand`,
//             times `crouch_run`), a sprint `notice_sprint`;
//   standing: a creep `notice_creep` (quiet movement counts as sneaking), a walk or speed not
//             known `notice_stand`, a run `notice_run`, a sprint `notice_sprint`;
//   then times `notice_duck` when crouched and the player's head is down by `duck_share`, and
//   times `notice_cover` in the game's hidden stance, and times the worn gear's Quiet (GearQuiet,
//   0.5 to 1). Each 0.1 to 1; the product 0.05 to 1.
inline NoticeWhy NoticeScaleFor(const Settings& s, const Posture& p) {
    const auto clean = [](float n) { return std::isfinite(n) ? Clamp(n, 0.1f, 1.0f) : 1.0f; };
    NoticeWhy w;
    w.gait = GaitOf(p.speed, s.creepSpeed);
    if (p.crouched) {
        const float crouchRun = std::isfinite(s.crouchRun) ? Clamp(s.crouchRun, 0.5f, 1.0f) : 1.0f;
        w.base = w.gait == Gait::Sprint ? clean(s.noticeSprint)
                 : w.gait == Gait::Run  ? clean(clean(s.noticeStand) * crouchRun)
                                        : clean(s.notice);
    } else {
        w.base = w.gait == Gait::Creep    ? clean(s.noticeCreep)
                 : w.gait == Gait::Run    ? clean(s.noticeRun)
                 : w.gait == Gait::Sprint ? clean(s.noticeSprint)
                                          : clean(s.noticeStand);
    }
    float scale = w.base;
    w.duck = p.crouched && std::isfinite(p.duck) && p.duck >= Clamp(s.duckShare, 0.2f, 0.8f);
    if (w.duck) scale *= clean(s.noticeDuck);
    w.cover = p.cover;
    if (w.cover) scale *= clean(s.noticeCover);
    const float quiet = GearQuiet().load(std::memory_order_relaxed);
    w.quiet = std::isfinite(quiet) ? Clamp(quiet, 0.5f, 1.0f) : 1.0f;
    scale *= w.quiet;
    w.scale = Clamp(scale, kLeastScale, 1.0f);
    return w;
}

// The game's own stance of the samurai, as its "is the hero stealthy" check reads it [static,
// build v1053.9: +0x8ED760, called by +0x8E8CC0 which +0x8E8C80 wraps, the check whose yes
// multiplies the sight rate by STEALTHY_TARGET_AWARENESS_BUILDUP_MULTIPLIER]: the hero skill's
// movement-set key first (10AC0C 3 standing, 75E153B 0, 26D1B3AB5 1, F50C99EF28 2 crouched,
// 11ED39 4), else with controller mode 1 its stance field (+0x660), else 3. The game counts
// stances 1 and 2 as stealthy. 2 is the crouch (crouch_direct asks it); 1 is its other stealthy
// stance, never seen in the logs up to 2026-12-15: tall grass is expected [inferred, to be seen
// live: `sneak: the game's hidden stance` in the log while in tall grass].
inline constexpr uint64_t kHiddenSetKey = 0x26D1B3AB5ull;

inline int GameStance(uint64_t setKey, int ctlMode, int stanceField) {
    switch (setKey) {
        case 0x10AC0Cull: return 3;
        case 0x75E153Bull: return 0;
        case kHiddenSetKey: return 1;
        case 0xF50C99EF28ull: return 2;
        case 0x11ED39ull: return 4;
        default: break;
    }
    if (ctlMode == 1) return stanceField;
    return 3;
}

inline bool HiddenStance(int stance) { return stance == 1; }

// The crouch in tall grass [static, build v1053.9; logs 2026-12-16; tall grass from the owner's
// report]. The game's crouch (stance 2) has more than one movement set. The hero's set key for a
// stance (+0x8EF7C0, and the same choice in the hero skill's update at +0x905772) gives, for
// stance 2 only:
//   - A748B53156AB6F34 (speeds 0/0/341) when the hero is concealed: +0x691AE0 (a value of the
//     hero's query at +0xA90 over 75), or his tag 0x97, or a zone flag (kind 0xD, bit 23);
//   - A748B5313DB02CDF when [skill+0xAD4] is set (not seen in a log yet);
//   - else the stance table at +0x1215620: F50C99EF28.
// The logs of 2026-12-16 09:59:42 and 10:08:28: crouch-running into tall grass, the set became
// A748B53156AB6F34 with his hips at 62 to 70 cm at 332 to 349 cm/s. The game's stealthy check
// (+0x8ED760) does not list these keys, so in controller mode 1 it reads the stance field (2,
// crouched): GameStance above stays the game's own. The game's crouch in tall grass is cover.
inline constexpr uint64_t kGrassCrouchKey = 0xA748B53156AB6F34ull;
inline constexpr uint64_t kCrouchOtherKey = 0xA748B5313DB02CDFull;

// Cover for the noticing and the tanto (`notice_cover`, AssassinArmedBy's `hidden`): the game's
// hidden stance (1), or its crouch in tall grass (the set kGrassCrouchKey).
inline bool InCover(int stance, uint64_t setKey) {
    return HiddenStance(stance) || setKey == kGrassCrouchKey;
}

inline const char* CoverName(int stance, uint64_t setKey) {
    if (setKey == kGrassCrouchKey) return "the game's crouch in tall grass";
    if (HiddenStance(stance)) return "the game's hidden stance";
    return "no cover";
}

// The tell: a meter for the samurai first passing `at` (SneakNotice.cpp), felt at most once in
// kTellGapMs, and never in a fight (every meter is full there, and the fight has its own sting).
inline constexpr uint64_t kTellGapMs = 4000;

// `gapMs`: sneak.txt's tell_gap (the tree's Mimi shortens it).
inline bool TellNow(bool on, bool fight, uint64_t now, uint64_t lastMs, uint64_t gapMs = kTellGapMs) {
    return on && !fight && (lastMs == 0 || now < lastMs || now - lastMs >= gapMs);
}

inline uint64_t TellGapMs(const Settings& s) {
    const float g = std::isfinite(s.tellGapS) ? Clamp(s.tellGapS, 1.0f, 10.0f) : 4.0f;
    return static_cast<uint64_t>(g * 1000.0f + 0.5f);
}

// --- The grace (the skill tree's Kasumi, 2026-12-16) -----------------------------------------
// Each onlooker's first noticing of the samurai: his meter fills at `grace_scale` for his first
// `grace` s (SneakNotice.cpp OnRate). An onlooker whose meter has not filled for kGraceForgetMs
// starts a new grace when he notices again. A fixed book of kGraceSlots: the one longest quiet is
// taken for a new onlooker. Plain data: the caller keeps it behind its own lock.
inline constexpr int kGraceSlots = 32;
inline constexpr uint64_t kGraceForgetMs = 3000;

class GraceBook {
public:
    // When `who` began noticing (now, if this is his first fill or the first after a quiet).
    uint64_t FirstSeen(uintptr_t who, uint64_t now) {
        int free = -1;
        for (int i = 0; i < kGraceSlots; ++i) {
            Slot& s = slots_[i];
            if (s.who == who && who != 0) {
                if (now < s.last || now - s.last > kGraceForgetMs) s.first = now;
                s.last = now;
                return s.first;
            }
            if (free < 0 || s.who == 0 || (slots_[free].who != 0 && s.last < slots_[free].last)) free = i;
        }
        if (free >= 0) slots_[free] = Slot{who, now, now};
        return now;
    }

private:
    struct Slot {
        uintptr_t who = 0;
        uint64_t first = 0;
        uint64_t last = 0;
    };
    Slot slots_[kGraceSlots];
};

// The grace's multiplier for a fill now, `firstMs` when that onlooker began (1: none).
inline float GraceScale(uint64_t now, uint64_t firstMs, float graceS, float scale) {
    if (!std::isfinite(graceS) || graceS <= 0.0f || now < firstMs) return 1.0f;
    if (static_cast<float>(now - firstMs) >= graceS * 1000.0f) return 1.0f;
    return std::isfinite(scale) ? Clamp(scale, 0.1f, 1.0f) : 1.0f;
}

// Assassinations from cover: the tanto's neck touch is armed when the player's own body is down
// (as before), or with `cover` also the game's crouch or its hidden stance (a player who pressed
// the crouch, or sits, or is in tall grass, need not also kneel).
inline bool AssassinArmedBy(bool playerDown, bool gameCrouched, bool hidden, bool cover) {
    return playerDown || (cover && (gameCrouched || hidden));
}

// From behind (Jin within kBehindCone degrees of the middle of his back: Backstab.h BackAngle,
// 0 straight behind) the neck may be `behind_reach` cm further: the neck is a guess (his feet
// plus 150 cm), and an approach from behind is the one the game's assassination plays best.
inline constexpr float kBehindCone = 70.0f;

inline float BehindExtra(float backAngle, float behindReach) {
    if (!std::isfinite(backAngle) || !std::isfinite(behindReach) || backAngle > kBehindCone) {
        return 0.0f;
    }
    return Clamp(behindReach, 0.0f, 30.0f);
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
