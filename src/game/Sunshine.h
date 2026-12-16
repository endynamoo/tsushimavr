#pragma once

// The Eternal Sunshine switch (sunshine.txt in the game folder; on while the file is there).
// The owner, 2026-12-08: daytime for testing and recording, night footage is too dark.
// Research: build/housekeeping/captures/ETERNAL-SUNSHINE-RESEARCH-2026-12-08.md.
//
// Three levers, all the game's own, none of them a hook:
//   The world's clock [static + MUSHIN-NIGHT-2026-12-06.md, build v1053.9.1110.1020]: the
//     time-of-day state is a static at +0x14AD970, +0xE0 the time as a fraction of the day.
//     Each tick the step (+0x65A5C0) READS +0xE0, adds the tick's advance (+0x657B00, scaled
//     by the rate +0xE8) and tail-calls SetTime (+0x65A1B0), which stores it back, works out
//     the period (+0xE4, four thresholds at +0x10C + 0x2C*i) and posts the period-change
//     events. So a fraction written to +0xE0 is taken by the next tick as if the game had set
//     it: the period, its events, the weather per period and the sound follow, as with the
//     game's own ForceHourOfDay. "hour 12" writes it back whenever it has run two seconds past.
//   The sun's override (the photo-mode-like byte at state+0 and hour at state+4, read only by
//     the sun's direction at +0x65B3EE; proven live by Mushin's night on 2026-12-07): "sun 12"
//     is visual only, the world's clock untouched (the period's weather and sound stay).
//   The weather maker (+0x34D7A80; Add +0x800490, Remove +0x7FF6F0; Mushin's Thunder request
//     proven live): a request for Clear (kind 0) at priority 50, over the game's own (1 and 2)
//     and under Mushin's Thunder (100), so Mushin's storm still wins while it lasts and the
//     sky clears again when it takes its request away. The kinds' names are the exe's own
//     table (rva +0x17BCD30: Clear, Fog, Fog_Heavy, SunBreak, Overcast, Precipitation,
//     Precipitation_Heavy, Thunder).
//
// No game or Windows code here (sunshine_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::sunshine {

// --- What the game has --------------------------------------------------------------------

inline constexpr uintptr_t kState = 0x14AD970;  // the time-of-day state (static)
inline constexpr size_t kOverrideAt = 0x0;      // byte: the sun uses kSunHourAt
inline constexpr size_t kSunHourAt = 0x4;       // float: the override's hour, 0..24
inline constexpr size_t kClockAt = 0xE0;        // float: the clock, a fraction of the day
inline constexpr size_t kPeriodAt = 0xE4;       // int: the period, 0..3
inline constexpr size_t kRateAt = 0xE8;         // float: the clock's rate
inline constexpr size_t kDayAt = 0xEC;          // int: the days gone by
inline constexpr size_t kPeriodStartAt = 0x10C; // float: period i starts at +0x10C + 0x2C*i
inline constexpr size_t kPeriodStride = 0x2C;
inline constexpr int kPeriods = 4;

// The step's read of the clock and its tail call to SetTime (+0x65A780 .. +0x65A7F6), the
// proof that a fraction written to +0xE0 is taken by the next tick:
//   +0x65A780 movss xmm1, [rbx+0xE0]  ; +0x65A7F6 jmp SetTime (+0x65A1B0)
inline constexpr uintptr_t kStepRead = 0x65A780;
inline constexpr uint8_t kStepReadBytes[8] = {0xF3, 0x0F, 0x10, 0x8B, 0xE0, 0x00, 0x00, 0x00};
inline constexpr uintptr_t kStepTail = 0x65A7F6;
inline constexpr uint8_t kStepTailBytes[5] = {0xE9, 0xB5, 0xF9, 0xFF, 0xFF};  // jmp +0x65A1B0
// SetTime's store of the clock: +0x65A1D8 movss [rbx+0xE0], xmm0.
inline constexpr uintptr_t kSetTimeStore = 0x65A1D8;
inline constexpr uint8_t kSetTimeStoreBytes[8] = {0xF3, 0x0F, 0x11, 0x83, 0xE0, 0x00, 0x00, 0x00};

