#pragma once

// Riding by the reins' motions (2026-12-08). The owner, after bout 234: "the motion controls
// need a complete rework. They're too confusing. They should be natural and simple." His design:
//
//   push the held reins forward (away from the body)   go, at a trot
//   pull them back toward the chest                    slow, and further, stop
//   move them left or right, as you would steer        turn that way, in proportion
//   shake the hand up and down so the reins whip       one speed step up: trot -> canter ->
//     (the "moosh")                                    gallop; it takes a few whips
//   nothing                                            the gait goes on; with no whip for
//                                                      `decay` s it settles one step back
//
// The rules (reins.txt words, `steer gesture` the default, `steer old` for Reins.h's own):
//   - The hands are read from where each took the reins (its neutral), in the player's frame
//     (x forward, y left, z up, cm; ReinSteer.h StageToRider). With two hands their middle
//     counts; with one, that hand. Either hand, either rein, one hand or two: one rule.
//   - GO: the middle pushed `push` cm forward (8) starts a standing horse at a trot. It goes on
//     with the hands back at rest (no need to hold them out); another push re-arms below half.
//   - SLOW and STOP: pulled back past `pull` cm (8) the stick eases off, and at `stop` cm (20)
//     the horse stops and stands; a pull also drops a canter or a gallop to the trot. Held at
//     the stop for kReverseHold s, or `reverse` cm further, it backs up, as before.
//   - TURN: the middle `turn` cm (13) to a side is a full turn, linear past `dead` cm (2); and
//     `twist` (0.5) of the two hands' forward difference counts as sideways (the left hand back
//     and the right forward turns left, as pulling the left rein would). Smoothed over `smooth`.
//   - WHIP: a quick down stroke of a hand of at least `whip` cm (5) within kStroke s, right
//     after it rose at least kRise of that within kRiseMost s (the up and down of a shake), and
//     more down than sideways or forward (kVertical). One whip per kWhipRest s, whichever hands.
//     Standing, a whip starts the trot; going, it raises one step; at the gallop, nothing more.
//   - DECAY: with no whip for `decay` s (8) the gait settles one step (gallop -> canter ->
//     trot), never below the trot while going; `decay 0` holds it until a pull. Chosen so that
//     the horse does not stay at a gallop forever while the player looks around, and slow
//     enough that a whip every few seconds keeps it there, as a rider's would.
//   - The stick the game gets: the trot `trot` (0.55) of the stick, the canter `canter` (1.0),
//     the gallop the canter's stick and one click of L3 (the game's gallop; a second click
//     ends it, so the click is only sent while the horse is not galloping, GaitPress).
//
// Pure logic, no game code: tested in tests/rein_gesture_selftest.cpp. Reins.h feeds it the
// offsets and HeadTracking.cpp sends the stick and the click.

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::reingesture {

enum class Gait { Stand, Trot, Canter, Gallop, Back };

inline const char* GaitName(Gait g) {
    switch (g) {
        case Gait::Stand: return "STAND";
        case Gait::Trot: return "TROT";
        case Gait::Canter: return "CANTER";
        case Gait::Gallop: return "GALLOP";
        case Gait::Back: return "BACK UP";
    }
    return "?";
}

// Why the gait changed this update.
enum class Why { None, Push, Pull, Stop, Whip, WhipGo, Top, Decay, Reverse, Took, Moving };

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::None: return "";
        case Why::Push: return "the reins pushed forward: go";
        case Why::Pull: return "the reins pulled back: slower, to the trot";
        case Why::Stop: return "the reins pulled to the stop: stand";
        case Why::Whip: return "a whip of the reins: one step faster";
        case Why::WhipGo: return "a whip of the reins from standing: go";
        case Why::Top: return "a whip at the gallop: already the fastest";
        case Why::Decay: return "no whip for a while: one step slower";
        case Why::Reverse: return "held at the stop: back up";
        case Why::Took: return "the reins taken";
        case Why::Moving: return "the reins taken while moving: the gait as fast as the horse";
    }
    return "?";
}

struct Config {
    bool on = true;         // steer gesture (the default); false: steer old (Reins.h)
    float push = 8.0f;      // cm forward: go
    float pull = 8.0f;      // cm back: starts to slow
    float stop = 20.0f;     // cm back: stop
    float turn = 13.0f;     // cm sideways: a full turn
    float dead = 2.0f;      // cm sideways that steer nothing
    float twist = 0.5f;     // share of the hands' forward difference that steers (0: none)
    float whip = 5.0f;      // cm, a whip's down stroke
    float decay = 8.0f;     // s with no whip for one step slower (0: hold until a pull)
    float trot = 0.55f;     // the stick for the trot
    float canter = 1.0f;    // and for the canter (and the gallop, with L3)
    float smooth = 0.1f;    // s the steer follows over
    float reverse = 8.0f;   // cm past the stop: back up at once (0: never)
};

inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.push == b.push && a.pull == b.pull && a.stop == b.stop &&
           a.turn == b.turn && a.dead == b.dead && a.twist == b.twist && a.whip == b.whip &&
           a.decay == b.decay && a.trot == b.trot && a.canter == b.canter &&
           a.smooth == b.smooth && a.reverse == b.reverse;
}

// A number word within [lo, hi].
inline bool Number(const std::string& w, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (!end || *end != '\0' || end == w.c_str() || !std::isfinite(v) || v < lo || v > hi) {
        return false;
    }
    *out = v;
    return true;
}

// reins.txt's gesture words (each line one; any other line is not theirs):
//   steer gesture | steer old
//   push <cm 2-30>  pull <cm 2-30>  stop <cm 5-50>  turn <cm 3-60>  dead <cm 0-15>
//   twist <0-2>  whip <cm 2-20>  decay <s 0-120>  trot <0.1-1>  canter <0.1-1>
//   smooth <s 0-1>  reverse <cm 0-40>
// `bad` counts the gesture lines not understood (each keeps its default).
inline Config Parse(const std::string& text, int* bad = nullptr) {
    Config c;
    int wrong = 0;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        for (char& ch : line) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        std::istringstream in(line);
        std::vector<std::string> w;
        for (std::string word; in >> word;) {
            w.push_back(word);
        }
        if (w.empty()) {
            continue;
        }
        if (w[0] == "steer") {
            if (w.size() == 2 && (w[1] == "gesture" || w[1] == "old")) {
                c.on = w[1] == "gesture";
            } else {
                ++wrong;
            }
            continue;
        }
        struct Word {
            const char* name;
            float lo, hi;
            float* to;
        };
        const Word words[] = {{"push", 2.0f, 30.0f, &c.push},   {"pull", 2.0f, 30.0f, &c.pull},
                              {"stop", 5.0f, 50.0f, &c.stop},   {"turn", 3.0f, 60.0f, &c.turn},
                              {"dead", 0.0f, 15.0f, &c.dead},   {"twist", 0.0f, 2.0f, &c.twist},
                              {"whip", 2.0f, 20.0f, &c.whip},   {"decay", 0.0f, 120.0f, &c.decay},
                              {"trot", 0.1f, 1.0f, &c.trot},    {"canter", 0.1f, 1.0f, &c.canter},
                              {"smooth", 0.0f, 1.0f, &c.smooth},
                              {"reverse", 0.0f, 40.0f, &c.reverse}};
        bool known = false;
        for (const Word& word : words) {
            if (w[0] == word.name) {
                known = true;
                float v = 0.0f;
                if (w.size() == 2 && Number(w[1], word.lo, word.hi, &v)) {
                    *word.to = v;
                } else {
                    ++wrong;
                }
            }
        }
        (void)known;  // other words are the rope's (ReinRope.h) or not ours
    }
    if (c.stop < c.pull + 2.0f) {
        c.stop = c.pull + 2.0f;
    }
    if (c.turn < c.dead + 2.0f) {
        c.turn = c.dead + 2.0f;
    }
    if (bad) {
        *bad = wrong;
    }
    return c;
}

// One hand's whips: a quick down stroke right after a rise (the up and down of a shake).
class WhipDetector {
public:
    static constexpr float kHysteresis = 1.0f;  // cm a turn of the motion must go to count
    static constexpr float kStroke = 0.25f;     // s, the most a whip's down stroke takes
    static constexpr float kRise = 0.4f;        // of `whip`, the rise before it at least
    static constexpr float kRiseMost = 0.6f;    // s before the top that rise is looked for
    static constexpr float kVertical = 1.5f;    // the stroke's other travel at most this times
                                                // its drop
    static constexpr int kSamples = 128;        // the heights kept (0.6 s at up to 210 Hz)

    void Reset() { *this = WhipDetector{}; }

