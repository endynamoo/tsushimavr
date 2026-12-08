#pragma once

// Getting on the horse by walking or jumping to it (the owner, 2026-12-08: "Once you're in
// range, you just automatically mount. That way, if you jump, you can still mount the horse,
// and you don't have to do any gripping. It leads right into the free reins"). No game or XR
// code here, so it is tested on its own (tests/auto_mount_selftest.cpp); CameraProbe.cpp
// measures where Jin's feet are from his horse's saddle and how fast both move (Measure), and
// HeadTracking.cpp feeds this and presses the game's own mount, RT, the button that mounts
// today (ReinMount.h, bout 167). The player's own RT still mounts as in the game.
//
//   his horse   the one he rode last this session (CameraProbe's g_lastHorse). Before his
//               first ride nothing is known and nothing is pressed: RT as in the game.
//   the zone    around the saddle's front (the middle of the rein ends, ReinAnchor.h), in
//               the horse's own frame: `range` cm to either side, kBehind times it behind
//               (over the hindquarters, a jump from behind) and kAhead times it ahead; his
//               feet from kBelow cm under that point (standing) to kAbove over it (falling
//               onto the horse).
//   moving to   his own feet's speed toward the saddle (cm/s), or a jump or a fall (his feet
//               rising or falling fast) that is not away from it. Standing still at the horse
//               never mounts, so stepping off and waiting beside it does not put him back on.
//   the gate    (the owner: "if you just got off, it's hard to get back on, but if you've been
//               off a while, it's easy"): for `cooldown` s after a dismount nothing; then the
//               zone starts at kHardScale of the range and needs kHardApproach cm/s toward the
//               saddle, and both ease (smoothstep) to the full range and kEasyApproach over
//               `ease` s. Off for longer, or never on this session: the full, easy zone.
//   never       in a cutscene or a menu, with the sword drawn, the bow up or a gadget in hand
//               (RT is theirs then), or while his horse moves faster than kHorseFast.
//   presses     RT for kPressMs, none within kCooldownMs of the last, at most kTries for one
//               approach; then he must leave the zone (kRearm of it) before it tries again.
//
// auto_mount.txt (optional; on without it): `off`; `probe` (measures and logs, never
// presses); `range <cm>`; `cooldown <s>`; `ease <s>`.

#include <cmath>
#include <cstdint>

namespace tsv::automount {

inline constexpr float kHardScale = 0.55f;     // the zone's size when the gate opens
inline constexpr float kHardApproach = 50.0f;  // cm/s toward the saddle needed then
inline constexpr float kEasyApproach = 10.0f;  // cm/s toward it once eased
inline constexpr float kJumpSpeed = 120.0f;    // cm/s up or down: a jump or a fall
inline constexpr float kJumpAway = 20.0f;      // cm/s away from the saddle a jump may have
inline constexpr float kAhead = 0.7f;          // the zone ahead of the saddle, times the range
inline constexpr float kBehind = 1.5f;         // and behind it
inline constexpr float kAbove = 150.0f;        // cm his feet may be over the saddle's front
inline constexpr float kBelow = 220.0f;        // and under it
inline constexpr float kHorseFast = 250.0f;    // cm/s: the horse moves too fast to get on
inline constexpr float kRearm = 1.25f;         // out past this much of the zone: try again
inline constexpr float kReinsApart = 25.1f;    // cm between the rein ends (ReinMount.h)
inline constexpr uint64_t kPressMs = 250;
inline constexpr uint64_t kCooldownMs = 1500;
inline constexpr int kTries = 3;

struct Config {
    bool on = true;
    bool probe = false;     // measure and log, never press
    float range = 90.0f;    // cm to either side of the saddle
    float cooldown = 3.0f;  // s after a dismount with no auto-mount at all
    float ease = 4.0f;      // s from the hard zone to the full one
};

inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.probe == b.probe && a.range == b.range &&
           a.cooldown == b.cooldown && a.ease == b.ease;
}

namespace detail {
inline bool Space(char c) {
    return c == ' ' || c == ',' || c == '\t' || c == '\r' || c == '\n' || c == '=';
}
inline bool Equal(const char* word, int length, const char* name) {
    int i = 0;
    for (; i < length && name[i]; ++i) {
        const char c = word[i] >= 'A' && word[i] <= 'Z' ? static_cast<char>(word[i] - 'A' + 'a')
                                                        : word[i];
        if (c != name[i]) {
            return false;
        }
    }
    return i == length && !name[i];
}
// A number: digits and one point, no sign. False when it is not one.
inline bool Number(const char* word, int length, float* out) {
    float value = 0.0f, scale = 0.0f;
    bool digit = false;
    for (int i = 0; i < length; ++i) {
        const char ch = word[i];
        if (ch >= '0' && ch <= '9') {
            digit = true;
            if (scale == 0.0f) {
                value = value * 10.0f + static_cast<float>(ch - '0');
            } else {
                value += scale * static_cast<float>(ch - '0');
                scale *= 0.1f;
            }
        } else if (ch == '.' && scale == 0.0f) {
            scale = 0.1f;
        } else {
            return false;
        }
    }
    *out = value;
    return digit;
}
}  // namespace detail

