#pragma once

// The tanto's perfect parry -> the dash-in impale (tanto_impale.txt, 2026-12-08). No game code
// here, so it is tested on its own (tanto_selftest).
//
// The owner: "When you perfect parry [with the tanto], you should be able to dash in and do that
// impale that you get with perfect dodge ... we just take that one and put the tanto in it."
// Research: captures/TANTO-PARRY-IMPALE-RESEARCH-2026-12-07.md. A tanto perfect parry opens the
// game's slow motion (BlockHit.cpp CounterWindow, CounterIsDodge false), but every swing in it
// was refused: the tanto makes no game moves on its hit path (Tanto.h AllowsGameMove) and the
// dodge counter is the dodge's alone (DodgeCounter.h).
//
// Now, in a PARRY's counter window (or `grace` ms after it) with the tanto in the main hand, a
// real swing (its tip at `speed` cm/s or more; a thrust, or a cut unless `thrust_only`) asks the
// perfect dodge's dash strike, the dive (RealHit.cpp StartDive, Kind::TantoImpale: the ability
// C35806AF2D079700 by +0x873320, reasons 123 then 117), at the nearest living enemy within
// `reach` cm and `cone` degrees of the view, once per window. The tanto stays in the hand through
// the move (CameraProbe.cpp: the game move does not send it home); the katana the game swings is
// the one the parry drew, shown in its scabbard (NativeDraw Sheathed). If the game never starts
// the dive, X while its slow motion lasts (the parry's own counter, a slash).
//
// tanto_impale.txt: no file, off. "probe": log only (the window, the katana's move, Jin's moves,
// what a swing would ask; nothing asked). Any other content, on. Words, each optional: "off";
// "on"; "probe"; "speed <cm/s>" (100 to 5000); "reach <cm>" (100 to 1000); "cone <deg>" (10 to
// 180); "grace <ms>" (0 to 1500); "thrust_only"; "key <hex>" (0: the dive's own, mushin.txt's
// `dive key`).
//
// 2026-12-08, bout 237 (docs/DEFENSE-EVENTS.md): the defaults are the tanto's row of the defense
// rules (DefenseEvents.h kTanto), and three more words: "dodge" / "no_dodge" (default dodge: a
// perfect DODGE's window with the tanto in the hand is the tanto's too, asked as the impale so
// the tanto stays in the hand; before, the dodge counter asked the katana's dash and the game took
// the tanto); "fallback own|x|none" (default own: when the game refuses the dive, X while its slow
// motion lasts with the mod's own strike behind it, then the mod's own counter strike within
// `fallback_reach` cm; x: X in the slow motion only, the old way); "mod_window <ms>" (0 to 3000,
// default 1200; 0 off: a perfect parry of the mod's grade that the game did not honour gives the
// tanto the mod's own counter strike for that long, from 400 ms after it); "damage <x>" (0 to 10,
// default 2: the own strike, times the weapon's hit); "fallback_reach <cm>" (0 to 600, 250).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/DefenseEvents.h"

namespace tsv::tantoimpale {

inline constexpr char kName[] = "tanto impale";

enum class Mode : uint8_t { Off, Probe, On };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Off: return "off";
        case Mode::Probe: return "probe";
        case Mode::On: return "on";
    }
    return "?";
}

struct Config {
    Mode mode = Mode::Off;
    float speed = defense::kTanto.counterSpeed;  // cm/s of the tip, at least (logged stabs 531 to 825)
    float reach = defense::kTanto.counterReach;  // cm to the enemy, at most
    float cone = defense::kTanto.counterCone;    // degrees either side of the view
    float grace = defense::kTanto.graceMs;       // ms after the slow motion ends that a swing still asks
    bool thrustOnly = false;
    uint64_t key = 0;      // 0: the dive's own
    bool dodge = defense::kTanto.takesDodge;     // a perfect dodge's window is the tanto's too
    defense::Fallback fallback = defense::kTanto.fallback;
    float modWindow = static_cast<float>(defense::kTanto.modWindowMs);  // ms, 0 off
    float damage = defense::kTanto.fallbackDamage;        // the own strike, times the weapon's
    float fallbackReach = defense::kTanto.fallbackReach;  // cm
    bool operator==(const Config& o) const {
        return mode == o.mode && speed == o.speed && reach == o.reach && cone == o.cone &&
               grace == o.grace && thrustOnly == o.thrustOnly && key == o.key &&
               dodge == o.dodge && fallback == o.fallback && modWindow == o.modWindow &&
               damage == o.damage && fallbackReach == o.fallbackReach;
    }
};