    // `p` the hand (x forward, y left, z up, cm), `t` the clock (s). True once per whip.
    bool Update(const float p[3], float t, float whip) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) ||
            !std::isfinite(t) || !(whip > 0.0f)) {
            Reset();
            return false;
        }
        Keep(p[2], t);
        if (!init_) {
            init_ = true;
            Set(peak_, p, t);
            Set(trough_, p, t);
            falling_ = false;
            riseAmp_ = 0.0f;
            return false;
        }
        if (!falling_) {
            if (p[2] >= peak_.z) {
                Set(peak_, p, t);
            } else if (peak_.z - p[2] > kHysteresis) {
                // The top: how far the hand rose to it within kRiseMost.
                riseAmp_ = peak_.z - Lowest(peak_.t - kRiseMost, peak_.t);
                falling_ = true;
                fired_ = false;
                Set(trough_, p, t);
            }
        } else {
            if (p[2] <= trough_.z) {
                Set(trough_, p, t);
            } else if (p[2] - trough_.z > kHysteresis) {
                falling_ = false;  // rising again from the bottom
                Set(peak_, p, t);
            }
        }
        if (!falling_ || fired_) {
            return false;
        }
        const float drop = peak_.z - trough_.z;
        const float across = std::sqrt((trough_.x - peak_.x) * (trough_.x - peak_.x) +
                                       (trough_.y - peak_.y) * (trough_.y - peak_.y));
        if (drop >= whip && trough_.t - peak_.t <= kStroke && riseAmp_ >= kRise * whip &&
            across <= kVertical * drop) {
            fired_ = true;
            return true;
        }
        return false;
    }

private:
    struct Mark {
        float x = 0.0f, y = 0.0f, z = 0.0f, t = 0.0f;
    };
    static void Set(Mark& m, const float p[3], float t) {
        m.x = p[0];
        m.y = p[1];
        m.z = p[2];
        m.t = t;
    }
    void Keep(float z, float t) {
        heights_[next_] = z;
        times_[next_] = t;
        next_ = (next_ + 1) % kSamples;
        count_ = count_ < kSamples ? count_ + 1 : kSamples;
    }
    // The lowest height kept between `from` and `to` (s).
    float Lowest(float from, float to) const {
        float low = peak_.z;
        for (int i = 0; i < count_; ++i) {
            if (times_[i] >= from && times_[i] <= to && heights_[i] < low) {
                low = heights_[i];
            }
        }
        return low;
    }
    bool init_ = false;
    bool falling_ = false;
    bool fired_ = false;
    Mark peak_, trough_;
    float riseAmp_ = 0.0f;
    float heights_[kSamples] = {};
    float times_[kSamples] = {};
    int next_ = 0;
    int count_ = 0;
};

inline constexpr float kWhipRest = 0.3f;     // s between two whips (both hands count once)
inline constexpr float kReverseHold = 0.5f;  // s held at the stop: back up
inline constexpr float kGalloping = 650.0f;  // cm/s: faster than a full stick (420 to 490)
inline constexpr float kCantering = 330.0f;  // cm/s: a horse this fast when taken: a canter
inline constexpr float kTrotting = 100.0f;   // cm/s: and this fast, a trot

struct Input {
    bool held[2] = {};
    float off[2][3] = {};  // each held hand from its neutral (x forward, y left, z up, cm)
    float at[2][3] = {};   // each held hand where it is (same frame), for the whips
    float dt = 0.0f;
    float speed = -1.0f;   // the horse, cm/s (-1 not known)
};

struct Output {
    bool any = false;
    Gait gait = Gait::Stand;
    Why why = Why::None;
    bool changed = false;   // the gait is not last update's
    float forward = 0.0f;   // cm the held hands' middle is forward (negative: back)
    float sideways = 0.0f;  // cm to the left, with the twist
    float twist = 0.0f;     // cm, the right hand forward of the left, halved
    float steer = 0.0f;     // -1 full right to 1 full left
    float brake = 0.0f;     // 0 to 1
    float stick = 0.0f;     // the stick's length for the gait, before the brake
    bool whip = false;      // a whip counted now
    int whips = 0;          // whips counted since the reins were taken
    bool reverse = false;
    int hands = 0;
};

inline float Clamp(float v, float lo, float hi) {
    return std::isfinite(v) ? (v < lo ? lo : v > hi ? hi : v) : lo;
}

// `v` cm to -1..1: 0 within `dead`, then linear to 1 at `full` (ReinSteer.h's Curve).
inline float Curve(float v, float dead, float full) {
    if (!std::isfinite(v)) {
        return 0.0f;
    }
    const float size = std::fabs(v);
    if (!(size > dead)) {
        return 0.0f;
    }
    const float span = full - dead;
    const float t = span > 0.0f ? std::fmin(1.0f, (size - dead) / span) : 1.0f;
    return std::copysign(t, v);
}

class Gesture {
public:
    void Reset() { *this = Gesture{}; }
    Gait gait() const { return Shown(); }
    int level() const { return level_; }
    bool moving() const { return moving_; }

