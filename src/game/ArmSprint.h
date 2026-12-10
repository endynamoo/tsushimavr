#pragma once

// The arm-swing sprint (arm_sprint.txt, docs/ARM-SWING-SPRINT.md). The owner, 2026-12-09: "if
// the player wants to sprint, they just move their arms in a sprinting motion, and the faster
// they do it, the faster Jin moves. They can go a little faster than the default sprint, to
// encourage people to move their arms."
//
// Pure logic only (no game, OpenXR or Windows code): arm_sprint_selftest.
//
// The detector (Detector::Update), each headset frame: each hand's velocity relative to the head
// (so walking in the room, a head bob or a turn of the body moves both alike and cancels), along
// the "pump" axis (forward plus up, in the head's yaw: a running arm swings forward-up and
// back-down). Running arms are a pair in opposite phase: the left pumps forward as the right
// pumps back. So it needs all of
//   - energy: the mean of both hands' pump speeds (m/s, eased over kEnergyTau), times
//     `sensitivity`, over kStartEnergy;
//   - opposite phase: the eased correlation of -left x right over their mean square, over
//     kAntiOn (a one-hand sword swing is ~0, two hands swinging together ~-1);
//   - both hands: the quieter hand's eased RMS at least kBalance of the louder one's;
//   - a cadence: the difference left - right crosses zero (with a hysteresis band) at least
//     kEngageFlips times in a row, each half cycle between kShortestHalf and 1 / (2 x
//     min_cadence) s; no crossing for longer than that ends it.
// Gates that hold it off whatever the arms do: not on foot (riding, climbing), Mushin's focus,
// a menu or no gameplay, the fist stance (a one-two punch is opposite phase), the bow held, a
// blade in hand in a fight, a blade hand faster than kStrikeSpeed (a strike: held kStrikeHold s).
//
// The speed (Map): effort 0..1 from the energy between kStartEnergy and kFullEnergy. Below
// kSprintEffort the arms push the stick from kWalkStick (a walk) to 1 (the game's run); at it
// they ask for the game's sprint (its L3 click), and from there up Jin's ground speed is set by
// the arms (SprintMultiple): the game's sprint at the threshold, rising with the arms' speed to
// `max` x the sprint at full effort, shaped by `curve`. The owner, 2026-12-09: "When you use your
// arms you should sprint even faster than Jin's sprint. Arms really fast = much faster. It's in
// line with how fast your arms are moving - not additive, a threshold thing." So it is a mapping
// (arm speed -> ground speed), not a bonus on top of whatever the game gives: Stretch scales his
// step to reach that speed from the speed the game moves him at. Eased in over kEaseIn, out over
// kEaseOut (and the step's own kStepEaseIn), so it does not jitter.
//
// The stick (Merge): pushed past kStickDead, the player's way is kept and its push is only ever
// raised by the arms (a light push plus arms is a sprint that way). Not pushed: `direction head`
// (the default) sends straight ahead (the game moves Jin relative to the view, which is the
// head), `hands` the swing's own way in the head's yaw (within kHandsMostTurn), and `stick` sends
// nothing (Blade & Sorcery's way: the arms only add to a pushed stick).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::armsprint {

// --- arm_sprint.txt ---------------------------------------------------------------------------

enum class Direction : uint8_t { Head, Stick, Hands };

inline const char* DirectionName(Direction d) {
    switch (d) {
        case Direction::Head: return "head";
        case Direction::Stick: return "stick";
        case Direction::Hands: return "hands";
    }
    return "?";
}

inline constexpr float kMaxDefault = 2.0f;  // x the game's sprint at full effort (the owner)
// The log's proof for the test sheet (2026-12-10): a step scaled this far past the sprint is
// "twice the sprint reached" (a little under 2: the stretch eases in).
inline constexpr float kTwiceSeen = 1.9f;
inline bool ReachedTwice(float scale) { return scale >= kTwiceSeen; }
inline constexpr float kMaxLeast = 1.0f;
inline constexpr float kMaxMost = 3.0f;
inline constexpr float kCurveDefault = 1.0f;  // 1: in line with the arms; > 1 the top end later
inline constexpr float kCurveLeast = 0.5f;
inline constexpr float kCurveMost = 3.0f;
inline constexpr float kMinCadenceDefault = 0.8f;  // arm cycles a second (one forward + back)
inline constexpr float kMinCadenceLeast = 0.4f;
inline constexpr float kMinCadenceMost = 2.5f;
inline constexpr float kSensitivityDefault = 1.0f;
inline constexpr float kSensitivityLeast = 0.25f;
inline constexpr float kSensitivityMost = 4.0f;

