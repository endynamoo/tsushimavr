#pragma once

// The perfect dodge's dash strike, by a swing at an enemy out of reach (dodge_counter.txt,
// 2026-12-07). No game code here, so it is tested on its own (block_selftest).
//
// Bout 227: after a perfect dodge (B), the game's slow motion is the counter window
// (BlockHit.cpp CounterWindow, CounterIsDodge), and a swing becomes the game's dash strike only
// if it MEETS an enemy (RealHit.cpp: gamemove::Choose, Kind::DodgeDash). After a dodge the
// enemy is 2 to 4 m away, so the blade meets nobody and nothing fires: the one perfect dodge of
// the session (12:35:11.487, slow motion from 11.652) had swings at 484 and 353 cm/s toward
// enemies 2.6 and 3.1 m away, and no strike.
//
// Now, in a dodge's counter window, a real swing (its tip at `speed` cm/s or more) asks the dive
// at once (RealHit.cpp StartDive: the dash strike C35806AF2D079700, reasons 123 then 117, the
// game's X if it says no) at the nearest living enemy within `reach` cm and `cone` degrees of
// the view, once per swing. A thrust asks `thrust_key` (0: the same dash strike: no stab of the
// game's after a dodge is known yet), a cut `slash_key` (0: Mushin's dive key).
//
// 2026-12-08: the game refused all three asks of the day: asked at the slow motion's first
// image and for only 200 ms, while Jin was still in his dodge. The game's own X, later, started
// a row of the same ability. Now the ask is made on every image through the slow motion and a
// little after (Mushin.h AskDiveInWindow), X only then
// (build/housekeeping/captures/DIVE-RESEARCH-2026-12-08.md).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/PerfectSlow.h"

