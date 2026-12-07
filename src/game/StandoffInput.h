#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

#include "game/StandoffKick.h"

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
// `strike own`: after the mod's own strike, Y stays held (a Y up in the wait is the game's
// strike) until the game's wait is over, and at most this long (real ms): the game's standoff
// should end once its opponent is dead [guess, for the bout]. If it still waits then, Y goes up
// and the log says so (any game strike after it is tagged in "finisher: START").
inline constexpr uint64_t kOwnHoldMs = 4000;
// A standoff this long is not one: the phase is stuck, or is not what it was taken for. The
// mod then leaves Y alone until the phase has been -1 again.
inline constexpr uint64_t kLongestMs = 60000;

// --- standoffs.txt ------------------------------------------------------------------------
// Words, in any order and on any line (spaces, commas or new lines between them). An empty
// file, as the launcher makes it, is the default. Words it does not know are ignored.
//   phases 2 3   only these phases (0 to 5) are the wait. The list ends at the first word that
//                is not a number; a list with a phase out of range ("7", "12") is ignored.
//   screen       the standoff's own camera stays on the virtual screen (the old way), not in
//                Jin's eyes.
//   any          the thumb's start sends D-pad up with no enemy known in front, and the game
//                alone decides (for when the mod's list of enemies does not see unaware ones).
//   stick        start with the thumb resting on the left stick (touched, not clicked), even
//                when the controller has a thumb rest (StandoffChain.h has the chain's words).
//   hold         the chain (StandoffChain.h) is the first strike's again: a still hand holds Y
//                and a swing lets it go, instead of a swing tapping Y.
//   chain N      at most N chained strikes by swings after the first (0 to 5, 0: none; 5).
//   gamechain    the game's own one-by-one chain (a swing taps Y, StandoffChain.h) instead of
//                the dash chain (StandoffDash.h, the default since bout 153).
//   dismember p  the chance (0 to 1; 0.35) that a dash chain kill dismembers (StandoffDash.h).
//   slowonly     a chained swing counts only while the game's time is slowed.
//   kick window <ms>  how long after the enemy's attack begins a kick is perfect (100 to 3000;
//                600). StandoffKick.h.
//   slow <scale> the game's time after a perfect kick (0.05 to 1; 0.2).
//   cut wait <s> how long (real seconds) the slowed time waits for the draw-cut (0.5 to 10; 3).
//   noghost      no ghost standoff (StandoffGhost.h) when the game refuses one: only the log.
//   ghost range <m>  the ghost standoff begins only on an opponent this near (2 to 40; 10).
//   strike game  the old way: the draw-cut lets Y go for the game's own standoff strike, which
//                takes Jin's body, and `gamechain` is reachable. `strike own` (the default since
//                2026-12-06): the draw-cut is the mod's own dash and hit, Jin keeps his body, and
//                no game move, finisher, pair or LB press runs in the standoff (StandoffDash.h).
inline constexpr float kGhostRangeDefault = 1000.0f;  // cm: `ghost range` (standoffs.txt, m)
inline constexpr float kGhostRangeLeast = 200.0f;
inline constexpr float kGhostRangeMost = 4000.0f;
inline constexpr int kChainMostDefault = 5;
inline constexpr int kChainMostLimit = 5;
struct Config {
    bool on = false;
    uint32_t phases = kAllPhases;
    bool firstPerson = true;
    bool anyStart = false;
    bool stickStart = false;
    bool chainTap = true;
    int chainMost = kChainMostDefault;
    bool slowOnly = false;
    uint64_t kickWindowMs = kKickWindowDefaultMs;
    float slow = kSlowDefault;
    uint64_t cutWaitMs = kCutWaitDefaultMs;
    bool graded = false;  // "graded": the kick is judged against the attack (StandoffKick.h)
    bool chainDash = true;   // the dash chain (StandoffDash.h); "gamechain": the game's own
    float dismember = 0.35f; // "dismember p": a dash chain kill's chance to dismember
    bool ghost = true;       // the ghost standoff when the game refuses ("noghost": none)
    float ghostRangeCm = kGhostRangeDefault;  // "ghost range m": its opponent this near at most
    bool strikeOwn = true;   // "strike own|game": the mod's own dash and hit, or the game's strike
};