// The tanto's row of the defense rules (DefenseEvents.h), with tanto_impale.txt's words on it.
inline defense::Rules RulesOf(const Config& c) {
    defense::Rules r = defense::kTanto;
    r.counterSpeed = c.speed;
    r.counterReach = c.reach;
    r.counterCone = c.cone;
    r.graceMs = c.grace;
    r.takesDodge = c.dodge;
    r.fallback = c.fallback;
    r.modWindowMs = static_cast<uint32_t>(c.modWindow);
    r.fallbackDamage = c.damage;
    r.fallbackReach = c.fallbackReach;
    return r;
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) {
        return c;  // off
    }
    c.mode = Mode::On;
    std::string words[32];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 32; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == ';' || ch == '=') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) return;
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v)) *out = std::fmin(std::fmax(v, low), high);
    };
    const auto key = [&](int at, uint64_t* out) {
        if (at >= count) return;
        std::string s = words[at];
        if (s.size() > 2 && s[0] == '0' && s[1] == 'x') s = s.substr(2);
        if (s.empty() || s.size() > 16) return;
        for (const char ch : s) {
            if (!std::isxdigit(static_cast<unsigned char>(ch))) return;
        }
        *out = std::strtoull(s.c_str(), nullptr, 16);
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") c.mode = Mode::Off;
        else if (w == "on") c.mode = Mode::On;
        else if (w == "probe") c.mode = Mode::Probe;
        else if (w == "speed") number(i + 1, 100.0f, 5000.0f, &c.speed);
        else if (w == "reach") number(i + 1, 100.0f, 1000.0f, &c.reach);
        else if (w == "cone") number(i + 1, 10.0f, 180.0f, &c.cone);
        else if (w == "grace") number(i + 1, 0.0f, 1500.0f, &c.grace);
        else if (w == "thrust_only") c.thrustOnly = true;
        else if (w == "key") key(i + 1, &c.key);
        else if (w == "dodge") c.dodge = true;
        else if (w == "no_dodge") c.dodge = false;
        else if (w == "mod_window") number(i + 1, 0.0f, 3000.0f, &c.modWindow);
        else if (w == "damage") number(i + 1, 0.0f, 10.0f, &c.damage);
        else if (w == "fallback_reach") number(i + 1, 0.0f, 600.0f, &c.fallbackReach);
        else if (w == "fallback" && i + 1 < count) {
            const std::string& f = words[i + 1];
            if (f == "own") c.fallback = defense::Fallback::Own;
            else if (f == "x") c.fallback = defense::Fallback::X;
            else if (f == "none") c.fallback = defense::Fallback::None;
        }
    }
    return c;
}

// The counter window as the tanto impale sees it: it opens with the game's slow motion after a
// perfect PARRY (and after a perfect DODGE when `takeDodge`: Config::dodge; else a dodge's is the
// dodge counter's), stays `grace` ms after it closes, and is spent by one ask. The camera
// update's own.
class Window {
public:
    enum class Event : uint8_t { None, Opened, Closed };

    // `game`: blockhit::CounterWindow(); `dodge`: blockhit::CounterIsDodge().
    Event Update(uint64_t now, bool game, bool dodge, bool takeDodge = false) {
        const bool parry = game && (!dodge || takeDodge);
        if (parry && !open_) {
            open_ = true;
            dodge_ = dodge;
            used_ = false;
            closedAt_ = 0;
            openedAt_ = now;
            swings_ = 0;
            ++count_;
            return Event::Opened;
        }
        if (!parry && open_) {
            open_ = false;
            closedAt_ = now ? now : 1;
            return Event::Closed;
        }
        return Event::None;
    }
    // A swing may ask now: open, or closed no more than `graceMs` ago, and not spent.
    bool Live(uint64_t now, float graceMs) const {
        if (used_) return false;
        if (open_) return true;
        return closedAt_ != 0 && now >= closedAt_ &&
               static_cast<float>(now - closedAt_) <= std::fmax(graceMs, 0.0f);
    }
    void Use() { used_ = true; }
    void NoteSwing() { ++swings_; }
    bool open() const { return open_; }
    bool dodge() const { return dodge_; }  // the window open (or last open) is a dodge's
    bool used() const { return used_; }
    uint32_t count() const { return count_; }
    uint32_t swings() const { return swings_; }
    uint64_t openedAt() const { return openedAt_; }

private:
    bool open_ = false;
    bool dodge_ = false;
    bool used_ = false;
    uint64_t openedAt_ = 0;
    uint64_t closedAt_ = 0;
    uint32_t count_ = 0;
    uint32_t swings_ = 0;
};

