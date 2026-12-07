#pragma once

// Mushin's night (mushin.txt's "night" words, docs/MUSHIN.md "The night"). The owner,
// 2026-12-06, about the storm: "Can it be a darker storm? Or make it night time?"
//
// As the focus begins, the sun goes down over the storm's rise (the shorter way round the
// clock to `night hour`); as it ends, it comes back to where the game's clock has it over the
// storm's ease, and the game's sun is its own again. With the storm on too: a dark stormy
// night, its lightning flashes brighter against it. No game or Windows code here, so the
// ramp, the hour and the restore can be tested on their own (mushin_night_selftest).
//
// [static, build v1053.9.1110.1020; build/housekeeping/captures/MUSHIN-NIGHT-2026-12-06.md]
// The time of day is one static state at +0x14AD970: +0xE0 the time as a fraction of the day
// (0..1), stepped each tick (+0x65A5C0) and set by SetTime (+0x65A1B0, which posts the
// period-change events; the weather maker, the timed-event schedule, the save and the sound
// read the clock). The sun's direction is worked out each tick at +0x65B290 (from +0x65A800,
// +0x4C4E50), and at +0x65B3EE:
//     cmp byte [state], 0 ; movss xmm6, [state+0xE0] ; je ; movss xmm6, [state+4] ; x 1/24
// so the byte at state+0 makes the sun use the hour at state+4 instead of the clock. The game
// sets the two with its UI handlers SetOverrideSunPosition (+0xD0A890 -> +0x996690, `mov
// [state], dl`) and OverrideSunTime (+0xD0A980 -> +0x993820, `movss [state+4], xmm1`), most
// likely its photo mode's time of day. Nothing else reads them: the clock, its period, the
// events, the schedule, the save and the sound never see the override. The night is visual
// only. The moon is the game's own (its own date and time); the directional light follows the
// sun down to the moon (+0x65A830); the sky is physically based on the two (SUN_BRIGHTNESS and
// MOON_BRIGHTNESS are in lux), with the game's auto exposure.
//
// The restore is exact: the override is taken only when the game's byte is 0, its hour is
// kept, and both are put back as they were when the ease is over; at that moment the
// override's hour is the clock's own, so letting go does not move the sun.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::mushinnight {

// --- What the game has (checked at the start, before any use) --------------------------------

inline constexpr uintptr_t kState = 0x14AD970;  // the time-of-day state (static)
inline constexpr size_t kOverrideAt = 0x0;      // byte: the sun uses kHourAt
inline constexpr size_t kHourAt = 0x4;          // float: the override's hour, 0..24
inline constexpr size_t kClockAt = 0xE0;        // float: the clock, a fraction of the day

// The sun's read of the override (+0x65B3EE, above), 26 bytes.
inline constexpr uintptr_t kSunRead = 0x65B3EE;
inline constexpr uint8_t kSunReadBytes[26] = {
    0x80, 0x3E, 0x00, 0xF3, 0x0F, 0x10, 0xB6, 0xE0, 0x00, 0x00, 0x00, 0x74, 0x0D,
    0xF3, 0x0F, 0x10, 0x76, 0x04, 0xF3, 0x0F, 0x59, 0x35, 0x98, 0x2B, 0xAE, 0x00};
// The game's setters, whose rip-relative stores name the state's two fields.
inline constexpr uintptr_t kSetOverride = 0x996690;  // mov [rip+X], dl ; ret
inline constexpr uint8_t kSetOverrideBytes[2] = {0x88, 0x15};
inline constexpr uintptr_t kSetHour = 0x993820;  // movss [rip+X], xmm1 ; ret
inline constexpr uint8_t kSetHourBytes[4] = {0xF3, 0x0F, 0x11, 0x0D};
// The sun's update is given the state (+0x4C4E49: lea rcx, [rip+X] ; call +0x65A800).
inline constexpr uintptr_t kSunUpdateCall = 0x4C4E49;
inline constexpr uint8_t kSunUpdateCallBytes[3] = {0x48, 0x8D, 0x0D};
// GetHourOfDay (+0x98BBA0): movss xmm0, [rip+X] (the clock) ; mulss xmm0, [24] ; ret.
inline constexpr uintptr_t kGetHour = 0x98BBA0;
inline constexpr uint8_t kGetHourBytes[4] = {0xF3, 0x0F, 0x10, 0x05};