// A number word ("600", "0.2"), or false.
inline bool NumberWord(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) {
        return false;
    }
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

inline bool Spacing(char ch) { return ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r'; }

inline Config ParseConfig(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    constexpr int kMostWords = 32;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        if (words[i] == "screen") {
            c.firstPerson = false;
        } else if (words[i] == "any") {
            c.anyStart = true;
        } else if (words[i] == "graded") {
            c.graded = true;
        } else if (words[i] == "stick") {
            c.stickStart = true;
        } else if (words[i] == "hold") {
            c.chainTap = false;
        } else if (words[i] == "slowonly") {
            c.slowOnly = true;
        } else if (words[i] == "gamechain") {
            c.chainDash = false;
        } else if (words[i] == "noghost") {
            c.ghost = false;
        } else if (words[i] == "ghost" && i + 2 < count && words[i + 1] == "range") {
            double v = 0.0;
            if (NumberWord(words[i + 2], &v) && v * 100.0 >= kGhostRangeLeast &&
                v * 100.0 <= kGhostRangeMost) {
                c.ghostRangeCm = static_cast<float>(v * 100.0);
                i += 2;
            }
        } else if (words[i] == "strike" && i + 1 < count &&
                   (words[i + 1] == "own" || words[i + 1] == "game")) {
            c.strikeOwn = words[i + 1] == "own";
            ++i;
        } else if (words[i] == "dismember" && i + 1 < count) {
            double v = 0.0;
            if (NumberWord(words[i + 1], &v)) {
                if (v >= 0.0 && v <= 1.0) {
                    c.dismember = static_cast<float>(v);
                }
                ++i;
            }
        } else if (words[i] == "kick" && i + 2 < count && words[i + 1] == "window") {
            double v = 0.0;
            if (NumberWord(words[i + 2], &v) && v >= static_cast<double>(kKickWindowLeastMs) &&
                v <= static_cast<double>(kKickWindowMostMs)) {
                c.kickWindowMs = static_cast<uint64_t>(v);
                i += 2;
            }
        } else if (words[i] == "slow" && i + 1 < count) {
            double v = 0.0;
            if (NumberWord(words[i + 1], &v) && v >= kSlowLeast && v <= kSlowMost) {
                c.slow = static_cast<float>(v);
                ++i;
            }
        } else if (words[i] == "cut" && i + 2 < count && words[i + 1] == "wait") {
            double v = 0.0;
            if (NumberWord(words[i + 2], &v) && v * 1000.0 >= static_cast<double>(kCutWaitLeastMs) &&
                v * 1000.0 <= static_cast<double>(kCutWaitMostMs)) {
                c.cutWaitMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
                i += 2;
            }
        } else if (words[i] == "chain") {
            if (i + 1 < count && words[i + 1].size() == 1 && words[i + 1][0] >= '0' &&
                words[i + 1][0] - '0' <= kChainMostLimit) {
                c.chainMost = words[i + 1][0] - '0';
                ++i;
            }
        } else if (words[i] == "phases") {
            uint32_t mask = 0;
            bool bad = false;
            int j = i + 1;
            for (; j < count && words[j][0] >= '0' && words[j][0] <= '9'; ++j) {
                const std::string& w = words[j];
                if (w.size() != 1 || w[0] - '0' >= kPhases) {
                    bad = true;
                } else {
                    mask |= 1u << (w[0] - '0');
                }
            }
            if (!bad && mask != 0) {
                c.phases = mask;
            }
            i = j - 1;
        }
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
    Own,     // `strike own`: the draw-cut is the mod's own dash and hit; Y stays held, Jin's body
             // stays the player's, until the wait ends (or kOwnHoldMs)
};

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Off: return "off";
        case Step::Settle: return "settling";
        case Step::Hold: return "holding Y";
        case Step::Strike: return "strike";
        case Step::Own: return "the mod's own strike (Y stays held)";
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
    OwnEnd,    // after the mod's own strike: the wait ended (or kOwnHoldMs), Y goes up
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
    // Y is held from the start of the wait, whatever the hands do (the kick's design,
    // StandoffKick.h): the game's standoff needs Y held, and the right hand need not be on
    // the hilt. False: the old way, a still hand on the hilt (or a still blade) holds it.
    bool fromStart = false;
    // `strike own` (standoffs.txt, the default): the draw-cut does not let Y go (the game's
    // strike would take Jin's body): it is the mod's own dash and hit, and Y stays held until the
    // game's wait is over.
    bool own = false;
    // TouchDraw: the right hand at the hilt with no grip, then drawn away fast (bout 227). With
    // the sword stored it is the draw-cut too, at `touchSpeed` over `touchTravel` cm.
    bool touchDraw = false;
    float touchSpeed = 0.0f;
    float touchTravel = 0.0f;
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
    bool own = false;        // with Release: the mod's own strike (Y stays held), not the game's
    bool capped = false;     // with OwnEnd: kOwnHoldMs ran out while the game still waited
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
            if (in.waiting && in.fromStart) {
                step_ = Step::Hold;
                heldAt_ = in.now;
                early_ = false;
                count_ = 0;
                out.event = Event::Holding;
                break;
            }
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
            } else if (in.stored && in.touchDraw) {
                count_ = 0;
                way = Way::DrawCut;  // the hand at the hilt, drawn away: no grip needed
                out.speed = in.touchSpeed;
                out.travel = in.touchTravel;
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
            if (in.own) {
                // The owner (2026-12-06): "we don't use animations, we just dash at and slice":
                // no Y up, so no game strike; the caller dashes and hits.
                step_ = Step::Own;
                strikeAt_ = in.now;
                ownStruck_ = true;
                out.own = true;
                out.event = Event::Release;
                break;
            }
            step_ = Step::Strike;
            strikeAt_ = in.now;
            out.letGoY = true;
            out.event = Event::Release;
            break;
        }
        case Step::Own: {
            const bool capped = in.now - strikeAt_ >= kOwnHoldMs;
            if (!in.waiting || capped) {
                step_ = Step::Off;
                out.letGoY = true;
                out.event = Event::OwnEnd;
                out.capped = capped && in.waiting;
                out.heldMs = in.now - heldAt_;
            }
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
        if (!in.running) {
            ownStruck_ = false;
        }
        out.holdY = step_ == Step::Hold || step_ == Step::Own;
        out.gameBody = step_ == Step::Strike;
        // The game's own standoff draws the sword for its strike: no draw by hand meanwhile,
        // and no redraw when it puts the sword away for the face-off. After the mod's own
        // strike (`strike own`) the draw is the player's hand's again.
        out.freezeDraw = (in.running && !ownStruck_) || step_ == Step::Strike;
        return out;
    }

    Step step() const { return step_; }
    // The kick let Y go (early, a feint or late: StandoffKick.h): the game strikes now, as for
    // a release. Returns how long Y was held, or 0 if it was not.
    uint64_t LetGo(uint64_t now) {
        if (step_ != Step::Hold) {
            return 0;
        }
        step_ = Step::Strike;
        strikeAt_ = now;
        return now - heldAt_ ? now - heldAt_ : 1;
    }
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
    bool ownStruck_ = false;  // the mod's own strike came in this standoff (no freeze after it)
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

