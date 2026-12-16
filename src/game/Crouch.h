#pragma once

#include <cmath>
#include <cstdint>

#include "game/Sneak.h"

// The crouch, rebuilt (docs/SNEAK.md "The crouch, one decision"). The owner, 2026-12-14: "We need
// to rebuild sneaking and fix the crouch. Crouch first."
//
// Until now four things pressed the game's crouch toggle, each on its own reading of a crouch
// the mod cannot see (the game's crouch is a toggle on B, and its flag is not found yet, so it
// is guessed from his hips): the right stick click's tap, the keeper's "the player crouches",
// "the player stands up" and "put back", and the run's stop-and-retry. The logs of 2026-12-14:
//   - the hips read "the game's crouch ON" at a walk with the katana out (hips 76 to 84 at 57 to
//     262 cm/s, 14:19:13 to 14:21:11: the crouch-walk band, 75 to 86 cm at 40 to 280 cm/s, is
//     also a standing walk in the katana's stance), and "off" again a moment later;
//   - so the keeper "put back" a crouch that never was, in a fight with the fight flag clear
//     (14:22:50.482, an enemy attacking, the katana in hand): it let go of the move stick for
//     344 ms and pressed B, which the game took as a dodge;
//   - the keeper's three B presses for the player's own crouch at 13:50:57 to 58 each became the
//     katana's dodge asks (reason 117), never a crouch, then it gave up.
//
// Now ONE decision (Decision) says whether Jin should be crouched, from:
//   - the player's own crouch (Body): the head over the floor against the player's standing
//     height (learnt as the highest the head has been lately, so it does not drift down while
//     crouched or after a recenter), with a gap between down and up and a short hold each way;
//   - the tap (the right stick click, or Kage-Kubi's tap with no enemy): it flips what the
//     player sees (the game's crouch as believed); a tap that stands Jin up while the player is
//     down holds until they stand; the player's head rising ends the tap's crouch too;
//   - the player's own B (the game's toggle) and the game's own stand-ups (a button, a sprint,
//     a jump): the game's choice is respected, never fought; only the player's own body, still
//     down, is put back (sneak.txt keep), and presses that do not take leave the game's state;
// and presses the game's toggle only when what is wanted and what the game has differ. What the
// game has is a belief: each press flips it, a plain hips reading (still, or at a run) corrects
// it; it is never flipped by an unexplained reading alone. Never in a fight, with the katana
// drawn (the toggle is the dodge then), riding or in a scene: there the tap is refused, said
// in the log, and the toggle forgotten (the game stands Jin up itself).
//
// The sneaking rebuild reads State (wanted, believed, why) for its detection and quiet moves.
//
// Header only, no game or Windows code: tests/crouch_selftest.cpp.
namespace tsv::crouch {

// --- The player's own crouch ----------------------------------------------------------------

inline constexpr float kEyeLeast = 100.0f;  // cm over the floor: a headset under this is no player
inline constexpr float kEyeMost = 230.0f;
inline constexpr float kRise = 0.5f;        // s: the standing height follows a higher head this fast
inline constexpr float kLowFor = 20.0f;     // s under the standing height before it follows down
inline constexpr float kFall = 10.0f;       // s: then it follows down this slowly
// 2026-12-16 11:40 (the owner: "Crouch is sticky [...] crouching by head height should engage and
// release with a small, symmetric hysteresis"). Was: down at the full drop for 0.25 s, up only
// under 0.6 of it for 0.35 s (a 13 cm band for a 33 cm crouch, and a stand-up held 0.35 s). Now
// one band of kBand cm under the drop, the same hold both ways: down at downCm, up at downCm -
// kBand, each after kHold.
inline constexpr float kBand = 6.0f;   // cm between down and up (3 cm either side of the middle)
inline constexpr float kHold = 0.15f;  // s each way (a nod or a tracking blip is not a crouch)

// Where the standing height comes from (the log says which).
enum class Source : uint8_t { None, Calibrated, HeadTop, LegsDrop, Seated };

inline const char* SourceName(Source src) {
    switch (src) {
        case Source::Calibrated: return "calibration.ini's eye height (the floor agrees)";
        case Source::HeadTop: return "the head's own top (the floor disagrees with calibration.ini)";
        case Source::Seated:
            return "the head's own top, under calibration.ini's: seated (the crouch sized from it)";
        case Source::LegsDrop: return "no floor from the runtime: the legs' drop";
        case Source::None: return "not known";
    }
    return "?";
}

// 2026-12-14 16:18 (the owner: "crouch broke"): the head over the floor read 117 to 123 cm
// standing for a player whose calibration.ini eye height is 166 cm, so "down" was 24 cm. Now the
// size of a crouch is always from calibration.ini (0.8 of 166: 33 cm), and the standing height is
// calibration.ini's whenever the floor's reading agrees with it within kAgree; else the head's own
// top (a floor that is off by a constant still gives the right drop). A recenter starts it again.
inline constexpr float kAgree = 15.0f;  // cm
// 2026-12-15 (the owner: "we support seated play"; v0.3.3 "crouch still broken"). Sized from
// calibration.ini alone, a seated player (the head's top 111 to 124 cm all of 16:14 to 16:32 for a
// 166 cm eye) had to drop the head 33 cm, to about 85 cm over the floor: never reached (no "the
// player CROUCHES" in any log of 2026-12-14). A head top under calibration.ini's by more than
// kAgree is a seated player (or a floor set low): the crouch is sized from that top (0.2 of 120:
// 24 cm), never more than calibration.ini's size. kSeatedLeast keeps a very low top from a tiny
// size (20 cm at 100 cm).
inline constexpr float kSeatedLeast = 100.0f;  // cm

class Body {
public:
    // `eyeCm`: the head over the floor (NAN not known). `legsDrop`: the legs' drop (cm,
    // NativeLegs.h), used only without a floor. `calibratedCm`: calibration.ini's eye height (0 or
    // NAN: not there). Returns whether the player is crouched.
    bool Update(float eyeCm, float legsDrop, const sneak::Settings& s, float dt,
                float calibratedCm = NAN) {
        dt = std::isfinite(dt) && dt > 0.0f ? dt : 0.0f;
        const bool calOk = std::isfinite(calibratedCm) && calibratedCm >= kEyeLeast &&
                           calibratedCm <= kEyeMost;
        float drop = NAN;
        if (std::isfinite(eyeCm) && eyeCm >= 50.0f && eyeCm <= kEyeMost + 50.0f) {
            if (!known_ || eyeCm >= top_) {
                top_ = known_ ? top_ + (eyeCm - top_) * Share(dt, kRise) : eyeCm;
                known_ = true;
                lowFor_ = 0.0f;
            } else {
                lowFor_ += dt;
                if (lowFor_ >= kLowFor) top_ += (eyeCm - top_) * Share(dt, kFall);
            }
            float sizeFrom = standing_;
            if (calOk && std::fabs(top_ - calibratedCm) <= kAgree) {
                standing_ = calibratedCm;
                source_ = Source::Calibrated;
                sizeFrom = calibratedCm;
            } else if (calOk && top_ < calibratedCm - kAgree) {
                standing_ = top_;
                source_ = Source::Seated;
                sizeFrom = top_ > kSeatedLeast ? top_ : kSeatedLeast;
            } else {
                standing_ = top_;
                source_ = Source::HeadTop;
                sizeFrom = calOk ? calibratedCm : standing_;
            }
            downCm_ = sneak::BodyDropFor(s, sizeFrom);
            drop = standing_ - eyeCm;
        } else {
            downCm_ = calOk ? sneak::BodyDropFor(s, calibratedCm) : s.bodyDrop;
            drop = std::isfinite(legsDrop) ? legsDrop : NAN;
            source_ = Source::LegsDrop;
        }
        drop_ = drop;
        const bool down = std::isfinite(drop) && drop >= downCm_;
        const bool up = !(std::isfinite(drop) && drop > UpCm(downCm_));
        downFor_ = down ? downFor_ + dt : 0.0f;
        upFor_ = up ? upFor_ + dt : 0.0f;
        if (!crouched_ && downFor_ >= kHold) crouched_ = true;
        if (crouched_ && upFor_ >= kHold) crouched_ = false;
        return crouched_;
    }
    // A recenter (or a new floor): the head's top is learnt again.
    void Reset() {
        known_ = false;
        crouched_ = false;
        lowFor_ = downFor_ = upFor_ = 0.0f;
    }
    bool crouched() const { return crouched_; }
    float standing() const { return known_ || source_ == Source::Calibrated ? standing_ : NAN; }
    float top() const { return known_ ? top_ : NAN; }
    float drop() const { return drop_; }      // cm down now
    float downCm() const { return downCm_; }        // cm down for "crouched"
    float upCm() const { return UpCm(downCm_); }    // at or under this, up again
    bool byFloor() const { return source_ != Source::LegsDrop; }
    Source source() const { return source_; }

