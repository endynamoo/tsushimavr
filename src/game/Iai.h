#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/Mushin.h"

// Iai Flash (居合, "being present": the sword art in which the draw IS the cut), the owner's pick
// of 2026-12-06: a lightning draw-cut straight from the scabbard outside a standoff, so the draw
// itself is the strike. Pure logic, no game code, tested in tests/iai_selftest.cpp; IaiGame.cpp
// ties it to the game, docs/IAI-FLASH.md is the whole story and
// build/housekeeping/captures/IAI-FLASH-2026-12-06.md the research.
//
// How it triggers. The blade comes free of the scabbard (NativeDraw: Sliding -> Held) with the
// drawing hand FAST (`speed`, cm/s against Jin, the best image from kBeforeMs before the blade is
// free to kAfterMs after) and moving ACROSS the draw line (`across` degrees or more off the
// scabbard's axis: a straight pull up the line is a plain draw, the blade must already be cutting
// as it leaves). Either hand: the left hand's draw is the reverse one (DualWield.h), the same rules.
// Then the nearest enemy in front (45 degrees either side of the gaze, as Mushin's dash) within
// `reach` (or `dash` for a strong draw, `strong` cm/s or more) is struck: a short hitch of the
// world's time (`hitch` s at x`slow`, one owner of the focus slot, below the standoff and
// Mushin), the mod's own hit on him (RealHit's own dash: Jin pulled to him if he is beyond the
// blade, OwnDash.h), at `damage` times the weapon's, or `perfect` times for a PERFECT iai (strong,
// `kPerfectAcross` across, him within `aim` degrees of the gaze): a normal enemy dies, a brute or
// an armoured one takes heavy damage, and a killing perfect cut may dismember (Dismember.h).
// Then `cooldown` (and `cost` Resolve, none while infinite_resolve.txt is on). No game animation
// takes Jin's body: the hit and the pull are the mod's own.
//
// Inside Mushin or a standoff it is nothing of its own: the draw is their draw-cut (their dash,
// their damage, their slot), and the log says so.
namespace tsv::iai {

inline constexpr const char* kName = "iai";

// --- Settings (iai.txt: on with no file, "off" in it turns it off) ----------------------------

// The draw's exit speed, the drawing wrist against Jin (cm/s). The standoff's draw-cut counts
// from 300 (StandoffInput.h kDrawRate, "a fast draw at 900 cm/s"), Mushin's from 300 (Mushin.h
// kStrikeHand); 51 logged Mushin draw-cuts were 302 to 1221 at their first image over 300 (median
// 329, 90th percentile 597, bouts 105 to 225). 800 is a deliberate, snapping draw, not a casual one.
inline constexpr float kSpeedDefault = 800.0f;
inline constexpr float kSpeedLeast = 200.0f;
inline constexpr float kSpeedMost = 4000.0f;
// A strong draw: the dash reaches further, and it may be perfect.
inline constexpr float kStrongDefault = 1100.0f;
// Degrees off the draw line (the scabbard's axis) the hand must move: a pull straight along it
// is about 0, a sweeping cut 40 to 90.
inline constexpr float kAcrossDefault = 30.0f;
inline constexpr float kPerfectAcross = 45.0f;
// Degrees between the gaze and him for a perfect one.
inline constexpr float kAimDefault = 20.0f;
// cm on the ground: the reach of a flash, and of a strong one (the mod's own dash closes it).
inline constexpr float kReachDefault = 250.0f;
inline constexpr float kDashDefault = 300.0f;
inline constexpr float kReachLeast = 50.0f;
inline constexpr float kReachMost = 600.0f;
// Times the weapon's damage (Mushin's 6 kills a basic enemy: Mushin.h kDamageDefault).
inline constexpr float kDamageDefault = 4.0f;
inline constexpr float kPerfectDefault = 8.0f;
inline constexpr float kDamageLeast = 1.0f;
inline constexpr float kDamageMost = 100.0f;
// The hitch: the world at x`slow` for `hitch` real ms, its last kEaseShare half way back to 1.
inline constexpr uint64_t kHitchDefaultMs = 200;
inline constexpr uint64_t kHitchMostMs = 600;
inline constexpr float kSlowDefault = 0.25f;
inline constexpr float kSlowLeast = 0.05f;
inline constexpr float kEaseShare = 0.4f;
inline constexpr uint64_t kCooldownDefaultMs = 6000;
inline constexpr uint64_t kCooldownMostMs = 120000;
inline constexpr float kCostDefault = 0.0f;  // the game's Resolve unit; 0: free
inline constexpr float kCostMost = 10.0f;
// The window round the blade coming free (real ms).
inline constexpr uint64_t kBeforeMs = 60;
inline constexpr uint64_t kAfterMs = 150;

struct Settings {
    bool on = true;
    float speed = kSpeedDefault;
    float strong = kStrongDefault;
    float across = kAcrossDefault;
    float aim = kAimDefault;
    float reach = kReachDefault;
    float dash = kDashDefault;  // "nodash": the same as reach
    float damage = kDamageDefault;
    float perfect = kPerfectDefault;
    uint64_t hitchMs = kHitchDefaultMs;
    float slow = kSlowDefault;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float cost = kCostDefault;
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.speed == b.speed && a.strong == b.strong && a.across == b.across &&
           a.aim == b.aim && a.reach == b.reach && a.dash == b.dash && a.damage == b.damage &&
           a.perfect == b.perfect && a.hitchMs == b.hitchMs && a.slow == b.slow &&
           a.cooldownMs == b.cooldownMs && a.cost == b.cost;
}

// Words on any line: "off", "speed 800" (cm/s), "strong 1100" (cm/s), "across 30" (deg),
// "aim 20" (deg), "reach 2.5" (m), "dash 3" (m), "nodash", "damage 4", "perfect 8" (times the
// weapon's), "hitch 0.2" (s, 0: none), "slow 0.25", "cooldown 6" (s), "cost 1" (Resolve). A
// number out of range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    (void)exists;  // on with no file
    constexpr int kMostWords = 48;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!mushin::Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    bool noDash = false;
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const bool next = i + 1 < count;
        double v = 0.0;
        const auto number = [&](double least, double most) {
            if (!next || !mushin::Number(words[i + 1], &v)) return false;
            ++i;
            return v >= least && v <= most;
        };
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "nodash") {
            noDash = true;
        } else if (w == "speed") {
            if (number(kSpeedLeast, kSpeedMost)) s.speed = static_cast<float>(v);
        } else if (w == "strong") {
            if (number(kSpeedLeast, kSpeedMost)) s.strong = static_cast<float>(v);
        } else if (w == "across") {
            if (number(0.0, 90.0)) s.across = static_cast<float>(v);
        } else if (w == "aim") {
            if (number(1.0, 45.0)) s.aim = static_cast<float>(v);
        } else if (w == "reach") {
            if (number(kReachLeast / 100.0, kReachMost / 100.0)) s.reach = static_cast<float>(v * 100.0);
        } else if (w == "dash") {
            if (number(kReachLeast / 100.0, kReachMost / 100.0)) s.dash = static_cast<float>(v * 100.0);
        } else if (w == "damage") {
            if (number(kDamageLeast, kDamageMost)) s.damage = static_cast<float>(v);
        } else if (w == "perfect") {
            if (number(kDamageLeast, kDamageMost)) s.perfect = static_cast<float>(v);
        } else if (w == "hitch") {
            if (number(0.0, kHitchMostMs / 1000.0)) s.hitchMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "slow") {
            if (number(kSlowLeast, 1.0)) s.slow = static_cast<float>(v);
        } else if (w == "cooldown") {
            if (number(0.0, kCooldownMostMs / 1000.0)) s.cooldownMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "cost") {
            if (number(0.0, kCostMost)) s.cost = static_cast<float>(v);
        }
    }
    if (s.dash < s.reach || noDash) s.dash = s.reach;  // the strong draw never reaches less
    if (s.strong < s.speed) s.strong = s.speed;
    if (s.perfect < s.damage) s.perfect = s.damage;
    return s;
}

