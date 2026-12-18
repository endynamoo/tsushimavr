#pragma once

// The game's own HUD in the headset: on, minimal or off (game_hud.txt; the owner, 2026-12-11:
// "disable the UI, and we'll just build our own new UI on top"; research and plan in
// build/housekeeping/captures/UI-DISABLE-RESEARCH.md, stage 1).
//
// A headset-side choice only: the game still draws its HUD (the flat window and recordings
// keep it), the mod just does not submit what it cut out of it. The game's HUD reaches the
// headset two ways, and this decides both:
//   - the quads (xr/HudLayer.cpp Layers, xr/HudLayout.h parts): the four corners, the
//     subtitles, the prompt line, the banner at the right, the pop-ups at the top, a card;
//   - out of a fight, the game's UI pixels in the eyes (xr/WorldUi.h, hudlayer::RecordEyes):
//     interact prompts, the objective marker, the wind's prompts where the game drew them.
// Menus, the map, loading, cutscenes and the death screen are on the floating screen
// (xr/FloatingUi.h) and are never touched. The mod's own surfaces (the item banner, Resolve
// pips, Ki, the ability banners, the debug panel) are layers of their own: never touched.
//
//   health   (no file, an empty file, or "health"; the owner, 2026-12-16: "just leave the health
//            and our banners and stuff"; docs/HUD-PERIPHERAL-CUES.md 4): the single quad keeps only
//            the health bar, the game's prompt lines (LOW HEALTH, STANDOFF) and the subtitles
//            (xr/HudHealth.h's rectangles); the Resolve pips and the stance and tools' corner are
//            dropped from the quad and the eyes; the rest of the game's UI (the meters over heads,
//            interact prompts, markers) goes to the eyes out of a fight, as before the single
//            quad. With the parts or the band (hud_layout parts, hud.txt layout band) every piece
//            stays, less the dropped corners.
//   on       everything, as before.
//   minimal  the subtitles, the prompt line and a card on quads; the game's UI in the eyes out
//            of a fight. The corners (health, tools, objective, pick-ups), the banner and the
//            pop-ups are dropped. With the band layout (hud.txt layout band, or the stall
//            guard's one quad) the band stays: it cannot be cut into parts.
//   off      no quad and nothing in the eyes: the world alone. Subtitles, tutorial text,
//            interact prompts and the objective marker go too.
// `#` starts a comment; an unknown word is logged and leaves the mode as it was read so far.
//
// Where the eyes show two of the game's elements (xr/HudMoves.h; the owner, 2026-12-16, in the
// headset: the area's name "too high and cut off", the pick-ups "too top-right"), with any mode:
//   top_band_down <share>   the area's name ("MONGOL TERRITORY") and the titles at the top in the
//                           middle that share of the view lower (0.22 with no word; 0: not moved)
//   top_right_in <factor>   the pick-ups at the right ("26x Supplies") that many times nearer the
//                           view's middle (3 with no word; 1: not moved)
//   top_band_rect u0 v0 u1 v1, top_right_rect u0 v0 u1 v1   the rectangles moved (shares of the
//                           image), for when a headset run shows an element outside its own.
//   region_to <u> <v>       a place's name ("KOMODA TOWN") drawn there while it is up (0.45 0.50; 0 0:
//                           where the game drew it)
//   title_scale <x>         0.4..1, the moved titles' size (0.75 with no word; 1: the game's size)
// The tight cutouts on the HUD's quad (xr/HudHealth.h, with `health`; the owner, 2026-12-18: "The
// elements on the UI need tight cutouts because there is artifacts bleeding through"):
//   cut_ink <0..1>          the text's rectangles (the prompt line, the subtitles and the bottom
//                           prompts) keep only light ink: a pixel whose UI colour is lighter than this
//                           in every channel (0.6 with no word; 0: everything the UI pass changed, as
//                           before)
//   cut_bar <0..1>          the health bar's rectangle keeps only pixels the UI covers at least this
//                           much (0.4 with no word; 0: as before)
// A word's number missing or not understood leaves its value as it was, and is logged.
//
// Pure (no Windows, no game), so game_hud_selftest can test it on its own.

#include <cstdlib>
#include <cstring>
#include <string>

#include "xr/HudHealth.h"
#include "xr/HudMoves.h"