struct Config {
    bool on = true;      // no file: on (the owner's rule: every gameplay feature ships on)
    bool probe = false;  // the detector runs and logs; nothing reaches the pad or Jin
    float max = kMaxDefault;
    float curve = kCurveDefault;
    float minCadence = kMinCadenceDefault;
    float sensitivity = kSensitivityDefault;
    Direction direction = Direction::Head;
    bool Acts() const { return on && !probe; }
    bool Runs() const { return on || probe; }
    bool operator==(const Config& o) const {
        return on == o.on && probe == o.probe && max == o.max && curve == o.curve &&
               minCadence == o.minCadence &&
               sensitivity == o.sensitivity && direction == o.direction;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

// The file's words, one or more a line (or on one line): on, off, probe, "max <x>", "curve <x>",
// "min_cadence <hz>", "sensitivity <x>", "direction head|stick|hands". No file (`exists` false)
// or an empty one: on with the defaults. Numbers out of range are clamped; unknown words ignored.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) return c;
    std::string t = text;
    for (char& ch : t) {
        if (ch == ',' || ch == ';' || ch == '=' || ch == '\t' || ch == '\r' || ch == '\n') ch = ' ';
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    size_t i = 0;
    const auto next = [&](std::string* word) {
        while (i < t.size() && t[i] == ' ') ++i;
        const size_t from = i;
        while (i < t.size() && t[i] != ' ') ++i;
        *word = t.substr(from, i - from);
        return !word->empty();
    };
    const auto number = [&](float* out, float least, float most) {
        const size_t keep = i;
        std::string w;
        if (!next(&w)) return;
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (end == w.c_str() || !std::isfinite(v)) {
            i = keep;  // not a number: the next word is read as a word
            return;
        }
        *out = std::clamp(v, least, most);
    };
    std::string w;
    while (next(&w)) {
        if (w == "on") {
            c.on = true;
            c.probe = false;
        } else if (w == "off") {
            c.on = false;
            c.probe = false;
        } else if (w == "probe") {
            c.probe = true;
        } else if (w == "max") {
            number(&c.max, kMaxLeast, kMaxMost);
        } else if (w == "curve") {
            number(&c.curve, kCurveLeast, kCurveMost);
        } else if (w == "min_cadence" || w == "cadence") {
            number(&c.minCadence, kMinCadenceLeast, kMinCadenceMost);
        } else if (w == "sensitivity") {
            number(&c.sensitivity, kSensitivityLeast, kSensitivityMost);
        } else if (w == "direction") {
            const size_t keep = i;
            std::string d;
            if (next(&d)) {
                if (d == "head") c.direction = Direction::Head;
                else if (d == "stick") c.direction = Direction::Stick;
                else if (d == "hands") c.direction = Direction::Hands;
                else i = keep;
            }
        }
    }
    return c;
}

inline void Describe(const Config& c, char* out, size_t size) {
    std::snprintf(out, size,
                  "%s: max x%.2f the game's sprint (curve %.2f), min cadence %.2f Hz, "
                  "sensitivity x%.2f, direction %s",
                  !c.on && !c.probe ? "OFF" : c.probe ? "PROBE (logs only)" : "ON", c.max,
                  c.curve, c.minCadence, c.sensitivity, DirectionName(c.direction));
}

// --- The detector -----------------------------------------------------------------------------

inline constexpr float kEnergyTau = 0.3f;    // s
inline constexpr float kPhaseTau = 0.45f;    // s
inline constexpr float kStartEnergy = 0.45f;  // m/s mean pump speed: below, no arm sprint
inline constexpr float kStopEnergy = 0.32f;   // ... and once on, it ends below this
inline constexpr float kFullEnergy = 2.2f;    // m/s: full effort
inline constexpr float kAntiOn = 0.45f;      // opposite phase to start
inline constexpr float kAntiOff = 0.25f;     // ... and to stay on
inline constexpr float kBalance = 0.3f;      // the quieter hand's share of the louder's RMS
inline constexpr float kFlipBand = 0.18f;    // m/s: the difference's hysteresis (/ sensitivity)
inline constexpr float kShortestHalf = 0.11f;  // s: a half cycle faster is a tremor (4.5 Hz)
inline constexpr int kEngageFlips = 3;       // half cycles in a row to start (~1.5 swings)
inline constexpr float kStrikeSpeed = 4.5f;  // m/s: a blade hand this fast strikes
inline constexpr float kStrikeHold = 0.6f;   // s held off after a strike
inline constexpr float kMostDt = 0.1f;       // s: a longer gap restarts the detector
inline constexpr float kMostHandSpeed = 12.0f;  // m/s: faster is a tracking jump

// Why the arm sprint is off (or on), for the log.
enum class Gate : uint8_t {
    Off,        // arm_sprint.txt off
    Sprinting,  // on: the arms drive Jin
    Idle,       // the arms are still or too slow
    OneHand,    // one hand moves alone (a swing, a wave)
    SamePhase,  // the hands move together, not in opposite phase
    Cadence,    // no steady cadence (yet)
    NoTrack,    // a hand or the head not tracked
    NotFoot,    // riding or climbing
    Mushin,     // Mushin's focus has its own speed
    Menu,       // a menu, a cutscene, no gameplay, the stick as the D-pad
    Fists,      // the fist stance (a one-two punch is opposite phase)
    Bow,        // the bow held
    FightBlade, // a blade in hand in a fight
    Strike,     // a blade hand struck (held kStrikeHold s)
};
inline constexpr int kGateCount = 14;

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Off: return "off";
        case Gate::Sprinting: return "arms";
        case Gate::Idle: return "idle";
        case Gate::OneHand: return "one hand";
        case Gate::SamePhase: return "same phase";
        case Gate::Cadence: return "no cadence";
        case Gate::NoTrack: return "not tracked";
        case Gate::NotFoot: return "not on foot";
        case Gate::Mushin: return "Mushin";
        case Gate::Menu: return "menu";
        case Gate::Fists: return "fist stance";
        case Gate::Bow: return "bow";
        case Gate::FightBlade: return "blade in a fight";
        case Gate::Strike: return "strike";
    }
    return "?";
}