// --- The release by the hand at the hilt (2026-12-07) ----------------------------------------
// Bout 227 (12:44:07 to :16): the standoff held Y for the player with "the right hand free" and
// grips=1/0 the whole time: the right hand never took the hilt with its grip, so no draw-cut
// could come, the enemy struck first, and the owner had expected to release it himself. Now the
// right hand AT the hilt (within kTouchHilt cm of where its grip would take hold, NativeDraw
// out.reach), resting there kTouchDwellMs, then drawn away from it at kDrawRate or more and
// kTouchTravel cm further within kTouchWindowMs, is the draw-cut too, grip or not. A hand that
// only passes the hilt (no dwell) does not count.
inline constexpr float kTouchHilt = 12.0f;          // cm
inline constexpr uint64_t kTouchDwellMs = 120;
inline constexpr uint64_t kTouchWindowMs = 350;
inline constexpr float kTouchTravel = 12.0f;         // cm
inline constexpr float kTouchFar = 60.0f;            // cm: out of reach (-1) after a touch

class TouchDraw {
public:
    // `reach`: cm from the right hand to where its grip takes the hilt (-1: out of reach);
    // `speed`: the right wrist, cm/s; `tracked`: the hand is tracked. True on the image the
    // draw is seen; `rate` and `travel` then say how fast and how far.
    bool Update(uint64_t now, float reach, float speed, bool tracked) {
        if (!tracked || !std::isfinite(speed)) {
            touching_ = false;
            ready_ = false;
            return false;
        }
        const bool at = reach >= 0.0f && reach <= kTouchHilt;
        if (at) {
            if (!touching_) {
                touching_ = true;
                touchSince_ = now;
                closest_ = reach;
            }
            closest_ = reach < closest_ ? reach : closest_;
            if (now - touchSince_ >= kTouchDwellMs) {
                ready_ = true;
                leftAt_ = now;
            }
            return false;
        }
        touching_ = false;
        if (!ready_) {
            return false;
        }
        if (now - leftAt_ > kTouchWindowMs) {
            ready_ = false;
            return false;
        }
        const float away = reach >= 0.0f ? reach : kTouchFar;
        if (away - closest_ >= kTouchTravel && speed >= kDrawRate) {
            ready_ = false;
            rate_ = speed;
            travel_ = away - closest_;
            return true;
        }
        return false;
    }
    bool ready() const { return ready_; }
    float rate() const { return rate_; }
    float travel() const { return travel_; }

private:
    bool touching_ = false;
    bool ready_ = false;
    uint64_t touchSince_ = 0;
    uint64_t leftAt_ = 0;
    float closest_ = 0.0f;
    float rate_ = 0.0f;
    float travel_ = 0.0f;
};

