#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/StandoffInput.h"
#include "game/SwingAim.h"

// Standoffs in VR, the chain (docs/STANDOFF-STATUS.md): the pure part, tested in
// tests/standoff_input_selftest.cpp. Standoff.cpp ties it to the game.
//
// The owner (2026-12-04): "then we QTE through enemies with VR motion swings. And we'll tween
// through the animations like we have been doing for the finishers." After the first kill
// (the game's, judged by the game: StandoffInput.h's Hold), the next enemies of the game's
// chain come one by one. Each is cut by a real swing of the player's right hand: fast enough
// and a cut (not a thrust), seen from the controller itself, never by the blade touching him.
// A swing taps Y for the game, which plays its own chained kill (StandOffSubsequent), and the
// game has Jin's body for it the same way it has it for a finisher (realhit::Finishing, so the
// FinisherGate's ease lets go of his arms and glides them back after).
//
// What is not known (2026-12-04, nothing here has run in the game): whether the game wants a
// press of Y (a tap, the default here) or a hold and a release (standoffs.txt "hold") for its
// chained kills, and whether it slows its own time in the chain. The mod has no slow motion of
// its own: SlowMotion.h only reads the game's time scale (+0x149EE00), and no writer of it is
// known. "slowonly" in standoffs.txt makes a chained swing count only while the game's own
// time is slowed, once the bout shows that it is.
namespace tsv::standoff {

// --- The swing ----------------------------------------------------------------------------
// From the right controller (the wrist in the world, z up), not from the shown blade: in the
// chain the game's animation has the blade, so its tip speed is the game's, not the player's.
// A swing: the hand at kChainHand or more over the newest kSwingRateMs (at least kRateSamples
// images), its way read from where it was kSwingSpanMs ago (swingaim::Classify). One swing is
// one cut: the hand must slow below kChainRearm before the next counts.
inline constexpr float kChainHand = 500.0f;      // cm/s, the hand (its tip is about twice that)
inline constexpr float kChainRearm = 200.0f;     // cm/s
inline constexpr uint64_t kSwingSpanMs = 150;
inline constexpr uint64_t kSwingRateMs = 40;
inline constexpr float kHandJump = 25.0f;        // cm in one image: a jump of the tracking

struct SwingSeen {
    bool swing = false;     // a fast swing, this image
    bool cut = false;       // ... and a cut (not a thrust)
    swingaim::Way way = swingaim::Way::None;  // None: Jin's facing not known
    float speed = 0.0f;     // cm/s, the hand
    float travel = 0.0f;    // cm, in kSwingSpanMs
    float degrees = 0.0f;   // swingaim's, across Jin's view
};

class SwingWatch {
public:
    // `at`: the right wrist in the world (cm); `forward`: Jin's facing on the ground (x, y),
    // or {0, 0} when not known (then every fast swing is taken for a cut).
    SwingSeen Update(uint64_t now, const float at[3], bool tracked, const float forward[2]) {
        SwingSeen seen;
        if (!tracked) {
            count_ = 0;
            return seen;
        }
        if (count_ > 0) {
            const Sample& last = samples_[count_ - 1];
            const float d[3] = {at[0] - last.at[0], at[1] - last.at[1], at[2] - last.at[2]};
            if (std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) > kHandJump) {
                count_ = 0;  // a jump: start again from here
            }
        }
        Note(now, at);
        // The speed over the newest kSwingRateMs.
        const Sample& last = samples_[count_ - 1];
        const Sample* rateFrom = nullptr;
        const Sample* spanFrom = nullptr;
        int images = 1;
        for (int i = count_ - 2; i >= 0; --i) {
            const Sample& s = samples_[i];
            if (now - s.ms > kSwingSpanMs) {
                break;
            }
            spanFrom = &s;
            if (!rateFrom) {
                ++images;
                if (now - s.ms >= kSwingRateMs) {
                    rateFrom = &s;
                }
            }
        }
        if (!rateFrom || images < kRateSamples) {
            return seen;
        }
        const float seconds = static_cast<float>(last.ms - rateFrom->ms) / 1000.0f;
        const float m[3] = {last.at[0] - rateFrom->at[0], last.at[1] - rateFrom->at[1],
                            last.at[2] - rateFrom->at[2]};
        const float speed =
            seconds > 0.0f ? std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]) / seconds : 0.0f;
        speed_ = speed;
        if (speed < kChainRearm) {
            armed_ = true;
        }
        if (!armed_ || speed < kChainHand) {
            return seen;
        }
        const float t[3] = {last.at[0] - spanFrom->at[0], last.at[1] - spanFrom->at[1],
                            last.at[2] - spanFrom->at[2]};
        const float travel = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (!(travel >= swingaim::kShortest)) {
            return seen;  // fast, but not far yet: the next image may tell
        }
        const bool facing = forward[0] * forward[0] + forward[1] * forward[1] > 1e-6f;
        seen.swing = true;
        seen.speed = speed;
        seen.travel = travel;
        if (facing) {
            const swingaim::Aim aim =
                swingaim::Classify(spanFrom->at, last.at, forward, false, speed, false);
            seen.way = aim.way;
            seen.degrees = aim.degrees;
            seen.cut = aim.way != swingaim::Way::Thrust && aim.way != swingaim::Way::None;
        } else {
            seen.cut = true;
        }
        armed_ = false;
        return seen;
    }

    bool armed() const { return armed_; }
    float speed() const { return speed_; }
    // The next swing counts only after the hand has slowed (after the first strike's draw-cut).
    void Disarm() { armed_ = false; }

