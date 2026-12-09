#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "xr/Comfort.h"

// The combat sting (docs/COMBAT-ENTRY-FX.md): once per fight entry, a short pulse at the edges
// of the view, dark with a slight red tint, the middle clear, drawn by the comfort vignette's
// pass (Comfort.h WithSting, shaders/vignette.hlsl) and the same in each eye. The owner
// (2026-12-07) liked the "oh no, I'm in combat" of the game's own effect, not its smear over
// the whole view: "made it really fast, like maybe 200 milliseconds, 400 milliseconds". Pure
// logic, tested in tests/combat_fx_selftest.cpp. No haptics (the owner's call, not made yet).
//
//   no_combat_fx.txt  no pulse, and the game's own effect as it is.
//   combat_fx.txt     one word a line (or on one line): "ms 300" (its length, 150 to 1000),
//                     "strength 0.55" (the edge's darkness at its peak, 0 to 1), "tint 0.35 0.02
//                     0.02" (the edge's colour), "rearm 10" (s of calm before the next one, 2 to
//                     120), "inner 30" and "outer 55" (the ring, degrees), "off", "keep_blur"
//                     (the game's radial blur stays: src/game/FightBlur.h), "blur_watch 3"
//                     (fight starts the blur's watch logs, 0 to 10). No file: on, with these.
//
// The trigger is the game's fight flag on Jin (roommove::GameFight), which is not purely
// "enemies engaged": it rises when the bow is drawn too, with no enemy anywhere
// (docs/FLOATING-UI.md; bout 226: 146 ms after "bow: LG took the bow"). So a rise within
// kBowMs of the bow held, with no census enemy within kEnemyNear m or attacking, is the bow's:
// no pulse, unless an enemy shows up while the flag stays up. And one pulse per fight: after
// one, the next waits until the flag has been down for `rearm` seconds, so a flicker of the
// flag or a horde's waves give one pulse. The caveat: an unaware camp is not in the census,
// so drawing the bow near one gives no pulse, and the flag's rise may lead or lag the game's
// own effect (combat_fx_probe.txt measures it).
namespace tsv::combatfx {

inline constexpr float kMsDefault = 300.0f;
inline constexpr float kMsLowest = 150.0f;
inline constexpr float kMsHighest = 1000.0f;
inline constexpr float kStrengthDefault = 0.55f;
inline constexpr float kTintDefault[3] = {0.35f, 0.02f, 0.02f};
inline constexpr float kRearmDefault = 10.0f;
inline constexpr float kRearmLowest = 2.0f;
inline constexpr float kRearmHighest = 120.0f;
// The ring, as half-angles from straight ahead (degrees): clear inside kInner, at the full
// darkness from kOuter out (Comfort.h Aperture). Not the research's 45 and 70: a headset shows
// about 45 to 55 degrees to each side, so that ring was all but outside the view (0.02 of the
// darkness at 50 degrees). This one is about 0.8 of it at 50 degrees, and the middle 60
// degrees stay clear.
inline constexpr float kInner = 30.0f;
inline constexpr float kOuter = 55.0f;
inline constexpr float kRingLowest = 10.0f;
inline constexpr float kRingHighest = 85.0f;
inline constexpr uint64_t kBowMs = 1500;  // a flag's rise this soon after the bow was held
inline constexpr float kEnemyNear = 20.0f;  // m: a census enemy this near makes it a fight
inline constexpr int kBlurWatchDefault = 3;  // fight starts the blur's watch logs (FightBlur.h)
inline constexpr int kBlurWatchHighest = 10;

struct Settings {
    bool on = true;
    bool noFile = false;  // no_combat_fx.txt
    bool offWord = false; // "off" in combat_fx.txt
    float ms = kMsDefault;
    float strength = kStrengthDefault;
    float tint[3] = {kTintDefault[0], kTintDefault[1], kTintDefault[2]};
    float rearm = kRearmDefault;
    float inner = kInner;
    float outer = kOuter;
    bool keepBlur = false;  // "keep_blur": the game's radial blur is not held at 0 (FightBlur.h)
    int blurWatch = kBlurWatchDefault;  // "blur_watch <n>": fight starts watched (FightBlur.h)
    int unknown = 0;  // words not understood
};

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// What combat_fx.txt (`exists`, `text`) and no_combat_fx.txt (`noFile`) say.
inline Settings Parse(bool exists, const std::string& text, bool noFile) {
    Settings s;
    s.noFile = noFile;
    if (exists) {
        const std::string lower = comfort::detail::Lower(text);
        size_t at = 0;
        float number = 0.0f;
        for (std::string word = comfort::detail::Word(lower, &at); !word.empty();
             word = comfort::detail::Word(lower, &at)) {
            if (word == "off") {
                s.offWord = true;
            } else if (word == "on") {
                // the default
            } else if (word == "keep_blur" || word == "keepblur") {
                s.keepBlur = true;
            } else if (word == "blur_watch") {
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    s.blurWatch = std::isfinite(number) ? static_cast<int>(Clamp(number, 0.0f,
                                                              static_cast<float>(kBlurWatchHighest)))
                                                        : kBlurWatchDefault;
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else if (word == "ms") {
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    s.ms = number;
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else if (word == "strength") {
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    s.strength = number;
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else if (word == "rearm" || word == "inner" || word == "outer") {
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    (word == "rearm" ? s.rearm : word == "inner" ? s.inner : s.outer) = number;
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else if (word == "tint") {
                float rgb[3];
                size_t next = at;
                bool ok = true;
                for (float& c : rgb) ok = ok && comfort::detail::Number(comfort::detail::Word(lower, &next), &c);
                if (ok) {
                    for (int i = 0; i < 3; ++i) s.tint[i] = rgb[i];
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else {
                ++s.unknown;
            }
        }
    }
    s.ms = Clamp(std::isfinite(s.ms) ? s.ms : kMsDefault, kMsLowest, kMsHighest);
    s.strength = Clamp(std::isfinite(s.strength) ? s.strength : kStrengthDefault, 0.0f, 1.0f);
    s.rearm = Clamp(std::isfinite(s.rearm) ? s.rearm : kRearmDefault, kRearmLowest, kRearmHighest);
    s.inner = Clamp(std::isfinite(s.inner) ? s.inner : kInner, kRingLowest, kRingHighest - 5.0f);
    s.outer = Clamp(std::isfinite(s.outer) ? s.outer : kOuter, s.inner + 5.0f, kRingHighest);
    for (float& c : s.tint) c = Clamp(std::isfinite(c) ? c : 0.0f, 0.0f, 1.0f);
    s.on = !s.noFile && !s.offWord && s.strength > 0.0f;
    return s;
}

// The pulse's course, 0 to 1, `ms` after it started, for a pulse `length` ms long: up in
// kRise (smoothly), held for kHold, then eased back to 0 at `length`. 0 before and after.
inline constexpr float kRise = 50.0f;
inline constexpr float kHold = 60.0f;

inline float Pulse(float ms, float length) {
    if (!(ms > 0.0f) || !(length > 0.0f) || ms >= length) return 0.0f;
    const float rise = std::fmin(kRise, 0.2f * length);
    const float hold = std::fmin(kHold, 0.2f * length);
    const auto smooth = [](float t) {
        t = comfort::Clamp01(t);
        return t * t * (3.0f - 2.0f * t);
    };
    if (ms < rise) return smooth(ms / rise);
    if (ms < rise + hold) return 1.0f;
    return 1.0f - smooth((ms - rise - hold) / (length - rise - hold));
}

// What a frame's update did, for the log.
enum class Event {
    None,
    Fired,      // a fight started: the pulse began
    Bow,        // the flag rose with the bow held and no enemy near: no pulse
    Debounced,  // the flag rose again before the rearm: no pulse
    NotInPlay,  // a fight started out of play (a cutscene, a menu): no pulse, used up
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::Fired: return "fired";
        case Event::Bow: return "the bow's";
        case Event::Debounced: return "within the rearm";
        case Event::NotInPlay: return "out of play";
        default: return "none";
    }
}

struct Inputs {
    bool gameplay = false;   // the headset shows Jin's play (not a menu, map or cutscene)
    bool flag = false;       // the game's fight flag
    bool bowRecent = false;  // the bow held now or within kBowMs
    bool enemyNear = false;  // a census enemy within kEnemyNear m, or one attacking
};

// The trigger: one pulse per fight entry (see above).
class Sting {
public:
    Event Update(const Inputs& in, uint64_t nowMs, float rearmSeconds) {
        Event event = Event::None;
        if (in.flag) {
            down_ = false;
            bool entry = false;
            if (!was_) {
                bow_ = in.bowRecent && !in.enemyNear;
                entry = !bow_;
                if (bow_) event = Event::Bow;
            } else if (bow_ && in.enemyNear) {
                bow_ = false;  // an enemy came while the bow's flag was up: a fight after all
                entry = true;
            }
            if (entry) {
                if (!in.gameplay) {
                    armed_ = false;
                    event = Event::NotInPlay;
                } else if (!armed_) {
                    event = Event::Debounced;
                } else {
                    armed_ = false;
                    fired_ = true;
                    firedAt_ = nowMs;
                    event = Event::Fired;
                }
            }
        } else {
            bow_ = false;
            if (!down_) {
                down_ = true;
                downAt_ = nowMs;
            }
            const float rearmMs = (rearmSeconds > 0.0f ? rearmSeconds : 0.0f) * 1000.0f;
            if (!armed_ && static_cast<float>(nowMs - downAt_) >= rearmMs) armed_ = true;
        }
        was_ = in.flag;
        return event;
    }

    // The pulse now, 0 to 1 (Pulse), for a pulse `length` ms long.
    float Amount(uint64_t nowMs, float length) const {
        if (!fired_ || nowMs < firedAt_) return 0.0f;
        return Pulse(static_cast<float>(nowMs - firedAt_), length);
    }

    bool armed() const { return armed_; }
    bool bowPeriod() const { return was_ && bow_; }  // the flag is up, and it is the bow's

private:
    bool was_ = false;
    bool bow_ = false;
    bool armed_ = true;
    bool down_ = false;
    uint64_t downAt_ = 0;
    bool fired_ = false;
    uint64_t firedAt_ = 0;
};

}  // namespace tsv::combatfx
