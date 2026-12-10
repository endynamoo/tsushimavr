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
// the arms (SprintMultiple): x1 the base (StepBase: the game's sprint when read, else his run) at
// the threshold, x2.5 at firm swings, `max` (3) at full effort. It does not wait for the game's
// sprint: his run is stretched too (2026-12-10). A burst of fast swings is a dash (Boost) that
// runs down over kDashDecay after the arms stop. The owner, 2026-12-09: "When you use your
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

// x the base speed at full effort. The owner, 2026-12-10: "you should be able to go 2.5 times
// faster, up to 3 times faster if you swing your arms, but you have to swing them pretty fast to
// get up to that 3." So 3 at full effort, and 2.5 at firm swings (kFirmEffort, below).
inline constexpr float kMaxDefault = 3.0f;
// The log's proof for the test sheet (2026-12-10): a step scaled this far past the sprint is
// "twice the sprint reached" (a little under 2: the stretch eases in).
inline constexpr float kTwiceSeen = 1.9f;
inline bool ReachedTwice(float scale) { return scale >= kTwiceSeen; }
inline constexpr float kMaxLeast = 1.0f;
inline constexpr float kMaxMost = 3.0f;
inline constexpr float kCurveDefault = 1.6f;  // the last stretch to `max`: > 1 the top end later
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

// A hard gate (riding, Mushin, a menu, the fists, the bow, a blade in a fight, a strike, off,
// not tracked) ends the arms' push and any dash at once; the soft ones (idle, one hand, same
// phase, no cadence) let it ease out.
inline bool HardGate(Gate g) {
    return g != Gate::Sprinting && g != Gate::Idle && g != Gate::OneHand &&
           g != Gate::SamePhase && g != Gate::Cadence;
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
        if (HardGate(g)) effort_ = 0.0f;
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

// The firm swing (the owner's "2.5 times faster"): at this effort (arms ~1.41 m/s x sensitivity)
// the multiple is 1 + kFirmShare x (max - 1): x2.5 at max 3. The owner's swings on 2026-12-10 read
// effort 0.44-0.61 for ordinary pumping, 0.75-0.96 for hard pumping.
inline constexpr float kFirmEffort = 0.55f;
inline constexpr float kFirmShare = 0.75f;

// The arms' speed past the sprint threshold -> Jin's ground speed, x the base speed (the game's
// sprint when read, else his run: StepBase). Two parts, so firm swings get most of it at once and
// the top is hard to reach:
//   kSprintEffort .. kFirmEffort: 1 -> 1 + kFirmShare x (max - 1), linear (a fast rise);
//   kFirmEffort .. 1:             that -> `max`, shaped by `curve` (u^curve: > 1 the top later).
// Defaults (max 3, curve 1.6): effort 0.3 x1.0, 0.425 x1.75, 0.55 x2.5, 0.7 x2.59, 0.8 x2.70,
// 0.9 x2.83, 1.0 x3.0. 1 below the threshold.
inline float SprintMultiple(float effort, float max, float curve) {
    if (!std::isfinite(effort) || effort <= kSprintEffort) return 1.0f;
    max = std::clamp(std::isfinite(max) ? max : kMaxDefault, kMaxLeast, kMaxMost);
    curve = std::clamp(std::isfinite(curve) ? curve : kCurveDefault, kCurveLeast, kCurveMost);
    effort = std::min(effort, 1.0f);
    const float firm = 1.0f + kFirmShare * (max - 1.0f);
    if (effort <= kFirmEffort) {
        return 1.0f + (firm - 1.0f) * (effort - kSprintEffort) / (kFirmEffort - kSprintEffort);
    }
    const float u = (effort - kFirmEffort) / (1.0f - kFirmEffort);
    return firm + (max - firm) * std::pow(u, curve);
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

// --- The boost and the dash burst ------------------------------------------------------------
//
// The owner, 2026-12-10: "if you want to do a quick manual dash, you can sprint your arms real
// quick, and it'll keep you active." The multiple the arms ask (SprintMultiple of the effort
// their speed gives now, not the eased one) is followed fast on the way up (kBoostRise) and more
// gently while the arms slow but still run (kBoostFall). When the arms stop, the boost does not
// drop at once: it runs down to x1 over kDashDecay, and while it is above kDashKeep the stick is
// kept pushed (PlayArmSprint), so a short burst of fast swings is a dash that carries on for
// about a second. A hard gate (HardGate) ends it at once; swinging again picks it up from where
// it is.
inline constexpr float kBoostRise = 0.12f;   // s: up
inline constexpr float kBoostFall = 0.5f;    // s: down while the arms still run
inline constexpr float kDashDecay = 1.0f;    // s: from the boost at the stop down to x1
inline constexpr float kDashKeep = 1.05f;    // above this the dash keeps the stick pushed

class Boost {
public:
    // `active` the arms drive now; `target` the multiple their speed asks now (1 below the
    // sprint's threshold); `hard` a hard gate. Returns the multiple to send (1: none).
    float Update(bool active, float target, bool hard, float dt) {
        dt = dt > 0.0f && dt < 0.25f ? dt : 0.0f;
        burst_ = false;
        if (hard || !std::isfinite(target)) {
            Reset();
            return value_;
        }
        target = std::clamp(target, 1.0f, kMaxMost);
        if (active) {
            if (dashing_) runFor_ = 0.0f;  // the arms again: a new run, from the boost left
            dashing_ = false;
            const float tau = target > value_ ? kBoostRise : kBoostFall;
            value_ += (target - value_) * (1.0f - std::exp(-dt / tau));
            runFor_ += dt;
            peak_ = std::max(peak_, value_);
            return value_;
        }
        if (!dashing_ && value_ > 1.0f) {  // the arms just stopped: the dash
            dashing_ = true;
            burst_ = true;
            from_ = value_;
            ranFor_ = runFor_;
        }
        if (dashing_) {
            value_ -= (from_ - 1.0f) * dt / kDashDecay;
            if (value_ <= 1.0f) {
                value_ = 1.0f;
                dashing_ = false;
                peak_ = 1.0f;
            }
        }
        runFor_ = 0.0f;
        return value_;
    }
    void Reset() {
        value_ = from_ = peak_ = 1.0f;
        dashing_ = burst_ = false;
        runFor_ = ranFor_ = 0.0f;
    }
    float value() const { return value_; }
    bool dashing() const { return dashing_; }
    // The dash keeps the stick pushed while it is still worth it.
    bool keepsStick() const { return dashing_ && value_ > kDashKeep; }
    bool burst() const { return burst_; }  // the dash began this update
    float from() const { return from_; }   // the boost as the arms stopped
    float peak() const { return peak_; }   // the most since the arms began
    float ranFor() const { return ranFor_; }  // s the arms ran before the dash

private:
    float value_ = 1.0f;
    float from_ = 1.0f;
    float peak_ = 1.0f;
    float runFor_ = 0.0f;
    float ranFor_ = 0.0f;
    bool dashing_ = false;
    bool burst_ = false;
};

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
// s the ask must be gone before a new ask clicks again. 2026-12-10's log: "69 of 72 frames
// pushed the stick, 11 with L3 (clicks 29)": the ask flickered (the stick pushed by the player
// did not count as the arms' push) and every flicker clicked, so a toggling click never held
// the game's sprint.
inline constexpr float kRewantAfter = 0.6f;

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
            if (wanted_ && now_ - lostAt_ >= kRewantAfter && lostAt_ >= 0.0f) wanted_ = false;
            if (lostAt_ < 0.0f) lostAt_ = now_;
            return now_ - clickAt_ < kClickTime;
        }
        lostAt_ = -1.0f;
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
    float lostAt_ = -1.0f;  // when the ask went (-1: asked now)
    bool wanted_ = false;
    int clicks_ = 0;
};

