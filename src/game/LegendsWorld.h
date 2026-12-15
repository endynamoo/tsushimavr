#pragma once

// Legends' world look in the story's overworld (legends_world.txt; docs/LEGENDS-WORLD.md). The
// owner, 2026-12-08: "can we make places red, with the same tone Legends has?"
//
// `red` (the prototype, docs/LEGENDS-WORLD.md section 4): a Legends-like red tone written into
// the game's blended environment, eased in where the Oni are. 2026-12-09, the owner: "I like the
// red effect. Instead of everywhere, place it when we run into Oni enemies, and at Mongol camps
// that have Oni." So its weight comes from the nearest live Oni (the spawn system's Oni members
// and any person of an Oni archetype near Jin) or the nearest occupied camp with an Oni in it
// (RedFor below); `everywhere` and `camps` (any occupied camp, the first prototype's) stay as
// test words. And (the owner, the same day): "When Oni are defeated, the red should shoot down to
// 0, and when you face Oni it goes back up to 0.7": the red follows the LIVE Oni only; full when
// one is within `near` or ahead of Jin's head (in its cone, up to `far`); the moment none is left
// it falls in `fall` seconds (0.5), and comes back up over `ease` (2); its strength is 0.7 (the
// owner: "lighten the red by 30%"). `probe` (read only):
// with `probe` in legends_world.txt, the game's blended
// environment parameters that make the look (exposure, the volumetric fog, bloom, desaturation,
// the vignette, contrast, the colour overlay, white balance, the sun's colours, the
// hallucination and Kurosawa overlays) are logged with their types and values every few
// seconds, so the prototype (docs/LEGENDS-WORLD.md "The first prototype") can be written against
// the values the game really has, and the types it really stores (Float, Vector, Rgb...).
//
// [static, build v1053.9.1110.1020] The set is the one steady render, the foliage layers and
// Mushin's storm already read and write (SteadyRender.h): +0x61B5A0 blends 353 parameters of
// the environment volumes round the camera and copies them to owner+0x110, 0x20 bytes each
// (the value at +0, the parameter's number at +0x10, its type at +0x14); the mod's hook is right
// after that copy. The names are the exe's table at +0x181E2D0; the notes the exe keeps beside
// them are at +0x181EE00 (one const char* per parameter, same order), e.g. WHITE_BALANCE
// "Applies a white balance chromatic adaptation transform that turns white into this color."
//
// No game or Windows code here (legends_world_selftest).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace tsv::legendsworld {

// --- What the game has ------------------------------------------------------------------------

inline constexpr uintptr_t kNotesTable = 0x181EE00;  // const char* note for each parameter

// The look's parameters: their number in the set and the exe's own name (the game side checks
// each name against the exe's table before it reads anything).
struct Param {
    int id;
    const char* name;
};

inline constexpr Param kLook[] = {
    {0, "EXPOSURE"},
    {1, "MID_GREY"},
    {6, "SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS"},
    {7, "AMBIENT_LIGHT_BRIGHTNESS"},
    {8, "SKY_BRIGHTNESS"},
    {9, "VOLFOG_SCATTERING"},
    {13, "VOLFOG_AMBIENT"},
    {14, "VOLFOG_ALBEDO"},
    {15, "VOLFOG_HEIGHT_Z"},
    {16, "VOLFOG_HEIGHT_FADE"},
    {17, "VOLFOG_HEIGHT_ABOVE"},
    {19, "VOLFOG_EXP_HEIGHT_STRENGTH"},
    {21, "VOLFOG_RAYLEIGH_COLOR"},
    {22, "VOLFOG_RAYLEIGH_STRENGTH"},
    {24, "VOLFOG_MIE_STRENGTH"},
    {31, "BLOOM_SCALE"},
    {33, "BLOOM_THRESHOLD"},
    {37, "DESATURATION"},
    {38, "VIGNETTE_SCALE_X"},
    {39, "VIGNETTE_SCALE_Y"},
    {40, "VIGNETTE_WIDTH"},
    {41, "CONTRAST_LOW"},
    {42, "CONTRAST_HIGH"},
    {43, "CONTRAST_GREY_POINT"},
    {44, "OVERLAY_COLOR"},
    {45, "OVERLAY_OPACITY"},
    {57, "FILM_GRAIN"},
    {58, "HALLUCINATION_STRENGTH"},
    {60, "HALLUCINATION_DESATURATION"},
    {83, "SUN_BRIGHTNESS"},
    {123, "SUN_LIGHT_COLOR"},
    {154, "SUN_FLARE_TINT"},
    {157, "CLOUD_BRIGHTNESS"},
    {158, "VOLFOG_BRIGHTNESS"},
    {200, "SUN_COLOR"},
    {208, "SKY_EXPOSURE_BIAS"},
    {244, "CLOUD_DENSITY"},
    {262, "CLOUD_SHADOW_COLOR"},
    {283, "WHITE_BALANCE"},
    {293, "PARTICLE_WEATHER_COLOR"},
    {294, "OVERLAY_COLOR_KUROSAWA"},
    {295, "OVERLAY_OPACITY_KUROSAWA"},
    {296, "DESATURATION_UI"},
};
inline constexpr int kLookCount = static_cast<int>(sizeof(kLook) / sizeof(kLook[0]));