// auto_mount.txt's text (null: no file, on with the defaults). Unknown words, and numbers out
// of range, are skipped: `range` 30 to 250 cm, `cooldown` and `ease` 0 to 30 s.
inline Config Parse(const char* text) {
    Config c;
    enum class Want { None, Range, Cooldown, Ease } want = Want::None;
    const char* at = text;
    while (at && *at) {
        while (*at && detail::Space(*at)) {
            ++at;
        }
        if (!*at) {
            break;
        }
        const char* word = at;
        int length = 0;
        while (*at && !detail::Space(*at)) {
            ++at;
            ++length;
        }
        float value = 0.0f;
        if (want != Want::None && detail::Number(word, length, &value)) {
            switch (want) {
                case Want::Range:
                    if (value >= 30.0f && value <= 250.0f) c.range = value;
                    break;
                case Want::Cooldown:
                    if (value <= 30.0f) c.cooldown = value;
                    break;
                case Want::Ease:
                    if (value <= 30.0f) c.ease = value;
                    break;
                case Want::None: break;
            }
            want = Want::None;
            continue;
        }
        want = Want::None;
        if (detail::Equal(word, length, "off")) {
            c.on = false;
        } else if (detail::Equal(word, length, "on")) {
            c.on = true;
        } else if (detail::Equal(word, length, "probe")) {
            c.probe = true;
        } else if (detail::Equal(word, length, "range")) {
            want = Want::Range;
        } else if (detail::Equal(word, length, "cooldown")) {
            want = Want::Cooldown;
        } else if (detail::Equal(word, length, "ease")) {
            want = Want::Ease;
        }
    }
    return c;
}

// --- The gate ---------------------------------------------------------------------------

enum class GateState : uint8_t { Easy, Shut, Hard };

inline const char* GateName(GateState s) {
    switch (s) {
        case GateState::Easy: return "easy";
        case GateState::Shut: return "shut";
        case GateState::Hard: return "hard";
    }
    return "?";
}

struct Gate {
    GateState state = GateState::Easy;
    float scale = 1.0f;               // of the range; 0 while shut
    float approach = kEasyApproach;   // cm/s toward the saddle needed
    float eased = 1.0f;               // 0 when the gate opens hard, 1 fully eased
};

// The gate `off` s after the last dismount (negative: none this session).
inline Gate GateAt(const Config& c, float off) {
    Gate g;
    if (!(off >= 0.0f) || !std::isfinite(off)) {
        return g;
    }
    if (off < c.cooldown) {
        g.state = GateState::Shut;
        g.scale = 0.0f;
        g.approach = kHardApproach;
        g.eased = 0.0f;
        return g;
    }
    const float t = c.ease > 0.0f ? (off - c.cooldown) / c.ease : 1.0f;
    if (t >= 1.0f) {
        return g;
    }
    const float s = t * t * (3.0f - 2.0f * t);
    g.state = GateState::Hard;
    g.eased = s;
    g.scale = kHardScale + (1.0f - kHardScale) * s;
    g.approach = kHardApproach + (kEasyApproach - kHardApproach) * s;
    return g;
}

// --- Where he is from the saddle --------------------------------------------------------

// Jin's feet (his root) from the saddle's front, in the horse's frame: forward, left, up (cm).
struct Place {
    bool known = false;
    float forward = 0.0f;
    float left = 0.0f;
    float up = 0.0f;
};