    // Up again at or under kBand less than down (never under half of it: a tiny crouch keeps a
    // band of its own).
    static float UpCm(float down) {
        const float up = down - kBand;
        return up > 0.5f * down ? up : 0.5f * down;
    }

private:
    static float Share(float dt, float time) { return dt / (dt + time); }
    bool known_ = false;
    bool crouched_ = false;
    Source source_ = Source::None;
    float top_ = NAN;
    float standing_ = NAN;
    float lowFor_ = 0.0f;
    float downFor_ = 0.0f;
    float upFor_ = 0.0f;
    float drop_ = NAN;
    float downCm_ = 25.0f;
};

// --- The game's own crouch: its movement set ------------------------------------------------

// 2026-12-15. The crouch probe (CameraProbe.cpp KeepCrouch, MushinLocoGame.h StanceNow) logged the
// hero skill's movement-set key on each change through 2026-12-14. It became F50C99EF28 (speeds
// 0/0/360) within 2 ms of each crouch that took (16:14:32.119, 16:42:39.611) and went back to
// 10AC0C as he stood (16:14:33.765), and it stayed F50C99EF28 while he crouch-ran at 362 to 388
// cm/s with his hips at 74 to 80 (16:42:41.6 to 42.4), which the hips and speed read as
// "standing" (a run's speed is never the crouch, Sneak.h ReadHips): the decision then "put back" a
// crouch the game still had, and that press, a dodge (B), stood him up. The set is the game's own
// state: it is read first; the hips only when the set is not one of these.
inline constexpr uint64_t kCrouchSetKey = 0xF50C99EF28ull;
// 2026-12-16 (the owner, ~10:35: "Tall grass also seems to be physically colliding with Jin,
// popping him out of crouch"). Not a collision: the game's crouch has other sets (Sneak.h
// kGrassCrouchKey, [static] +0x8EF7C0). At 09:59:42.828 and 10:08:28.345 a crouch-run into tall
// grass turned the set to A748B53156AB6F34, which was not a known one, so the hips read it: 62 to
// 70 cm at 332 to 349 cm/s, "standing" (a run's speed is never the crouch, Sneak.h ReadHips). The
// decision said "the game stood Jin up with no button" and put the crouch back: it let go of the
// move stick (he stopped dead, as at a wall) and pressed the toggle, which STOOD HIM UP (the set
// 10AC0C 36 ms later), then crouched him again, then up, three tries. Every crouch set is the
// crouch now; an unknown set reads the stance field the toggle itself reads before the hips.
inline constexpr uint64_t kCrouchSetKeys[] = {kCrouchSetKey, sneak::kGrassCrouchKey,
                                              sneak::kCrouchOtherKey};
// Standing sets seen: 10AC0C (on foot), 75E153B (the katana's walk), 11ED39 (a sprint).
inline constexpr uint64_t kStandSetKeys[] = {0x10AC0Cull, 0x75E153Bull, 0x11ED39ull};

// The game's crouch from its movement-set key: 1 crouched, 0 standing, -1 not one of the known.
inline int ReadSet(uint64_t key) {
    for (uint64_t k : kCrouchSetKeys) {
        if (key == k) return 1;
    }
    for (uint64_t k : kStandSetKeys) {
        if (key == k) return 0;
    }
    return -1;
}

// The set's name for the log.
inline const char* SetName(uint64_t key) {
    switch (key) {
        case kCrouchSetKey: return "the crouch";
        case sneak::kGrassCrouchKey: return "the crouch in tall grass";
        case sneak::kCrouchOtherKey: return "the crouch's other set";
        case 0x10AC0Cull: return "standing";
        case 0x75E153Bull: return "the katana's walk";
        case 0x11ED39ull: return "a sprint";
        default: return "not a known one";
    }
}

// The game's crouch from the hero skill's stance field [skill+0x660], which the game's own toggle
// reads (+0x904AD6: it asks the crouch when the field is not 2, else standing): 2 crouched; the
// other stances (0, 1, 3, 4) standing; anything else not known.
inline int ReadStance(int field) {
    if (field == 2) return 1;
    if (field >= 0 && field <= 4) return 0;
    return -1;
}

enum class ReadBy : uint8_t { None, Set, Hips, Stance };

inline const char* ReadByName(ReadBy r) {
    switch (r) {
        case ReadBy::Set: return "the game's movement set";
        case ReadBy::Stance: return "the game's stance field";
        case ReadBy::Hips: return "his hips";
        case ReadBy::None: return "nothing";
    }
    return "nothing";
}

// The game's crouch for the decision: the set's when it is known, else the stance field's, else
// the hips' (-1 not plain).
inline int GameRead(int setRead, int stanceRead, int hipsRead, ReadBy* by) {
    ReadBy b = ReadBy::None;
    int r = -1;
    if (setRead >= 0) {
        r = setRead;
        b = ReadBy::Set;
    } else if (stanceRead >= 0) {
        r = stanceRead;
        b = ReadBy::Stance;
    } else if (hipsRead >= 0) {
        r = hipsRead;
        b = ReadBy::Hips;
    }
    if (by) *by = b;
    return r;
}

// The set's when it is known, else the hips' (no stance field).
inline int GameRead(int setRead, int hipsRead, ReadBy* by = nullptr) {
    return GameRead(setRead, -1, hipsRead, by);
}

// The crouch in tall grass, counted for a line every 10 s (CameraProbe.cpp KeepCrouch): images in
// it, and how many of them the hips alone would have read as standing (each a "put back" press
// that stood him up before 2026-12-16).
struct GrassTally {
    int images = 0;
    int hipsWouldStand = 0;
    void Add(uint64_t setKey, int hipsRead) {
        if (setKey != sneak::kGrassCrouchKey) return;
        ++images;
        if (hipsRead == 0) ++hipsWouldStand;
    }
    void Reset() { images = hipsWouldStand = 0; }
};

// --- The one decision -----------------------------------------------------------------------

// Why the crouch cannot be pressed now.
enum class Block : uint8_t {
    None,
    Busy,    // in a game move, a finisher or the air: held as it is, pressed after
    Fight,   // the game's fight, or an enemy attacked lately (B is the dodge)
    Katana,  // the katana drawn in the game (B is the dodge)
    Riding,  // on the horse (B dismounts)
    Scene,   // a scripted shot, or 2 s after one
    // The game still has its katana drawn, but the player put it back by hand (NativeDraw.h
    // Sheathed: shown in the scabbard, the game's put-away timer held off). 2026-12-15 08:59:44:
    // the right stick click's tap was refused "the katana is drawn" 44 s after the player had
    // sheathed it (08:59:00 `draw: SHEATHED ... game=1`), and the game kept it drawn until
    // 09:01:37. Now a crouch wanted then asks the game to put its katana away first
    // (vr_input.txt `crouch_putaway`), and is held, not forgotten, until it has (at most
    // kPutAwayMs; then the katana's refusal).
    Sheathing,
};

inline constexpr uint64_t kPutAwayMs = 3000;  // ms: the game's put-away for a crouch, at most

inline const char* BlockName(Block b) {
    switch (b) {
        case Block::None: return "nothing";
        case Block::Busy: return "a game move or the air";
        case Block::Fight: return "a fight (the game's button is the dodge)";
        case Block::Katana: return "the katana is drawn (the game's button is the dodge)";
        case Block::Riding: return "riding";
        case Block::Scene: return "a scene";
        case Block::Sheathing:
            return "the game still has its katana drawn (shown sheathed): it is put away first";
    }
    return "?";
}

// Blocks that forget the toggle: the game stands Jin up itself there.
inline bool Forgets(Block b) {
    return b != Block::None && b != Block::Busy && b != Block::Sheathing;
}

// The katana's block, from the game's drawn katana (`gameDrawn`: 1 drawn, 0 not, -1 not known),
// whether the player's sword is shown in the scabbard (`shownSheathed`), `putAway` (vr_input.txt
// `crouch_putaway`) and how long the put-away has waited (`waitedMs`, 0 when it has not begun).
inline Block KatanaBlock(int gameDrawn, bool shownSheathed, bool putAway, uint64_t waitedMs) {
    if (gameDrawn != 1) return Block::None;
    if (shownSheathed && putAway && waitedMs < kPutAwayMs) return Block::Sheathing;
    return Block::Katana;
}

enum class Act : uint8_t { None, Crouch, Stand };

inline const char* ActName(Act a) {
    return a == Act::Crouch ? "crouch" : a == Act::Stand ? "stand up" : "nothing";
}

struct In {
    float dt = 0.0f;
    bool body = false;         // Body::crouched (sneak.txt `body` applied by the caller)
    int taps = 0;              // the crouch's taps since the last update
    int read = -1;             // the game's crouch from his hips: 1, 0, -1 not plain
    Block block = Block::None;
    bool button = false;       // a button that may stand him up went down (not the mod's crouch)
    bool crouchButton = false; // the player's B went down for the game (its crouch toggle)
    bool keep = true;          // sneak.txt `keep`: a crouch the game ended with no button is put back
    // A tap the pad's thread already pressed for (vr_input.txt crouch_fast, FastAct): 1 to
    // crouch, 0 to stand up, -1 none. Taken before `taps`.
    int fastTo = -1;
};

// What changed this update, for the log (one line each).
enum class Note : uint8_t {
    None,
    TapCrouch,     // a tap: crouch
    TapStand,      // a tap: stand up
    TapStandBody,  // a tap: stand up while the player is down (held off until they stand)
    TapRefused,    // a tap while blocked (BlockName says why)
    BodyDown,      // the player crouched
    BodyUp,        // the player stood up
    Forgot,        // a block began: the toggle forgotten
    Held,          // a press was seen to take
    NotTaken,      // a press was not seen to take: pressed again
    GaveUp,        // kMostTries presses did not take
    ButtonStood,   // a button stood him up: the player's choice
    GameStood,     // the game stood him up with no button
    OwnB,          // the player's own B crouched him
    Unexplained,   // the hips read a crouch nobody pressed (a landing, a slope): not acted on
    TapHeld,       // a tap while the last one is still held (the katana's put-away, a move)
    TapFast,       // a tap the pad's thread pressed at once (crouch_fast)
};

inline const char* NoteText(Note n) {
    switch (n) {
        case Note::TapCrouch: return "the tap: crouch";
        case Note::TapStand: return "the tap: stand up";
        case Note::TapStandBody:
            return "the tap: stand up (the player is down: held off until they stand)";
        case Note::TapRefused: return "the tap is refused";
        case Note::BodyDown: return "the player crouches";
        case Note::BodyUp: return "the player stands up";
        case Note::Forgot: return "the toggle is forgotten";
        case Note::Held: return "the press took";
        case Note::NotTaken: return "the press did not take (the hips say so): the belief follows them";
        case Note::GaveUp: return "presses did not take: it waits for a new ask";
        case Note::ButtonStood: return "a button stood Jin up: the player's choice";
        case Note::GameStood: return "the game stood Jin up with no button";
        case Note::OwnB: return "the player's own B crouched Jin";
        case Note::Unexplained: return "the hips read a crouch nobody pressed: left as it is";
        case Note::TapHeld:
            return "a tap while the last one still waits (held): the same crouch, still wanted";
        case Note::TapFast: return "the tap: pressed at once on the pad's thread (crouch_fast)";
        case Note::None: return "nothing";
    }
    return "?";
}

struct Out {
    Act act = Act::None;
    Note note = Note::None;  // the most telling change this update
    bool changed = false;    // wanted or believed changed
};

inline constexpr float kCooldown = 0.35f;    // s between presses (the game holds one 4 frames)
// 2026-12-14 16:17:54 to 16:18:01 (the owner: "crouch broke"): a crouch press did not take (the
// hips stayed 98 cm), the belief said crouched for 2 s anyway, so the next tap pressed "stand up"
// and crouched Jin; and that stand-up was "seen to take" at once because the hips were already
// standing. Now the hips are trusted over a press once it is kYoung old: a press is taken only
// when the plain reading MOVES to it (from what it was at the press); a plain reading the other
// way after kYoung means the press did not take, and the belief follows the hips before anything
// is pressed again. The crouch's hips are under 75 within 0.2 to 0.6 s of a press that takes
// (16:14:32.08 -> 32.27 "STARTS", 32.69 read; the stand: 33.73 -> 34.20).
inline constexpr float kYoung = 0.7f;        // s: younger, the hips have not caught up yet
inline constexpr float kVerify = 2.5f;       // s: unconfirmed this long with no plain reading
                                             // (a walk, between the lines): believed as pressed
inline constexpr float kLook = 0.3f;         // s: not known at all: look at the hips this long first
inline constexpr float kButtonWindow = 1.0f; // s: a stand-up this soon after a button is its
inline constexpr int kMostTries = 3;

class Decision {
public:
    Out Update(const In& in) {
        Out out;
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? in.dt : 0.0f;
        cooldown_ = cooldown_ > dt ? cooldown_ - dt : 0.0f;
        sincePress_ += dt;
        bool young = sincePress_ < kYoung;
        sinceButton_ = in.button ? 0.0f : sinceButton_ + dt;
        sinceB_ = in.crouchButton ? 0.0f : sinceB_ + dt;
        const bool wasWant = want_;
        const int wasBelief = belief_;
        const auto note = [&](Note n) {
            if (out.note == Note::None || n == Note::TapRefused) out.note = n;
        };

        // The player's own crouch, its edges. The head rising always wins (2026-12-16, the owner:
        // "the player's stand-up must always win immediately"): it ends the tap's crouch too.
        if (in.body != body_) {
            body_ = in.body;
            note(body_ ? Note::BodyDown : Note::BodyUp);
            if (!body_) {
                veto_ = false;  // stood up: the body may crouch Jin again
                toggled_ = false;
            }
        }
        block_ = in.block;

        // Blocked: nothing pressed. A fight, the katana, the horse or a scene forget the toggle
        // and the taps (the game stands him up itself); a move, or the game's put-away of a
        // katana shown sheathed, holds everything for after.
        if (Forgets(in.block)) {
            if (in.taps > 0) note(Note::TapRefused);
            if (toggled_) note(Note::Forgot);
            toggled_ = false;
            heldTap_ = false;
            veto_ = body_;  // a crouch for after must be a new one
            unconfirmed_ = false;
            tries_ = 0;
            unexplained_ = false;
            if (in.block == Block::Riding) belief_ = 0;
            else if (in.read >= 0) belief_ = in.read;
            want_ = false;
            out.changed = want_ != wasWant || belief_ != wasBelief;
            return out;
        }

        // A tap the pad's thread already pressed (FastAct, from the last image): the flip, and the
        // press as if made here, so the reading below sees it as a young press.
        bool fast = false;
        if (in.fastTo == 0 || in.fastTo == 1) {
            if (in.fastTo == 0) {  // the way the pad's thread pressed
                StandAsked();
            } else {
                toggled_ = true;
                veto_ = false;
            }
            fast = true;
            heldTap_ = false;
            preRead_ = in.fastTo == 1 ? 0 : 1;
            belief_ = in.fastTo;
            pressedTo_ = in.fastTo;
            unconfirmed_ = true;
            sincePress_ = 0.0f;
            young = true;
            cooldown_ = kCooldown;
            ++presses_;
            note(Note::TapFast);
        }
        for (int i = 0; i < in.taps; ++i) {
            // 2026-12-15 11:22:11 to 13: a tap held for the katana's put-away (1.7 s in the game),
            // a second tap flipped it to "stand up" while nothing had shown yet, so the put-away
            // ended with nothing wanted and a third tap was needed. A tap while the last one
            // still waits is the same ask again.
            if (heldTap_ && (in.block == Block::Sheathing || in.block == Block::Busy)) {
                note(Note::TapHeld);
                continue;
            }
            // 2026-12-16 11:19:53.617: after three presses that did not take, the decision still
            // wanted the crouch with the samurai standing, so the player's tap flipped it to
            // "stand up" (nothing to press) and a second tap was needed (11:19:55.116). A tap
            // flips what the player sees: the game's crouch as believed, once it is settled.
            if (Seen()) {
                StandAsked();
                note(body_ ? Note::TapStandBody : Note::TapStand);
            } else {
                toggled_ = true;
                veto_ = false;
                note(Note::TapCrouch);
            }
            // Held when the block keeps it from being pressed now (it stays wanted for after).
            heldTap_ = in.block == Block::Sheathing || in.block == Block::Busy;
        }

        // The game's own reading, when it is plain and not in a move.
        if (in.block == Block::None && in.read >= 0) {
            if (unconfirmed_ && in.read == pressedTo_ && preRead_ != in.read) {
                belief_ = in.read;  // the hips moved to the press: it took
                unconfirmed_ = false;
                tries_ = 0;
                note(Note::Held);
            } else if (young) {
                // A fresh press: the hips have not caught up yet.
            } else if (unconfirmed_) {
                // The hips say plainly the press did not move him: the belief follows the hips.
                belief_ = in.read;
                unconfirmed_ = false;
                if (tries_ >= kMostTries) {
                    // Given up: what is wanted follows the game (11:19:51.677: it kept wanting
                    // the crouch with him standing, and the next tap was swallowed).
                    note(Note::GaveUp);
                    FollowGame();
                } else {
                    note(Note::NotTaken);
                }
            } else if (in.read != belief_) {
                if (belief_ == 1 && in.read == 0) {
                    belief_ = 0;
                    if (unexplained_) {
                        unexplained_ = false;  // the crouch nobody pressed is gone
                    } else if (sinceButton_ <= kButtonWindow) {
                        toggled_ = false;
                        if (body_) veto_ = true;
                        note(Note::ButtonStood);
                    } else {
                        // 2026-12-16 (the owner: "the mod must never re-crouch someone who
                        // stood"): a tap's crouch the game ended stays ended. Only the player's
                        // own body, still down, is put back (sneak.txt keep).
                        note(Note::GameStood);
                        toggled_ = false;
                        if (!in.keep && body_) veto_ = true;
                    }
                } else if (in.read == 1) {
                    belief_ = 1;
                    if (sinceB_ <= kButtonWindow) {
                        if (!Want()) toggled_ = true;  // the player's own toggle: kept as theirs
                        veto_ = false;
                        note(Note::OwnB);
                    } else if (!Want()) {
                        unexplained_ = true;
                        note(Note::Unexplained);
                    }
                } else {
                    belief_ = in.read;  // from not known
                }
            }
        }
        // Unconfirmed with no plain reading for kVerify (a walk, between the lines): believed.
        if (unconfirmed_ && sincePress_ >= kVerify) unconfirmed_ = false;

        want_ = Want();
        if (want_ != wasWant) {
            tries_ = 0;
            edge_ = true;
            unexplained_ = false;
        }
        if (fast) {
            tries_ = 1;  // the pad's press is this want's first
            edge_ = false;
        }
        lookFor_ = belief_ < 0 && in.block == Block::None ? lookFor_ + dt : 0.0f;

        // Press when wanted and believed differ. Not known: the hips are looked at for kLook
        // first, then it counts as standing. An unexplained crouch is not stood up (never ours).
        const bool believedCrouched = belief_ == 1;
        const bool differ = want_ != believedCrouched && !(believedCrouched && unexplained_);
        const bool looked = belief_ >= 0 || lookFor_ >= kLook;
        // Never while a press is young and unseen: the toggle has no direction, so a second
        // press before the first shows would go the wrong way if the first did not take.
        const bool settled = !(unconfirmed_ && young) && (edge_ || !unconfirmed_);
        if (in.block == Block::None && differ && looked && cooldown_ <= 0.0f && settled &&
            tries_ < kMostTries) {
            out.act = want_ ? Act::Crouch : Act::Stand;
            preRead_ = in.read;
            belief_ = want_ ? 1 : 0;
            pressedTo_ = belief_;
            unconfirmed_ = true;
            sincePress_ = 0.0f;
            cooldown_ = kCooldown;
            ++tries_;
            edge_ = false;
            ++presses_;
        }
        // The held tap is over once pressed, or once nothing differs any more.
        if (out.act != Act::None || want_ == (belief_ == 1)) heldTap_ = false;
        out.changed = want_ != wasWant || belief_ != wasBelief;
        return out;
    }