// --- The step (RoomMove.cpp's move hook) -------------------------------------------------------
//
// 2026-12-10, the owner: "it looks like it wasn't triggering ... Same speed as the sprint speed."
// The log: "step x1.64 asked: 0 updates scaled ..., 101 no gait speeds; 599 -> 599 cm/s (sprint 0
// cm/s)". The multiple was a multiple of the game's sprint speed, read from his walk/run skill
// (+0x8C run, +0x94 sprint); but those read as the live gait's speed, one slot at a time ("run 599
// / sprint 0" running, "run 0 / sprint 425", "run 193 / sprint 193" walking), so the sprint was
// never known and every step was left as the game's. And the step was only stretched once he
// moved at 80% of that sprint, which his run (the game never sprinted) never did. Now the base is
// StepBase's: the game's sprint only when it reads plausibly over the run, else the run read,
// else his own ground speed, else kRunDefault; and his run is enough to stretch.

inline constexpr float kStepWindow = 0.1f;   // s over which his speed is judged
inline constexpr float kStepEaseIn = 0.15f;  // s (0.3 before 2026-12-10: a dash must rise fast)
inline constexpr float kStepWarp = 100.0f;   // cm in one update: the game placed him
inline constexpr float kStepGameMove = 2.08f; // x the base (at least kRunDefault): a game move's
// step (a dodge's or a lunge's start), not his run; his own steps are never this fast before the
// stretch
inline constexpr float kStepMostScale = 3.5f; // the step's most stretch
// His full-stick run on foot, measured 2026-12-10 ("run 599 / sprint 0 cm/s, Jin 599 cm/s"; 591
// to 604 over the session): the base when nothing better is known.
inline constexpr float kRunDefault = 599.0f;
inline constexpr float kRunLeast = 300.0f;     // cm/s: a run read below this is a walk's (193)
inline constexpr float kGaitMost = 5000.0f;    // cm/s: more is not a gait speed
inline constexpr float kSprintOverRun = 1.05f;  // a sprint read must be this far over the run read
inline constexpr float kRunShare = 0.6f;       // of the run (read, else kRunDefault): he runs

enum class Base : uint8_t {
    Sprint,    // the game's sprint, read (over the run read)
    Run,       // the game's run, read
    Ground,    // his own ground speed (the game's step, before the stretch)
    Constant,  // kRunDefault
};