// --- The view in a standoff (2026-12-07) -------------------------------------------------------
// Bout 227: "anchor: proposing foot room standoff; winner standoff ... auto-centre 80/80" every
// second of the standoff: the view was corrected the whole time. Now the view turns to the
// first enemy found (a cone of the view, out to kFindFar) during the walk-up only, at most
// kTurnRate, at most kTurnMost in all, and not for less than kTurnLeast; once settled (the
// helper's wait, phase 3 or later, or kWalkUpMs after the start), no more corrections: no
// auto-centre and the anchor held (CameraProbe.cpp) until the strike or the end.
inline constexpr float kFindFar = 4000.0f;          // cm: the start's second, wider search
inline constexpr float kFindCone = 1.0471976f;      // rad: 60 degrees either side of the view
inline constexpr float kTurnRate = 1.5707963f;      // rad/s: 90 degrees a second
inline constexpr float kTurnMost = 2.6179939f;      // rad: 150 degrees
inline constexpr float kTurnLeast = 0.0872665f;     // rad: 5 degrees
inline constexpr uint64_t kWalkUpMs = 2500;
inline constexpr int kWaitPhase = 3;

inline float WrapPi(float a) {
    if (!std::isfinite(a)) return 0.0f;
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

// The turn from `gaze` (heading, radians) to an enemy at (dx, dy) from Jin: 0 when it is under
// kTurnLeast, capped at kTurnMost either way.
inline float TurnToward(float gaze, float dx, float dy) {
    if (!(std::fabs(dx) + std::fabs(dy) > 1.0f)) return 0.0f;
    const float d = WrapPi(std::atan2(dy, dx) - gaze);
    if (std::fabs(d) < kTurnLeast) return 0.0f;
    return d > kTurnMost ? kTurnMost : d < -kTurnMost ? -kTurnMost : d;
}

// The share of `left` (radians) to turn in `dt` seconds: at most kTurnRate.
inline float TurnStep(float left, float dt) {
    if (!std::isfinite(left) || !(dt > 0.0f)) return 0.0f;
    const float most = kTurnRate * (dt > 0.1f ? 0.1f : dt);
    return left > most ? most : left < -most ? -most : left;
}

// Settled in the standoff: running, and in the helper's wait (phase 3 or later) or past the
// walk-up's time.
inline bool Settled(bool running, int phase, uint64_t sinceStart) {
    return running && (phase >= kWaitPhase || sinceStart >= kWalkUpMs);
}

// The enemy's attack tell: his melee move (his comp +0x500, -1 none) starting. True on the
// rising edge, at most once in kTellQuietMs.
inline constexpr uint64_t kTellQuietMs = 1500;
class TellWatch {
public:
    bool Update(uint64_t now, int moveState) {
        const bool moving = moveState >= 0;
        const bool rose = moving && !was_;
        was_ = moving;
        if (!rose || (fired_ && now - firedAt_ < kTellQuietMs)) return false;
        fired_ = true;
        firedAt_ = now;
        return true;
    }
    // Another source of the same tell (the census's attackers): the quiet time is shared.
    bool Fire(uint64_t now) {
        if (fired_ && now - firedAt_ < kTellQuietMs) return false;
        fired_ = true;
        firedAt_ = now;
        return true;
    }
    void Reset() { *this = TellWatch(); }

private:
    bool was_ = false;
    bool fired_ = false;
    uint64_t firedAt_ = 0;
};

// --- The start: the thumb rests on the held scabbard ----------------------------------------
// The owner (2026-12-04): "Grip it and then your thumb stays on the thumb rest". The left grip
// holds the scabbard, and the left thumb rests on the controller's thumb rest (its capacitive
// touch, not a click) for kRestBeatMs, facing enemies: that is the game's own start, D-pad up,
// and NativeDraw shows the thumb pushing the hilt up (the koiguchi). The left stick click (L3)
// never starts it: the owner uses L3 as a test marker, so a click blocks the start for
// kClickBlockMs. A controller with no thumb-rest sensor (its touch action is not there) uses
// the thumb resting on the left stick instead: touched, not clicked, and not pushed.
//
// Facing enemies: a living enemy within kStartRange on the flat, within kStartCone of where the
// player looks, who allows standoffs (his AI flags have AllowStandOff, when they can be read),
// and none of them already attacking Jin (his attack ring; a fight is not a standoff).
inline constexpr float kStartRange = 1500.0f;          // cm
inline constexpr float kStartCone = 0.7853982f;        // rad (45 degrees either side)
inline constexpr float kFightRange = 1000.0f;          // cm: an attacker this near is a fight
inline constexpr uint32_t kAllowStandOff = 0x20000;    // RE-NOTES: [person+0xB8]+0x218
// D-pad up is held this long, like the mod's other presses (the game misses a shorter one).
inline constexpr unsigned kStartPressMs = 150;
// If the helper's phase has not left -1 this long after the press, the game said no.
inline constexpr uint64_t kStartWaitMs = 3000;

struct Foe {
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm, in the world's flat axes
    bool flagsKnown = false;
    uint32_t flags = 0;          // his AI's behaviour flags
    bool attacking = false;      // in Jin's attack ring, not waiting
};

struct Ahead {
    int count = 0;           // facing, near, and allowed
    int refused = 0;         // facing and near, but without AllowStandOff
    bool fight = false;      // somebody near already attacks Jin
    float nearest = -1.0f;   // cm, of those counted
};

// `gaze`: where the player looks, a heading (atan2(y, x)) in the world.
inline Ahead FoesAhead(const Foe* foes, int n, float gaze) {
    Ahead a;
    const float look[2] = {std::cos(gaze), std::sin(gaze)};
    for (int i = 0; i < n; ++i) {
        const Foe& f = foes[i];
        const float cm = std::sqrt(f.dx * f.dx + f.dy * f.dy);
        if (f.attacking && cm <= kFightRange) {
            a.fight = true;
        }
        if (cm > kStartRange || cm < 1.0f) {
            continue;
        }
        const float along = (f.dx * look[0] + f.dy * look[1]) / cm;
        if (along < std::cos(kStartCone)) {
            continue;
        }
        if (f.flagsKnown && !(f.flags & kAllowStandOff)) {
            ++a.refused;
            continue;
        }
        ++a.count;
        a.nearest = a.nearest < 0.0f || cm < a.nearest ? cm : a.nearest;
    }
    return a;
}

// The nearest of `foes` within `reach` and `cone` (radians either side) of `gaze`, or -1;
// with no gaze known, the nearest within reach.
inline int Opponent(const Foe* foes, int n, bool gazeKnown, float gaze, float reach, float cone) {
    int best = -1;
    float bestCm = reach;
    for (int i = 0; i < n; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > bestCm) continue;
        if (gazeKnown && cm > 1.0f &&
            std::fabs(WrapPi(std::atan2(foes[i].dy, foes[i].dx) - gaze)) > cone) {
            continue;
        }
        best = i;
        bestCm = cm;
    }
    return best;
}