struct Frame {
    float dt = 0.0f;              // s since the last frame
    bool tracked[2] = {};         // each hand
    bool headTracked = false;
    float head[3] = {};           // m (OpenXR: X right, Y up, -Z forward)
    float hand[2][3] = {};        // m, left and right
    float forward[2] = {0.0f, -1.0f};  // the head's yaw forward on the floor (X, Z), unit
    // The gates (see the top).
    bool onFoot = true;
    bool riding = false;
    bool mushin = false;
    bool blocked = false;  // a menu, no gameplay, a tutorial's freeze, the stick as the D-pad
    bool fists = false;
    bool bow = false;
    bool bladeInHand = false;
    bool fight = false;
};

struct Reading {
    bool active = false;   // the arms drive Jin now
    float effort = 0.0f;   // 0..1, eased (0 when off)
    float energy = 0.0f;   // m/s, x sensitivity
    float anti = 0.0f;     // -1..1: 1 opposite phase
    float balance = 0.0f;  // 0..1
    float cadence = 0.0f;  // arm cycles a second (0: none)
    float swingWay = 0.0f; // the swing's way in the head's yaw (radians, + to the left)
    Gate gate = Gate::Idle;
};

class Detector {
public:
    Reading Update(const Frame& f, const Config& c) {
        now_ += f.dt > 0.0f && f.dt < 1.0f ? f.dt : 0.0f;
        const float sens = std::clamp(c.sensitivity, kSensitivityLeast, kSensitivityMost);
        Gate hold = Gate::Sprinting;
        if (!c.Runs()) hold = Gate::Off;
        else if (!f.tracked[0] || !f.tracked[1] || !f.headTracked) hold = Gate::NoTrack;
        if (hold != Gate::Sprinting || !(f.dt > 0.0f) || f.dt > kMostDt) {
            Restart();
            r_ = Reading{};
            r_.gate = hold == Gate::Sprinting ? Gate::Idle : hold;
            return r_;
        }
        // Each hand relative to the head, along the pump axis (forward + up in the head's yaw)
        // and sideways (for the swing's way).
        float fwd[2] = {f.forward[0], f.forward[1]};
        const float fl = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1]);
        if (fl > 1e-3f) {
            fwd[0] /= fl;
            fwd[1] /= fl;
        } else {
            fwd[0] = 0.0f;
            fwd[1] = -1.0f;
        }
        float rel[2][3];
        for (int s = 0; s < 2; ++s) {
            for (int i = 0; i < 3; ++i) rel[s][i] = f.hand[s][i] - f.head[i];
        }
        if (!have_) {
            std::memcpy(last_, rel, sizeof(rel));
            std::memcpy(lastRaw_, f.hand, sizeof(lastRaw_));
            have_ = true;
            r_ = Reading{};
            r_.gate = Gate::Idle;
            return r_;
        }
        float pump[2], side[2], fore[2], raw[2];
        bool jump = false;
        for (int s = 0; s < 2; ++s) {
            float v[3], w[3];
            for (int i = 0; i < 3; ++i) {
                v[i] = (rel[s][i] - last_[s][i]) / f.dt;
                w[i] = (f.hand[s][i] - lastRaw_[s][i]) / f.dt;
            }
            fore[s] = v[0] * fwd[0] + v[2] * fwd[1];
            side[s] = v[0] * -fwd[1] + v[2] * fwd[0];  // + to the right
            pump[s] = (fore[s] + v[1]) * 0.70710678f;
            raw[s] = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            const float rv = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (!std::isfinite(rv) || rv > kMostHandSpeed || !std::isfinite(raw[s])) jump = true;
        }
        std::memcpy(last_, rel, sizeof(rel));
        std::memcpy(lastRaw_, f.hand, sizeof(lastRaw_));
        if (jump) {  // a tracking jump: skip this frame
            r_.gate = r_.active ? r_.gate : Gate::Idle;
            return r_;
        }
        const float ke = 1.0f - std::exp(-f.dt / kEnergyTau);
        const float kp = 1.0f - std::exp(-f.dt / kPhaseTau);
        energy_ += ((std::fabs(pump[0]) + std::fabs(pump[1])) * 0.5f - energy_) * ke;
        sq_[0] += (pump[0] * pump[0] - sq_[0]) * kp;
        sq_[1] += (pump[1] * pump[1] - sq_[1]) * kp;
        cross_ += (-pump[0] * pump[1] - cross_) * kp;
        // The swing's way: the difference's forward and sideways parts, squared and crossed.
        const float df = fore[0] - fore[1], ds = side[0] - side[1];
        sff_ += (df * df - sff_) * kp;
        sss_ += (ds * ds - sss_) * kp;
        sfs_ += (df * ds - sfs_) * kp;
        const float mean = (sq_[0] + sq_[1]) * 0.5f;
        const float anti = mean > 1e-4f ? std::clamp(cross_ / mean, -1.0f, 1.0f) : 0.0f;
        const float rmsL = std::sqrt(std::max(sq_[0], 0.0f));
        const float rmsR = std::sqrt(std::max(sq_[1], 0.0f));
        const float loud = std::max(rmsL, rmsR);
        const float balance = loud > 1e-3f ? std::min(rmsL, rmsR) / loud : 0.0f;
        // The cadence: the difference crossing its hysteresis band.
        const float diff = pump[0] - pump[1];
        const float band = kFlipBand / sens;
        const float longestHalf = 0.5f / std::clamp(c.minCadence, kMinCadenceLeast,
                                                    kMinCadenceMost);
        int sign = sign_;
        if (diff > band) sign = 1;
        else if (diff < -band) sign = -1;
        if (sign != sign_ && sign != 0) {
            if (sign_ != 0) {
                const float half = now_ - flipAt_;
                if (half >= kShortestHalf && half <= longestHalf) {
                    ++flips_;
                    half_ = half_ > 0.0f ? half_ + (half - half_) * 0.5f : half;
                } else if (half < kShortestHalf) {
                    flips_ = 0;  // a tremor or tracking noise
                } else {
                    flips_ = 1;  // a new start
                    half_ = 0.0f;
                }
            }
            sign_ = sign;
            flipAt_ = now_;
        }
        const bool stale = sign_ == 0 || now_ - flipAt_ > longestHalf * 1.25f;
        if (stale) {
            flips_ = 0;
            half_ = 0.0f;
        }
        // The blade's strike (held off for kStrikeHold).
        if (f.bladeInHand && std::max(raw[0], raw[1]) > kStrikeSpeed) strikeAt_ = now_;
        const bool struck = strikeAt_ >= 0.0f && now_ - strikeAt_ < kStrikeHold;

        Reading r;
        r.energy = energy_ * sens;
        r.anti = anti;
        r.balance = balance;
        r.cadence = half_ > 0.0f && !stale ? 0.5f / half_ : 0.0f;
        {
            const float a = 0.5f * std::atan2(2.0f * sfs_, sff_ - sss_);  // radians from forward
            r.swingWay = std::isfinite(a) ? -a : 0.0f;  // + to the left
        }
        Gate g = Gate::Sprinting;
        if (!c.Runs()) g = Gate::Off;
        else if (!f.onFoot || f.riding) g = Gate::NotFoot;
        else if (f.mushin) g = Gate::Mushin;
        else if (f.blocked) g = Gate::Menu;
        else if (f.fists) g = Gate::Fists;
        else if (f.bow) g = Gate::Bow;
        else if (f.bladeInHand && f.fight) g = Gate::FightBlade;
        else if (struck) g = Gate::Strike;
        const bool wasOn = r_.active;
        if (g == Gate::Sprinting) {
            const float least = wasOn ? kStopEnergy : kStartEnergy;
            if (r.energy < least) g = Gate::Idle;
            else if (balance < kBalance) g = Gate::OneHand;
            else if (anti < (wasOn ? kAntiOff : kAntiOn)) g = Gate::SamePhase;
            else if (stale || (!wasOn && flips_ < kEngageFlips)) g = Gate::Cadence;
        }
        r.active = g == Gate::Sprinting;
        r.gate = g;
        // A hard gate (riding, Mushin, a menu, the fists, the bow, a strike, ...) ends it at
        // once, with no tail: the arms' push is gone this frame.
        const bool hard = g != Gate::Sprinting && g != Gate::Idle && g != Gate::OneHand &&
                          g != Gate::SamePhase && g != Gate::Cadence;
        if (hard) effort_ = 0.0f;
        // The effort, eased in and out (Map's kEaseIn / kEaseOut).
        const float want = r.active ? EffortOf(r.energy) : 0.0f;
        const float tau = want > effort_ ? kEaseIn : kEaseOut;
        effort_ += (want - effort_) * (1.0f - std::exp(-f.dt / tau));
        if (!r.active && effort_ < 0.01f) effort_ = 0.0f;
        r.effort = r.active ? std::max(effort_, 0.0f) : 0.0f;
        tail_ = r.active ? 0.0f : effort_;
        r_ = r;
        return r;
    }

    // Effort 0..1 from the energy (m/s, x sensitivity).
    static float EffortOf(float energy) {
        if (!std::isfinite(energy)) return 0.0f;
        return std::clamp((energy - kStartEnergy) / (kFullEnergy - kStartEnergy), 0.0f, 1.0f);
    }

    // The effort easing out after the arms stopped (0 once gone); the stick fades with it.
    float tail() const { return tail_; }
    const Reading& last() const { return r_; }

    void Restart() {
        have_ = false;
        energy_ = cross_ = sff_ = sss_ = sfs_ = 0.0f;
        sq_[0] = sq_[1] = 0.0f;
        sign_ = 0;
        flips_ = 0;
        half_ = 0.0f;
        effort_ = tail_ = 0.0f;
    }

    static constexpr float kEaseIn = 0.35f;   // s
    static constexpr float kEaseOut = 0.25f;  // s