namespace tsv::gamehud {

enum class Mode { On = 0, Minimal = 1, Off = 2, Health = 3 };

// The pieces of the game's HUD the headset can show (xr/HudLayout.h): the five parts in the
// order of hud::Parts(), then the quads that come and go, then the band.
enum class Piece {
    BottomLeft = 0,  // health, Resolve, the tools
    BottomRight,     // the prompts, the arrows, the selected tool's count
    TopLeft,         // the objective, the notices
    TopRight,        // the pick-ups, the wind's prompts
    Subtitles,
    PromptLine,  // "LOW HEALTH! PRESS (+) TO HEAL" in a fight
    Banner,      // the notices and the bow's names at the right
    Popups,      // the area's name at the top
    Card,        // a card (level-up, new item, tutorial) on its own quad
    Band,        // the whole image on one quad (layout band, the stall guard)
};

inline constexpr int kPieces = 10;

struct Config {
    Mode mode = Mode::Health;
    bool unknown = false;  // a word not understood (logged)
    hudmoves::Settings moves;  // top_band_down, top_right_in and their rectangles
    float cutInk = hudhealth::kCutInk;  // cut_ink (0: no ink gate)
    float cutBar = hudhealth::kCutBar;  // cut_bar (0: no cover gate)
};

// A number word: the whole word read as a float.
inline bool Number(const std::string& word, float* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (!end || *end != '\0' || !(v == v)) return false;
    *out = v;
    return true;
}

inline Config Parse(const std::string& text) {
    Config c;
    std::string word;
    bool comment = false;
    // A word that takes numbers: which (1 top_band_down, 2 top_right_in, 3 top_band_rect, 4
    // top_right_rect, 5 region_to, 6 title_scale, 7 cut_ink, 8 cut_bar), how many it still wants, and
    // those read so far.
    int key = 0, wanted = 0, got = 0;
    float numbers[4] = {};
    const auto finish = [&]() {
        if (!key) return;
        if (got < wanted) {
            c.unknown = true;  // a word's numbers missing: its value stays
        } else if (key == 1) {
            c.moves.topBandDown = hudmoves::BandDown(numbers[0]);
        } else if (key == 2) {
            c.moves.topRightIn = hudmoves::RightIn(numbers[0]);
        } else if (key == 5) {
            c.moves.regionU = numbers[0];
            c.moves.regionV = numbers[1];
        } else if (key == 6) {
            c.moves.titleScale = hudmoves::TitleScale(numbers[0]);
        } else if (key == 7) {
            c.cutInk = hudhealth::CutLevel(numbers[0], hudhealth::kCutInk);
        } else if (key == 8) {
            c.cutBar = hudhealth::CutLevel(numbers[0], hudhealth::kCutBar);
        } else {
            const hudmoves::Rect r = {numbers[0], numbers[1], numbers[2], numbers[3]};
            if (!hudmoves::Valid(r)) {
                c.unknown = true;
            } else if (key == 3) {
                c.moves.topBand = r;
            } else {
                c.moves.topRight = r;
            }
        }
        key = wanted = got = 0;
    };
    const auto take = [&]() {
        if (word.empty()) return;
        for (char& ch : word) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (key) {
            float v = 0.0f;
            if (Number(word, &v)) {
                numbers[got++] = v;
                if (got == wanted) finish();
                word.clear();
                return;
            }
            finish();  // not a number: the word before it lacked its numbers
        }
        if (word == "top_band_down" || word == "top_right_in" || word == "top_band_rect" || word == "top_right_rect") {
            key = word == "top_band_down" ? 1 : word == "top_right_in" ? 2 : word == "top_band_rect" ? 3 : 4;
            wanted = key <= 2 ? 1 : 4;
            got = 0;
        } else if (word == "region_to") {
            key = 5;
            wanted = 2;
            got = 0;
        } else if (word == "title_scale" || word == "cut_ink" || word == "cut_bar") {
            key = word == "title_scale" ? 6 : word == "cut_ink" ? 7 : 8;
            wanted = 1;
            got = 0;
        } else if (word == "health" || word == "health_only") {
            c.mode = Mode::Health;
        } else if (word == "on" || word == "1" || word == "full") {
            c.mode = Mode::On;
        } else if (word == "minimal" || word == "min") {
            c.mode = Mode::Minimal;
        } else if (word == "off" || word == "0" || word == "none") {
            c.mode = Mode::Off;
        } else {
            c.unknown = true;
        }
        word.clear();
    };
    for (const char ch : text) {
        if (ch == '\n' || ch == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (ch == '#') {
            take();
            comment = true;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == ';') {
            take();
            continue;
        }
        word += ch;
    }
    take();
    finish();
    return c;
}

inline const char* Name(Mode m) {
    return m == Mode::Off ? "off" : m == Mode::Minimal ? "minimal" : m == Mode::Health ? "health" : "on";
}

// Whether a piece of the game's HUD is put on its quad in this mode.
inline bool PieceShown(Mode m, Piece p) {
    if (m == Mode::On || m == Mode::Health) return true;  // health: the shader keeps its rectangles
    if (m == Mode::Off) return false;
    return p == Piece::Subtitles || p == Piece::PromptLine || p == Piece::Card || p == Piece::Band;
}

// hud::Parts()'s index (0 to 4) as a piece.
inline Piece PartPiece(int index) {
    return index >= 0 && index <= 4 ? static_cast<Piece>(index) : Piece::Band;
}

// Whether the game's UI goes into the eyes out of a fight (xr/WorldUi.h).
inline bool EyesShown(Mode m) { return m != Mode::Off; }

// One line for the log: what the mode keeps and drops.
inline const char* Describe(Mode m) {
    if (m == Mode::Off) {
        return "no quads, nothing in the eyes: the world alone (subtitles, prompts and markers "
               "too); menus, map, cutscenes and the mod's own banners as before";
    }
    if (m == Mode::Minimal) {
        return "the subtitles, the prompt line and cards on quads, the prompts and markers in "
               "the eyes out of a fight; the corners, the banner and the pop-ups dropped";
    }
    if (m == Mode::Health) {
        return "the health bar, the game's prompt lines (LOW HEALTH, STANDOFF) and the subtitles on the "
               "HUD's quad; the Resolve pips and the stance and tools' corner dropped from the quad and the "
               "eyes; the rest of the game's UI (markers, interact prompts) in the eyes out of a fight";
    }
    return "the game's HUD as before (all its quads, its prompts in the eyes out of a fight)";
}

}  // namespace tsv::gamehud
