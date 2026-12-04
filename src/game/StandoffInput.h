#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Standoffs in VR (docs/STANDOFF-PLAN.md steps 2 and 5, docs/STANDOFF-STATUS.md): the pure
// part, with no game code, tested in tests/standoff_input_selftest.cpp. Standoff.cpp ties it
// to the game.
//
// In the flat game the player holds Y (Triangle) while the enemy winds up, and lets go when
// he attacks: the game judges that moment against his windup, and a release on a feint loses.
// In VR the player's hand on the sheathed hilt, held still, is the held Y, and a real fast
// draw-cut lets Y go. The mod never judges the window itself: the game still does, and the
// real swing only decides *when* Y goes up. So feints test the player's nerve, as in the flat
// game, and not a timer of the mod's.
//
// What is known and what is not (2026-12-03): the probe (standoff_probe.txt) has not run in a
// bout yet. "A standoff runs" is read as the CStandoffHelper's phase being 0 to 5, after it
// was seen at -1 [static reading, a guess to check live]. Which of the phases is the wait for
// the enemy's attack is not known, so by default all of them count; standoffs.txt can narrow
// that ("phases 2 3") once the probe's log shows which ones the wait is.
namespace tsv::standoff {

// --- The game's helper --------------------------------------------------------------------
inline constexpr int32_t kNoStandoff = -1;  // the helper's phase between standoffs [static]
inline constexpr int32_t kUnread = -99;     // the phase could not be read
inline constexpr int kPhases = 6;           // 0 to 5, from its jump table [static]
inline constexpr uint32_t kAllPhases = (1u << kPhases) - 1u;

// --- The rules' numbers -------------------------------------------------------------------
// Ready: the right hand on the sheathed hilt, still (under Swing.h's kEnd, 120 cm/s) for
// kStillHiltMs, so that a fast reach for the hilt does not count as a held Y and then, a
// moment later, as a release (the plan's risks). A drawn blade must be still a little longer.
inline constexpr float kStill = 120.0f;  // cm/s
inline constexpr uint64_t kStillHiltMs = 200;
inline constexpr uint64_t kStillBladeMs = 300;
// The iaido draw-cut from the sheath: the hand pulls the hilt away from the scabbard (NativeDraw
// out.pull, the pull measured along and away from it) at kDrawRate or more, and has pulled it
// kDrawTravel in the last kDrawWindowMs. A slow draw never releases.
inline constexpr float kDrawRate = 300.0f;    // cm/s
inline constexpr float kDrawTravel = 15.0f;   // cm
inline constexpr uint64_t kDrawWindowMs = 150;
// The rate is over this much of the newest pull, from at least kRateSamples images, and no
// image in the window may move the pull more than kJump: one image's tracking jump is not a
// draw. A fast draw at 900 cm/s moves it 12.5 cm an image at 72 images a second.
inline constexpr uint64_t kRateMs = 40;
inline constexpr int kRateSamples = 3;
inline constexpr float kJump = 15.0f;  // cm
// From a drawn blade: the tip at BladeBlock's kSoftSwing. The grade (kPerfectSwing) is logged
// only. With the tip's speed not known, the hand at half of it (the tip moves about twice as
// fast as the hand: CombatArbiter.h).
inline constexpr float kDrawnSwing = 1200.0f;
inline constexpr float kPerfectSwing = 2400.0f;
inline constexpr float kDrawnHand = 600.0f;
// Y must have been held this long before a release counts: the game reads the pad at its own
// rate, and a Y that went down and up within a few of its frames may never have been seen as
// held. A guess, to check in the first bout.
inline constexpr uint64_t kMinHoldMs = 250;
// After a release, Y stays up at least this long (a tap of the player's own Y cannot undo it).
inline constexpr uint64_t kReleaseUpMs = 300;
// The game's strike has Jin's body from the release: at least kStrikeMinMs, then until the
// helper's phase is back at -1, and at most kStrikeMaxMs (GameMove.h's Standoff profile:
// endMinMs 1200, endMaxMs 2400). A paired strike handed back in its middle crashed once
// (bout 23), so it is never ended early.
inline constexpr uint64_t kStrikeMinMs = 1200;
inline constexpr uint64_t kStrikeMaxMs = 2400;
// A standoff this long is not one: the phase is stuck, or is not what it was taken for. The
// mod then leaves Y alone until the phase has been -1 again.
inline constexpr uint64_t kLongestMs = 60000;

// --- standoffs.txt ------------------------------------------------------------------------
// Empty: every phase 0 to 5 is the wait. "phases 2 3" (any order, spaces or commas): only
// those. Anything else in it is ignored, so an empty file from the launcher is the default.
struct Config {
    bool on = false;
    uint32_t phases = kAllPhases;
};

inline Config ParseConfig(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    const size_t at = text.find("phases");
    if (at == std::string::npos) {
        return c;
    }
    uint32_t mask = 0;
    for (size_t i = at + 6; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch >= '0' && ch < '0' + kPhases) {
            // A single digit only: "12" is not a phase.
            const bool alone = i + 1 >= text.size() || text[i + 1] < '0' || text[i + 1] > '9';
            if (!alone) {
                return c;
            }
            mask |= 1u << (ch - '0');
        } else if (ch == '\n' || ch == '\r') {
            break;
        } else if (ch != ' ' && ch != ',' && ch != '\t') {
            return c;  // not a list of phases: the default
        }
    }
    if (mask != 0) {
        c.phases = mask;
    }
    return c;
}