// The set's layout (SteadyRender.h has the same; repeated so this header stands alone).
inline constexpr int kSetCount = 0x161;  // 353
inline constexpr size_t kEntry = 0x20;
inline constexpr size_t kIdAt = 0x10;
inline constexpr size_t kTypeAt = 0x14;

// The entry's type (SteadyRender.h Type).
inline const char* TypeName(int32_t type) {
    switch (type) {
        case 0: return "float";
        case 1: return "vector";
        case 2: return "oid";
        case 3: return "bool";
        case 4: return "rgb";
        case 5: return "int";
    }
    return "?";
}

// One entry's value as text: "0.250 float", "(1.000 0.200 0.100 0.000) rgb", "1 bool".
inline std::string FormatEntry(const uint8_t* entry) {
    int32_t type = -1;
    std::memcpy(&type, entry + kTypeAt, 4);
    char out[96];
    float f[4] = {};
    std::memcpy(f, entry, sizeof(f));
    int32_t i = 0;
    std::memcpy(&i, entry, 4);
    uint64_t q = 0;
    std::memcpy(&q, entry, 8);
    switch (type) {
        case 0:
            std::snprintf(out, sizeof(out), "%.3f float", f[0]);
            break;
        case 1:
        case 4:
            std::snprintf(out, sizeof(out), "(%.3f %.3f %.3f %.3f) %s", f[0], f[1], f[2], f[3],
                          TypeName(type));
            break;
        case 3:
            std::snprintf(out, sizeof(out), "%d bool", entry[0] ? 1 : 0);
            break;
        case 5:
            std::snprintf(out, sizeof(out), "%d int", i);
            break;
        case 2:
            std::snprintf(out, sizeof(out), "0x%llX oid", static_cast<unsigned long long>(q));
            break;
        default:
            std::snprintf(out, sizeof(out), "? type %d", type);
            break;
    }
    return out;
}

// The entry `id` of `set` is that parameter (its number where it should be).
inline bool EntryAt(const uint8_t* set, int id) {
    if (id < 0 || id >= kSetCount) return false;
    int32_t got = -1;
    std::memcpy(&got, set + static_cast<size_t>(id) * kEntry + kIdAt, 4);
    return got == id;
}

// --- The red: Legends' tone near Oni-held camps -----------------------------------------------
//
// The look is a list of {parameter, op, value} written into the blended set at a weight w (0..1),
// as Mushin's storm writes its sky (MushinStorm.h Look): out = game + (target - game) * w, where
// the target is the op applied to the game's own value. w = 0 writes nothing, so the game's look
// is its own bit for bit.
//
// The preset, calibrated against the game's own values that the probe logged (legends_world.txt
// `probe`, the owner's session 2026-12-08 19:34, daytime): in the open world WHITE_BALANCE
// (0.787 0.903 1.0) (the game itself grades cool; (1 1 1) on the title), OVERLAY_COLOR (0 0 0)
// at OVERLAY_OPACITY 0, DESATURATION 0, CONTRAST_LOW 1.12, CONTRAST_HIGH 1, VOLFOG_SCATTERING 6,
// VOLFOG_ALBEDO (0.954 0.954 0.954), VOLFOG_RAYLEIGH_COLOR (0.403 0.633 1.0), SUN_COLOR
// (1.0 0.949 0.934), CLOUD_DENSITY 0, EXPOSURE -8, SUN_BRIGHTNESS 100000. Colours are stored rgb
// with a 4th float equal to the blue (kept so). Hence: white balance is set (To), not scaled, as
// the game's own is cool and a scale would leave it grey-violet; the sun's colour and the fog's
// albedo, which follow the time of day, are scaled (Times) and land on the research's start
// values at noon: SUN_COLOR (1, 0.949, 0.934) x (1, 0.47, 0.32) = (1, 0.45, 0.30); the haze gets
// +2 (6 -> 8 of the exe's "10 relatively heavy"), not +3, as the game's own is already 6.