// The weather maker's request list (Add +0x800490 and Remove +0x7FF6F0 read it so): entries of
// 0x20 bytes at maker+0x2E18 (priority, id, applied, kind, blend, mode, tag), the count at
// +0x2F18 (at most 8), DISABLE_WEATHER's flag at +0x2F68.
inline constexpr size_t kListAt = 0x2E18;
inline constexpr size_t kListEntry = 0x20;
inline constexpr size_t kListCountAt = 0x2F18;
inline constexpr int kListMost = 8;
inline constexpr size_t kDisableAt = 0x2F68;
inline constexpr int kPriority = 50;  // over the game's 1 and 2, under Mushin's Thunder (100)
inline constexpr int kBlend = 1;      // eased in
inline constexpr int kMode = 2;       // replaces an older mode-2 request of the same priority

inline constexpr int kGameWeather = -1;  // "weather off": the game picks its own
inline constexpr int kClear = 0;
inline constexpr int kKinds = 8;
inline const char* KindName(int kind) {
    static const char* const kNames[kKinds] = {"Clear",    "Fog",           "Fog_Heavy",
                                               "SunBreak", "Overcast",      "Precipitation",
                                               "Precipitation_Heavy",       "Thunder"};
    return kind >= 0 && kind < kKinds ? kNames[kind] : "the game's own";
}

// --- Settings (sunshine.txt) ----------------------------------------------------------------

enum class Time : uint8_t {
    Game,    // "hour off": the clock is the game's
    Hold,    // "hour 12": the world's clock held at the hour
    Window,  // "hours 10 14": the clock runs, and back to the first hour once past the second
    Sun,     // "sun 12": only the sun at the hour (visual), the world's clock untouched
};

inline constexpr float kHourDefault = 12.0f;
inline constexpr uint32_t kProbeDefaultMs = 3000;
inline constexpr uint32_t kProbeLeastMs = 500;
inline constexpr uint32_t kProbeMostMs = 60000;
// The held clock may run this far past the hour before it is written back (hours: a minute).
inline constexpr float kHoldSlack = 1.0f / 60.0f;
// "hour 12" writes the clock back once it has run this far (hours: two seconds). Until
// 2026-12-09 it was kHoldSlack: the clock ran a game minute (about 10 s at the game's rate),
// then jumped back, and the sun with it (0.25 degrees: every shadow in the world stepped, its
// cascades re-fitted; the owner's "the shadows are flickering"). Two seconds is a step of
// 0.008 degrees about three times a second: the sun stands still.
inline constexpr float kHoldStep = 2.0f / 3600.0f;

struct Settings {
    bool on = false;            // the file is there and has no "off"
    Time time = Time::Hold;
    float hour = kHourDefault;  // Hold and Sun
    float from = 10.0f;         // Window
    float to = 14.0f;
    int weather = kClear;       // a kind, or kGameWeather
    bool probe = false;         // "probe [s]": the clock and the weather in the log
    uint32_t probeMs = kProbeDefaultMs;
    // "still" (fix/ns-canopy-light, 2026-12-14): with "hour", the sun's override pinned at the
    // held hour too. The held clock runs kHoldStep (two game seconds, about 0.008 degrees of
    // sun) and is written back several times a second, so the sun saws back and forth; the
    // game's shadows follow the sun's matrix every fit (+0x653FAE: the sun object's +0x150..
    // +0x180), and its far shadow tile cache marks all 256 tiles dirty whenever the sun's
    // direction moves more than 1e-4 in any axis (+0x656254..+0x65629B), a step the saw
    // straddles. With the override the sun's direction is the hour's, exactly, every tick.
    // The default since fix/ship-flicker (2026-12-14): the owner's "left eye shadow flickering
    // ... the sun light map", then both eyes, in play with "hour 12" (16:17:44-16:18:13: the log's
    // clock writes rose ~15 a second, the clock 0.50000..0.50004, so the tile cache was dirtied
    // again and again and refreshed tile by tile, the two renders refreshing different tiles).
    // "sun free" brings the old saw back (an A/B only).
    bool still = true;
};