// "0 1 2 3 4 5" for the log.
inline void PhaseList(uint32_t mask, char* out, size_t size) {
    size_t used = 0;
    out[0] = '\0';
    for (int p = 0; p < kPhases && used + 3 < size; ++p) {
        if (mask & (1u << p)) {
            used += static_cast<size_t>(std::snprintf(out + used, size - used, used ? " %d" : "%d", p));
        }
    }
}

// --- Whether a standoff runs --------------------------------------------------------------
// From the helper's phase each image. Only after it has been seen at -1 (so a phase that is
// never -1 is never taken for a standoff), and not for longer than kLongestMs.
class Watch {
public:
    struct State {
        bool running = false;     // a standoff, any phase
        bool waiting = false;     // in one of the phases taken for its wait
        bool started = false;     // it began this image
        bool ended = false;       // it ended this image
        bool stuck = false;       // it became stuck this image
        bool phaseChanged = false;
        uint64_t sincePhase = 0;  // ms in this phase
    };

    State Update(int32_t phase, uint64_t now, uint32_t mask) {
        State s;
        if (phase != phase_) {
            s.phaseChanged = true;
            phase_ = phase;
            phaseAt_ = now;
        }
        if (phase == kNoStandoff) {
            armed_ = true;
            stuck_ = false;
        }
        const bool any = armed_ && !stuck_ && phase >= 0 && phase < kPhases;
        if (any && !running_) {
            since_ = now;
            s.started = true;
        }
        if (any && now - since_ > kLongestMs) {
            stuck_ = true;
            s.stuck = true;
        }
        const bool runs = any && !stuck_;
        s.ended = running_ && !runs;
        running_ = runs;
        s.running = runs;
        s.waiting = runs && (mask & (1u << phase)) != 0;
        s.sincePhase = now - phaseAt_;
        return s;
    }

    bool armed() const { return armed_; }
    int32_t phase() const { return phase_; }

private:
    bool armed_ = false;
    bool stuck_ = false;
    bool running_ = false;
    int32_t phase_ = kUnread;
    uint64_t phaseAt_ = 0;
    uint64_t since_ = 0;
};

// --- The hold and the release -------------------------------------------------------------
enum class Step : uint8_t {
    Off,     // no standoff, or not ready yet
    Settle,  // ready, and still: not yet for long enough
    Hold,    // Y is held for the player
    Strike,  // Y went up on a real swing: the game strikes, and has his body
};

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Off: return "off";
        case Step::Settle: return "settling";
        case Step::Hold: return "holding Y";
        case Step::Strike: return "strike";
    }
    return "?";
}

enum class Event : uint8_t {
    None,
    Holding,   // Y goes down for the player
    Release,   // a real swing: Y goes up
    TooEarly,  // a swing before Y was held kMinHoldMs: ignored, Y stays down
    Left,      // the standoff (or its wait) ended with Y held: Y goes up, no strike
    StrikeEnd, // the game's strike gives his body back
};

enum class Way : uint8_t { None, DrawCut, DrawnSwing };

inline const char* WayName(Way w) {
    return w == Way::DrawCut ? "draw-cut from the sheath" : w == Way::DrawnSwing ? "drawn swing" : "none";
}

struct Input {
    uint64_t now = 0;       // ms
    bool running = false;   // Watch: a standoff
    bool waiting = false;   // Watch: in its wait
    bool stored = false;    // the katana is in the scabbard (Stored or Sheathed)
    bool handle = false;    // the right hand holds its hilt
    bool held = false;      // the katana is drawn and in the right hand
    float pull = 0.0f;      // cm the right hand has pulled the hilt away (NativeDraw out.pull)
    float handSpeed = 0.0f; // the right hand, cm/s
    float tipSpeed = -1.0f; // the drawn blade's tip, cm/s, or < 0 not known
};

struct Output {
    bool holdY = false;      // keep Y down for the game now
    bool letGoY = false;     // Y goes up now, and stays up kReleaseUpMs
    bool gameBody = false;   // the game's strike has Jin's body
    bool freezeDraw = false; // no hand-made draw: the game draws for its strike
    Event event = Event::None;
    Way way = Way::None;
    float speed = 0.0f;      // the release's speed: the pull's rate, or the tip's (cm/s)
    float travel = 0.0f;     // the draw-cut's pull in its window (cm)
    uint64_t heldMs = 0;     // how long Y was held, at a release or a TooEarly
};

