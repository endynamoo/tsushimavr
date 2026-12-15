#pragma once

#include <cstdint>

#include "game/ThumbSense.h"

// The thumb-rest gesture (moved here from the retired StandoffInput.h on 2026-12-08): the left
// grip on the scabbard with the katana in it, and the left thumb on the thumb rest for a beat
// (on a controller without one: resting on the left stick, ThumbSense.h, 2026-12-12). It starts a challenge (Challenge.h). Pure logic, tested in tests/challenge_selftest.cpp.
namespace tsv::challenge {

// The thumb's beat. Each image, from the pose job: whether the left grip holds the scabbard,
// where the katana is, and the left thumb's sensors. Fires once when the thumb has rested for
// the beat (kRestBeatMs; kDrawnBeatMs with the katana in the hand), then again every
// kRestRetryMs while it stays, until Spend: the challenge was asked for, and the thumb must be
// lifted (or the scabbard let go) before the next.
//
// Forgiving (fix/challenge-gesture2, 2026-12-15; the owner: "Challenge was not triggering by
// gestures when I tried it earlier"). The logs of that morning (tsushimavr.1.log 08:57:57 to
// 08:58:04): the scabbard held for 7 s with the katana in the right hand and the thumb rested
// three times (2.1, 1.4 and 1.3 s), and nothing happened and nothing was logged: the katana had
// to be in the scabbard. Then it was sheathed and the gesture started it at once. And at 08:58:11.9
// the thumb rest read untouched for 150 ms in a steady rest. So:
//   - the katana drawn in the hand starts it too, after a longer, deliberate rest (kDrawnBeatMs,
//     so a sheathe with the thumb on the rest is not one); challenge.txt `sheathed` asks for the
//     scabbard's katana as before;
//   - a thumb lifted or the scabbard's hold lost for up to kThumbGraceMs is forgiven (the count goes
//     on);
//   - the near miss is told (Refuse): the thumb resting for the beat with the left grip closed
//     near the scabbard but not on it (the draw machine takes it only on a press within its
//     reach), or with no katana to draw (dropped); once a hold, for the log and a short buzz.
inline constexpr uint64_t kRestBeatMs = 400;
inline constexpr uint64_t kDrawnBeatMs = 1000;
inline constexpr uint64_t kRestRetryMs = 1000;
inline constexpr uint64_t kClickBlockMs = 1000;
inline constexpr uint64_t kThumbGraceMs = 250;
inline constexpr uint64_t kRestLeastMs = 200;   // challenge.txt "rest <s>"
inline constexpr uint64_t kRestMostMs = 3000;
inline constexpr uint64_t kThumbGraceMostMs = 1000;  // challenge.txt "grace <s>" (0 allowed)
// The left grip closed this near the scabbard's hold (cm; the draw machine takes it within 24.2)
// but not holding it: a near miss.
inline constexpr float kNearMissCm = 35.0f;
// The stick pushed further than this is walking, not resting (ThumbSense.h's dead zone).
inline constexpr float kRestingStick = thumbsense::kDeadZone;

enum class ThumbBy : uint8_t { Rest, Stick };

inline const char* ThumbByName(ThumbBy by) {
    return by == ThumbBy::Rest ? "the thumb rest" : "the thumb resting on the left stick (no thumb rest)";
}

// Where the katana is, for the gesture.
enum class Katana : uint8_t {
    In,      // in its scabbard (stored or sheathed)
    Hand,    // drawn, in a hand
    Moving,  // going in or coming out: wait
    Gone,    // dropped, or not known: nothing to draw
};

inline const char* KatanaName(Katana k) {
    switch (k) {
        case Katana::In: return "the katana in its scabbard";
        case Katana::Hand: return "the katana drawn, in the hand";
        case Katana::Moving: return "the katana going in or out";
        case Katana::Gone: return "no katana (dropped or not known)";
    }
    return "?";
}

enum class Refuse : uint8_t {
    None,
    OffScabbard,  // the left grip closed near the scabbard, not on it
    NoKatana,     // the scabbard held, but no katana to draw
    Drawn,        // the katana drawn, and challenge.txt says `sheathed`
};

inline const char* RefuseName(Refuse r) {
    switch (r) {
        case Refuse::None: return "none";
        case Refuse::OffScabbard:
            return "the left grip closed near the scabbard but not on it (it is taken only by a "
                   "grip pressed at it): let go and grip it again at the scabbard";
        case Refuse::NoKatana:
            return "the scabbard held, but the katana is neither in it nor in a hand: pick it up "
                   "or pull it first";
        case Refuse::Drawn:
            return "the katana is drawn and challenge.txt says `sheathed`: sheathe it first";
    }
    return "?";
}

struct RestInput {
    uint64_t now = 0;
    bool scabbard = false;   // the left grip holds the scabbard
    bool stored = false;     // the katana is in it (kept for the old callers: Katana::In)
    // Where the katana is; Moving with `stored` false is read from `stored` (In or Moving).
    bool drawn = false;      // the katana drawn, in a hand
    bool gone = false;       // dropped or not known
    // The near miss: the left grip closed (the sword machine's) and how far the hand is from
    // the scabbard's hold (cm, -1 not known).
    bool grip = false;
    float reach = -1.0f;
    // The left thumb by ThumbSense.h (xr::LeftThumbSense): DownOf, -1 not known, 0 or 1, and
    // whether it was read on the stick (no thumb rest). -2: not given, the sensors below decide.
    int thumb = -2;
    bool onStick = false;
    int rest = -1;           // the left thumb rest's touch: -1 no such sensor, 0 or 1
    int stickTouch = -1;     // the left stick's touch: -1 no such sensor, 0 or 1
    float stick = 0.0f;      // how far the left stick is pushed, 0 to 1
    bool click = false;      // the left stick click (L3) is down
    bool stickOnly = false;  // challenge.txt "stick": always the stick, as if there were no thumb rest
    bool sheathedOnly = false;  // challenge.txt "sheathed": the drawn katana starts nothing
    uint64_t beatMs = kRestBeatMs;   // challenge.txt "rest <s>"
    uint64_t graceMs = kThumbGraceMs;     // challenge.txt "grace <s>"
};

struct RestOutput {
    bool fire = false;       // the beat is complete: a start gesture now
    bool retry = false;      // ... and it is a repeat within this hold
    bool resting = false;    // the thumb rests on the held scabbard now (counting or fired)
    bool clicked = false;    // L3 went down while it rested: blocked
    ThumbBy by = ThumbBy::Rest;
    Katana katana = Katana::Gone;  // where the katana was when it fired (or was refused)
    uint64_t heldMs = 0;     // how long the thumb had rested when it fired (or was refused)
    int forgiven = 0;        // lifts or losses forgiven in this hold (kThumbGraceMs)
    Refuse refuse = Refuse::None;  // a near miss, once a hold
};

inline Katana KatanaOf(const RestInput& in) {
    if (in.stored) return Katana::In;
    if (in.drawn) return Katana::Hand;
    if (in.gone) return Katana::Gone;
    return Katana::Moving;
}

class RestBeat {
public:
    RestOutput Update(const RestInput& in) {
        RestOutput out;
        bool thumb = false;
        if (in.stickOnly) {
            out.by = ThumbBy::Stick;
            thumb = thumbsense::StickNow(in.stickTouch, in.stick, in.click) == thumbsense::State::Down;
        } else if (in.thumb >= -1) {
            out.by = in.onStick ? ThumbBy::Stick : ThumbBy::Rest;
            thumb = in.thumb == 1 && !in.click;
        } else {
            out.by = in.rest >= 0 ? ThumbBy::Rest : ThumbBy::Stick;
            thumb = out.by == ThumbBy::Rest
                        ? in.rest == 1
                        : thumbsense::StickNow(in.stickTouch, in.stick, in.click) == thumbsense::State::Down;
        }
        if (in.click) {
            out.clicked = down_;
            blockedUntil_ = in.now + kClickBlockMs;
        }
        const bool blocked = in.now < blockedUntil_;
        const Katana katana = KatanaOf(in);
        out.katana = katana;

        // The near miss (Refuse): the thumb resting with the grip closed near the scabbard but
        // not holding it, or the scabbard held with no katana, or drawn with `sheathed`.
        Refuse miss = Refuse::None;
        if (thumb && !blocked) {
            if (!in.scabbard && in.grip && in.reach >= 0.0f && in.reach <= kNearMissCm) {
                miss = Refuse::OffScabbard;
            } else if (in.scabbard && katana == Katana::Gone) {
                miss = Refuse::NoKatana;
            } else if (in.scabbard && katana == Katana::Hand && in.sheathedOnly) {
                miss = Refuse::Drawn;
            }
        }
        if (miss != Refuse::None) {
            if (missKind_ != miss) {
                missKind_ = miss;
                missSince_ = in.now;
            }
            if (!missTold_ && in.now - missSince_ >= in.beatMs) {
                missTold_ = true;
                out.refuse = miss;
                out.heldMs = in.now - missSince_;
            }
        } else if (!(in.grip || in.scabbard) || !thumb) {
            missKind_ = Refuse::None;  // let go, or the thumb lifted: the next may be told
            missTold_ = false;
        } else {
            missKind_ = Refuse::None;
        }

        const bool usable = katana == Katana::In || (katana == Katana::Hand && !in.sheathedOnly);
        const bool down = in.scabbard && thumb && usable && !blocked;
        if (!down) {
            // Forgiven: a short lift of the thumb, or the hold lost for a moment (not L3, and
            // not the katana going in or out: those start the count again).
            const bool forgivable = down_ && !in.click && in.now - lastDown_ <= in.graceMs &&
                                    (usable || katana == Katana::Moving);
            if (forgivable) {
                if (!lapsed_) {
                    lapsed_ = true;
                    ++forgiven_;
                }
                out.resting = true;
                out.forgiven = forgiven_;
                return out;
            }
            down_ = spent_ = lapsed_ = false;
            fired_ = 0;
            forgiven_ = 0;
            return out;
        }
        lapsed_ = false;
        lastDown_ = in.now;
        if (!down_ || katana != katana_) {
            // A new hold, or the katana moved (drawn while resting, or sheathed): count again.
            down_ = true;
            since_ = in.now;
            fired_ = 0;
            katana_ = katana;
        }
        out.resting = true;
        out.forgiven = forgiven_;
        const uint64_t beat =
            katana == Katana::Hand ? (in.beatMs > kDrawnBeatMs ? in.beatMs : kDrawnBeatMs) : in.beatMs;
        if (!spent_ && in.now - since_ >= beat &&
            (fired_ == 0 || in.now - fired_ >= kRestRetryMs)) {
            out.fire = true;
            out.retry = fired_ != 0;
            out.heldMs = in.now - since_;
            fired_ = in.now;
        }
        return out;
    }

    // The challenge was asked for from this hold: no more until the thumb is lifted.
    void Spend() { spent_ = true; }

private:
    bool down_ = false;
    bool spent_ = false;
    bool lapsed_ = false;
    int forgiven_ = 0;
    Katana katana_ = Katana::Gone;
    uint64_t since_ = 0;
    uint64_t lastDown_ = 0;
    uint64_t fired_ = 0;
    uint64_t blockedUntil_ = 0;
    Refuse missKind_ = Refuse::None;
    bool missTold_ = false;
    uint64_t missSince_ = 0;
};

}  // namespace tsv::challenge