enum class Op : uint8_t {
    To,       // the value itself
    AtLeast,  // the game's, or the value if the game's is lower
    Add,      // the game's plus the value
    Times,    // the game's times the value (each channel for a colour)
};

inline constexpr int32_t kFloat = 0;
inline constexpr int32_t kRgb = 4;

struct Red {
    int id;
    Op op;
    int32_t type;  // kFloat or kRgb: what the entry must be, else it is left alone (-1: either)
    float v[3];    // a float uses v[0]
};

// 2026-12-15, the owner, after seeing it in the headset ("Awesome"): "We need to make the red
// slightly less saturated and vibrant so it mixes with the environment more instead of looking
// like an overlay. It's the sun turning red and shining red." So the flat parts of the first look
// are gone: no OVERLAY_COLOR wash (the red laid over the image), no contrast change, a much milder
// white balance (a warm sunset grade, not "white turns red"), little desaturation. The red now
// comes from the LIGHT: SUN_COLOR (the exe: "Color of solar radiation (in space). Affects sky,
// volfog, clouds, and directional light.") turns a blood-orange sunset red and its luminance stays
// near the game's (its red channel raised as green and blue fall), the air's Rayleigh colour and the
// haze's albedo follow it, and the clouds open a little so the sun shines through. Every colour is
// then pulled toward its own grey by `saturation` (SaturatedColour), 0.75 shipped.
inline constexpr Red kRedPreset[] = {
    {283, Op::To, kRgb, {1.0f, 0.80f, 0.66f}},        // WHITE_BALANCE: a warm sunset grade
    {37, Op::AtLeast, kFloat, {0.15f}},               // DESATURATION: the greens a little drained
    {9, Op::Add, kFloat, {1.5f}},                     // VOLFOG_SCATTERING: haze to carry the light
    {14, Op::Times, kRgb, {1.0f, 0.70f, 0.55f}},      // VOLFOG_ALBEDO: the haze lit red
    {21, Op::To, kRgb, {1.0f, 0.50f, 0.32f}},         // VOLFOG_RAYLEIGH_COLOR: blood-orange air
    {200, Op::Times, kRgb, {1.10f, 0.62f, 0.42f}},    // SUN_COLOR: the sun itself turns red
    {244, Op::AtLeast, kFloat, {0.20f}},              // CLOUD_DENSITY: some sky, the sun through
};
inline constexpr int kRedPresetCount = static_cast<int>(sizeof(kRedPreset) / sizeof(kRedPreset[0]));

// The parameter's name (kLook), "" if it is not one of the look's.
inline const char* NameOf(int id) {
    for (int i = 0; i < kLookCount; ++i)
        if (kLook[i].id == id) return kLook[i].name;
    return "";
}

// A value the game could have: finite and not huge (a stale or wrong entry is left alone).
inline bool Sane(float v) { return v == v && v < 1.0e7f && v > -1.0e7f; }

inline float Target(Op op, float game, float value) {
    switch (op) {
        case Op::To: return value;
        case Op::AtLeast: return game > value ? game : value;
        case Op::Add: return game + value;
        case Op::Times: return game * value;
    }
    return game;
}

// A colour pulled toward its own grey (Rec. 709 luma) by `saturation` (1: as given, 0: grey of
// the same luminance), so a softer red keeps the scene's brightness.
inline void SaturatedColour(float v[3], float saturation) {
    if (!(saturation >= 0.0f)) saturation = 0.0f;
    if (saturation > 1.0f) saturation = 1.0f;
    const float luma = 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
    for (int c = 0; c < 3; ++c) v[c] = luma + (v[c] - luma) * saturation;
}

