#pragma once

// Native stereo, shadow work the two renders share (docs/NATIVE-STEREO.md "B13-shared-shadows",
// branch feat/ns-shared-shadows). Pure helpers and the places, tested in
// tests/stereo_shared_shadows_selftest.cpp; the hooks are in StereoSharedShadowsGame.cpp. Nothing
// here runs without native_stereo.txt `on` (the AER path never reaches it).
//
// Words (native_stereo.txt, read twice a second, live):
//   tile_left=1   the second render picks no tile of the shadow tile cache (view kind 3): only
//                 the left render refreshes it, so both eyes of a pair see one cache
//   tile_left=0   each render picks its own tile (the game's way under native stereo)
//
// [static, build v1053.9.1110.1020; the places are checked by their bytes at start]

#include <cstdint>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::sharedshadows {

// --- The words -----------------------------------------------------------------------------------

struct Words {
    bool tileLeft = false;  // tile_left=1
};

inline bool SameWords(const Words& a, const Words& b) {
    return a.tileLeft == b.tileLeft;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key
// value`, any case); only these words are taken, the last one wins. "1", "on", "yes" set a word;
// "0", "off", "no" clear it; anything else leaves it as it was.
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                const std::string key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (key == "tile_left") {
                    if (value == "1" || value == "on" || value == "yes") w.tileLeft = true;
                    else if (value == "0" || value == "off" || value == "no") w.tileLeft = false;
                }
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- 1. The shadow tile cache (view kind 3, +0x33C8580) [static] -------------------------------
// The probe of fix/ns-right-radius (shadow_probe=1, the owner's run 2026-12-14 12:52): view 3's
// "cascades" are drawn in alternation, the left render the even ones (3.0, 3.2, ...), the right
// the odd ones. View 3 (+0x33C8580, made by +0x63EC60 with kind 3) is not a cascade set: frame
// view's fit +0x653E50 sends kind 3 to +0x6561C0 (+0x653EC4: cmp ecx, 3), which
//   - releases the view's 256 entries (+0x645BA0 on each of [view+0x18], 0x100 bytes apart),
//   - with the camera mode +0x658080 picks the dirty cells of a 8 x 32 grid around the camera,
//   - else (the usual case) takes the next dirty tile after a round-robin cursor +0x14AD920
//     ((cursor + 1) & 0xFF, the dirty bits at [view+0x1D0], the wrap +0x64D8E0), stores it back
//     into the cursor (+0x656543) and sets it up (+0x656600(view, camera, tile), which does
//     nothing when the tile is not dirty).
// A tile's bit is cleared once drawn (+0x6456A0, +0x6458B7 btr). The tiles live in one array
// texture (+0x64E690's kind-3 branch: one struct, the tile index as its slice), shared by both
// renders. So under native stereo each render takes ONE tile: the left eye's tick sees tile k
// freshly drawn, the right eye one more (k + 1), and the cursor runs twice as fast. The eyes
// then sample a cache that differs by one tile for the right eye's whole frame, and which render
// drew a tile (its proxy items and LOD are its own eye's) alternates tile by tile.
// tile_left=1: in the second render the hook at +0x6562AC (the camera-mode test, after the
// release and before any pick) goes straight to the function's end +0x6565A2, the path the game
// takes itself when there is no light (+0x656219) or nothing is dirty: no tile is set up, the
// view draws nothing new (its drawer +0x6456A0 finds no entry, as on a clean frame). The cursor
// does not move, so the next left render takes the next dirty tile. Both eyes of a pair see the
// same cache, and the right render no longer draws a tile (a little GPU saved).
inline constexpr uint32_t kTileView = 0x33C8580;
inline constexpr uint32_t kTileKindTest = 0x653EBE;  // mov ecx,[rcx+0x1C0]; cmp ecx,3; jne; call
inline constexpr uint32_t kTileFit = 0x6561C0;       // (view, camera)
inline constexpr uint32_t kTileChoose = 0x6562AC;    // call +0x658080 (hook: rip = kTileEnd)
inline constexpr uint32_t kTileCameraMode = 0x658080;
inline constexpr uint32_t kTileEnd = 0x6565A2;       // mov rcx,[rsp+0x40]; xor rcx,rsp; call
inline constexpr uint32_t kTileCursorRead = 0x6564AE;  // mov ebx,[cursor]; inc ebx; and ebx,0x800000FF
inline constexpr uint32_t kTileCursor = 0x14AD920;
inline constexpr uint32_t kTilePick = 0x656541;      // mov ebx,eax; mov [cursor],eax; ...; call
inline constexpr uint32_t kTilePickCall = 0x656552;  // call +0x656600 (hook at kTilePick + 8)
inline constexpr uint32_t kTileSetUp = 0x656600;

struct TilePiece {
    uint32_t rva;
    const char* pattern;
};
inline constexpr TilePiece kTilePieces[] = {
    {kTileKindTest, "8B 89 C0 01 00 00 83 F9 03 75 0D 48 8B CE E8"},
    {kTileFit, "40 53 55 57 41 56 41 57 48 81 EC 80 00 00 00"},
    {kTileChoose, "E8 ?? ?? ?? ?? 84 C0 0F 84"},
    {kTileEnd, "48 8B 4C 24 40 48 33 CC E8"},
    {kTileCursorRead, "8B 1D ?? ?? ?? ?? FF C3 81 E3 FF 00 00 80"},
    {kTilePick, "8B D8 89 05 ?? ?? ?? ?? 44 8B C3 49 8B D6 48 8B CD E8"},
};

struct Places {
    bool tiles = false;
};

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places p;
    bool all = true;
    for (const TilePiece& g : kTilePieces) {
        const size_t n = PatternSize(g.pattern);
        all = all && n && Matches(fetch(g.rva, n), g.pattern);
    }
    p.tiles = all && RelTarget(kTileKindTest + 14, 1, 5, fetch) == kTileFit &&
              RelTarget(kTileChoose, 1, 5, fetch) == kTileCameraMode &&
              RelTarget(kTileCursorRead, 2, 6, fetch) == kTileCursor &&
              RelTarget(kTilePick + 2, 2, 6, fetch) == kTileCursor &&
              RelTarget(kTilePickCall, 1, 5, fetch) == kTileSetUp;
    return p;
}

// Whether the second render skips its tile pick: the word, the places, and only in the second
// render of a pair (the left render, AER and the menus always take the game's path).
inline bool SkipsTile(bool word, bool found, bool secondRender) {
    return word && found && secondRender;
}

}  // namespace tsv::syncstereo::sharedshadows