private:
    bool have_ = false;
    float last_[2][3] = {};
    float lastRaw_[2][3] = {};
    float now_ = 0.0f;
    float energy_ = 0.0f;
    float sq_[2] = {};
    float cross_ = 0.0f;
    float sff_ = 0.0f, sss_ = 0.0f, sfs_ = 0.0f;
    int sign_ = 0;
    float flipAt_ = 0.0f;
    int flips_ = 0;
    float half_ = 0.0f;
    float strikeAt_ = -1.0f;
    float effort_ = 0.0f;
    float tail_ = 0.0f;
    Reading r_;
};

// --- The speed --------------------------------------------------------------------------------

inline constexpr float kWalkStick = 0.45f;     // the stick at the least effort: a walk
inline constexpr float kSprintEffort = 0.3f;   // the game's sprint from this effort
inline constexpr float kSprintEffortOff = 0.2f;  // ... and it is let go below this

struct Speed {
    float stick = 0.0f;    // how far the arms push the stick (0: not at all)
    bool sprint = false;   // the game's sprint asked
    float stretch = 1.0f;  // Jin's ground speed wanted, x the game's sprint (1: the game's own)
};

// The arms' speed past the sprint threshold -> Jin's ground speed, x the game's sprint: 1 at
// kSprintEffort, `max` at full effort, 1 + (max - 1) x u^curve between (u 0..1 from the threshold
// to full effort; effort is linear in the arms' speed, so curve 1 is "in line with" them). 1
// below the threshold.
inline float SprintMultiple(float effort, float max, float curve) {
    if (!std::isfinite(effort) || effort <= kSprintEffort) return 1.0f;
    max = std::clamp(std::isfinite(max) ? max : kMaxDefault, kMaxLeast, kMaxMost);
    curve = std::clamp(std::isfinite(curve) ? curve : kCurveDefault, kCurveLeast, kCurveMost);
    const float u = std::min((effort - kSprintEffort) / (1.0f - kSprintEffort), 1.0f);
    return 1.0f + (max - 1.0f) * std::pow(u, curve);
}