// --- The draw's exit: how fast, and how far across the draw line --------------------------

// Degrees between the hand's move `v` and the draw line `axis` (either way along it): 0 straight
// along it, 90 square across. 0 for a hand that does not move or a line that is not known.
inline float AcrossDeg(const float v[3], const float axis[3]) {
    const float vl = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float al = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!(vl > 1.0f) || !(al > 1e-4f) || !std::isfinite(vl) || !std::isfinite(al)) {
        return 0.0f;
    }
    float c = std::fabs(v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2]) / (vl * al);
    c = c > 1.0f ? 1.0f : c;
    return std::acos(c) * 57.2957795f;
}

enum class Why : uint8_t {
    None,
    Slow,       // never `speed` round the exit
    Straight,   // fast, but along the draw line (a pull, not a cut)
    LeftHand,   // the blade left the hand inside the window
    Untracked,  // the hand was not tracked round the exit
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::None: return "none";
        case Why::Slow: return "too slow";
        case Why::Straight: return "pulled straight along the scabbard, not across";
        case Why::LeftHand: return "the blade left the hand";
        case Why::Untracked: return "the hand was not tracked";
    }
    return "?";
}

struct ExitInput {
    uint64_t now = 0;   // real ms
    bool freed = false; // the blade came free of the scabbard this image
    bool held = false;  // it is in the hand
    bool known = false; // the hand's speed and the line are known this image
    float speed = 0.0f; // the drawing wrist against Jin, cm/s
    float across = 0.0f;  // AcrossDeg of its move
};