    Output Update(const Config& c, const Input& in) {
        Output out;
        const bool timeOk = std::isfinite(in.dt) && in.dt >= 0.0f && in.dt <= 0.5f;
        const float dt = timeOk ? in.dt : 0.0f;
        int hands = 0;
        float fwd = 0.0f, side = 0.0f;
        for (int h = 0; h < 2; ++h) {
            if (in.held[h]) {
                fwd += in.off[h][0];
                side += in.off[h][1];
                ++hands;
            }
        }
        out.hands = hands;
        if (hands == 0) {
            const Gait was = Shown();
            const bool had = taken_;
            *this = Gesture{};
            out.gait = Gait::Stand;
            out.changed = had && was != Gait::Stand;
            return out;
        }
        out.any = true;
        const Gait was = Shown();
        Why why = Why::None;
        if (!taken_) {
            // Taken: a moving horse keeps its gait (no sudden stop), a standing one stands.
            taken_ = true;
            if (in.speed >= kTrotting) {
                moving_ = true;
                level_ = in.speed >= kGalloping ? 2 : in.speed >= kCantering ? 1 : 0;
                why = Why::Moving;
            } else {
                why = Why::Took;
            }
        }
        fwd /= static_cast<float>(hands);
        side /= static_cast<float>(hands);
        if (hands == 2) {
            out.twist = 0.5f * (in.off[1][0] - in.off[0][0]);
        }
        if (hands != hands_) {  // a hand came or went: its jump is no whip
            for (WhipDetector& w : whips_) {
                w.Reset();
            }
            hands_ = hands;
        }
        clock_ += dt;
        sinceWhip_ += dt;
        out.forward = fwd;
        out.sideways = side + (std::isfinite(c.twist) ? c.twist : 0.0f) * out.twist;
        // The brake and the stop.
        const float back = -fwd;
        const float span = c.stop - c.pull;
        out.brake = back > c.pull ? (span > 0.0f ? Clamp((back - c.pull) / span, 0.0f, 1.0f) : 1.0f)
                                  : 0.0f;
        const bool pulling = back > c.pull;
        if (pulling) {
            pushArmed_ = false;
            decayClock_ = 0.0f;
            if (level_ > 0) {
                level_ = 0;
                why = Why::Pull;
            }
            if (out.brake >= 1.0f && moving_) {
                moving_ = false;
                why = Why::Stop;
            }
        }
        // Backing up: at the stop for kReverseHold, or `reverse` cm further; until the hands
        // come back near the stop.
        stopped_ = out.brake >= 1.0f ? stopped_ + dt : 0.0f;
        if (!(c.reverse > 0.0f)) {
            reverse_ = false;
        } else if (reverse_) {
            reverse_ = back >= c.stop - 4.0f;
        } else if (out.brake >= 1.0f &&
                   (stopped_ >= kReverseHold || back >= c.stop + c.reverse)) {
            reverse_ = true;
            why = Why::Reverse;
        }
        // The push: go (re-armed once the hands are back below half of it).
        if (fwd < 0.5f * c.push) {
            pushArmed_ = true;
        }
        if (!pulling && pushArmed_ && fwd >= c.push) {
            pushArmed_ = false;
            if (!moving_) {
                moving_ = true;
                level_ = 0;
                decayClock_ = 0.0f;
                why = Why::Push;
            }
        }
        // The whips, from either held hand; both hands' whip of one shake counts once.
        bool whip = false;
        for (int h = 0; h < 2; ++h) {
            if (!in.held[h]) {
                whips_[h].Reset();
                continue;
            }
            whip = whips_[h].Update(in.at[h], clock_, c.whip) || whip;
        }
        if (whip && sinceWhip_ >= kWhipRest && !pulling && timeOk) {
            sinceWhip_ = 0.0f;
            out.whip = true;
            ++count_;
            decayClock_ = 0.0f;
            if (!moving_) {
                moving_ = true;
                level_ = 0;
                why = Why::WhipGo;
            } else if (level_ < 2) {
                ++level_;
                why = Why::Whip;
            } else {
                why = Why::Top;
            }
        }
        // The decay: one step slower with no whip for `decay` s.
        if (moving_ && level_ > 0 && c.decay > 0.0f) {
            decayClock_ += dt;
            if (decayClock_ >= c.decay) {
                decayClock_ = 0.0f;
                --level_;
                why = Why::Decay;
            }
        } else {
            decayClock_ = 0.0f;
        }
        out.whips = count_;
        // The steer, smoothed.
        const float target = Clamp(Curve(out.sideways, c.dead, c.turn), -1.0f, 1.0f);
        const bool smooth = c.smooth > 0.0f && dt > 0.0f && steered_;
        steer_ = smooth ? steer_ + (target - steer_) * (1.0f - std::exp(-dt / c.smooth)) : target;
        steered_ = true;
        out.steer = Clamp(steer_, -1.0f, 1.0f);
        out.reverse = reverse_;
        out.gait = Shown();
        out.stick = !moving_ || reverse_ ? 0.0f : level_ == 0 ? c.trot : c.canter;
        out.changed = out.gait != was;
        out.why = why;
        return out;
    }

private:
    Gait Shown() const {
        if (reverse_) {
            return Gait::Back;
        }
        if (!moving_) {
            return Gait::Stand;
        }
        return level_ == 0 ? Gait::Trot : level_ == 1 ? Gait::Canter : Gait::Gallop;
    }