// Where a rip-relative instruction at `at`, `length` bytes long with the displacement `disp`,
// points (offsets from the exe's base).
inline uintptr_t RipTarget(uintptr_t at, size_t length, int32_t disp) {
    return static_cast<uintptr_t>(static_cast<intptr_t>(at + length) + disp);
}
// The instructions above: each one's length, and where its displacement starts.
inline constexpr size_t kSetOverrideLength = 6, kSetOverrideDispAt = 2;  // -> state+0
inline constexpr size_t kSetHourLength = 8, kSetHourDispAt = 4;          // -> state+4
inline constexpr size_t kSunUpdateCallLength = 7, kSunUpdateCallDispAt = 3;  // -> state
inline constexpr size_t kGetHourLength = 8, kGetHourDispAt = 4;          // -> state+0xE0

// --- Settings (mushin.txt) -------------------------------------------------------------------

inline constexpr float kHourDefault = 0.0f;  // midnight: the sun as far down as it goes
inline constexpr uint32_t kRiseDefaultMs = 1000;  // the storm's
inline constexpr uint32_t kEaseDefaultMs = 2500;
inline constexpr uint32_t kQuickEaseMs = 400;
inline constexpr uint32_t kTimeMostMs = 10000;

enum class Look : uint8_t { Moonlit, Dark };

struct Settings {
    bool on = true;              // "night off": the game's sun stays
    float hour = kHourDefault;   // "night hour <0..24>"
    Look look = Look::Moonlit;   // "night dark": a lower exposure ceiling, dimmer moonlight
    uint32_t riseMs = kRiseDefaultMs;  // "night rise <s>"
    uint32_t easeMs = kEaseDefaultMs;  // "night ease <s>"
};

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.hour == b.hour && a.look == b.look && a.riseMs == b.riseMs &&
           a.easeMs == b.easeMs;
}

inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

// mushin.txt's words for the night, read from the same text as Mushin.h's and MushinStorm.h's
// Parse (neither has a word "night"): "night off" / "night on", "night moonlit" / "night dark",
// "night hour 23.5" (0 to 24; 24 is 0), "night rise 1" and "night ease 2.5" (s). A number out
// of range leaves the default. No file: the defaults (Mushin itself is off without mushin.txt).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    constexpr int kMostWords = 64;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!(ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r')) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i + 1 < count; ++i) {
        if (words[i] != "night") continue;
        const std::string& a = words[i + 1];
        const bool more = i + 2 < count;
        double v = 0.0;
        if (a == "off" || a == "on") {
            s.on = a == "on";
            ++i;
        } else if (a == "moonlit" || a == "dark") {
            s.look = a == "dark" ? Look::Dark : Look::Moonlit;
            ++i;
        } else if (a == "hour" && more) {
            if (Number(words[i + 2], &v) && v <= 24.0) {
                s.hour = v >= 24.0 ? 0.0f : static_cast<float>(v);
            }
            i += 2;
        } else if ((a == "rise" || a == "ease") && more) {
            if (Number(words[i + 2], &v) && v * 1000.0 <= kTimeMostMs) {
                (a == "rise" ? s.riseMs : s.easeMs) = static_cast<uint32_t>(v * 1000.0 + 0.5);
            }
            i += 2;
        }
    }
    return s;
}

// --- The hour --------------------------------------------------------------------------------

// The hour `h` into 0..24.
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