struct Exit {
    bool decided = false;  // once a draw
    bool flash = false;
    Why why = Why::None;
    float speed = 0.0f;   // the flash's image, or the fastest one
    float across = 0.0f;
    float bestAcross = 0.0f;  // not a flash: the most across of the images fast enough (or 0)
};

class ExitWatch {
public:
    // Each image of the pose job, whatever the sword does.
    Exit Update(const ExitInput& in, const Settings& s) {
        Exit out;
        if (in.known) {
            Keep(in.now, in.speed, in.across);
        }
        if (in.freed) {
            open_ = true;
            openAt_ = in.now;
            sawHand_ = false;
            peak_ = 0.0f;
            peakAcross_ = 0.0f;
            fastAcross_ = 0.0f;
            // The images just before it came free count: the snap starts in the scabbard.
            int best = -1;
            for (int i = 0; i < n_; ++i) {
                if (in.now - at_[i] > kBeforeMs) continue;
                Note(speed_[i], across_[i], s);
                if (Qualifies(speed_[i], across_[i], s) && (best < 0 || speed_[i] > speed_[best])) {
                    best = i;
                }
            }
            if (best >= 0) {
                return Decide(true, Why::None, speed_[best], across_[best]);
            }
            return out;  // the images after it decide
        }
        if (!open_) {
            return out;
        }
        if (!in.held) {
            return Decide(false, Why::LeftHand, peak_, peakAcross_);
        }
        if (in.known) {
            Note(in.speed, in.across, s);
            if (Qualifies(in.speed, in.across, s)) {
                return Decide(true, Why::None, in.speed, in.across);
            }
        }
        if (in.now - openAt_ >= kAfterMs) {
            const Why why = !sawHand_ ? Why::Untracked : peak_ < s.speed ? Why::Slow : Why::Straight;
            return Decide(false, why, peak_, peakAcross_);
        }
        return out;
    }

    bool open() const { return open_; }

    static bool Qualifies(float speed, float across, const Settings& s) {
        return std::isfinite(speed) && speed >= s.speed && speed < 1.0e5f && across >= s.across;
    }

private:
    static constexpr int kKeep = 16;

    void Keep(uint64_t now, float speed, float across) {
        if (n_ == kKeep) {
            for (int i = 1; i < kKeep; ++i) {
                at_[i - 1] = at_[i];
                speed_[i - 1] = speed_[i];
                across_[i - 1] = across_[i];
            }
            --n_;
        }
        at_[n_] = now;
        speed_[n_] = speed;
        across_[n_] = across;
        ++n_;
    }

    void Note(float speed, float across, const Settings& s) {
        if (!std::isfinite(speed) || speed >= 1.0e5f) return;
        sawHand_ = true;
        if (speed > peak_) {
            peak_ = speed;
            peakAcross_ = across;
        }
        if (speed >= s.speed && across > fastAcross_) fastAcross_ = across;
    }

    Exit Decide(bool flash, Why why, float speed, float across) {
        Exit e;
        e.decided = true;
        e.flash = flash;
        e.why = why;
        e.speed = speed;
        e.across = across;
        e.bestAcross = fastAcross_;
        open_ = false;
        return e;
    }

    uint64_t at_[kKeep] = {};
    float speed_[kKeep] = {};
    float across_[kKeep] = {};
    int n_ = 0;
    bool open_ = false;
    uint64_t openAt_ = 0;
    bool sawHand_ = false;
    float peak_ = 0.0f;
    float peakAcross_ = 0.0f;
    float fastAcross_ = 0.0f;
};

// --- Whether a flash may strike now ---------------------------------------------------------

enum class Gate : uint8_t {
    Strike,    // its own
    Mushin,    // the draw is Mushin's draw-cut
    Standoff,  // the draw is the standoff's draw-cut
    Off,
    Dead,
    Scene,     // a cutscene or a menu
    Riding,
    Busy,      // the game's move, a finisher, Kage-Kubi: something has Jin's body
    Cooldown,
    Resolve,
};

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Strike: return "it strikes";
        case Gate::Mushin: return "inside Mushin: it is Mushin's draw-cut (its dash, its damage)";
        case Gate::Standoff: return "in a standoff: it is the standoff's draw-cut";
        case Gate::Off: return "iai.txt says off";
        case Gate::Dead: return "Jin is dead or down";
        case Gate::Scene: return "a cutscene or a menu";
        case Gate::Riding: return "on horseback";
        case Gate::Busy: return "something has Jin's body (a game move, a finisher, Kage-Kubi)";
        case Gate::Cooldown: return "still cooling down";
        case Gate::Resolve: return "not enough Resolve";
    }
    return "?";
}

