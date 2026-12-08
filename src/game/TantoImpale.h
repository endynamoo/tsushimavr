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

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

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
    float speed = 500.0f;  // cm/s of the tip, at least (logged tanto stabs 531 to 825)
    float reach = 500.0f;  // cm to the enemy, at most
    float cone = 45.0f;    // degrees either side of the view (after a parry he is in front)
    float grace = 300.0f;  // ms after the slow motion ends that a swing still asks
    bool thrustOnly = false;
    uint64_t key = 0;      // 0: the dive's own
    bool operator==(const Config& o) const {
        return mode == o.mode && speed == o.speed && reach == o.reach && cone == o.cone &&
               grace == o.grace && thrustOnly == o.thrustOnly && key == o.key;
    }
};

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
    }
    return c;
}

// The parry's counter window as the tanto impale sees it: it opens with the game's slow motion
// after a perfect PARRY (a dodge's is the dodge counter's), stays `grace` ms after it closes, and
// is spent by one ask. The camera update's own.
class Window {
public:
    enum class Event : uint8_t { None, Opened, Closed };

    // `game`: blockhit::CounterWindow(); `dodge`: blockhit::CounterIsDodge().
    Event Update(uint64_t now, bool game, bool dodge) {
        const bool parry = game && !dodge;
        if (parry && !open_) {
            open_ = true;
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
    bool used() const { return used_; }
    uint32_t count() const { return count_; }
    uint32_t swings() const { return swings_; }
    uint64_t openedAt() const { return openedAt_; }

private:
    bool open_ = false;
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
        case Why::NoWindow: return "no perfect parry's counter window";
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
// counter), or nothing.
inline bool FallbackX(bool slowMotion) { return slowMotion; }

inline int Describe(const Config& c, char* out, size_t size) {
    if (c.mode == Mode::Off) {
        return std::snprintf(out, size,
                             "OFF: a tanto perfect parry's counter window asks nothing (no "
                             "tanto_impale.txt, or it says off)");
    }
    return std::snprintf(out, size,
                         "%s: in a tanto perfect parry's counter window (and %.0f ms after), a %s "
                         "of %.0f cm/s or more asks the dive %016llX (0: the dive's own) at the "
                         "nearest enemy within %.1f m and %.0f deg of the view, once a window%s",
                         c.mode == Mode::Probe ? "PROBE (log only)" : "ON", c.grace,
                         c.thrustOnly ? "thrust" : "thrust or cut", c.speed,
                         static_cast<unsigned long long>(c.key), c.reach / 100.0f, c.cone,
                         c.mode == Mode::Probe ? "; nothing is asked" : "");
}

}  // namespace tsv::tantoimpale
