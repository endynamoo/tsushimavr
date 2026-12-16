#pragma once

// The native stereo profile (stereo_profile.txt; docs/NATIVE-STEREO.md "B13-profile"). Native
// stereo draws everything twice a tick, so the alternate-eye profile's fidelity (grass 4x,
// flowers 6x, sun shadows 2x) costs twice. The owner, 2026-12-14 in the headset: "reduce
// fidelity, but increase draw distance and shadow draw distance" ("shadows only get drawn about
// 3 meters in front of me ... We need it 10 times that"). While native stereo runs, this
// profile's values replace foliage.txt's layers, shadow_distance.txt's scale and (when
// native_stereo.txt has no lod_scale=) the LOD scale; alternate eyes keep today's files as they
// are. No game or Windows code here (stereo_profile_selftest).
//
// The sun's near cascades [static, our disassembly of build v1053.9.1110.1020]: the cascade fit
// (+0x653E50, SyncStereo.h kCascadeFit) copies the view's split distances ([view+0xF4], a count
// at +0x100; the sun's view +0x33B2E80 is made with 910 and 3000 cm by +0x63EC60), and at
// +0x6541CD multiplies each by 0.9 / fov, fov being the camera's +0x678 rounded up to the next
// of 0.35, 0.9, 1.1, 1.5 (or itself above 1.5). The flat game's 51.6 degree view is 0.9 rad:
// factor 1. The headset's view is 1.92 rad: factor 0.469, so the sharp cascade ends at 4.3 m
// instead of 9.1 m and the next at 14 m instead of 30 m. Grass and small casters show in the
// near cascades only, so in the headset their shadows end a few metres away (the owner's
// "3 m"; in the game's settings preview, at the flat view's width, they reach further).
// `near x` puts the splits at x times the flat game's (the 0.9 / fov taken back out).

#include <cmath>
#include <cstdint>
#include <string>

#include "game/FoliageLayers.h"

namespace tsv::stereoprofile {

// --- What the game has --------------------------------------------------------------------------

// movaps xmm0, xmm14 (0.9); divss xmm0, xmm8 (fov); mulss xmm7/xmm6/xmm1, xmm0; then the three
// stores. The hook is at the first store (kSplitStore): xmm7, xmm6, xmm1 are the three split
// distances (cm, already times 0.9 / fov), xmm0 that factor, xmm8 the fov, rsi the view.
inline constexpr uintptr_t kSplitScale = 0x6541CD;
inline constexpr uint8_t kSplitBytes[] = {
    0x41, 0x0F, 0x28, 0xC6,              // movaps xmm0, xmm14
    0xF3, 0x41, 0x0F, 0x5E, 0xC0,        // divss xmm0, xmm8
    0xF3, 0x0F, 0x59, 0xF8,              // mulss xmm7, xmm0
    0xF3, 0x0F, 0x59, 0xF0,              // mulss xmm6, xmm0
    0xF3, 0x0F, 0x59, 0xC8,              // mulss xmm1, xmm0
    0xF3, 0x0F, 0x11, 0x7D, 0x20,        // movss [rbp+0x20], xmm7   <- the hook
    0xF3, 0x0F, 0x11, 0x75, 0x24,        // movss [rbp+0x24], xmm6
    0xF3, 0x0F, 0x11, 0x4D, 0x28,        // movss [rbp+0x28], xmm1
};
inline constexpr uintptr_t kSplitStore = kSplitScale + 21;
inline constexpr uintptr_t kViewKindAt = 0x1C0;  // int: 0 the sun's cascades (+0x63EC60's edx)
inline constexpr float kFlatFov = 0.9f;          // xmm14 there (+0x1117578), the flat game's
// CSM2_SHADOW_DISTANCE (ShadowDistance.h): the last cascade's end, cm. A split stays under it.
inline constexpr uintptr_t kFarDistance = 0x14AD844;
inline constexpr float kMostShareOfFar = 0.6f;

// --- The words ------------------------------------------------------------------------------------

inline constexpr float kNearGame = 0.0f;  // `near game`: the splits left as the game makes them
inline constexpr float kNearLeast = 0.25f;
inline constexpr float kNearMost = 6.0f;

struct Settings {
    bool file = false;    // stereo_profile.txt is there
    bool on = true;       // `off`: native stereo uses the same files as alternate eyes
    // foliage.txt's layers (FoliageLayers.h ranges), while native stereo runs. Since 2026-12-16
    // one set of distances (docs/NATIVE-STEREO.md "One set of radii"): under native stereo the
    // view's LOD scale is lod x the game's (4..9), which the game clamps to 2 for the grass, so the
    // grass's distances are 25 m x grass (the detailed ring and its morph), 50 m x flowers (the
    // second range's end) and 420 m x far (the far end), whatever the bushes. These keep the
    // owner's tested 2026-12-14 distances (66.7 m, 66.7 m, 420 m), which the old rule made from
    // grass 4, flowers 2, far 1.5 by taking bushes 1.5 out of the clamped 2.
    float grass = 2.7f;    // the detailed blades' ring: 67.5 m
    float flowers = 1.35f; // the second shader range's end: 67.5 m, with the ring (6 flickered, 2026-12-14)
    float farLayer = 1.0f; // the grass's far end: 420 m
    float bushes = 1.5f;   // every mesh's LOD (as alternate eyes)
    // shadows 1 (ns-popin, 2026-12-14 14:22): with `shadows 2` the owner saw the tree tops'
    // shadow shapes on the ground flicker; `shadows 1` ended it ("clear now, looks great").
    float shadows = 1.0f; // the sun's shadow distance, times the game's (alternate eyes: 2)
    // The sun's near cascades, times the flat game's (kNearGame: as is). `near 1` since
    // 2026-12-16: the flat game's 9.1 m and 30 m, the splits the game is made for. The headset's
    // own (near game) are 4.3 m and 14.1 m: the sharp-to-blurry line 4 m and 14 m away, and the
    // last cascade (14 to 200 m) 14 times the second's size ("a sharp transition of sharp shadows
    // right into blurry shadows"). `near 3.75` once made the left eye's soft tree shadows flicker
    // (2026-12-14 13:57, before the sun was pinned); `near game` stays the word to go back.
    float nearShadows = 1.0f;
    float lod = 6.0f;     // native_stereo.txt's lod_scale= when that file does not say (the owner's 2026-12-16)
};

inline bool Within(float v, float least, float most) { return v >= least && v <= most; }

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

inline bool Number(const std::string& w, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (end != w.c_str() + w.size() || !(v == v)) return false;
    *out = v;
    return true;
}

// stereo_profile.txt: words on any lines, `word value` or `word=value`, '#' comments, any case,
// the last wins. A value out of range leaves the default.
//   off | on
//   grass <1..4>  flowers <1..8>  far <0.5..3>  bushes <0.5..3>   (foliage.txt's layers;
//                 under native stereo 25 m x grass, 50 m x flowers, 420 m x far)
//   shadows <0.5..4>              the sun's shadow distance (shadow_distance.txt's number)
//   near <0.25..6> | near game    the sun's near cascades, times the flat game's
//   lod <0.5..8>                  lod_scale= when native_stereo.txt has none (8 since 2026-12-15)
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.file = exists;
    if (!exists) return s;
    std::string words[128];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 128; ++i) {
        char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
            ch = ' ';
        }
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '=' || ch == ',') {
            if (!word.empty()) words[count++] = Lower(word);
            word.clear();
        } else {
            word += ch;
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "on" || w == "off") {
            s.on = w == "on";
            continue;
        }
        if (i + 1 >= count) break;
        const std::string& next = words[i + 1];
        float v = 0.0f;
        const bool num = Number(next, &v);
        bool took = true;
        if (w == "grass") { if (num && Within(v, 1.0f, 4.0f)) s.grass = v; }
        else if (w == "flowers" || w == "flower") { if (num && Within(v, 1.0f, 8.0f)) s.flowers = v; }
        else if (w == "far") { if (num && Within(v, 0.5f, 3.0f)) s.farLayer = v; }
        else if (w == "bushes" || w == "bush") { if (num && Within(v, 0.5f, 3.0f)) s.bushes = v; }
        else if (w == "shadows") { if (num && Within(v, 0.5f, 4.0f)) s.shadows = v; }
        else if (w == "near") {
            if (next == "game" || next == "off") s.nearShadows = kNearGame;
            else if (num && Within(v, kNearLeast, kNearMost)) s.nearShadows = v;
        } else if (w == "lod") { if (num && Within(v, 0.5f, 8.0f)) s.lod = v; }
        else took = false;
        if (took) ++i;
    }
    return s;
}