// The arms' speed (energy, m/s x sensitivity) an effort comes from (Detector::EffortOf's
// inverse), for the log.
inline float EnergyOf(float effort) {
    return kStartEnergy + std::clamp(effort, 0.0f, 1.0f) * (kFullEnergy - kStartEnergy);
}

// `effort` (eased, 0 off) and whether the arms drive now; `wasSprint` the last answer's sprint
// (its hysteresis). `max` and `curve` arm_sprint.txt's.
inline Speed Map(float effort, bool active, bool wasSprint, float max,
                 float curve = kCurveDefault) {
    Speed s;
    if (!std::isfinite(effort) || effort <= 0.0f) return s;
    effort = std::min(effort, 1.0f);
    max = std::clamp(std::isfinite(max) ? max : kMaxDefault, kMaxLeast, kMaxMost);
    s.stick = std::min(1.0f, kWalkStick + (1.0f - kWalkStick) * effort / kSprintEffort);
    s.sprint = active && effort >= (wasSprint ? kSprintEffortOff : kSprintEffort);
    if (s.sprint) s.stretch = SprintMultiple(effort, max, curve);
    return s;
}

// --- The stick --------------------------------------------------------------------------------

inline constexpr float kStickDead = 0.2f;
inline constexpr float kHandsMostTurn = 1.0471976f;  // 60 degrees