private:
    struct Sample {
        uint64_t ms;
        float at[3];
    };
    static constexpr int kSamples = 64;

    void Note(uint64_t now, const float at[3]) {
        if (count_ == kSamples) {
            std::memmove(samples_, samples_ + 1, sizeof(Sample) * (kSamples - 1));
            --count_;
        }
        samples_[count_] = {now, {at[0], at[1], at[2]}};
        ++count_;
    }

    Sample samples_[kSamples] = {};
    int count_ = 0;
    bool armed_ = false;
    float speed_ = 0.0f;
};

// --- The chain ----------------------------------------------------------------------------
// From the first strike's release (Y up), while the game's standoff runs:
//   Armed  kChainGapMs, so the first draw-cut's follow-through is never the second swing;
//   Open   a cut taps Y (kChainTapMs) and is a Cut; a thrust is not a cut; nothing for
//          kChainIdleMs: no next enemy came, Done;
//   Cut    the game has Jin's body for its chained kill (as for a finisher), at least
//          kStrikeMinMs and at most kStrikeMaxMs (never ended in the middle: bout 23). From
//          kChainNextMs after the tap the next swing may already cut (a quick chain). Then
//          Open again, or Done once `most` were cut;
//   Done   nothing until the standoff ends.
// The standoff ending (the phase back at -1) ends the chain at once, except a Cut, which keeps
// his body for its kStrikeMinMs.
inline constexpr uint64_t kChainGapMs = 600;
inline constexpr uint64_t kChainNextMs = 400;
inline constexpr uint64_t kChainIdleMs = 6000;
inline constexpr unsigned kChainTapMs = 150;  // as the mod's other presses (the game misses less)

enum class ChainStep : uint8_t { Off, Armed, Open, Cut, Done };

inline const char* ChainStepName(ChainStep s) {
    switch (s) {
        case ChainStep::Off: return "off";
        case ChainStep::Armed: return "armed";
        case ChainStep::Open: return "open";
        case ChainStep::Cut: return "cut";
        case ChainStep::Done: return "done";
    }
    return "?";
}

enum class ChainEvent : uint8_t {
    None,
    Armed,    // the first strike's release: the chain waits kChainGapMs
    Opened,   // swings count from now
    Cut,      // a swing cut: Y tapped
    Thrust,   // a fast swing that is not a cut: ignored
    NotSlow,  // "slowonly", and the game's time is not slowed: ignored
    Closed,   // the chain is over (ChainEnd says why)
};

enum class ChainEnd : uint8_t { None, StandoffOver, Idle, AllCut };

