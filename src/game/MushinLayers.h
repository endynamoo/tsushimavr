#pragma once

// Mushin's layers (mushin_layers.txt, docs/MUSHIN.md "Layers"): which of the game's systems are
// slowed with the world in Mushin's focus and which keep real time. The owner (bout 206): "for
// mushin then we need layers of exclusion or inclusion and we need to separate the wind and Jin
// from everything." No game or Windows code here: the table, its words and the decisions are
// tested on their own (mushin_layers_selftest); MushinLayers.cpp puts them in the game.
//
// How the slowed time reaches a system [static, build v1053.9.1110.1020]. The game's clock
// (+0x149EDF0, stepped by +0x56EE80) keeps five channels of {int ticks, float dt, float frac,
// float scale}: the game's (dt +0x149EDF8), B (+0x149EE08), real (+0x149EE18, slot 0 only), D
// (+0x149EE28) and E (+0x149EE38). The focus slot (3, 1 or 5) is in every channel but the real
// one, so each system that steps by a channel's dt is slowed. A layer is given real time the
// way Jin is: its time step is multiplied by 1/scale (the inverse of what the focus slot holds),
// at the one place it reads its dt, only while Mushin's focus runs.

#include <cmath>
#include <cstdint>
#include <string>

namespace tsv::mushinlayers {

enum Layer : int {
    kJin = 0,      // Jin's animation and moves (the game's time dilation on him)
    kWind,         // the world's wind and the vegetation: the wind's time, the gusts' travel
    kLeaves,       // the leaves and the wind's particles
    kParticles,    // every other particle and effect
    kCloth,        // cloth, hair and banners
    kWeather,      // the weather, the clouds and the time of day
    kAudio,        // the sounds' pitch
    kEnemies,      // the enemies (their animation, moves and minds)
    kProjectiles,  // arrows and thrown things in flight
    kCount
};

inline constexpr const char* kNames[kCount] = {"jin",     "wind",  "leaves",
                                               "particles", "cloth", "weather",
                                               "audio",   "enemies", "projectiles"};

enum class Mode : uint8_t { Slow, Real };

// The owner's defaults: Jin, the wind and the leaves keep real time; the rest is slowed.
inline constexpr Mode kDefaults[kCount] = {Mode::Real, Mode::Real, Mode::Real,
                                           Mode::Slow, Mode::Slow, Mode::Slow,
                                           Mode::Slow, Mode::Slow, Mode::Slow};

inline const char* ModeName(Mode m) { return m == Mode::Real ? "real" : "slow"; }

// Other words for a layer, as a player may write it.
inline int LayerOf(const std::string& w) {
    for (int i = 0; i < kCount; ++i) {
        if (w == kNames[i]) return i;
    }
    if (w == "vegetation" || w == "grass" || w == "trees") return kWind;
    if (w == "leaf" || w == "debris") return kLeaves;
    if (w == "vfx" || w == "effects") return kParticles;
    if (w == "hair" || w == "banners" || w == "flags") return kCloth;
    if (w == "clouds" || w == "sky") return kWeather;
    if (w == "sound" || w == "pitch") return kAudio;
    if (w == "enemy") return kEnemies;
    if (w == "arrows") return kProjectiles;
    return -1;
}

struct Table {
    Mode mode[kCount] = {kDefaults[0], kDefaults[1], kDefaults[2], kDefaults[3], kDefaults[4],
                         kDefaults[5], kDefaults[6], kDefaults[7], kDefaults[8]};
    bool set[kCount] = {};  // named in the file
    int bad = 0;            // lines not understood
    std::string firstBad;   // the first of them, for the log
    bool off = false;       // "off": every layer slowed with the world (Jin too)
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// One line per layer: "<layer> slow|real" ("wind real", "audio slow"); '#' starts a comment;
// blank lines are skipped; "off" alone: every layer slow (the focus slows everything, as before
// the layers). A line not understood is counted and left out. No file: the defaults.
inline Table Parse(bool exists, const std::string& text) {
    Table t;
    if (!exists) return t;
    size_t at = 0;
    int lines = 0;
    while (at <= text.size() && lines < 200) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        ++lines;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::string words[3];
        int count = 0;
        std::string word;
        for (size_t i = 0; i <= line.size(); ++i) {
            const char ch = i < line.size() ? line[i] : ' ';
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == ',' || ch == ':' || ch == '=') {
                if (!word.empty()) {
                    if (count < 3) words[count] = Lower(word);
                    ++count;
                    word.clear();
                }
            } else {
                word += ch;
            }
        }
        if (count == 0) continue;
        if (count == 1 && words[0] == "off") {
            t.off = true;
            continue;
        }
        const int layer = count == 2 ? LayerOf(words[0]) : -1;
        const bool real = count == 2 && words[1] == "real";
        const bool slow = count == 2 && words[1] == "slow";
        if (layer < 0 || (!real && !slow)) {
            if (t.bad++ == 0) t.firstBad = line;
            continue;
        }
        t.mode[layer] = real ? Mode::Real : Mode::Slow;
        t.set[layer] = true;
    }
    if (t.off) {
        for (Mode& m : t.mode) m = Mode::Slow;
    }
    return t;
}