// The sun's override is wanted: "sun N", or "hour N" with "still".
inline bool SunWanted(const Settings& s) {
    return s.on && (s.time == Time::Sun || (s.time == Time::Hold && s.still));
}

// fix/ship-flicker: the sun's override kept through a closed gate? Only for a load (a menu over
// the world, the VR menu's pause, a fast travel): giving it back there snapped the sun from the
// held hour to the world's own clock and back on every menu (16:20-16:23: 12:00 -> 13:30, 13:54,
// 14:00, 14:05 and back), each snap dirtying the whole far shadow tile cache. A cutscene, the
// title or the prologue still get the game's own sun. `wanted` is SunWanted() before the gate.
inline bool KeepSunThroughGate(bool wanted, bool gateOpen, bool closedForLoad) {
    return wanted && !gateOpen && closedForLoad;
}

// fix/weather-through-menus (2026-12-16, the owner at 12:20 and 13:00: "road textures break", "the
// road and sky change"): the weather request kept through a closed gate too, for a load only (a menu
// over the world, the VR menu's pause, a fast travel), as the sun's override is. Taken away at each
// menu, the game's own weather came back for its length (the place's rain: the title's probe read
// `Thunder` from the game), and ours was asked again blended after it: the roads went wet (the
// rain's puddles: a glossy, broken-looking path near him) and the sky changed, a little more with
// every map or menu, and dried slowly between. A cutscene, the title or the prologue still get the
// game's own weather. `wanted`: sunshine on with a weather word, before the gate.
inline bool KeepWeatherThroughGate(bool wanted, bool gateOpen, bool closedForLoad) {
    return wanted && !gateOpen && closedForLoad;
}

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.time == b.time && a.hour == b.hour && a.from == b.from &&
           a.to == b.to && a.weather == b.weather && a.probe == b.probe && a.probeMs == b.probeMs &&
           a.still == b.still;
}

inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

// An hour word: 0..24 (24 is 0), "12:30" too. False otherwise.
inline bool HourWord(const std::string& w, float* out) {
    const size_t colon = w.find(':');
    double h = 0.0, m = 0.0;
    if (colon == std::string::npos) {
        if (!Number(w, &h)) return false;
    } else {
        if (!Number(w.substr(0, colon), &h) || !Number(w.substr(colon + 1), &m)) return false;
        if (m >= 60.0 || h != std::floor(h)) return false;
    }
    h += m / 60.0;
    if (h < 0.0 || h > 24.0) return false;
    *out = h >= 24.0 ? 0.0f : static_cast<float>(h);
    return true;
}

inline std::string Lower(std::string w) {
    for (char& c : w) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return w;
}

// A weather word: a kind, kGameWeather for "off"/"game", -2 for a word it is not.
inline int WeatherWord(const std::string& w) {
    if (w == "off" || w == "game") return kGameWeather;
    if (w == "clear" || w == "sunny" || w == "sun") return 0;
    if (w == "fog") return 1;
    if (w == "fog_heavy" || w == "heavyfog") return 2;
    if (w == "sunbreak") return 3;
    if (w == "overcast" || w == "cloudy") return 4;
    if (w == "precipitation" || w == "rain") return 5;
    if (w == "precipitation_heavy" || w == "heavyrain") return 6;
    if (w == "thunder" || w == "storm") return 7;
    return -2;
}