// The way the sun goes, chosen once as the night begins: +1 forward (through the evening),
// -1 back (the day unwound), the shorter one (forward on a tie).
inline int Way(float clockHour, float target) {
    const float ahead = Wrap(target - clockHour);  // 0..24
    return ahead <= 12.0f ? 1 : -1;
}

// How far the night's hour is from the clock's, in hours, the chosen way (`way`), so the
// sun never turns round mid-ramp: forward 0..24, back -24..0. The clock moves on during the
// focus; once it has passed the target, the way left is short and the other way (a small
// step back rather than nearly a day round).
inline float Span(float clockHour, float target, int way) {
    const float ahead = Wrap(target - clockHour);  // 0..24, forward
    if (way >= 0) return ahead > 18.0f ? ahead - 24.0f : ahead;
    const float back = ahead - 24.0f;  // -24..0
    return back < -18.0f ? ahead : back;
}

// The override's hour at `weight` (0..1): the clock's own at 0, the target at 1, between them
// the chosen way round.
inline float NightHour(float clockHour, float target, float weight, int way) {
    if (!(weight > 0.0f)) return Wrap(clockHour);
    if (weight > 1.0f) weight = 1.0f;
    return Wrap(clockHour + Span(clockHour, target, way) * weight);
}

// --- The override: taken, held, given back ---------------------------------------------------

enum class Step : uint8_t {
    None,     // nothing to do
    Take,     // keep the game's hour, then write ours and set the byte
    Write,    // write ours (the byte stays set)
    Release,  // put the game's byte and hour back
    Refuse,   // the game's own override is on (photo mode?): the night is not brought
};

// One image: `weight` the night's (0 when over), `held` the override is ours now,
// `gameByte` the byte as read now (ours when held), `usable` the bytes were found at the start.
inline Step Next(float weight, bool held, uint8_t gameByte, bool usable) {
    if (held) return weight > 0.0f ? Step::Write : Step::Release;
    if (!(weight > 0.0f) || !usable) return Step::None;
    return gameByte != 0 ? Step::Refuse : Step::Take;
}

// What was there before the night: put back as it was.
struct Kept {
    uint8_t byte = 0;
    float hour = 0.0f;
};

// --- The look for "night dark" (the environment's values, as the storm's) -------------------

enum Id : int {
    kExposureMax = 67,     // EXPOSURE_MAX "relative to sky"
    kMoonBrightness = 85,  // MOON_BRIGHTNESS "in lux"
};

enum class Op : uint8_t { Times, Add };

struct Value {
    int id;
    const char* name;  // the exe's own name (its table at +0x181E2D0), checked at the start
    Op op;
    float value;
};

inline constexpr Value kDark[] = {
    {kExposureMax, "EXPOSURE_MAX", Op::Add, -2.0f},       // 2 stops less brightening
    {kMoonBrightness, "MOON_BRIGHTNESS", Op::Times, 0.35f},
};
inline constexpr int kDarkCount = static_cast<int>(sizeof(kDark) / sizeof(kDark[0]));

// The night's value for the game's `game` at `weight` (0..1): the game's own, bit for bit, at
// 0 (and for a value the game could not have).
inline float ApplyDark(const Value& v, float game, float weight) {
    if (!std::isfinite(game) || std::fabs(game) >= 1.0e7f) return game;
    if (!(weight > 0.0f)) return game;
    if (weight > 1.0f) weight = 1.0f;
    const float target = v.op == Op::Times ? game * v.value : game + v.value;
    return game + (target - game) * weight;
}

// The storm's flashes against the night: its flash gains times this (1 by day, 4 at full
// night), so a strike still lights a dark field.
inline constexpr float kNightFlashGain = 4.0f;
inline float FlashGain(float nightWeight) {
    if (!(nightWeight > 0.0f)) return 1.0f;
    if (nightWeight > 1.0f) nightWeight = 1.0f;
    return 1.0f + (kNightFlashGain - 1.0f) * nightWeight;
}

}  // namespace tsv::mushinnight