enum class StartWhy : uint8_t {
    None,        // no start gesture now
    Pressed,     // D-pad up goes to the game
    InStandoff,  // one runs, or was just asked for
    NoScabbard,  // the left hand does not hold the scabbard
    Drawn,       // the sword is not in the scabbard
    Fight,       // somebody already attacks Jin
    NoFoe,       // nobody in front who allows it: nothing happens
};

inline const char* StartWhyName(StartWhy w) {
    switch (w) {
        case StartWhy::None: return "none";
        case StartWhy::Pressed: return "D-pad up for the game's standoff";
        case StartWhy::InStandoff: return "a standoff already runs";
        case StartWhy::NoScabbard: return "the left hand does not hold the scabbard";
        case StartWhy::Drawn: return "the sword is out";
        case StartWhy::Fight: return "a fight, not a standoff";
        case StartWhy::NoFoe: return "no enemy in front who allows a standoff";
    }
    return "?";
}

struct StartInput {
    uint64_t now = 0;
    bool gesture = false;     // the thumb's beat on the held scabbard is complete now (RestBeat)
    bool scabbard = false;    // the left hand holds the scabbard
    bool stored = false;      // the katana is in it
    bool running = false;     // Watch: a standoff runs
    Ahead ahead;              // asked only for a gesture
    bool anyStart = false;    // standoffs.txt "any"
    // The ghost standoff (StandoffGhost.h): after D-pad up, this long without the game's
    // standoff is the game's refusal (0: wait kStartWaitMs and only log it).
    uint64_t ghostAfterMs = 0;
};