// The player's stick (x, y) merged with the arms' push `arms` (0..1). Writes the stick to send.
// Returns whether the arms moved it.
inline bool Merge(float* x, float* y, float arms, Direction d, float swingWay) {
    if (!(arms > 0.0f) || !std::isfinite(arms)) return false;
    arms = std::min(arms, 1.0f);
    const float push = std::sqrt(*x * *x + *y * *y);
    if (push >= kStickDead && std::isfinite(push)) {
        if (push >= arms) return false;  // the player's push is already more
        *x = *x / push * arms;
        *y = *y / push * arms;
        return true;
    }
    if (d == Direction::Stick) return false;  // the arms only add to a pushed stick
    float way = 0.0f;
    if (d == Direction::Hands && std::isfinite(swingWay)) {
        way = std::clamp(swingWay, -kHandsMostTurn, kHandsMostTurn);
    }
    // The stick's angle counter-clockwise from forward: x = -sin, y = cos.
    *x = -std::sin(way) * arms;
    *y = std::cos(way) * arms;
    return true;
}

// --- The game's sprint (its L3 click) ---------------------------------------------------------

inline constexpr float kClickTime = 0.15f;     // s held: one click
inline constexpr float kReclickAfter = 1.5f;   // s: not sprinting by then, click again
inline constexpr float kSprintShare = 0.8f;    // of the sprint speed: he sprints
inline constexpr float kMovingShare = 0.5f;    // of the run speed: he moves