inline const char* BaseName(Base b) {
    switch (b) {
        case Base::Sprint: return "sprint";
        case Base::Run: return "run";
        case Base::Ground: return "ground";
        case Base::Constant: return "default run";
    }
    return "?";
}

struct BaseSpeed {
    float speed = kRunDefault;  // cm/s
    Base kind = Base::Constant;
};

// The speed the arms' multiple is of (cm/s): never unknown, so the stretch never stops for want
// of a gait speed. `run`, `sprint` read from the walk/run skill (0: not read), `ground` his own
// speed now.
inline BaseSpeed StepBase(float run, float sprint, float ground) {
    const bool runOk = std::isfinite(run) && run >= kRunLeast && run <= kGaitMost;
    if (runOk && std::isfinite(sprint) && sprint >= kSprintOverRun * run && sprint <= kGaitMost) {
        return {sprint, Base::Sprint};
    }
    if (runOk) return {run, Base::Run};
    if (std::isfinite(ground) && ground >= kRunLeast && ground <= kGaitMost) {
        return {ground, Base::Ground};
    }
    return {kRunDefault, Base::Constant};
}

enum class StepGate : uint8_t {
    Off,        // no stretch asked
    Scaled,     // his run or sprint, made longer
    NotRunning, // slower than kRunShare of the run (a walk, a start)
    NotFoot,
    NotWalk,    // a jump, a fall, a dodge, a roll (not his walk/run's solve)
    Pair,
    Dash,
    Mushin,
    GameMove,
    Reset,
};
inline constexpr int kStepGateCount = 10;

inline const char* StepGateName(StepGate g) {
    switch (g) {
        case StepGate::Off: return "off";
        case StepGate::Scaled: return "scaled";
        case StepGate::NotRunning: return "not running yet";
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
    float want = 1.0f;        // the arms' ground speed, x the base (1: none; stale: 1)
    bool onFoot = false;
    bool pair = false;
    bool dash = false;
    bool mushin = false;
    bool walkGround = false;  // every solve since the last update was the walk/run's, none fell
    float run = 0.0f;         // the game's run speed read, cm/s (0: not known)
    float sprint = 0.0f;      // the game's sprint speed read, cm/s (0: not known)
    float dt = 0.0f;
};

// Sets Jin's ground speed to want x the base (StepBase): his step scaled by that speed over the
// speed the game moves him at (judged over kStepWindow), eased over kStepEaseIn. Not a bonus on
// the game's step: if the game's run is still speeding up or a slope slows it, the scale makes up
// the difference, so the ground speed follows the arms alone.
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
        // His own speed as a base is taken only while his steps are the game's (held while they
        // are stretched, so a stretched step never raises its own base).
        if (gate_ != StepGate::Scaled) ground_ = speed_;
        base_ = StepBase(in.run, in.sprint, ground_);
        const bool runOk = std::isfinite(in.run) && in.run >= kRunLeast && in.run <= kGaitMost;
        const float run = runOk ? in.run : kRunDefault;
        const float want = std::isfinite(in.want) ? std::clamp(in.want, 1.0f, kMaxMost) : 1.0f;
        StepGate g = StepGate::Scaled;
        if (!(want > 1.0f)) g = StepGate::Off;
        else if (in.mushin) g = StepGate::Mushin;
        else if (!in.onFoot) g = StepGate::NotFoot;
        else if (in.pair) g = StepGate::Pair;
        else if (in.dash) g = StepGate::Dash;
        else if (!in.walkGround) g = StepGate::NotWalk;
        else if (length / in.dt > kStepGameMove * std::max(base_.speed, kRunDefault))
            g = StepGate::GameMove;
        else if (speed_ < kRunShare * run) g = StepGate::NotRunning;
        if (g != StepGate::Scaled) {
            scale_ = 1.0f;  // out at once
            target_ = 0.0f;
            gate_ = g;
            return 1.0f;
        }
        // The speed wanted over the game's own (at least kRunShare of the run here).
        const float target = std::clamp(want * base_.speed / std::max(speed_, 1.0f), 1.0f,
                                        kStepMostScale);
        target_ = want * base_.speed;
        scale_ += (target - scale_) * (1.0f - std::exp(-in.dt / kStepEaseIn));
        step[0] *= scale_;
        step[1] *= scale_;
        gate_ = g;
        return scale_;
    }
    void Reset() {
        scale_ = 1.0f;
        moved_ = time_ = speed_ = target_ = ground_ = 0.0f;
    }
    float scale() const { return scale_; }
    float speed() const { return speed_; }    // the game's own, cm/s
    float target() const { return target_; }  // the ground speed wanted, cm/s (0: none)
    const BaseSpeed& base() const { return base_; }  // the last update's base
    StepGate gate() const { return gate_; }

private:
    float scale_ = 1.0f;
    float moved_ = 0.0f;
    float time_ = 0.0f;
    float speed_ = 0.0f;
    float target_ = 0.0f;
    float ground_ = 0.0f;  // his own speed while unstretched, cm/s
    BaseSpeed base_;
    StepGate gate_ = StepGate::Off;
};

}  // namespace tsv::armsprint
