#pragma once

#include <cmath>
#include <cstdlib>
#include <cstring>

// The near plane of the views the mod poses (play, and cutscenes in Jin's eyes):
// docs/CUTSCENE-FLICKER.md.
//
// The game sets the main view's near plane on every blend of its environment volumes
// (`+0x61B908` calls View::SetNear `+0x8074C0` with max(NEAR_CLIP, 1 cm)). NEAR_CLIP is
// volume value 5, 10 cm in play; a cutscene's volumes change it for the game's own shot
// camera, shot by shot. In Jin's eyes that near plane is wrong: it is per shot, so near
// meshes are cut away or come back at each of the game's cuts. The mod's views get their
// own near plane instead, which is also the "culling sphere" at the head: what is nearer
// than it to the eye is never drawn, so a view inside a mesh shows nothing rather than its
// inside.
//
// view_near.txt (on with no file):
//   near_cull <cm>   the near plane in cm (1 to 120; default 16.5)
//   game_cutscene    in a cutscene in Jin's eyes, keep the cutscene's own near plane (A/B)
//   off              the game's near plane everywhere, as before
// Words and numbers may come in any order; a bare number is the distance too.
namespace tsv::viewnear {

// View::SetNear(view, cm): stores +0x664 and rebuilds the projection (vtable +0x150).
// Callers: the volumes' blend (+0x61B908), +0x99B163, and the cinematic code (+0xA3298E,
// +0xA32FEF) [static, 1110.1020].
inline constexpr unsigned kSetNearOffset = 0x8074C0;
inline constexpr unsigned char kSetNearBytes[20] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48,
                                                    0x8B, 0x01, 0x48, 0x8B, 0xD9, 0xF3, 0x0F,
                                                    0x11, 0x89, 0x64, 0x06, 0x00, 0x00};
inline constexpr unsigned kViewNear = 0x664;  // the view's near plane, cm

inline constexpr float kDefaultCm = 16.5f;  // the owner: 10% over the first 15 cm (45 was too big)
inline constexpr float kGameCm = 10.0f;  // NEAR_CLIP's default, the game's in play
inline constexpr float kMinCm = 1.0f;    // the game's own floor (+0x61B900)
inline constexpr float kMaxCm = 120.0f;

inline bool ValidCm(float cm) { return std::isfinite(cm) && cm >= kMinCm && cm <= kMaxCm; }

struct Settings {
    bool on = true;
    bool gameInCutscene = false;
    float cm = kDefaultCm;
    // Looking down (the owner, bout 184): the hollow inside Jin's chest armour shows through
    // the neck opening of his hidden head. Past `downFrom` degrees below level the near plane
    // grows to `downCm` by `downTo`, so the collar ring and the cavity (about 20-30 cm from the
    // eyes) are not drawn; the hands and the hilt at the hip (50 cm and more) still are.
    // "down_cull <cm>" sets it, "down_cull 0" turns it off.
    float downCm = 34.0f;
    float downFrom = 30.0f;
    float downTo = 55.0f;
    int unknown = 0;  // words not understood, for the log
};

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* p = text;
    bool expectNumber = false;
    bool expectDown = false;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') {
            ++p;
        }
        if (!*p) {
            break;
        }
        if (*p == '#') {  // a comment to the end of the line
            while (*p && *p != '\n') {
                ++p;
            }
            continue;
        }
        const char* start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != ',') {
            ++p;
        }
        const size_t n = static_cast<size_t>(p - start);
        char word[32]{};
        if (n >= sizeof(word)) {
            ++s.unknown;
            continue;
        }
        std::memcpy(word, start, n);
        char* end = nullptr;
        const float value = std::strtof(word, &end);
        if (end && end != word && *end == 0) {
            if (expectDown) {
                s.downCm = value <= 0.0f ? 0.0f : (ValidCm(value) ? value : s.downCm);
                expectDown = false;
            } else if (ValidCm(value)) {
                s.cm = value;
            } else {
                ++s.unknown;
            }
            expectNumber = false;
            continue;
        }
        if (expectNumber) {
            ++s.unknown;  // "near_cull" without a number after it
            expectNumber = false;
        }
        if (std::strcmp(word, "near_cull") == 0) {
            expectNumber = true;
        } else if (std::strcmp(word, "down_cull") == 0) {
            expectDown = true;
        } else if (std::strcmp(word, "off") == 0) {
            s.on = false;
        } else if (std::strcmp(word, "on") == 0) {
            s.on = true;
        } else if (std::strcmp(word, "game_cutscene") == 0) {
            s.gameInCutscene = true;
        } else {
            ++s.unknown;
        }
    }
    return s;
}

// The near plane (cm) for a SetNear call that asks for `gameCm`. `owned`: the view is one
// the mod poses (the eye view in play, or in Jin's eyes in a cutscene); `cutscene`: that
// pose is Jin's eyes in a cutscene. Other views (shadows, reflections, the game's own shot
// on the screen) keep the game's value.
inline float Near(float gameCm, bool owned, bool cutscene, const Settings& s,
                  float pitchDeg = 0.0f) {
    if (!s.on || !owned || (cutscene && s.gameInCutscene) || !ValidCm(s.cm)) {
        return gameCm;
    }
    // Looking down past downFrom: grow toward downCm (never in a cutscene, never below cm).
    if (!cutscene && s.downCm > s.cm && std::isfinite(pitchDeg) && s.downTo > s.downFrom) {
        const float below = -pitchDeg;
        float k = (below - s.downFrom) / (s.downTo - s.downFrom);
        k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
        return s.cm + (s.downCm - s.cm) * k;
    }
    return s.cm;
}

}  // namespace tsv::viewnear