// --- The decisions ------------------------------------------------------------------------------

inline constexpr float kMostFactor = 20.0f;  // the least `slow` (0.05) escaped in full

// A layer's time step is multiplied by this while the focus slot holds `scale` for Mushin: real
// time is 1/scale (as Jin's), never under 1 or over kMostFactor; slowed is 1. Not in a focus
// (scale 1, or the standoff's) it is always 1.
inline float Factor(Mode mode, float scale) {
    if (mode != Mode::Real || !std::isfinite(scale) || !(scale > 0.0f) || !(scale < 1.0f)) {
        return 1.0f;
    }
    const float f = 1.0f / scale;
    return f > kMostFactor ? kMostFactor : f;
}

// A time step `dt` (the game's, read by the layer's system) multiplied by `factor`, kept sane:
// a dt that is not a number or not positive is left as the game's.
inline float Scaled(float dt, float factor) {
    if (!std::isfinite(dt) || !(dt > 0.0f) || !std::isfinite(factor) || !(factor > 1.0f)) {
        return dt;
    }
    const float out = dt * factor;
    return std::isfinite(out) ? out : dt;
}

// A cloth's factor: the cloth layer's, or Jin's for his own cloth (his time object is the
// owner's), whichever is more; none for a cloth already on real time (its dt is the real one).
inline float ClothFactor(float cloth, float jin, bool isJin, float dt, float realDt) {
    if (dt == realDt) return 1.0f;
    const float f = isJin && jin > cloth ? jin : cloth;
    return f > 1.0f && std::isfinite(f) ? f : 1.0f;
}

// What the mod can do for each layer in this build (found statically; docs/MUSHIN.md).
enum class Support : uint8_t {
    Separated,  // its own time step is found: real time is given there
    Partly,     // separated where noted, the rest follows the world
    NotYet,     // not separable yet (the reason is logged)
};

struct LayerInfo {
    Support support;
    const char* how;  // how real time is given, or why it cannot be yet
};

// What a layer does this time, for the log and the hooks.
enum class State : uint8_t {
    Slow,         // slowed with the world (the table says so)
    Real,         // real time, its hook(s) in
    NotSeparable, // the table asks real time, but it cannot be separated yet
    NoHook,       // the table asks real time, but its hook's bytes differ (another build)
};

inline State Decide(Mode mode, Support support, bool hooked) {
    if (mode != Mode::Real) return State::Slow;
    if (support == Support::NotYet) return State::NotSeparable;
    return hooked ? State::Real : State::NoHook;
}

// --- Where each layer's time is read [static, build v1053.9.1110.1020] --------------------------

inline constexpr uintptr_t kClock = 0x149EDF0;
inline constexpr uintptr_t kRealDt = 0x28;  // the real channel's dt, in the clock