namespace tsv::dodgecounter {

inline constexpr char kName[] = "dodge counter";

// The dash-kill after a perfect parry or dodge (ParryCounter.h, 2026-12-11; the owner: "it should
// just always hit the enemy"): `Own` makes a FRESH swing after it (PerfectSlow.h FreshSwing) the
// mod's dash-kill (Mushin's own dash, a sure kill); `Game`: none, the blade itself must meet him.
// Since 2026-12-17 a parry's is off without its word ("it triggers a magnetic attack and kills the
// enemies too easily"): its reward is the slow motion and the player's own blade (PerfectSlow.h).
enum class ParryCounter : uint8_t { Own, Game };

inline const char* ParryCounterName(ParryCounter p) { return p == ParryCounter::Own ? "own" : "game"; }

struct Config {
    bool on = true;
    float speed = 600.0f;  // cm/s of the tip, at least
    float reach = 500.0f;  // cm to the enemy, at most
    float cone = 70.0f;    // degrees either side of the view
    uint64_t slashKey = 0;  // 0: the dive's own (mushin.txt `dive key`)
    uint64_t thrustKey = 0;
    // The game's perfect-dodge window times this (DodgeWindow.h, docs/DODGE-WINDOW.md): 1 the
    // game's own. Not tied to "off": that is the dash strike's.
    float window = 1.15f;
    // Perfect parries, easier by this (ParryWindow.h): the game's perfect-parry window times it,
    // the mod's perfect-parry speeds and turns divided by it, its angles times it. 1: as before.
    float parryWindow = 1.2f;
    // The swing (cm/s) a perfect parry needs, for every guard (ParryWindow.h); 0: each file's own.
    float perfectSpeed = 100.0f;
    // The game's perfect-dodge window is at least this long (s; 0: no least). Bouts 369 and 370:
    // 9 dodges graded, 0.029 to 0.649 s before the strike, against a window of 0.075 s (the game's
    // 0.050 times 1.5): one perfect.
    float dodgeLeast = 0.25f;
    // The slow motion after a perfect parry or dodge, and the counter by the player's own blade
    // in it (PerfectSlow.h): the first clean hit kills a normal enemy; an elite or a boss takes
    // `parryCounterDamage` times the weapon's hit, through his guard.
    perfectslow::Settings slow;
    // The mod's dash-kill after a perfect parry (off) and after a perfect dodge (on): the blade
    // slowed under `counterRest` cm/s after it, then a swing of `counterSpeed` or more not away
    // from him, from `counterWait` ms after it, dashes Jin to the attacker (else the nearest in
    // the view) within `parryCounterReach` cm. The tanto's speeds by its row (DefenseEvents.h).
    // 2026-12-17, after bout 372: on after both, easier, and a finisher (the owner: "I think the
    // perfect counters and dodges should turn into animations/finishers. Then we can tune them to
    // be harder after").
    ParryCounter parryCounter = ParryCounter::Own;
    ParryCounter dodgeDash = ParryCounter::Own;
    float counterSpeed = 900.0f;
    float counterRest = 300.0f;
    uint32_t counterWait = 300;
    // The counter that kills a normal enemy is the game's finisher (the tanto: its assassination),
    // in real time, unless the swing itself takes a head or a limb off.
    bool finisher = true;
    float parryCounterReach = 500.0f;
    float parryCounterDamage = 4.0f;
    // With the tanto in the main hand, after either (the owner, bout 371: "It counters with tanto
    // wierd and doesnt give it a hit when it had one, we should make it ... a slash that one hit
    // kills them with a magnetic attack counter that can dismember too"): its blade is too short
    // for an enemy who reels 2 m away, so a fresh swing of `tantoSpeed` (its tip) is the dash-kill
    // at any distance within reach. Game: the blade alone after a parry, the dive after a dodge.
    ParryCounter tantoCounter = ParryCounter::Own;
    float tantoSpeed = 450.0f;
    bool operator==(const Config& o) const {
        return on == o.on && speed == o.speed && reach == o.reach && cone == o.cone &&
               slashKey == o.slashKey && thrustKey == o.thrustKey && window == o.window &&
               parryWindow == o.parryWindow && perfectSpeed == o.perfectSpeed &&
               parryCounter == o.parryCounter && dodgeDash == o.dodgeDash &&
               counterSpeed == o.counterSpeed && counterRest == o.counterRest &&
               counterWait == o.counterWait && parryCounterReach == o.parryCounterReach &&
               parryCounterDamage == o.parryCounterDamage && dodgeLeast == o.dodgeLeast &&
               finisher == o.finisher && tantoCounter == o.tantoCounter && tantoSpeed == o.tantoSpeed && slow == o.slow;
    }
};

// dodge_counter.txt: words on any line, each optional: "off"; "on"; "speed <cm/s>" (100 to
// 5000); "reach <cm>" (100 to 1000); "cone <deg>" (10 to 180); "slash_key <hex>" and
// "thrust_key <hex>"; "dodge_window <x>" (0.5 to 3, the game's perfect-dodge window times x;
// 1 the game's own); "parry_window <x>" (0.5 to 3, perfect parries easier by x: ParryWindow.h).
// "perfect_speed <cm/s>" (0 to 5000; 0 each file's own): the swing of a perfect parry.
// "dodge_least <s>" (0 to 0.5: the perfect-dodge window is at least this long, whatever x).
// "perfect_slow own|game" (PerfectSlow.h; own the default; game: the game's slow motion and its
// counter alone, as before 2026-12-17); "slow_depth <x>" (0.05 to 0.9, the world's time scale),
// "slow_time <s>" (0.2 to 5), "slow_return <s>" (0 to 2).
// "parry_counter own|game|off" and "dodge_dash own|game|off" (the dash-kill, ParryCounter.h; off
// is game: none); "counter_speed <cm/s>" (100 to 5000), "counter_rest <cm/s>" (50 to 2000),
// "counter_wait <ms>" (0 to 1500): the fresh swing that starts it; "parry_counter_reach <cm>" (100
// to 1000); "parry_counter_damage <x>" (0.5 to 20, on an elite or a boss); "tanto_counter
// own|game|off" and "tanto_speed <cm/s>" (100 to 5000), the tanto's dash-kill; "counter_finisher
// own|game" (game: the game's finisher; own: the player's own hit alone). No file: the defaults
// (on, dodge_window 1.15, dodge_least 0.25, parry_window 1.2, perfect_speed 100, perfect_slow own,
// slow_depth 0.1, slow_time 1, slow_return 0.45, parry_counter own, dodge_dash own, counter_speed
// 900, counter_rest 300, counter_wait 300, counter_finisher game, reach 500, damage 4, tanto_counter own, tanto_speed
// 450).
inline Config Parse(const std::string& text) {
    Config c;
    constexpr int kMostWords = 64;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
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
        if (w == "perfect_slow") {
            if (i + 1 < count) {  // its own word, as below
                const std::string& v = words[++i];
                if (v == "own" || v == "on") c.slow.on = true;
                else if (v == "game" || v == "off") c.slow.on = false;
            }
        } else if (w == "slow_depth") number(i + 1, 0.05f, 0.9f, &c.slow.depth);
        else if (w == "slow_time" || w == "slow_return" || w == "counter_wait") {
            const bool ms = w == "counter_wait";
            uint32_t& out = ms ? c.counterWait : w == "slow_time" ? c.slow.holdMs : c.slow.returnMs;
            float v = ms ? static_cast<float>(out) : out / 1000.0f;
            number(i + 1, w == "slow_time" ? 0.2f : 0.0f, ms ? 1500.0f : w == "slow_time" ? 5.0f : 2.0f, &v);
            out = static_cast<uint32_t>((ms ? v : v * 1000.0f) + 0.5f);
        } else if (w == "counter_rest") number(i + 1, 50.0f, 2000.0f, &c.counterRest);
        else if (w == "dodge_least") number(i + 1, 0.0f, 0.5f, &c.dodgeLeast);
        else if (w == "parry_counter" || w == "dodge_dash" || w == "tanto_counter") {
            // Its word is its own (the next word is not the dash strike's).
            ParryCounter& m = w == "parry_counter" ? c.parryCounter
                              : w == "dodge_dash"  ? c.dodgeDash
                                                   : c.tantoCounter;
            if (i + 1 < count) {
                const std::string& v = words[++i];
                if (v == "own" || v == "on") m = ParryCounter::Own;
                else if (v == "game" || v == "off") m = ParryCounter::Game;
            }
        } else if (w == "counter_speed") number(i + 1, 100.0f, 5000.0f, &c.counterSpeed);
        else if (w == "counter_finisher") {
            if (i + 1 < count) {
                const std::string& v = words[++i];
                if (v == "game" || v == "on") c.finisher = true;
                else if (v == "own" || v == "off") c.finisher = false;
            }
        } else if (w == "tanto_speed") number(i + 1, 100.0f, 5000.0f, &c.tantoSpeed);
        else if (w == "parry_counter_reach") number(i + 1, 100.0f, 1000.0f, &c.parryCounterReach);
        else if (w == "parry_counter_damage") number(i + 1, 0.5f, 20.0f, &c.parryCounterDamage);
        else if (w == "off") c.on = false;
        else if (w == "on") c.on = true;
        else if (w == "speed") number(i + 1, 100.0f, 5000.0f, &c.speed);
        else if (w == "reach") number(i + 1, 100.0f, 1000.0f, &c.reach);
        else if (w == "cone") number(i + 1, 10.0f, 180.0f, &c.cone);
        else if (w == "slash_key") key(i + 1, &c.slashKey);
        else if (w == "thrust_key") key(i + 1, &c.thrustKey);
        else if (w == "dodge_window") number(i + 1, 0.5f, 3.0f, &c.window);
        else if (w == "parry_window") number(i + 1, 0.5f, 3.0f, &c.parryWindow);
        else if (w == "perfect_speed") number(i + 1, 0.0f, 5000.0f, &c.perfectSpeed);
    }
    return c;
}