    bool taken_ = false;
    bool moving_ = false;
    int level_ = 0;  // 0 trot, 1 canter, 2 gallop
    bool pushArmed_ = false;
    bool reverse_ = false;
    float stopped_ = 0.0f;
    float clock_ = 0.0f;
    float sinceWhip_ = kWhipRest;
    float decayClock_ = 0.0f;
    float steer_ = 0.0f;
    bool steered_ = false;
    int count_ = 0;
    int hands_ = 0;
    WhipDetector whips_[2];
};

// The left stick for the reins' gesture: `steer` (-1 right to 1 left, counter-clockwise as the
// stick), the gait's `stick` length less the brake. Backing up: straight back.
inline void Stick(const Output& out, float* x, float* y) {
    if (out.reverse) {
        *x = 0.0f;
        *y = -1.0f;
        return;
    }
    const float size = out.stick * (1.0f - Clamp(out.brake, 0.0f, 1.0f));
    const float angle = Clamp(out.steer, -1.0f, 1.0f) * 1.57079633f;
    *x = -std::sin(angle) * size;
    *y = std::cos(angle) * size;
}

// The game's gallop is a click of L3 that toggles it (bout 134: a second click stopped it). So:
// wanting the gallop, one click while the horse is slower than kGalloping, again after kRetry s
// if it still is not galloping (kTries in all); not wanting it while the horse still gallops
// kOffHold s after the stick came down to the canter, one click to end it (kTries in all).
// With the speed not known, one click when the gallop is wanted, and none to end it.
class GaitPress {
public:
    static constexpr float kRetry = 1.5f;
    static constexpr float kOffHold = 1.0f;
    static constexpr int kTries = 2;

    enum class Click { None, Gallop, Retry, End };

    void Reset() { *this = GaitPress{}; }

    Click Update(bool wantGallop, float speed, float dt) {
        const bool known = std::isfinite(speed) && speed >= 0.0f;
        const float step = std::isfinite(dt) && dt > 0.0f && dt <= 0.5f ? dt : 0.0f;
        since_ += step;
        Click click = Click::None;
        if (wantGallop) {
            off_ = 0.0f;
            endTries_ = 0;
            if (!wanted_) {
                tries_ = 0;
            }
            if (!known) {
                if (!wanted_) {
                    click = Click::Gallop;
                }
            } else if (speed < kGalloping && tries_ < kTries &&
                       (tries_ == 0 || since_ >= kRetry)) {
                click = tries_ == 0 ? Click::Gallop : Click::Retry;
            } else if (speed >= kGalloping) {
                tries_ = kTries;  // galloping: no more clicks
            }
        } else {
            tries_ = 0;
            off_ = known && speed >= kGalloping ? off_ + step : 0.0f;
            if (off_ >= kOffHold && endTries_ < kTries && since_ >= kRetry) {
                click = Click::End;
                ++endTries_;
                off_ = 0.0f;
            }
        }
        if (click == Click::Gallop || click == Click::Retry) {
            ++tries_;
        }
        if (click != Click::None) {
            since_ = 0.0f;
        }
        wanted_ = wantGallop;
        return click;
    }

private:
    bool wanted_ = false;
    int tries_ = 0;
    int endTries_ = 0;
    float since_ = kRetry;
    float off_ = 0.0f;
};

inline const char* ClickText(GaitPress::Click c) {
    switch (c) {
        case GaitPress::Click::None: return "";
        case GaitPress::Click::Gallop: return "L3 clicked: the game's gallop";
        case GaitPress::Click::Retry: return "L3 clicked again: the horse was not galloping yet";
        case GaitPress::Click::End: return "L3 clicked: the gallop ended (it was still galloping)";
    }
    return "?";
}

}  // namespace tsv::reingesture