// A site is a place where a layer's system has its time step (or its time scale) in an xmm
// register. The mid hook multiplies that register's low float by the layer's factor (1/scale in
// Mushin's focus, else 1): the system then runs at real time while the world is slowed. The 16
// bytes at `check` are compared first; on a mismatch the site is not hooked and the layer stays
// slowed (logged).
enum class SiteKind : uint8_t {
    Load,   // `check` loads a clock channel's dt (movss xmm, [rip+...]); `hook` is the next
            // instruction
    Scale,  // `check` is `mulss xmm0, xmm7` with the game channel's scale in xmm0; hooked there
    Join,   // `check` loads channel E's dt, then `jmp short` to `hook`, where the other path's
            // dt (the owner's own channel, +0x9B9BE0) joins it; a real dt is not scaled there
};

struct Site {
    int layer;
    SiteKind kind;
    uintptr_t check;    // the bytes compared, from here
    uint8_t bytes[16];
    uintptr_t hook;     // the mid hook's place
    int xmm;            // the register scaled
    const char* what;
};

inline constexpr Site kSites[] = {
    // The world's wind (+0x65C0E0, on the wind state +0x14AD970, each frame): `movss xmm11,
    // [E dt]` (the clock's channel E, +0x149EE38). That one dt steps the wind's time (+0x1E0, the
    // vegetation's sway: the constants +0x5678B0 hand it to the shaders at +8), the gusts' time
    // (+0x1E4, at +0xC), the gust map's offset (+0x1C0: speed x GUST_TRAVEL_SPEED x dt along
    // WIND_DIRECTION) and the high-frequency gust map's (+0x1D0).
    {kWind, SiteKind::Load, 0x65C2D9,
     {0xF3, 0x44, 0x0F, 0x10, 0x1D, 0x56, 0x2B, 0xE4, 0x00, 0x40, 0x32, 0xED, 0xF3, 0x0F, 0x10,
      0x0D},
     0x65C2E2, 11, "the wind's own clock (its time, the gusts' time, the gust maps' travel)"},
    // The same function's other branch, taken while one of the environment's values 128 to 131
    // (WIND_TIME_OVERRIDE, GUST_TIME_OVERRIDE, GUST_OFFSET_OVERRIDE, GUST_OFFSET_HIGH_FREQ_
    // OVERRIDE) is set: the high-frequency gusts' travel there.
    {kWind, SiteKind::Load, 0x65C3B5,
     {0xF3, 0x44, 0x0F, 0x10, 0x1D, 0x7A, 0x2A, 0xE4, 0x00, 0x48, 0x8B, 0xFB, 0x48, 0x8B, 0xEB,
      0x48},
     0x65C3BE, 11, "the wind's clock when the game overrides the wind's time"},
    // The time of day (+0x65A5C0, the same state: +0xE0 in hours, stepped by the game's dt x the
    // rate at +0xE8; the sky, the sun and the period of the day follow it).
    {kWeather, SiteKind::Load, 0x65A75A,
     {0xF3, 0x0F, 0x10, 0x15, 0x96, 0x46, 0xE4, 0x00, 0xF3, 0x0F, 0x59, 0x93, 0xE8, 0x00, 0x00,
      0x00},
     0x65A762, 2, "the time of day's step"},
    // The cloth (+0x57E080, each cloth of the list +0x1EF2360, from +0x579D97): its owner's time
    // object (rbx, [actor+0x2F8]) picks the channel (+0x9B9A80): 0 is channel E (this load),
    // else +0x9B9BE0 (B, real or the game's; no dilation, so Jin's does not reach his cloth).
    // Both join at +0x57E100 in xmm14, then clamped to 1/30 s. Hair is most likely cloth too.
    {kCloth, SiteKind::Join, 0x57E0E9,
     {0xF3, 0x44, 0x0F, 0x10, 0x35, 0x46, 0x0D, 0xF2, 0x00, 0xEB, 0x0C, 0x48, 0x8B, 0xCB, 0xE8,
      0xE4},
     0x57E100, 14, "the cloth's time step"},
    // The sound (+0x5BA890, each frame from the sound update +0x5B3FC0): the game channel's scale
    // (+0x56F140, clock +0x10) x 100 goes to Wwise as the global RTPCs "global_clock_speed"
    // (0xB8A9787F) and "cutscene_clock_speed" (0x3BFEA1C6) through the cache +0x5B7B90. What
    // they do is in the sound banks (most likely the slow motion's pitch and filter).
    {kAudio, SiteKind::Scale, 0x5BA8E5,
     {0xF3, 0x0F, 0x59, 0xC7, 0xBA, 0x7F, 0x78, 0xA9, 0xB8, 0x48, 0x8B, 0xCB, 0x0F, 0x28, 0xD0,
      0xE8},
     0x5BA8E5, 0, "the sound's global_clock_speed"},
    {kAudio, SiteKind::Scale, 0x5BA925,
     {0xF3, 0x0F, 0x59, 0xC7, 0xBA, 0xC6, 0xA1, 0xFE, 0x3B, 0x48, 0x8B, 0xCB, 0x0F, 0x28, 0xD0,
      0xE8},
     0x5BA925, 0, "the sound's cutscene_clock_speed"},
};
inline constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));