enum class Why : uint8_t { Ask, Off, NoWindow, NotDodge, Asked, Moving, Slow, Tanto };

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Ask: return "asked";
        case Why::Off: return "dodge_counter.txt says off";
        case Why::NoWindow: return "no counter window";
        case Why::NotDodge: return "the window is a perfect parry's, not a dodge's";
        case Why::Asked: return "asked already for this swing";
        case Why::Moving: return "a game move has Jin's body";
        case Why::Slow: return "the swing is too slow";
        case Why::Tanto:
            return "the tanto's: the tanto impale takes a perfect dodge's window (tanto_impale.txt)";
    }
    return "?";
}

// Whether this swing asks the dash strike now: in a dodge's counter window, the first time
// the swing's tip is fast enough, with no game move playing. `tantoTakes`: the tanto is the
// main blade and the tanto impale takes dodge windows (DefenseEvents.h kTanto.takesDodge): the
// window is its, not the katana's dash (bout 237). False for the katana: as before.
inline Why Gate(const Config& c, bool window, bool dodge, bool askedThisSwing, bool moving,
                float speed, bool tantoTakes = false) {
    if (!c.on) return Why::Off;
    if (!window) return Why::NoWindow;
    // Asked before NotDodge: a refused swing in a parry's window is said once, not each image
    // (272 lines in one window, TANTO-PARRY-IMPALE-RESEARCH 2).
    if (askedThisSwing) return Why::Asked;
    if (!dodge) return Why::NotDodge;
    if (tantoTakes) return Why::Tanto;
    if (moving) return Why::Moving;
    if (!(speed >= c.speed)) return Why::Slow;
    return Why::Ask;
}