    // What the pad's thread may press for a tap at once (FastAct), as of this update.
    struct Snap {
        Block block = Block::None;
        int belief = -1;
        bool want = false;
        bool unconfirmed = false;
        bool unexplained = false;
        bool held = false;
        float cooldown = 0.0f;
    };
    Snap Snapshot() const {
        Snap s;
        s.block = block_;
        s.belief = belief_;
        s.want = want_;
        s.unconfirmed = unconfirmed_;
        s.unexplained = unexplained_;
        s.held = heldTap_;
        s.cooldown = cooldown_;
        return s;
    }

    bool want() const { return want_; }
    int belief() const { return belief_; }  // the game's crouch as believed: 1, 0, -1 not known
    bool toggled() const { return toggled_; }
    bool body() const { return body_; }
    bool veto() const { return veto_; }
    Block block() const { return block_; }
    int tries() const { return tries_; }
    int presses() const { return presses_; }
    bool verifying() const { return unconfirmed_; }

private:
    bool Want() const { return toggled_ || (body_ && !veto_); }
    // What the player sees: the game's crouch as believed once it is known and no press is still
    // unseen; else what is wanted (a second tap before the first press shows).
    bool Seen() const { return belief_ >= 0 && !unconfirmed_ ? belief_ == 1 : Want(); }
    // The player asked to stand up (a tap, or the pad's fast press): the tap's crouch ends, the
    // body's is held off until they stand, and a crouch nobody pressed may be stood up.
    void StandAsked() {
        toggled_ = false;
        if (body_) veto_ = true;
        unexplained_ = false;
    }
    // What is wanted becomes what the game has (after presses that did not take).
    void FollowGame() {
        if (belief_ == 1) {
            if (!Want()) toggled_ = true;
        } else if (belief_ == 0) {
            toggled_ = false;
            if (body_) veto_ = true;
        }
    }