// One entry of the look written into `set` at weight w. False (and nothing written) when the
// entry is not that parameter, not of the type expected, or not a sane value.
inline bool ApplyOne(uint8_t* set, const Red& r, float w) {
    if (!(w > 0.0f)) return false;
    if (w > 1.0f) w = 1.0f;
    if (!EntryAt(set, r.id)) return false;
    uint8_t* e = set + static_cast<size_t>(r.id) * kEntry;
    int32_t type = -1;
    std::memcpy(&type, e + kTypeAt, 4);
    if (r.type < 0 ? (type != kFloat && type != kRgb) : type != r.type) return false;
    float f[4] = {};
    std::memcpy(f, e, sizeof(f));
    const int n = type == kRgb ? 3 : 1;
    for (int c = 0; c < n; ++c)
        if (!Sane(f[c])) return false;
    const bool fourthIsBlue = type == kRgb && f[3] == f[2];
    for (int c = 0; c < n; ++c) f[c] = f[c] + (Target(r.op, f[c], r.v[c]) - f[c]) * w;
    if (fourthIsBlue) f[3] = f[2];
    std::memcpy(e, f, type == kRgb ? 16 : 4);
    return true;
}

// --- The weight -------------------------------------------------------------------------------

// Full within `nearM` of the nearest Oni or Oni-held camp (or occupied camp, with `camps`), none
// beyond `farM`, smooth between. distM < 0: none known.
inline float CampWeight(float distM, float nearM, float farM) {
    if (!(distM >= 0.0f)) return 0.0f;
    if (distM <= nearM) return 1.0f;
    if (farM <= nearM || distM >= farM) return 0.0f;
    const float t = (farM - distM) / (farM - nearM);  // 1 at near, 0 at far
    return t * t * (3.0f - 2.0f * t);
}

// Why the red is on (or not), for the log.
enum class RedWhy : uint8_t { None, Everywhere, Oni, OniCamp, Camp };

inline const char* RedWhyName(RedWhy w) {
    switch (w) {
        case RedWhy::None: return "no Oni near";
        case RedWhy::Everywhere: return "everywhere";
        case RedWhy::Oni: return "a live Oni";
        case RedWhy::OniCamp: return "an Oni-held camp";
        case RedWhy::Camp: return "an occupied camp";
    }
    return "?";
}

// The nearest of `n` flat places (metres) to `at`, -1 if none; its index in `which`.
inline float NearestM(const float (*places)[2], int n, const float at[2], int* which = nullptr) {
    float best = -1.0f;
    for (int i = 0; i < n; ++i) {
        const float dx = places[i][0] - at[0], dy = places[i][1] - at[1];
        const float m = std::sqrt(dx * dx + dy * dy);
        if (best < 0.0f || m < best) {
            best = m;
            if (which) *which = i;
        }
    }
    return best;
}

// The nearest camp (flat metres) that has a live Oni within `radiusM` of it, its distance from
// `jin`, -1 if none; its index in `which`, how many Oni are in it in `oniIn`.
inline float NearestOniCampM(const float (*camps)[2], int campCount, const float (*oni)[2],
                             int oniCount, const float jin[2], float radiusM, int* which = nullptr,
                             int* oniIn = nullptr) {
    float best = -1.0f;
    for (int c = 0; c < campCount; ++c) {
        int in = 0;
        for (int o = 0; o < oniCount; ++o) {
            const float dx = oni[o][0] - camps[c][0], dy = oni[o][1] - camps[c][1];
            in += std::sqrt(dx * dx + dy * dy) <= radiusM ? 1 : 0;
        }
        if (!in) continue;
        const float dx = camps[c][0] - jin[0], dy = camps[c][1] - jin[1];
        const float m = std::sqrt(dx * dx + dy * dy);
        if (best < 0.0f || m < best) {
            best = m;
            if (which) *which = c;
            if (oniIn) *oniIn = in;
        }
    }
    return best;
}

struct RedPick {
    float target = 0.0f;  // 0..1, before the strength
    RedWhy why = RedWhy::None;
    float distM = -1.0f;  // to what made it
};

// The half-angle of the head's cone in which an Oni counts as faced (45 degrees each side).
inline constexpr float kAheadHalfCone = 0.7853982f;