inline const char* ChainEndName(ChainEnd e) {
    switch (e) {
        case ChainEnd::None: return "none";
        case ChainEnd::StandoffOver: return "the standoff ended";
        case ChainEnd::Idle: return "no next enemy came";
        case ChainEnd::AllCut: return "all of the chain was cut";
    }
    return "?";
}

struct ChainInput {
    uint64_t now = 0;
    bool running = false;    // Watch: the game's standoff runs
    bool released = false;   // the first strike's Y went up this image (Hold: Event::Release)
    SwingSeen swing;
    bool slow = false;       // the game's time is slowed now (SlowMotion.h's reading)
    int most = kChainMostDefault;  // standoffs.txt "chain N"
    bool slowOnly = false;   // standoffs.txt "slowonly"
};

struct ChainOutput {
    bool tapY = false;       // press Y for kChainTapMs now
    bool gameBody = false;   // the game's chained kill has Jin's body
    ChainEvent event = ChainEvent::None;
    ChainEnd end = ChainEnd::None;
    int count = 0;           // chained kills cut so far in this standoff
};

class Chain {
public:
    ChainOutput Update(const ChainInput& in) {
        ChainOutput out;
        switch (step_) {
        case ChainStep::Off:
            if (in.released && in.running && in.most > 0) {
                step_ = ChainStep::Armed;
                at_ = in.now;
                count_ = 0;
                out.event = ChainEvent::Armed;
            }
            break;
        case ChainStep::Armed:
            if (!in.running) {
                Close(&out, ChainEnd::StandoffOver, ChainStep::Off);
            } else if (in.now - at_ >= kChainGapMs) {
                step_ = ChainStep::Open;
                at_ = in.now;
                out.event = ChainEvent::Opened;
            }
            break;
        case ChainStep::Open:
            if (!in.running) {
                Close(&out, ChainEnd::StandoffOver, ChainStep::Off);
            } else if (in.swing.swing) {
                Try(in, &out);
            } else if (in.now - at_ >= kChainIdleMs) {
                Close(&out, ChainEnd::Idle, ChainStep::Done);
            }
            break;
        case ChainStep::Cut: {
            const uint64_t since = in.now - cutAt_;
            if (in.swing.swing && in.running && since >= kChainNextMs && count_ < in.most) {
                Try(in, &out);
                break;
            }
            if (since >= kStrikeMaxMs || (since >= kStrikeMinMs && !in.running)) {
                if (!in.running) {
                    Close(&out, ChainEnd::StandoffOver, ChainStep::Off);
                } else if (count_ >= in.most) {
                    Close(&out, ChainEnd::AllCut, ChainStep::Done);
                } else {
                    step_ = ChainStep::Open;
                    at_ = in.now;
                }
            } else if (since >= kStrikeMinMs && count_ < in.most) {
                step_ = ChainStep::Open;  // his body back between kills; the idle counts from here
                at_ = in.now;
            }
            break;
        }
        case ChainStep::Done:
            if (!in.running) {
                step_ = ChainStep::Off;
            }
            break;
        }
        out.gameBody = step_ == ChainStep::Cut;
        out.count = count_;
        return out;
    }

    ChainStep step() const { return step_; }
    int count() const { return count_; }
    // The chain took this standoff over (so the first strike's Hold does not hold Y again).
    bool active() const { return step_ != ChainStep::Off; }

private:
    void Try(const ChainInput& in, ChainOutput* out) {
        if (!in.swing.cut) {
            out->event = ChainEvent::Thrust;
        } else if (in.slowOnly && !in.slow) {
            out->event = ChainEvent::NotSlow;
        } else {
            ++count_;
            step_ = ChainStep::Cut;
            cutAt_ = in.now;
            out->tapY = true;
            out->event = ChainEvent::Cut;
        }
    }

    void Close(ChainOutput* out, ChainEnd why, ChainStep next) {
        step_ = next;
        out->event = ChainEvent::Closed;
        out->end = why;
    }

    ChainStep step_ = ChainStep::Off;
    uint64_t at_ = 0;
    uint64_t cutAt_ = 0;
    int count_ = 0;
};

}  // namespace tsv::standoff