struct GateInput {
    uint64_t now = 0;
    bool mushin = false;
    bool standoff = false;
    bool dead = false;
    bool scene = false;
    bool riding = false;
    bool busy = false;
    bool resolveKnown = false;  // false while infinite_resolve.txt is on: free
    float resolve = 0.0f;
};

class Cooldown {
public:
    Gate Check(const GateInput& in, const Settings& s, uint64_t* left = nullptr) const {
        if (!s.on) return Gate::Off;
        if (in.standoff) return Gate::Standoff;  // the standoff owns the slot first (Arbitrate)
        if (in.mushin) return Gate::Mushin;
        if (in.dead) return Gate::Dead;
        if (in.scene) return Gate::Scene;
        if (in.riding) return Gate::Riding;
        if (in.busy) return Gate::Busy;
        if (lastAt_ && in.now < lastAt_ + s.cooldownMs) {
            if (left) *left = lastAt_ + s.cooldownMs - in.now;
            return Gate::Cooldown;
        }
        if (in.resolveKnown && s.cost > 0.0f && in.resolve + 1e-3f < s.cost) return Gate::Resolve;
        return Gate::Strike;
    }
    void Struck(uint64_t now) { lastAt_ = now ? now : 1; }

private:
    uint64_t lastAt_ = 0;
};

// --- The grade, the target and the damage ---------------------------------------------------

// Degrees between the gaze `heading` (radians) and a foe at (dx, dy); 0 with no heading.
inline float AimDeg(float dx, float dy, bool headingKnown, float heading) {
    const float cm = std::sqrt(dx * dx + dy * dy);
    if (!headingKnown || !(cm > 1.0f) || !std::isfinite(cm)) return 0.0f;
    float c = (dx * std::cos(heading) + dy * std::sin(heading)) / cm;
    c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
    return std::acos(c) * 57.2957795f;
}

inline bool Strong(float speed, const Settings& s) { return speed >= s.strong; }

// How far a flash of `speed` reaches (cm on the ground).
inline float ReachOf(float speed, const Settings& s) { return Strong(speed, s) ? s.dash : s.reach; }

// A perfect iai: strong, well across, and him near the gaze's middle.
inline bool Perfect(float speed, float across, float aimDeg, const Settings& s) {
    return Strong(speed, s) && across >= kPerfectAcross && aimDeg <= s.aim;
}

inline float TimesOf(bool perfect, const Settings& s) { return perfect ? s.perfect : s.damage; }

// The hit's damage: `times` the weapon's `plain`; an amount of exactly his `health` is raised past
// it (a kill whenever it suffices, as Mushin.h MushinHitAmount).
inline float HitAmount(float plain, float health, float times) {
    float a = plain * times;
    if (!std::isfinite(a) || a < 0.0f) a = 0.0f;
    if (std::isfinite(health) && health > 0.0f && !(a > health) && !(a < health)) a = health + 1.0f;
    return a;
}

// The blade speed handed to the dismemberment and the gash (Dismember.h wants a firm cut,
// DamagePower.h kCutFirm, for power 1): a perfect iai is a firm cut whatever the tip read; else
// the tip's own (or twice the hand's when the tip is not known: CombatArbiter.h).
inline float CutSpeed(bool perfect, float tip, float hand, float firm) {
    const float own = tip > 0.0f && std::isfinite(tip) ? tip : 2.0f * hand;
    return perfect && own < firm ? firm : own;
}

// --- The hitch ------------------------------------------------------------------------------

// The focus slot's scale `sinceMs` after the flash: `slow` for the first (1 - kEaseShare) of
// `hitchMs`, then half way back to 1 for the rest (one step: the slot is set, and logged, three
// times a hitch, not every image); 1 after it, and always with no hitch.
inline float HitchScale(uint64_t sinceMs, uint64_t hitchMs, float slow) {
    if (hitchMs == 0 || sinceMs >= hitchMs || !(slow > 0.0f) || !(slow < 1.0f)) return 1.0f;
    const float hold = static_cast<float>(hitchMs) * (1.0f - kEaseShare);
    return static_cast<float>(sinceMs) < hold ? slow : 0.5f * (slow + 1.0f);
}

// --- The log --------------------------------------------------------------------------------

inline const char* HandName(int side, bool reverse) {
    return side == 0 ? (reverse ? "the left hand (a reverse draw)" : "the left hand")
                     : (reverse ? "the right hand (a reverse draw)" : "the right hand");
}

// "exit 1340 cm/s, across 62 deg" for both log lines.
inline int DescribeExit(float speed, float across, char* out, size_t size) {
    return std::snprintf(out, size, "exit %.0f cm/s, across %.0f deg", speed, across);
}

}  // namespace tsv::iai