// Whether `at` is ahead of the head at `from` looking along `yaw` (radians, 0 is +X), within the
// cone and `farM` (flat metres).
inline bool Ahead(const float from[2], float yaw, const float at[2], float farM,
                  float halfCone = kAheadHalfCone) {
    const float dx = at[0] - from[0], dy = at[1] - from[1];
    const float m = std::sqrt(dx * dx + dy * dy);
    if (!(m <= farM) || !std::isfinite(yaw)) return false;
    if (m < 1e-3f) return true;
    const float c = (dx * std::cos(yaw) + dy * std::sin(yaw)) / m;
    return c >= std::cos(halfCone);
}

// The red's target: everywhere (the test word); else the strongest of the nearest live Oni
// (`oniM`; full when one is ahead, `oniAhead`), the nearest Oni-held camp (`oniCampM`, a camp
// with a live Oni in it), and with `camps` the nearest occupied camp (`campM`), each by
// CampWeight (-1: none). A tie goes to the Oni.
inline RedPick RedFor(bool everywhere, bool camps, float oniM, float oniCampM, float campM,
                      float nearM, float farM, bool oniAhead = false) {
    RedPick p;
    if (everywhere) {
        p.target = 1.0f;
        p.why = RedWhy::Everywhere;
        return p;
    }
    const float o = oniAhead && oniM >= 0.0f && oniM <= farM ? 1.0f : CampWeight(oniM, nearM, farM);
    const float oc = CampWeight(oniCampM, nearM, farM);
    const float c = camps ? CampWeight(campM, nearM, farM) : 0.0f;
    if (o > 0.0f && o >= oc && o >= c) {
        p = RedPick{o, RedWhy::Oni, oniM};
    } else if (oc > 0.0f && oc >= c) {
        p = RedPick{oc, RedWhy::OniCamp, oniCampM};
    } else if (c > 0.0f) {
        p = RedPick{c, RedWhy::Camp, campM};
    }
    return p;
}

// How fast the weight moves now: `fallMs` when it falls because no live Oni is near (the
// owner: "shoot down to 0"), else `easeMs`.
inline uint32_t EaseMsFor(float target, float w, RedWhy why, uint32_t easeMs, uint32_t fallMs) {
    return why == RedWhy::None && target < w ? fallMs : easeMs;
}

// The weight eased toward its target at 1 per `easeMs` (both ways); `cut` drops it to 0 at once
// (a cutscene). The first step after a long gap (a load, a pause of the blend) is one frame's.
struct Ease {
    float w = 0.0f;
    uint64_t at = 0;
    float Step(float target, uint64_t now, uint32_t easeMs, bool cut) {
        uint64_t dt = at && now > at ? now - at : 0;
        if (dt > 250) dt = 16;
        at = now;
        if (target < 0.0f) target = 0.0f;
        if (target > 1.0f) target = 1.0f;
        if (cut) {
            w = 0.0f;
            return w;
        }
        const float stepBy = easeMs ? static_cast<float>(dt) / static_cast<float>(easeMs) : 1.0f;
        if (w < target) {
            w += stepBy;
            if (w > target) w = target;
        } else if (w > target) {
            w -= stepBy;
            if (w < target) w = target;
        }
        return w;
    }
};

// --- legends_world.txt ------------------------------------------------------------------------
//
// Words in any order, one or more a line, # starts a comment, case-blind:
//   off             as if there were no file
//   probe [s]       log the look's parameters every s seconds (3; 1..60). Read only.
//   red [on|off|x]  the Legends red near the Oni (on when the word is there; x 0..1 is also its
//                   strength)
//   near <m>        full red within this of a live Oni or an Oni-held camp (80; 5..2000)
//   far <m>         none beyond this (250; near+1..5000)
//   camp <m>        an occupied camp with a live Oni within this of it is Oni-held (120; 10..1000)
//   camps           any occupied camp, Oni in it or not (the first prototype's; a test word)
//   strength <x>    the whole look's weight at most (0.7 since 2026-12-09, was 1; 0..1)
//   saturation <x>  the preset's colours toward their grey: 1 as written, 0 grey (0.75 since
//                   2026-12-15, the owner: "slightly less saturated and vibrant"; 0..1)
//   ease <s>        seconds to fade in or out (2; 0..30)
//   fall <s>        seconds to fade out when the last live Oni near is down (0.5; 0..30)
//   everywhere      ignore the camps: the red is everywhere (for a first look)
//   set <PARAM> <v> [g b]   the look's PARAM (one of the probe's names) set to v (a colour: three
//                   values, or one for all three); replaces the preset's entry for it
//   set <PARAM> off the preset leaves PARAM alone