// From the rein ends of his horse `ends` (the world: [0] the left's, [1] the right's) and his
// root `root` (row-vector, rows forward, left, up, then its place). Not known when the ends
// are not a pair of reins or anything is not finite. The horse's forward is its left turned
// a quarter clockwise about up (x = y cross z).
inline Place Locate(const float ends[2][3], const float root[16]) {
    Place p;
    float model[2][3];
    for (int side = 0; side < 2; ++side) {
        const float d[3] = {ends[side][0] - root[12], ends[side][1] - root[13],
                            ends[side][2] - root[14]};
        for (int r = 0; r < 3; ++r) {
            model[side][r] = d[0] * root[r * 4] + d[1] * root[r * 4 + 1] + d[2] * root[r * 4 + 2];
        }
    }
    const float bar[3] = {model[0][0] - model[1][0], model[0][1] - model[1][1],
                          model[0][2] - model[1][2]};
    const float apart = std::sqrt(bar[0] * bar[0] + bar[1] * bar[1] + bar[2] * bar[2]);
    const float flat = std::sqrt(bar[0] * bar[0] + bar[1] * bar[1]);
    if (!std::isfinite(apart) || !(std::fabs(apart - kReinsApart) < 3.0f) || !(flat > 5.0f)) {
        return p;
    }
    const float left[2] = {bar[0] / flat, bar[1] / flat};
    const float forward[2] = {left[1], -left[0]};
    // Jin (the model's origin) from the middle of the ends.
    const float rel[3] = {-(model[0][0] + model[1][0]) * 0.5f, -(model[0][1] + model[1][1]) * 0.5f,
                          -(model[0][2] + model[1][2]) * 0.5f};
    p.forward = rel[0] * forward[0] + rel[1] * forward[1];
    p.left = rel[0] * left[0] + rel[1] * left[1];
    p.up = rel[2];
    p.known = std::isfinite(p.forward) && std::isfinite(p.left) && std::isfinite(p.up);
    return p;
}

// How far into the zone of `range` cm he is: 1 at its edge, below 1 inside. Infinity when
// his feet are too high over the saddle or too far under it, or nothing is known.
inline float Reach(const Place& p, float range) {
    if (!p.known || !(range > 0.0f) || p.up > kAbove || p.up < -kBelow) {
        return INFINITY;
    }
    const float along = p.forward / (range * (p.forward >= 0.0f ? kAhead : kBehind));
    const float across = p.left / range;
    return std::sqrt(along * along + across * across);
}

// cm/s of Jin's feet toward the saddle, from his velocity `v` (his model space: forward, left,
// up) and the saddle's place in it `saddle` (his root to the saddle's front). Only across the
// ground; 0 when he is over it.
inline float Approach(const float v[3], const float saddle[3]) {
    const float flat = std::sqrt(saddle[0] * saddle[0] + saddle[1] * saddle[1]);
    if (!(flat > 1.0f) || !std::isfinite(v[0]) || !std::isfinite(v[1])) {
        return 0.0f;
    }
    return (v[0] * saddle[0] + v[1] * saddle[1]) / flat;
}

// The velocity of a point over time (cm/s), smoothed; samples closer than kMin s apart are
// skipped, and a gap over kGap s starts again.
class Velocity {
public:
    static constexpr double kMin = 0.03;
    static constexpr double kGap = 0.5;
    static constexpr float kTau = 0.1f;  // s

    // `seconds` any steady clock. True once a velocity is known.
    bool Update(double seconds, const float p[3]) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
            return known_;
        }
        if (!have_ || seconds - at_ > kGap || seconds < at_) {
            have_ = true;
            known_ = false;
            at_ = seconds;
            for (int i = 0; i < 3; ++i) {
                last_[i] = p[i];
                v_[i] = 0.0f;
            }
            return false;
        }
        const double dt = seconds - at_;
        if (dt < kMin) {
            return known_;
        }
        const float k = known_ ? static_cast<float>(1.0 - std::exp(-dt / kTau)) : 1.0f;
        for (int i = 0; i < 3; ++i) {
            const float now = static_cast<float>((p[i] - last_[i]) / dt);
            v_[i] += (now - v_[i]) * k;
            last_[i] = p[i];
        }
        at_ = seconds;
        known_ = true;
        return true;
    }
    bool known() const { return known_; }
    const float* value() const { return v_; }
    float speed() const { return std::sqrt(v_[0] * v_[0] + v_[1] * v_[1] + v_[2] * v_[2]); }

private:
    bool have_ = false;
    bool known_ = false;
    double at_ = 0.0;
    float last_[3] = {};
    float v_[3] = {};
};

// --- The machine ------------------------------------------------------------------------

// What CameraProbe measured (Measure), for HeadTracking.
struct Seen {
    int riding = -1;          // 1 in the saddle, 0 on foot, -1 not known
    bool horse = false;       // his horse (the one he rode last) was found, on foot
    Place place;              // his feet from its saddle's front
    float horseSpeed = -1.0f; // cm/s, -1 not known
    float approach = 0.0f;    // cm/s of his feet toward the saddle
    float rise = 0.0f;        // cm/s of his feet up (negative: falling)
    bool moved = false;       // his velocity is known
};

struct Input {
    uint64_t now = 0;      // ms
    Seen seen;
    bool play = false;     // the game shows play: no cutscene, no menu
    bool busy = false;     // the sword drawn, the bow up, or a gadget in hand: RT is theirs
};

