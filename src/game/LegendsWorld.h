#pragma once

// Legends' world look in the story's overworld (legends_world.txt; docs/LEGENDS-WORLD.md). The
// owner, 2026-12-08: "can we make places red, with the same tone Legends has?"
//
// This first slice is a READ-ONLY probe: with `probe` in legends_world.txt, the game's blended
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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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

// --- legends_world.txt ------------------------------------------------------------------------
//
// Words in any order, one or more a line, # starts a comment, case-blind:
//   off          as if there were no file
//   probe [s]    log the look's parameters every s seconds (3; 1..60). Read only.
// With no word the file does nothing yet (the prototype's words come with the prototype).

inline constexpr uint32_t kProbeDefaultMs = 3000;
inline constexpr uint32_t kProbeLeastMs = 1000;
inline constexpr uint32_t kProbeMostMs = 60000;

struct Settings {
    bool on = false;  // the file is there and has no "off"
    bool probe = false;
    uint32_t probeMs = kProbeDefaultMs;
};

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.probe == b.probe && a.probeMs == b.probeMs;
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
    std::string list[64];
    int n = 0;
    size_t at = 0;
    while (at < words.size() && n < 64) {
        while (at < words.size() && (words[at] == ' ' || words[at] == '\t' || words[at] == '\r'))
            ++at;
        size_t end = at;
        while (end < words.size() && words[end] != ' ' && words[end] != '\t' &&
               words[end] != '\r')
            ++end;
        if (end > at) list[n++] = detail::Lower(words.substr(at, end - at));
        at = end;
    }
    for (int i = 0; i < n; ++i) {
        const std::string& w = list[i];
        if (w == "off") {
            s.on = false;
        } else if (w == "probe") {
            s.probe = true;
            double sec = 0.0;
            if (i + 1 < n && detail::Seconds(list[i + 1], &sec)) {
                ++i;
                double ms = sec * 1000.0;
                if (ms < kProbeLeastMs) ms = kProbeLeastMs;
                if (ms > kProbeMostMs) ms = kProbeMostMs;
                s.probeMs = static_cast<uint32_t>(ms);
            }
        } else {
            ++unknown;
        }
    }
    if (!s.on) s.probe = false;
    if (bad) *bad = unknown;
    return s;
}

}  // namespace tsv::legendsworld