struct Foe {
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm
};

// The nearest of `foes` within `reach` cm and `cone` degrees of `heading` (radians), or -1.
// With no heading known, the nearest within reach. `apart` (cm) and `off` (degrees from the
// heading) for the one picked.
inline int Pick(const Foe* foes, int n, bool headingKnown, float heading, float reach, float cone,
                float* apart = nullptr, float* off = nullptr) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    const float coneCos = std::cos(cone * 0.017453293f);
    int best = -1;
    float bestCm = reach;
    float bestOff = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > bestCm) continue;
        float o = 0.0f;
        if (headingKnown && cm > 1.0f) {
            const float c = (foes[i].dx * fx + foes[i].dy * fy) / cm;
            if (c < coneCos) continue;
            o = std::acos(std::fmin(1.0f, std::fmax(-1.0f, c))) * 57.29578f;
        }
        best = i;
        bestCm = cm;
        bestOff = o;
    }
    if (best >= 0) {
        if (apart) *apart = bestCm;
        if (off) *off = bestOff;
    }
    return best;
}

inline int DescribeMain(const Config& c, char* out, size_t size) {
    if (!c.on) {
        return std::snprintf(out, size,
                             "OFF: a swing in a dodge's window must meet him; the game's "
                             "perfect-dodge window x%.2f; perfect parries x%.2f easier, from "
                             "%.0f cm/s",
                             c.window, c.parryWindow, c.perfectSpeed);
    }
    return std::snprintf(out, size,
                         "ON: in a perfect dodge's counter window a swing of %.0f cm/s or more asks "
                         "the dash strike at once, at the nearest enemy within %.1f m and %.0f deg "
                         "of the view; a cut asks %016llX, a thrust %016llX (0: the dive's own); "
                         "the game's perfect-dodge window x%.2f; perfect parries x%.2f easier, "
                         "from %.0f cm/s",
                         c.speed, c.reach / 100.0f, c.cone,
                         static_cast<unsigned long long>(c.slashKey),
                         static_cast<unsigned long long>(c.thrustKey), c.window, c.parryWindow,
                         c.perfectSpeed);
}

inline int DescribeParryCounter(const Config& c, char* out, size_t size) {
    return std::snprintf(out, size,
                         " (at least %.3f s); the counter %.1fx the weapon's hit on an elite or a "
                         "boss; the dash-kill (the blade under %.0f cm/s after it, then a fresh "
                         "swing of %.0f or more from %u ms after it, within %.1f m): after a "
                         "perfect parry %s, after a perfect dodge %s; with the tanto %s (%.0f cm/s); a kill is %s",
                         c.dodgeLeast, c.parryCounterDamage, c.counterRest, c.counterSpeed,
                         c.counterWait, c.parryCounterReach / 100.0f,
                         c.parryCounter == ParryCounter::Own ? "yes" : "no (your own blade)",
                         c.dodgeDash == ParryCounter::Own ? "yes" : "no (the game's dive)",
                         c.tantoCounter == ParryCounter::Own ? "after both" : "no (its own rules)",
                         c.tantoSpeed, c.finisher ? "the game's finisher" : "your own hit");
}

inline int Describe(const Config& c, char* out, size_t size) {
    const int n = DescribeMain(c, out, size);
    if (n < 0 || static_cast<size_t>(n) >= size) return n;
    return n + DescribeParryCounter(c, out + n, size - static_cast<size_t>(n));
}

}  // namespace tsv::dodgecounter