enum class Event : uint8_t {
    None,
    Dismounted,  // he got off: the gate shuts
    Gate,        // the gate changed (shut, hard, easy)
    Mount,       // in the zone, moving to the horse: RT
    Retry,       // still in the zone on foot after a press: RT again
    Probe,       // probe: it would have pressed
    TooFast,     // in the zone, moving to it, but the horse moves too fast
    Busy,        // in the zone, moving to it, but a weapon or gadget has RT
    NotPlay,     // in the zone, moving to it, but a cutscene or menu
    Spent,       // kTries presses and he is still on foot: out of the zone to try again
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Dismounted: return "dismounted";
        case Event::Gate: return "gate";
        case Event::Mount: return "mount";
        case Event::Retry: return "retry";
        case Event::Probe: return "probe";
        case Event::TooFast: return "too fast";
        case Event::Busy: return "busy";
        case Event::NotPlay: return "not in play";
        case Event::Spent: return "spent";
    }
    return "?";
}

struct Output {
    Event event = Event::None;
    Gate gate;
    float off = -1.0f;         // s since the last dismount, -1 none
    float zone = 0.0f;         // cm: the range now (0 while shut)
    float reach = INFINITY;    // Reach() at that range
    bool inZone = false;
    bool moving = false;       // toward the horse enough for the gate, or jumping
    bool press = false;        // hold RT now
    int tries = 0;
};

class AutoMount {
public:
    Output Update(const Config& c, const Input& in) {
        Output out;
        if (!c.on) {
            *this = AutoMount();
            return out;
        }
        const Seen& s = in.seen;
        if (s.riding == 0 && riding_ == 1) {
            offAt_ = in.now == 0 ? 1 : in.now;
            out.event = Event::Dismounted;
        }
        if (s.riding != -1) {
            riding_ = s.riding;
        }
        out.off = offAt_ != 0 && in.now >= offAt_
                      ? static_cast<float>(in.now - offAt_) / 1000.0f
                      : -1.0f;
        out.gate = GateAt(c, out.off);
        if (out.gate.state != gateWas_) {
            gateWas_ = out.gate.state;
            if (out.event == Event::None) {
                out.event = Event::Gate;
            }
        }
        out.tries = tries_;
        if (s.riding != 0) {
            // In the saddle (or not known): the approach is over; no RT held into the ride.
            tries_ = 0;
            armed_ = true;
            pressAt_ = s.riding == 1 ? 0 : pressAt_;
            out.press = s.riding == -1 && Pressing(in.now);
            return out;
        }
        out.zone = c.range * out.gate.scale;
        const float full = Reach(s.place, c.range);
        out.reach = s.horse ? Reach(s.place, out.zone) : INFINITY;
        out.inZone = s.horse && out.gate.scale > 0.0f && out.reach <= 1.0f;
        const bool jump = std::fabs(s.rise) >= kJumpSpeed && s.approach >= -kJumpAway;
        out.moving = s.moved && (s.approach >= out.gate.approach || jump);
        // Out of the (full) zone, or his horse not seen: a new approach may press again.
        if (!s.horse || !(full <= kRearm)) {
            armed_ = true;
            tries_ = 0;
        }
        if (out.inZone && armed_ && tries_ < kTries && (tries_ == 0 ? out.moving : true) &&
            Cool(in.now) && out.event == Event::None) {
            if (!in.play) {
                out.event = Event::NotPlay;
            } else if (s.horseSpeed > kHorseFast) {
                out.event = Event::TooFast;
            } else if (in.busy) {
                out.event = Event::Busy;
            } else if (c.probe) {
                out.event = Event::Probe;
                armed_ = false;  // once per approach
            } else {
                out.event = tries_ == 0 ? Event::Mount : Event::Retry;
                pressAt_ = in.now == 0 ? 1 : in.now;
                ++tries_;
            }
        } else if (armed_ && tries_ >= kTries && Cool(in.now) && out.event == Event::None) {
            armed_ = false;
            out.event = Event::Spent;
        }
        out.tries = tries_;
        out.press = Pressing(in.now);
        return out;
    }

private:
    bool Cool(uint64_t now) const { return pressAt_ == 0 || now - pressAt_ >= kCooldownMs; }
    bool Pressing(uint64_t now) const { return pressAt_ != 0 && now - pressAt_ < kPressMs; }

    int riding_ = -1;
    uint64_t offAt_ = 0;     // ms of the last dismount, 0 none
    GateState gateWas_ = GateState::Easy;
    bool armed_ = true;      // a new approach: may press
    int tries_ = 0;          // presses on this approach
    uint64_t pressAt_ = 0;   // ms of the last press, 0 none
};

}  // namespace tsv::automount