// Clicks L3 once as the sprint is asked (the game's sprint is a click while moving, not a hold),
// and again while it is asked if Jin has moved slower than kSprintShare of the sprint speed (but
// faster than kMovingShare of the run) for kReclickAfter s in a row (a jump or a stop let it go). Speeds in cm/s, 0 when not known: then only the
// first click.
class Clicker {
public:
    // Returns whether L3 is down this frame.
    bool Update(bool want, float dt, float speed, float run, float sprint) {
        now_ += dt > 0.0f && dt < 1.0f ? dt : 0.0f;
        if (!want) {
            wanted_ = false;
            return now_ - clickAt_ < kClickTime;
        }
        if (!wanted_) {
            wanted_ = true;
            Click();
        } else {
            const bool slow = sprint > 0.0f && run > 0.0f && std::isfinite(speed) &&
                              speed < kSprintShare * sprint && speed > kMovingShare * run;
            slowFor_ = slow ? slowFor_ + (dt > 0.0f && dt < 1.0f ? dt : 0.0f) : 0.0f;
            if (slowFor_ >= kReclickAfter && now_ - clickAt_ >= kReclickAfter) Click();
        }
        return now_ - clickAt_ < kClickTime;
    }
    int clicks() const { return clicks_; }

private:
    void Click() {
        clickAt_ = now_;
        slowFor_ = 0.0f;
        ++clicks_;
    }
    float now_ = 0.0f;
    float slowFor_ = 0.0f;
    float clickAt_ = -10.0f;
    bool wanted_ = false;
    int clicks_ = 0;
};

// --- The step past the sprint (RoomMove.cpp's move hook) --------------------------------------

inline constexpr float kStepWindow = 0.1f;   // s over which his speed is judged
inline constexpr float kStepEaseIn = 0.3f;   // s
inline constexpr float kStepWarp = 100.0f;   // cm in one update: the game placed him
inline constexpr float kStepGameMove = 2.08f; // x sprint (the game's own step): a game move's
// step, not his run (1.3 x the old 1.6 cap; his own steps are never this fast before the stretch)
inline constexpr float kStepMostScale = 3.5f; // the step's most stretch (kMaxMost / kSprintShare
// would be 3.75: a sprint still speeding up is not chased that hard)

enum class StepGate : uint8_t {
    Off,       // no stretch asked
    Scaled,    // his sprint, made longer
    NotSprint, // slower than kSprintShare of the sprint (not the game's sprint yet)
    NoGait,    // the game's sprint speed not read
    NotFoot,
    NotWalk,   // a jump, a fall, a dodge, a roll (not his walk/run's solve)
    Pair,
    Dash,
    Mushin,
    GameMove,
    Reset,
};
inline constexpr int kStepGateCount = 11;