inline constexpr uint32_t kProbeDefaultMs = 3000;
inline constexpr uint32_t kProbeLeastMs = 1000;
inline constexpr uint32_t kProbeMostMs = 60000;

struct Override {
    int id = -1;
    bool off = false;
    int n = 0;  // values given (1 or 3)
    float v[3] = {};
};

struct Settings {
    bool on = false;  // the file is there and has no "off"
    bool probe = false;
    uint32_t probeMs = kProbeDefaultMs;
    bool red = false;
    float nearM = 80.0f;
    float farM = 250.0f;
    float strength = 0.7f;   // the owner, 2026-12-09: "lighten the red by 30%"
    float saturation = 0.75f;  // the owner, 2026-12-15: "slightly less saturated and vibrant"
    uint32_t easeMs = 2000;
    uint32_t fallMs = 500;
    bool everywhere = false;
    bool camps = false;          // any occupied camp (a test word)
    float campRadiusM = 120.0f;  // Oni within this of a camp make it Oni-held
    std::vector<Override> overrides;
};

inline bool Same(const Settings& a, const Settings& b) {
    if (!(a.on == b.on && a.probe == b.probe && a.probeMs == b.probeMs && a.red == b.red &&
          a.nearM == b.nearM && a.farM == b.farM && a.strength == b.strength &&
          a.saturation == b.saturation &&
          a.easeMs == b.easeMs && a.fallMs == b.fallMs && a.everywhere == b.everywhere && a.camps == b.camps &&
          a.campRadiusM == b.campRadiusM &&
          a.overrides.size() == b.overrides.size()))
        return false;
    for (size_t i = 0; i < a.overrides.size(); ++i) {
        const Override& x = a.overrides[i];
        const Override& y = b.overrides[i];
        if (x.id != y.id || x.off != y.off || x.n != y.n || x.v[0] != y.v[0] ||
            x.v[1] != y.v[1] || x.v[2] != y.v[2])
            return false;
    }
    return true;
}

namespace detail {

inline std::string Lower(std::string w) {
    for (char& c : w) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return w;
}

inline bool Seconds(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !(v == v)) return false;
    *out = v;
    return true;
}

// A number that may be negative.
inline bool Number(const std::string& w, double* out) {
    if (w.empty()) return false;
    const char c = w[0];
    if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !(v == v) || v > 1.0e6 || v < -1.0e6) return false;
    *out = v;
    return true;
}

inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The look's parameter by its name, case-blind; -1 if not one of kLook.
inline int ParamId(const std::string& lower) {
    for (int i = 0; i < kLookCount; ++i)
        if (Lower(kLook[i].name) == lower) return kLook[i].id;
    return -1;
}

}  // namespace detail