struct StartOutput {
    StartWhy why = StartWhy::None;  // for a gesture
    bool pressUp = false;           // press D-pad up now
    bool ours = false;              // this gesture is the standoff's (no draw by hand from it)
    bool starting = false;          // waiting for the game to start it
    bool started = false;           // the game started it (once)
    bool refused = false;           // the game did not, in kStartWaitMs (once)
    bool ghost = false;             // the game did not, in ghostAfterMs: the ghost's turn (once)
};

class Starter {
public:
    StartOutput Update(const StartInput& in) {
        StartOutput out;
        if (starting_ && in.running) {
            starting_ = false;
            out.started = true;
        } else if (starting_ && in.ghostAfterMs > 0 && in.now - pressedAt_ >= in.ghostAfterMs) {
            starting_ = false;
            out.ghost = true;
        } else if (starting_ && in.now - pressedAt_ >= kStartWaitMs) {
            starting_ = false;
            out.refused = true;
        }
        if (in.gesture) {
            out.why = !in.scabbard            ? StartWhy::NoScabbard
                      : in.running || starting_ ? StartWhy::InStandoff
                      : !in.stored            ? StartWhy::Drawn
                      : in.ahead.fight        ? StartWhy::Fight
                      : in.ahead.count == 0 && !in.anyStart ? StartWhy::NoFoe
                                                            : StartWhy::Pressed;
            if (out.why == StartWhy::Pressed) {
                out.pressUp = true;
                starting_ = true;
                pressedAt_ = in.now;
            }
            // In a standoff (or its start) the gesture is the standoff's too: no draw starts.
            out.ours = out.why == StartWhy::Pressed || out.why == StartWhy::InStandoff;
        }
        out.starting = starting_;
        return out;
    }

    bool starting() const { return starting_; }

private:
    bool starting_ = false;
    uint64_t pressedAt_ = 0;
};

// The thumb's beat. Each image, from the pose job: whether the left grip holds the scabbard,
// the sword is in it, and the left thumb's sensors. Fires once when the thumb has rested for
// kRestBeatMs, then again every kRestRetryMs while it stays (the player may turn to face the
// enemies with the thumb already down), until Spend: a D-pad up went out, and the thumb must
// be lifted (or the scabbard let go) before the next.
inline constexpr uint64_t kRestBeatMs = 400;
inline constexpr uint64_t kRestRetryMs = 1000;
inline constexpr uint64_t kClickBlockMs = 1000;
// The fallback on the stick: the stick pushed further than this is walking, not resting.
inline constexpr float kRestingStick = 0.25f;

enum class ThumbBy : uint8_t { Rest, Stick };

inline const char* ThumbByName(ThumbBy by) {
    return by == ThumbBy::Rest ? "the thumb rest" : "the left stick touched (no thumb-rest sensor)";
}