// sunshine.txt's words, on any lines, any case; the last word wins. An empty file is the
// defaults: on, the clock held at 12:00, clear weather, no probe.
//   off | on
//   hour 12 | hour 12:30 | hour off       the world's clock held (off: the game's clock)
//   hours 10 14                           the clock runs between them (22 4 wraps midnight)
//   sun 12                                the sun only (visual), the world's clock untouched
//   still                                 with hour: the sun's override at that hour too (no
//                                         saw; the default since fix/ship-flicker)
//   sun free                              with hour: the sun follows the held clock (the old saw)
//   weather clear|sunbreak|overcast|fog|fog_heavy|rain|heavyrain|thunder|off
//   probe | probe 5                       the clock and the weather in the log every 3 (5) s
// A number out of range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    s.on = true;
    constexpr int kMostWords = 64;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') {  // a comment to the end of the line
            while (i < text.size() && text[i] != '\n') ++i;
        }
        if (!(ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '#')) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = Lower(word);
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const bool more = i + 1 < count;
        const std::string next = more ? words[i + 1] : std::string();
        float h = 0.0f, h2 = 0.0f;
        if (w == "off" || w == "on") {
            s.on = w == "on";
        } else if (w == "hour" && more) {
            if (next == "off" || next == "game") {
                s.time = Time::Game;
            } else if (HourWord(next, &h)) {
                s.time = Time::Hold;
                s.hour = h;
            }
            ++i;
        } else if (w == "hours" && i + 2 < count) {
            if (HourWord(next, &h) && HourWord(words[i + 2], &h2)) {
                if (h == h2) {
                    s.time = Time::Hold;
                    s.hour = h;
                } else {
                    s.time = Time::Window;
                    s.from = h;
                    s.to = h2;
                }
            }
            i += 2;
        } else if (w == "sun" && more) {
            if (next == "free") {
                s.still = false;  // with hour: the sun follows the held clock's steps
            } else if (HourWord(next, &h)) {
                s.time = Time::Sun;
                s.hour = h;
            }
            ++i;
        } else if (w == "weather" && more) {
            const int k = WeatherWord(next);
            if (k >= kGameWeather) s.weather = k;
            ++i;
        } else if (w == "still") {
            s.still = true;
        } else if (w == "probe") {
            s.probe = true;
            double v = 0.0;
            if (more && Number(next, &v)) {
                if (v * 1000.0 >= kProbeLeastMs && v * 1000.0 <= kProbeMostMs) {
                    s.probeMs = static_cast<uint32_t>(v * 1000.0 + 0.5);
                }
                ++i;
            }
        }
    }
    return s;
}

// --- The hour ---------------------------------------------------------------------------------

inline float Wrap(float h) {
    if (!std::isfinite(h)) return 0.0f;
    float w = std::fmod(h, 24.0f);
    if (w < 0.0f) w += 24.0f;
    if (w >= 24.0f) w = 0.0f;
    return w;
}

// The clock's fraction of the day as an hour; false for a value the game could not have.
inline bool ClockHour(float fraction, float* hour) {
    if (!std::isfinite(fraction) || fraction < -0.001f || fraction > 1.001f) return false;
    *hour = Wrap(fraction * 24.0f);
    return true;
}

inline float Fraction(float hour) { return Wrap(hour) / 24.0f; }

// Two hours apart on the clock's face (0..12).
inline float Apart(float a, float b) {
    const float d = Wrap(a - b);
    return d > 12.0f ? 24.0f - d : d;
}

// `h` within [from, to) on the clock's face (to < from wraps midnight).
inline bool InWindow(float h, float from, float to) {
    h = Wrap(h);
    from = Wrap(from);
    to = Wrap(to);
    if (from == to) return Apart(h, from) <= kHoldSlack;
    if (from < to) return h >= from && h < to;
    return h >= from || h < to;
}

// What the world's clock should be set to now, from the clock's hour as read: true and the
// hour in `*out` when it is to be written, false to leave it.
inline bool ClockWrite(const Settings& s, float clockHour, float* out) {
    if (!s.on) return false;
    switch (s.time) {
        case Time::Hold:
            if (Apart(clockHour, s.hour) <= kHoldStep) return false;
            *out = Wrap(s.hour);
            return true;
        case Time::Window:
            if (InWindow(clockHour, s.from, s.to)) return false;
            *out = Wrap(s.from);
            return true;
        default:
            return false;
    }
}

// --- The game's own clock, kept while ours holds (given back when the switch goes off, or the
// world look's gate closes: WorldLook.h) ------------------------------------------------------
//
// Bout 255: sunshine.txt off live left the clock at 12:00 (it "stays where it is and runs on"),
// so a cutscene lit for dusk stayed white. Now the game's hour is followed while ours holds: the
// first read is the game's; each read after is either the game's run since the last (a small
// step, added) or the game setting the clock itself (a jump of more than kGameSetHours: a load,
// a cutscene's own hour, taken as the game's); our writes are not the game's. Given back, the
// clock is written to the game's hour (unless the game set its own since, already the read).
inline constexpr float kGameSetHours = 0.25f;