// The file's text; `bad` counts the words not understood (they change nothing).
inline Settings Parse(bool exists, const std::string& text, int* bad = nullptr) {
    Settings s;
    int unknown = 0;
    if (!exists) {
        if (bad) *bad = 0;
        return s;
    }
    s.on = true;
    // Words, comments cut at '#' on each line.
    std::string words;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        words += line;
        words += ' ';
        from = to + 1;
    }
    constexpr int kMostWords = 160;
    std::string list[kMostWords];
    int n = 0;
    size_t at = 0;
    while (at < words.size() && n < kMostWords) {
        while (at < words.size() && (words[at] == ' ' || words[at] == '\t' || words[at] == '\r'))
            ++at;
        size_t end = at;
        while (end < words.size() && words[end] != ' ' && words[end] != '\t' &&
               words[end] != '\r')
            ++end;
        if (end > at) list[n++] = detail::Lower(words.substr(at, end - at));
        at = end;
    }
    bool farGiven = false;
    for (int i = 0; i < n; ++i) {
        const std::string& w = list[i];
        double x = 0.0;
        if (w == "off") {
            s.on = false;
        } else if (w == "probe") {
            s.probe = true;
            if (i + 1 < n && detail::Seconds(list[i + 1], &x)) {
                ++i;
                s.probeMs = static_cast<uint32_t>(detail::Clamp(x * 1000.0, kProbeLeastMs, kProbeMostMs));
            }
        } else if (w == "red") {
            s.red = true;
            if (i + 1 < n && list[i + 1] == "on") {
                ++i;
            } else if (i + 1 < n && list[i + 1] == "off") {
                ++i;
                s.red = false;
            } else if (i + 1 < n && detail::Seconds(list[i + 1], &x)) {
                ++i;
                s.strength = static_cast<float>(detail::Clamp(x, 0.0, 1.0));
            }
        } else if ((w == "near" || w == "far" || w == "strength" || w == "ease" || w == "camp" ||
                    w == "fall" || w == "saturation") &&
                   i + 1 < n &&
                   detail::Seconds(list[i + 1], &x)) {
            ++i;
            if (w == "near") s.nearM = static_cast<float>(detail::Clamp(x, 5.0, 2000.0));
            if (w == "far") {
                s.farM = static_cast<float>(detail::Clamp(x, 6.0, 5000.0));
                farGiven = true;
            }
            if (w == "strength") s.strength = static_cast<float>(detail::Clamp(x, 0.0, 1.0));
            if (w == "saturation") s.saturation = static_cast<float>(detail::Clamp(x, 0.0, 1.0));
            if (w == "ease") s.easeMs = static_cast<uint32_t>(detail::Clamp(x * 1000.0, 0.0, 30000.0));
            if (w == "fall") s.fallMs = static_cast<uint32_t>(detail::Clamp(x * 1000.0, 0.0, 30000.0));
            if (w == "camp") s.campRadiusM = static_cast<float>(detail::Clamp(x, 10.0, 1000.0));
        } else if (w == "everywhere") {
            s.everywhere = true;
        } else if (w == "camps") {
            s.camps = true;
        } else if (w == "set" && i + 1 < n && detail::ParamId(list[i + 1]) >= 0) {
            Override o;
            o.id = detail::ParamId(list[i + 1]);
            ++i;
            if (i + 1 < n && list[i + 1] == "off") {
                ++i;
                o.off = true;
            } else {
                while (o.n < 3 && i + 1 < n && detail::Number(list[i + 1], &x)) {
                    ++i;
                    o.v[o.n++] = static_cast<float>(x);
                }
                if (o.n == 2) o.n = 1;  // two values: only the first is used
                if (o.n == 0) {
                    ++unknown;
                    continue;
                }
            }
            // A later set of the same parameter replaces an earlier one.
            bool replaced = false;
            for (Override& had : s.overrides) {
                if (had.id == o.id) {
                    had = o;
                    replaced = true;
                }
            }
            if (!replaced) s.overrides.push_back(o);
        } else {
            ++unknown;
        }
    }
    // far stays beyond near.
    if (s.farM <= s.nearM) s.farM = farGiven ? s.nearM + 1.0f : s.nearM + 170.0f;
    if (!s.on) {
        s.probe = false;
        s.red = false;
    }
    if (bad) *bad = unknown;
    return s;
}

// The look as written: the preset (its colours at the file's `saturation`) with the file's
// overrides, which are taken as given. An override is `To` its values (a
// colour given one value gets it in all three); its type is the preset's for that parameter, or
// else rgb for three values and whichever the entry is (float or rgb) for one.
inline std::vector<Red> Recipe(const Settings& s) {
    std::vector<Red> out;
    for (int i = 0; i < kRedPresetCount; ++i) {
        Red r = kRedPreset[i];
        if (r.type == kRgb) SaturatedColour(r.v, s.saturation);
        out.push_back(r);
    }
    for (const Override& o : s.overrides) {
        int32_t type = o.n == 3 ? kRgb : -1;
        size_t found = out.size();
        for (size_t k = 0; k < out.size(); ++k)
            if (out[k].id == o.id) found = k;
        if (found < out.size()) {
            type = out[found].type;
            out.erase(out.begin() + static_cast<std::ptrdiff_t>(found));
        }
        if (o.off) continue;
        Red r{o.id, Op::To, type, {o.v[0], o.v[0], o.v[0]}};
        if (o.n == 3) {
            r.v[1] = o.v[1];
            r.v[2] = o.v[2];
        }
        out.push_back(r);
    }
    return out;
}

// The whole look at weight w; how many entries were written.
inline int ApplyRed(uint8_t* set, const std::vector<Red>& recipe, float w) {
    int wrote = 0;
    for (const Red& r : recipe) wrote += ApplyOne(set, r, w) ? 1 : 0;
    return wrote;
}

}  // namespace tsv::legendsworld