// How each layer is given real time in this build, or why it cannot be yet (docs/MUSHIN.md).
inline LayerInfo Info(int layer) {
    switch (layer) {
        case kJin:
            return {Support::Separated,
                    "the game's own time dilation on Jin (+0x9A9080), 1/scale, renewed each "
                    "second; his cloth's step (+0x57E100) too"};
        case kWind:
            return {Support::Separated,
                    "the wind state's time step (+0x65C2E2, +0x65C3BE) x1/scale: the trees' and "
                    "grass's sway, the gusts and the gust maps' travel"};
        case kWeather:
            return {Support::Partly,
                    "the time of day's step (+0x65A762) x1/scale; not the clouds (+0x775470 steps "
                    "on the game's ticks against stamps: it needs a tick offset of its own) or "
                    "the scripted weather blends (their CLOCK_KIND +0x2D5C)"};
        case kAudio:
            return {Support::Separated,
                    "the sound's clock-speed RTPCs (+0x5BA8E5, +0x5BA925) x1/scale: 100, the "
                    "normal speed"};
        case kLeaves:
            return {Support::NotYet,
                    "leaves are particles, and an effect's clock is a byte of its definition "
                    "(+0xC1, channel E by default) read inline by every particle; leaves alone "
                    "need their effects' IDs"};
        case kParticles:
            return {Support::NotYet,
                    "the particles' clock (channel E, ticks read inline at 13 places, +0x7437FC "
                    "... +0x75271C) needs a clock of the mod's own kept ahead of E for good; a "
                    "plain switch to real time would age every live particle at once"};
        case kCloth:
            return {Support::Separated,
                    "the cloth's time step (+0x57E100) x1/scale: every character's cloth and "
                    "hair, and the world's if banners are cloth (not known); Jin's own cloth "
                    "follows the jin layer"};
        case kEnemies:
            return {Support::NotYet,
                    "the game's dilation on each enemy would speed their bodies, but their minds' "
                    "timers read the game's clock at about 2,000 places"};
        case kProjectiles:
            return {Support::NotYet,
                    "an arrow's own flight takes real dt with its byte +0x148 = 1, but a guided "
                    "arrow's path is timed in the game's ticks (+0xBAC9B0): not built"};
    }
    return {Support::NotYet, "?"};
}

inline const char* StateName(State s) {
    switch (s) {
        case State::Slow: return "slowed with the world";
        case State::Real: return "REAL time";
        case State::NotSeparable: return "real wanted, NOT SEPARABLE YET: slowed with the world";
        case State::NoHook: return "real wanted, its hook NOT in (other bytes): slowed";
    }
    return "?";
}

}  // namespace tsv::mushinlayers
