#pragma once

#include <cstdint>
#include <string>

#include "game/MainMenu.h"  // NameHash, kTitleWorldHash

// The title menu's background in the Legends red (title_background.txt, docs/MAIN-MENU.md
// "The Legends background"). The owner: "Even just red, to the Legends background, is good for
// now."
//
// What the game has [static, build v1053.9.1110.1020]:
// - The Ghost title's background is the world ghost_title (the katana in the pampas grass),
//   warped to by WarpForTitleWorld (+0x50FB20) from a global name (+0x1CF5280, made from the
//   literal "ghost_title" by a static constructor at +0x2DA50). The warp passes the package
//   (game.sprig), that world and flags only: the time of day, the weather and the camera
//   shot are the world's own data, not native code.
// - Legends' own menu (the red one) is not a title world. It is the main island ("tsu") with
//   two missions, m_lm_menu and t_menu, warped to by +0x864B30 (the hashes 0x1085E9F04A374F5D
//   and 0x11E30490D44); m_lm_menu's package holds "Camera Placer Editor: Multiplayer Menu" and
//   the classes' videos. It is reached through the Legends session (WARP_TO_LOBBY sets the
//   session's state 5) and runs Legends' own menu scripts. Loading it behind the Ghost title
//   would load the whole island and start Legends' menu, with no Ghost title script: not a
//   backdrop. movies/uifullscreen has five gadget tutorials and no Legends background.
//
// So the mod makes the look itself: while the title world is loaded and its image is on the
// floating screen in the headset, the game's image is drawn through a red-and-black grade in
// the Legends style (shaders/title_grade.hlsl, render/TitleGrade.cpp): dark parts to black,
// the middle to a deep red, the light parts to Legends red, white stays white (the menu's
// text). Nothing of the game's is read or changed but the world's hash; the window on the
// monitor keeps the game's own image.
//
// This header is the pure part, tested offline by title_background_selftest: the file's
// words, the grade (as the shader computes it) and when it is drawn.
namespace tsv::titlebg {

enum class Mode { Legends, Game };

inline const char* ModeName(Mode mode) { return mode == Mode::Legends ? "legends" : "game"; }

// title_background.txt. Off until finished (the owner, 2026-12-06: the real Legends scene, not
// a grade): no file, or an empty one, is the game's own katana in the grass; "legends" turns
// the red grade on.
struct Settings {
    Mode mode = Mode::Game;
};

namespace detail {

inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline bool SameWord(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != b[i]) return false;
    }
    return i == a.size() && b[i] == 0;
}

}  // namespace detail

// One line: "legends", "game", empty, or a "#" comment (also after the word). False if it is
// not understood: it then changes nothing.
inline bool ParseLine(std::string line, Settings* settings) {
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    size_t at = 0;
    while (at < line.size() && detail::Space(line[at])) ++at;
    size_t end = at;
    while (end < line.size() && !detail::Space(line[end])) ++end;
    const std::string word = line.substr(at, end - at);
    size_t rest = end;
    while (rest < line.size() && detail::Space(line[rest])) ++rest;
    if (word.empty()) return true;
    if (rest != line.size()) return false;  // one word a line
    if (detail::SameWord(word, "legends")) {
        settings->mode = Mode::Legends;
        return true;
    }
    if (detail::SameWord(word, "game")) {
        settings->mode = Mode::Game;
        return true;
    }
    return false;
}

// The whole file; `bad` counts the lines not understood. The last word wins.
inline Settings Parse(const std::string& text, int* bad) {
    Settings settings;
    int notUnderstood = 0;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        if (!ParseLine(text.substr(from, to - from), &settings)) ++notUnderstood;
        from = to + 1;
    }
    if (bad) *bad = notUnderstood;
    return settings;
}

// --- What the game has (the selftest checks the hashes against the names) -----------------

// Legends' menu: the island and its two missions (+0x864B30 pushes the missions' hashes).
inline constexpr const char* kLegendsMenuWorld = "tsu";
inline constexpr uint64_t kLegendsMenuMissionHash = 0x1085E9F04A374F5Dull;  // "m_lm_menu"
inline constexpr uint64_t kLegendsMenuTaskHash = 0x0000011E30490D44ull;     // "t_menu"

// --- The grade ------------------------------------------------------------------------------
//
// In the values the headset's blit reads (the game's image as it is presented, not linear):
// the luma (Rec. 709 weights) is stretched between kBlack and kWhite, then mapped along four
// colours evenly spaced: near black, deep red, Legends red, warm white. Straight lerps, as
// the shader has them (no branches): lerp(s0, s1, t3), then toward s2 by t3 - 1, then toward
// s3 by t3 - 2, each clamped to 0..1, with t3 = 3t.

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};

inline constexpr float kBlack = 0.04f;  // luma at or below this is the first colour
inline constexpr float kWhite = 0.85f;  // luma at or above this is the last (white text stays)
inline constexpr Rgb kStops[4] = {
    {0.030f, 0.004f, 0.008f},  // ink: near black, a little red
    {0.400f, 0.030f, 0.030f},  // deep red
    {0.820f, 0.090f, 0.060f},  // Legends red
    {1.000f, 0.930f, 0.880f},  // warm white
};

inline float Saturate(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Rgb Lerp(const Rgb& a, const Rgb& b, float t) {
    return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t)};
}

inline float Luma(const Rgb& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

// The colour the grade gives `c`, as shaders/title_grade.hlsl computes it.
inline Rgb Grade(const Rgb& c) {
    const float t = Saturate((Luma(c) - kBlack) / (kWhite - kBlack)) * 3.0f;
    Rgb out = Lerp(kStops[0], kStops[1], Saturate(t));
    out = Lerp(out, kStops[2], Saturate(t - 1.0f));
    out = Lerp(out, kStops[3], Saturate(t - 2.0f));
    return out;
}

// The shader's constants (b0): the four colours (w unused), then kBlack, kWhite and two
// unused. 20 floats.
struct GradeConstants {
    float stops[4][4];
    float params[4];
};
static_assert(sizeof(GradeConstants) == 20 * sizeof(float));

inline GradeConstants Constants() {
    GradeConstants k{};
    for (int i = 0; i < 4; ++i) {
        k.stops[i][0] = kStops[i].r;
        k.stops[i][1] = kStops[i].g;
        k.stops[i][2] = kStops[i].b;
        k.stops[i][3] = 1.0f;
    }
    k.params[0] = kBlack;
    k.params[1] = kWhite;
    return k;
}

// --- When it is drawn -------------------------------------------------------------------------

// The grade is drawn over the game's image in the headset when legends is asked for, the
// byte checks matched (the title world can be read), the world loaded is the title's, and the
// image is not shown from the head (it is on the floating screen, as the title always is).
inline bool GradeOn(Mode mode, bool checked, bool known, uint64_t worldHash, bool playView) {
    return mode == Mode::Legends && checked && known &&
           worldHash == mainmenu::kTitleWorldHash && !playView;
}

}  // namespace tsv::titlebg