// The signed difference a - b on the clock's face (-12..12).
inline float Signed(float a, float b) {
    float d = Wrap(a - b);
    if (d > 12.0f) d -= 24.0f;
    return d;
}

class GameClock {
public:
    // Each tick while ours may hold, with the clock as read (before any write this tick).
    void Note(float read) {
        read = Wrap(read);
        if (!kept_) {
            kept_ = true;
            hour_ = read;
        } else if (Apart(read, last_) > kGameSetHours) {
            hour_ = read;  // the game set it itself
        } else {
            hour_ = Wrap(hour_ + Signed(read, last_));  // the game's run
        }
        last_ = read;
    }
    // After our write of `to` (not the game's).
    void Wrote(float to) { last_ = Wrap(to); }
    // Giving it back, with the clock as read now: true and the hour to write when it differs
    // from the read; false with nothing kept or nothing to write. Forgets either way.
    bool Release(float read, float* out) {
        if (!kept_) return false;
        Note(read);
        kept_ = false;
        if (Apart(hour_, Wrap(read)) <= kHoldSlack) return false;
        *out = hour_;
        return true;
    }
    bool kept() const { return kept_; }
    float hour() const { return hour_; }

private:
    bool kept_ = false;
    float hour_ = 0.0f;  // the game's hour, as it would be without ours
    float last_ = 0.0f;  // the clock after the last read or our write
};

// "HH:MM" of an hour.
inline void Clock(float hour, char (&out)[8]) {
    const int minutes = static_cast<int>(Wrap(hour) * 60.0f + 0.5f) % (24 * 60);
    out[0] = static_cast<char>('0' + minutes / 600);
    out[1] = static_cast<char>('0' + (minutes / 60) % 10);
    out[2] = ':';
    out[3] = static_cast<char>('0' + (minutes % 60) / 10);
    out[4] = static_cast<char>('0' + minutes % 10);
    out[5] = 0;
}

// --- The weather request ----------------------------------------------------------------------

enum class Ask : uint8_t {
    None,
    Add,     // ask the maker for the settings' kind
    Remove,  // take ours away (off, or another kind wanted)
    Forget,  // ours is gone without us (a new maker after a load, or the game dropped it)
};

// `want` the kind wanted (kGameWeather: none), `held` a request of ours stands as far as we
// know, `heldKind` its kind, `sameMaker` the maker is the one it was made on, `listed` its id
// is still in that maker's list, `usable` the functions were found, `world` Jin is there.
inline Ask WeatherStep(bool on, int want, bool held, int heldKind, bool sameMaker, bool listed,
                       bool usable, bool world) {
    if (held) {
        if (!sameMaker || !listed) return Ask::Forget;
        if (!on || want < 0 || want != heldKind) return Ask::Remove;
        return Ask::None;
    }
    if (on && want >= 0 && want < kKinds && usable && world) return Ask::Add;
    return Ask::None;
}

// --- The sun's override ("sun 12") ------------------------------------------------------------

enum class Sun : uint8_t {
    None,
    Take,     // keep the game's byte and hour, write ours
    Write,    // ours again (the hour changed, or the game wrote over it)
    Release,  // put the game's back
    Refuse,   // the game's own override is on (photo mode?): not taken
    Yield,    // Mushin's night holds it now: hands off until it gives it back
};

// `want` sun mode is on, `held` the override is ours, `gameByte` the byte as read,
// `nightHolds` Mushin's night has it, `usable` the bytes were found.
inline Sun SunStep(bool want, bool held, uint8_t gameByte, bool nightHolds, bool usable) {
    if (nightHolds) return held ? Sun::Yield : Sun::None;
    if (held) return want ? Sun::Write : Sun::Release;
    if (!want || !usable) return Sun::None;
    return gameByte != 0 ? Sun::Refuse : Sun::Take;
}

}  // namespace tsv::sunshine