inline const char* StepGateName(StepGate g) {
    switch (g) {
        case StepGate::Off: return "off";
        case StepGate::Scaled: return "scaled";
        case StepGate::NotSprint: return "not sprinting";
        case StepGate::NoGait: return "no gait speeds";
        case StepGate::NotFoot: return "not on foot";
        case StepGate::NotWalk: return "not his walk/run";
        case StepGate::Pair: return "a pair";
        case StepGate::Dash: return "the dash";
        case StepGate::Mushin: return "Mushin";
        case StepGate::GameMove: return "a game move";
        case StepGate::Reset: return "reset";
    }
    return "?";
}

struct StepIn {
    float want = 1.0f;        // the arms' ground speed, x the game's sprint (1: none; stale: 1)
    bool onFoot = false;
    bool pair = false;
    bool dash = false;
    bool mushin = false;
    bool walkGround = false;  // every solve since the last update was the walk/run's, none fell
    float sprint = 0.0f;      // the game's sprint speed, cm/s (0: not known)
    float dt = 0.0f;
};

// Sets Jin's ground speed to want x the game's sprint: his step scaled by that speed over the
// speed the game moves him at (judged over kStepWindow), eased over kStepEaseIn. Not a bonus on
// the game's step: if the game's sprint is still speeding up or a slope slows it, the scale makes
// up the difference, so the ground speed follows the arms alone.
class Stretch {
public:
    float Update(float step[2], const StepIn& in) {
        if (!(in.dt > 0.0f) || in.dt > 0.25f) {
            Reset();
            gate_ = StepGate::Reset;
            return 1.0f;
        }
        const float length = std::sqrt(step[0] * step[0] + step[1] * step[1]);
        if (!std::isfinite(length) || length > kStepWarp) {
            Reset();
            gate_ = StepGate::Reset;
            return 1.0f;
        }
        const float keep = std::exp(-in.dt / kStepWindow);
        moved_ = moved_ * keep + length;
        time_ = time_ * keep + in.dt;
        speed_ = time_ > 1e-4f ? moved_ / time_ : 0.0f;
        const float want = std::isfinite(in.want) ? std::clamp(in.want, 1.0f, kMaxMost) : 1.0f;
        StepGate g = StepGate::Scaled;
        if (!(want > 1.0f)) g = StepGate::Off;
        else if (in.mushin) g = StepGate::Mushin;
        else if (!in.onFoot) g = StepGate::NotFoot;
        else if (in.pair) g = StepGate::Pair;
        else if (in.dash) g = StepGate::Dash;
        else if (!in.walkGround) g = StepGate::NotWalk;
        else if (!(in.sprint > 50.0f) || in.sprint > 5000.0f || !std::isfinite(in.sprint))
            g = StepGate::NoGait;
        else if (length / in.dt > kStepGameMove * in.sprint) g = StepGate::GameMove;
        else if (speed_ < kSprintShare * in.sprint) g = StepGate::NotSprint;
        if (g != StepGate::Scaled) {
            scale_ = 1.0f;  // out at once
            target_ = 0.0f;
            gate_ = g;
            return 1.0f;
        }
        // The speed wanted over the game's own (at least kSprintShare of the sprint here).
        const float target = std::clamp(want * in.sprint / std::max(speed_, 1.0f), 1.0f,
                                        kStepMostScale);
        target_ = want * in.sprint;
        scale_ += (target - scale_) * (1.0f - std::exp(-in.dt / kStepEaseIn));
        step[0] *= scale_;
        step[1] *= scale_;
        gate_ = g;
        return scale_;
    }
    void Reset() {
        scale_ = 1.0f;
        moved_ = time_ = speed_ = target_ = 0.0f;
    }
    float scale() const { return scale_; }
    float speed() const { return speed_; }    // the game's own, cm/s
    float target() const { return target_; }  // the ground speed wanted, cm/s (0: none)
    StepGate gate() const { return gate_; }

private:
    float scale_ = 1.0f;
    float moved_ = 0.0f;
    float time_ = 0.0f;
    float speed_ = 0.0f;
    float target_ = 0.0f;
    StepGate gate_ = StepGate::Off;
};

}  // namespace tsv::armsprint