struct RestInput {
    uint64_t now = 0;
    bool scabbard = false;   // the left grip holds the scabbard
    bool stored = false;     // the katana is in it
    int rest = -1;           // the left thumb rest's touch: -1 no such sensor, 0 or 1
    int stickTouch = -1;     // the left stick's touch: -1 no such sensor, 0 or 1
    float stick = 0.0f;      // how far the left stick is pushed, 0 to 1
    bool click = false;      // the left stick click (L3) is down
    bool stickOnly = false;  // standoffs.txt "stick"
};

struct RestOutput {
    bool fire = false;       // the beat is complete: a start gesture now
    bool retry = false;      // ... and it is a repeat within this hold
    bool resting = false;    // the thumb rests on the held scabbard now (counting or fired)
    bool clicked = false;    // L3 went down while it rested: blocked
    ThumbBy by = ThumbBy::Rest;
};

class RestBeat {
public:
    RestOutput Update(const RestInput& in) {
        RestOutput out;
        out.by = in.rest >= 0 && !in.stickOnly ? ThumbBy::Rest : ThumbBy::Stick;
        const bool thumb = out.by == ThumbBy::Rest
                               ? in.rest == 1
                               : in.stickTouch == 1 && !in.click && in.stick < kRestingStick;
        if (in.click) {
            out.clicked = down_;
            blockedUntil_ = in.now + kClickBlockMs;
        }
        const bool down = in.scabbard && in.stored && thumb && in.now >= blockedUntil_;
        if (!down) {
            down_ = spent_ = false;
            fired_ = 0;
            return out;
        }
        if (!down_) {
            down_ = true;
            since_ = in.now;
            fired_ = 0;
        }
        out.resting = true;
        if (!spent_ && in.now - since_ >= kRestBeatMs &&
            (fired_ == 0 || in.now - fired_ >= kRestRetryMs)) {
            out.fire = true;
            out.retry = fired_ != 0;
            fired_ = in.now;
        }
        return out;
    }

    // A D-pad up went out from this hold: no more until the thumb is lifted.
    void Spend() { spent_ = true; }

private:
    bool down_ = false;
    bool spent_ = false;
    uint64_t since_ = 0;
    uint64_t fired_ = 0;
    uint64_t blockedUntil_ = 0;
};

// --- The cues: the controllers buzz with the enemy ----------------------------------------
// The owner asked for VR cues, as for a quick-time event. The game's windup flag of the target
// (IS_TARGET_IN_STANDOFF_WINDUP) is not found in memory yet, so for now:
//   - a soft tick in both hands when the helper's phase changes in a standoff (its steps, as
//     the game paces them);
//   - a strong pulse when an enemy near enters Jin's attack ring during the wait: the attack
//     is coming. A feint may be in the ring too [guess], so the pulse says "now or never" only
//     as much as the game's own tells do; the player still reads him.
inline constexpr float kPhaseTick = 0.3f;
inline constexpr unsigned kPhaseTickMs = 40;
inline constexpr float kAttackPulse = 0.9f;
inline constexpr unsigned kAttackPulseMs = 120;

struct CueOut {
    float strength = 0.0f;  // 0: none
    unsigned ms = 0;
    bool attack = false;    // the strong one
};

class Cue {
public:
    CueOut Update(bool running, bool phaseChanged, int attackers) {
        CueOut c;
        if (!running) {
            attackers_ = 0;
            return c;
        }
        if (attackers > attackers_) {
            c.strength = kAttackPulse;
            c.ms = kAttackPulseMs;
            c.attack = true;
        } else if (phaseChanged) {
            c.strength = kPhaseTick;
            c.ms = kPhaseTickMs;
        }
        attackers_ = attackers;
        return c;
    }

private:
    int attackers_ = 0;
};

// --- The view: the standoff stays in Jin's eyes -------------------------------------------
// While the game starts or runs a standoff, its own cameras (the approach, the face-off, the
// strike) are treated as the player's: the view stays in Jin's head, from the headset, and the
// floating UI's screen does not take over (it opens only for a scripted camera). "screen" in
// standoffs.txt keeps the old virtual screen.
inline bool KeepView(const Config& c, bool running, bool starting, bool strike) {
    return c.on && c.firstPerson && (running || starting || strike);
}

}  // namespace tsv::standoff