class Hold {
public:
    Output Update(const Input& in) {
        Output out;
        const bool sheathReady = in.stored && in.handle && in.handSpeed < kStill;
        const float bladeSpeed = in.tipSpeed >= 0.0f ? in.tipSpeed : in.handSpeed;
        const bool bladeReady = in.held && bladeSpeed < kStill;
        switch (step_) {
        case Step::Off:
        case Step::Settle:
            if (!in.waiting || !(sheathReady || bladeReady)) {
                step_ = Step::Off;
                break;
            }
            if (step_ == Step::Off) {
                step_ = Step::Settle;
                stillSince_ = in.now;
            }
            if (in.now - stillSince_ >= (sheathReady ? kStillHiltMs : kStillBladeMs)) {
                step_ = Step::Hold;
                heldAt_ = in.now;
                early_ = false;
                count_ = 0;
                out.event = Event::Holding;
            }
            break;
        case Step::Hold: {
            if (!in.waiting) {
                step_ = Step::Off;
                out.letGoY = true;
                out.event = Event::Left;
                out.heldMs = in.now - heldAt_;
                break;
            }
            Way way = Way::None;
            if (in.stored && in.handle) {
                Note(in.now, in.pull);
                if (DrawCut(in.now, &out.speed, &out.travel)) {
                    way = Way::DrawCut;
                }
            } else {
                count_ = 0;  // the pull starts again when the hand takes the hilt again
                if (in.held && bladeSpeed >= (in.tipSpeed >= 0.0f ? kDrawnSwing : kDrawnHand)) {
                    way = Way::DrawnSwing;
                    out.speed = bladeSpeed;
                }
            }
            if (way == Way::None) {
                break;
            }
            out.way = way;
            out.heldMs = in.now - heldAt_;
            if (out.heldMs < kMinHoldMs) {
                if (!early_) {
                    early_ = true;
                    out.event = Event::TooEarly;
                }
                break;
            }
            step_ = Step::Strike;
            strikeAt_ = in.now;
            out.letGoY = true;
            out.event = Event::Release;
            break;
        }
        case Step::Strike: {
            const uint64_t since = in.now - strikeAt_;
            if (since >= kStrikeMaxMs || (since >= kStrikeMinMs && !in.running)) {
                step_ = Step::Off;
                out.event = Event::StrikeEnd;
            }
            break;
        }
        }
        out.holdY = step_ == Step::Hold;
        out.gameBody = step_ == Step::Strike;
        // The game's own standoff draws the sword for its strike: no draw by hand meanwhile,
        // and no redraw when it puts the sword away for the face-off.
        out.freezeDraw = in.running || step_ == Step::Strike;
        return out;
    }

    Step step() const { return step_; }
    // ms since the strike began, for the log.
    uint64_t sinceStrike(uint64_t now) const { return step_ == Step::Strike ? now - strikeAt_ : 0; }

private:
    struct Sample {
        uint64_t at;
        float pull;
    };
    static constexpr int kSamples = 64;

    void Note(uint64_t now, float pull) {
        if (count_ == kSamples) {
            std::memmove(samples_, samples_ + 1, sizeof(Sample) * (kSamples - 1));
            --count_;
        }
        samples_[count_++] = {now, pull};
    }

    // The newest pull's rate over kRateMs, and how far it has come in kDrawWindowMs.
    bool DrawCut(uint64_t now, float* rate, float* travel) const {
        if (count_ < 2) {
            return false;
        }
        const Sample& last = samples_[count_ - 1];
        float lowest = last.pull;
        const Sample* rateFrom = nullptr;
        int images = 1;
        for (int i = count_ - 2; i >= 0; --i) {
            const Sample& s = samples_[i];
            if (now - s.at > kDrawWindowMs) {
                break;
            }
            const float step = samples_[i + 1].pull - s.pull;
            if (step > kJump || step < -kJump) {
                return false;  // a jump of the tracking in the window
            }
            lowest = s.pull < lowest ? s.pull : lowest;
            if (!rateFrom) {
                ++images;
                if (now - s.at >= kRateMs) {
                    rateFrom = &s;
                }
            }
        }
        if (!rateFrom || images < kRateSamples) {
            return false;
        }
        const float seconds = static_cast<float>(last.at - rateFrom->at) / 1000.0f;
        *rate = seconds > 0.0f ? (last.pull - rateFrom->pull) / seconds : 0.0f;
        *travel = last.pull - lowest;
        return *rate >= kDrawRate && *travel >= kDrawTravel;
    }

    Step step_ = Step::Off;
    uint64_t stillSince_ = 0;
    uint64_t heldAt_ = 0;
    uint64_t strikeAt_ = 0;
    bool early_ = false;
    Sample samples_[kSamples] = {};
    int count_ = 0;
};

// The grade of a release, for the log only: it changes nothing yet.
inline const char* Grade(Way way, float speed) {
    if (way == Way::DrawnSwing) {
        return speed >= kPerfectSwing ? "perfect" : "soft";
    }
    return "draw-cut";
}

}  // namespace tsv::standoff