    bool want_ = false;
    bool toggled_ = false;
    bool body_ = false;
    bool veto_ = false;
    bool edge_ = false;
    bool unexplained_ = false;
    bool unconfirmed_ = false;
    int belief_ = -1;
    int pressedTo_ = -1;
    int preRead_ = -1;
    int tries_ = 0;
    int presses_ = 0;
    float cooldown_ = 0.0f;
    float sincePress_ = 1e9f;
    float lookFor_ = 0.0f;
    float sinceButton_ = 1e9f;
    float sinceB_ = 1e9f;
    Block block_ = Block::None;
    bool heldTap_ = false;  // a tap's want waits for a block to end (Sheathing, Busy)
};

// --- The fast tap (vr_input.txt crouch_fast) ----------------------------------------------------

// 2026-12-15 11:22:13: a tap went right stick click up -> Kage-Kubi's check on the next image
// (+31 ms) -> the pad's thread -> the decision on the image after (+34 ms) -> the press -> the
// game's movement set reading crouched (+33 ms): about 100 ms after the click was let go. When the
// decision's last image (`snap`, at most kFastAgeMs old) is plain (nothing blocks, the game's
// crouch known, no press still unseen, no cooldown), a tap's outcome is plain too: the flip of what
// is wanted. The pad's thread then presses at once and tells the decision (In::fastTo), which takes
// it as its own press. Anything else: the decision's next image, as before.
inline constexpr uint64_t kFastAgeMs = 100;

inline Act FastAct(const Decision::Snap& snap, uint64_t ageMs) {
    if (ageMs > kFastAgeMs || snap.block != Block::None || snap.belief < 0 || snap.unconfirmed ||
        snap.held || snap.cooldown > 0.0f) {
        return Act::None;
    }
    // A tap flips what the player sees (Decision::Seen): the game's crouch as believed. Before
    // 2026-12-16 it flipped what was wanted, so a want left over (presses that did not take)
    // swallowed the tap, and a crouch nobody pressed was never stood up by one.
    return snap.belief == 1 ? Act::Stand : Act::Crouch;
}

// A tap this soon after the last one taken is the same tap (a click that bounced, or two reads of
// one): dropped, with its line. 2026-12-15 owner: "avoid double toggles".
inline constexpr uint64_t kTapDebounceMs = 150;

class TapGate {
public:
    // Whether a tap at `nowMs` is a new one (and if so, it is the last one taken).
    bool Allow(uint64_t nowMs) {
        if (taken_ && nowMs - last_ < kTapDebounceMs) return false;
        taken_ = true;
        last_ = nowMs;
        return true;
    }

private:
    bool taken_ = false;
    uint64_t last_ = 0;
};

// --- The press, on the input thread ----------------------------------------------------------

// Bout 230 and 2026-12-11: at a run the game makes the crouch press a quick dip and runs on. A
// crouch press at a run first lets go of the move stick (only the mod's copy for the game) until
// he slows to a walk (at least kStopLeast, at most kStopMost), then presses. A stand-up asked
// while it waits cancels both (nothing pressed: he never crouched).
inline constexpr float kWalkSpeed = 150.0f;  // cm/s: the run has ended at or under this
inline constexpr float kStopLeast = 0.20f;
inline constexpr float kStopMost = 0.70f;

enum class Press : uint8_t { None, Now, Stopping, AfterStop, Cancelled };

inline const char* PressName(Press p) {
    switch (p) {
        case Press::Now: return "pressed at once";
        case Press::Stopping: return "at a run: the move stick let go to end the run first";
        case Press::AfterStop: return "the run ended: pressed";
        case Press::Cancelled: return "a stand-up while it waited: nothing pressed";
        case Press::None: return "nothing";
    }
    return "?";
}

class Presser {
public:
    // `speed` his own (cm/s, < 0 or NAN not known); `runStop` sneak.txt `run_crouch`.
    Press Ask(Act a, float speed, bool runStop) {
        if (a == Act::None) return Press::None;
        if (stopping_) {
            if (a == Act::Stand) {
                stopping_ = false;
                return Press::Cancelled;
            }
            return Press::None;  // a crouch already on its way
        }
        const bool fast = std::isfinite(speed) && speed >= sneak::kRunSpeed;
        if (a == Act::Crouch && fast && runStop) {
            stopping_ = true;
            time_ = 0.0f;
            return Press::Stopping;
        }
        return Press::Now;
    }
    // Each input update. `blockMove`: send the move stick as zero now.
    Press Update(float dt, float speed, bool* blockMove) {
        if (blockMove) *blockMove = false;
        if (!stopping_) return Press::None;
        time_ += std::isfinite(dt) && dt > 0.0f ? dt : 0.0f;
        const bool slow = std::isfinite(speed) && speed >= 0.0f && speed <= kWalkSpeed;
        if ((time_ >= kStopLeast && slow) || time_ >= kStopMost) {
            stopping_ = false;
            stopped_ = time_;
            return Press::AfterStop;
        }
        if (blockMove) *blockMove = true;
        return Press::None;
    }
    bool stopping() const { return stopping_; }
    float stopped() const { return stopped_; }

private:
    bool stopping_ = false;
    float time_ = 0.0f;
    float stopped_ = 0.0f;
};

}  // namespace tsv::crouch