enum class Why : uint8_t { Ask, Off, NoWindow, NotTanto, Asked, Moving, Dead, Slow, NotThrust };

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Ask: return "asked";
        case Why::Off: return "tanto_impale.txt says off";
        case Why::NoWindow: return "no perfect parry's (or dodge's) counter window";
        case Why::NotTanto: return "the tanto is not the main hand's blade";
        case Why::Asked: return "asked already for this swing";
        case Why::Moving: return "a game move has Jin's body";
        case Why::Dead: return "Jin is dead";
        case Why::Slow: return "the swing is too slow";
        case Why::NotThrust: return "a cut, and tanto_impale.txt says thrust_only";
    }
    return "?";
}

// Not logged: the common cases, or "not yet" (a swing that is still speeding up).
inline bool Quiet(Why w) {
    return w == Why::Off || w == Why::NoWindow || w == Why::NotTanto || w == Why::Asked ||
           w == Why::Slow;
}

// Whether this swing asks the impale now. `live`: Window::Live; `tanto`: the main hand's blade is
// the tanto; `askedThisSwing`: this swing was judged already (asked or refused once).
inline Why Gate(const Config& c, bool live, bool tanto, bool askedThisSwing, bool moving, bool dead,
                float speed, bool thrust) {
    if (c.mode == Mode::Off) return Why::Off;
    if (!live) return Why::NoWindow;
    if (!tanto) return Why::NotTanto;
    if (askedThisSwing) return Why::Asked;
    if (!(speed >= c.speed)) return Why::Slow;
    if (moving) return Why::Moving;
    if (dead) return Why::Dead;
    if (c.thrustOnly && !thrust) return Why::NotThrust;
    return Why::Ask;
}

// The move the dive did not start: X while the game's slow motion still lasts (the parry's own
// counter), or nothing. `fallback x`; the default (`own`) is defense::AfterRefusal.
inline bool FallbackX(bool slowMotion) { return slowMotion; }

// What follows the tanto's dive the game refused (bout 237): `fallback x`, the old way (X in the
// slow motion, else nothing); `own` (the default) and `none` by the defense rules
// (DefenseEvents.h AfterRefusal: X in the slow motion with the mod's own strike behind it, then
// the mod's own counter strike within `fallback_reach`). `apart`: cm to him, below 0 unknown.
inline defense::After AfterRefusal(const Config& c, bool slowMotion, float apart) {
    if (c.fallback == defense::Fallback::X) {
        return FallbackX(slowMotion) ? defense::After::PressX : defense::After::Nothing;
    }
    return defense::AfterRefusal(RulesOf(c), slowMotion, apart);
}

inline int Describe(const Config& c, char* out, size_t size) {
    if (c.mode == Mode::Off) {
        return std::snprintf(out, size,
                             "OFF: a tanto perfect parry's counter window asks nothing (no "
                             "tanto_impale.txt, or it says off)");
    }
    char modWindow[96];
    if (c.modWindow > 0.0f) {
        std::snprintf(modWindow, sizeof(modWindow), "for %.0f ms from %u ms after it",
                      c.modWindow, defense::kTanto.modWaitMs);
    } else {
        std::snprintf(modWindow, sizeof(modWindow), "never (mod_window 0)");
    }
    return std::snprintf(out, size,
                         "%s: in a tanto perfect parry's%s counter window (and %.0f ms after), a "
                         "%s of %.0f cm/s or more asks the dive %016llX (0: the dive's own) at "
                         "the nearest enemy within %.1f m and %.0f deg of the view, once a "
                         "window; refused: fallback %s (the own strike %.1fx within %.1f m); a "
                         "perfect parry of the mod's that the game did not honour gives the own "
                         "strike %s%s",
                         c.mode == Mode::Probe ? "PROBE (log only)" : "ON",
                         c.dodge ? " or perfect dodge's" : "", c.grace,
                         c.thrustOnly ? "thrust" : "thrust or cut", c.speed,
                         static_cast<unsigned long long>(c.key), c.reach / 100.0f, c.cone,
                         defense::FallbackName(c.fallback), c.damage, c.fallbackReach / 100.0f,
                         modWindow, c.mode == Mode::Probe ? "; nothing is asked" : "");
}

}  // namespace tsv::tantoimpale