inline bool Same(const Settings& a, const Settings& b) {
    return a.file == b.file && a.on == b.on && a.grass == b.grass && a.flowers == b.flowers &&
           a.farLayer == b.farLayer && a.bushes == b.bushes && a.shadows == b.shadows &&
           a.nearShadows == b.nearShadows && a.lod == b.lod;
}

// Whether the profile is in force: native stereo's pairs run and the file does not say off.
inline bool Active(const Settings& s, bool pairs) { return pairs && s.on; }

// foliage.txt's targets (FoliageLayers.h Resolve) with the profile's layers while it is in
// force; as they were otherwise.
inline foliage::Targets Layers(foliage::Targets t, const Settings& s, bool active) {
    if (!active) return t;
    t.scale[foliage::kGrass] = s.grass;
    t.scale[foliage::kFlowers] = s.flowers;
    t.scale[foliage::kFar] = s.farLayer;
    t.scale[foliage::kBushes] = s.bushes;
    return t;
}

// shadow_distance.txt's number, or the profile's while it is in force.
inline float SunShadows(float fileScale, const Settings& s, bool active) {
    return active ? s.shadows : fileScale;
}

// --- The near cascades --------------------------------------------------------------------------

// One split as the hook writes it back. `split` the game's (cm, times `factor`), `factor` the
// game's 0.9 / fov, `near` the profile's (kNearGame: as is), `farCm` the last cascade's end.
// 0 (an unused split) and anything not a distance are left alone.
inline float NearSplit(float split, float factor, float nearShadows, float farCm) {
    if (nearShadows == kNearGame || !(split > 0.0f && split < 1.0e6f) ||
        !(factor > 0.05f && factor <= 4.0f) || !Within(nearShadows, kNearLeast, kNearMost)) {
        return split;
    }
    float v = split / factor * nearShadows;
    if (farCm > 0.0f && farCm < 1.0e7f && v > farCm * kMostShareOfFar) v = farCm * kMostShareOfFar;
    return v;
}

// The three splits together; they stay in order (a later one never under an earlier one).
inline void NearSplits(float split[3], float factor, float nearShadows, float farCm) {
    float last = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float was = split[i];
        float v = NearSplit(was, factor, nearShadows, farCm);
        if (was > 0.0f && v < last) v = last;
        split[i] = v;
        if (v > 0.0f) last = v;
    }
}

}  // namespace tsv::stereoprofile
