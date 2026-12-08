#pragma once

// The dropped-weapon finder (weapon_finder.txt, docs/WEAPON-SYSTEM.md): every weapon or
// scabbard lying in the world (the katana, its scabbard, the tanto, its sheath, and any later
// WeaponDef or ScabbardDef) gets a small glowing marker a little above it, like the game's own
// pickup dot, and keeps its orange highlight while it is in the loaded scene: bright within the
// force pull's reach, dimmer beyond it. No game or Windows code here, so it can be tested on its
// own (weapon_finder_selftest).
//
// The owner, 2026-12-07: "can we add a sort of UI similar to the little dot they show and the
// little glowing dots? Whenever we drop a scabbard or a weapon, because right now they're
// almost impossible to find in the tall grass. When they're on the ground, that orange
// highlight, it should be lit up if you are in the radius of the game scene where the object
// exists."
//
// The marker is drawn by the highlight's own pipeline (render/Highlight.h), filled
// (glow::Glow::fill), with no depth: it shows through grass and terrain. It is a small upright
// diamond of a nearly constant angular size (kMinDegrees to kMaxDegrees, times `size`),
// projected in each eye with the camera that eye's image is drawn with, so it sits at one
// depth. Within the force pull's reach it is brighter and pulses gently.
//
// In the loaded scene: from its drop until it is taken, pulled, or given back by a load, fast
// travel or Jin alive again (the scene it lay in is gone), and while it is within kSceneCm of
// Jin.
//
// weapon_finder.txt (on without it), words in any order:
//   off             no marker, and the highlight only within reach (as before the finder)
//   size <0.5..3>   the marker's size, times its own (1)
//   reach_only      the marker and the highlight only within the force pull's reach
//   dim <0..1>      the highlight's strength beyond reach (kDefaultDim); within it is 1

#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>

#include "render/GlowMath.h"

namespace tsv::finder {

// Things marked at once: the katana, its scabbard, the tanto, its sheath, and up to four loose
// enemy weapons (the weapon system's dynamic entries, WeaponObjects.h; bout 239). A new weapon
// or scabbard that can lie in the world takes one more.
inline constexpr int kMost = 8;

inline constexpr float kSceneCm = 100000.0f;  // 1 km from Jin: beyond, out of the scene
inline constexpr float kSceneBackCm = 90000.0f;  // and back in within this
inline constexpr float kWorldRadius = 3.0f;   // cm: the marker's size where that is in range
inline constexpr float kMinDegrees = 0.45f;   // its angular radius: never smaller (far away)
inline constexpr float kMaxDegrees = 1.1f;    // nor bigger (near)
inline constexpr float kLiftCm = 25.0f;       // above the thing, at the least
inline constexpr float kLiftRadii = 3.0f;     // and at least this many of its radii (far away)
inline constexpr float kTall = 1.5f;          // the diamond's half height, in radii
inline constexpr float kTip = 0.2f;           // its tips' radius, of its middle's
inline constexpr float kPulseSeconds = 1.4f;  // within reach
inline constexpr float kNearLow = 0.75f;      // within reach it pulses from this to 1
inline constexpr float kFarMarker = 0.55f;    // beyond reach
inline constexpr float kDefaultDim = 0.35f;   // the highlight beyond reach
inline constexpr float kMinSize = 0.5f;
inline constexpr float kMaxSize = 3.0f;
inline constexpr float kPi = 3.14159265f;

struct Config {
    bool on = true;
    float size = 1.0f;
    bool reachOnly = false;
    float dim = kDefaultDim;
};

inline float ValidSize(float size) {
    return size >= kMinSize && size <= kMaxSize ? size : 1.0f;
}

inline float ValidDim(float dim) { return dim >= 0.0f && dim <= 1.0f ? dim : kDefaultDim; }

// The words of weapon_finder.txt. `exists` false (no file) is the defaults; an empty file too.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) {
        return c;
    }
    std::istringstream words(text);
    std::string word;
    while (words >> word) {
        for (char& ch : word) {
            if (ch >= 'A' && ch <= 'Z') {
                ch = static_cast<char>(ch - 'A' + 'a');
            }
        }
        if (word == "off") {
            c.on = false;
        } else if (word == "on") {
            c.on = true;
        } else if (word == "reach_only") {
            c.reachOnly = true;
        } else if (word == "size" || word == "dim") {
            std::string number;
            if (!(words >> number)) {
                break;
            }
            float value = -1.0f;
            try {
                value = std::stof(number);
            } catch (...) {
                value = -1.0f;
            }
            if (word == "size") {
                c.size = ValidSize(value);
            } else {
                c.dim = ValidDim(value);
            }
        }
    }
    return c;
}

// How a thing is shown: not at all, beyond the force pull's reach, or within it.
enum class Level { Hidden, Far, Near };

inline const char* LevelName(Level l) {
    return l == Level::Near ? "within reach" : l == Level::Far ? "beyond reach" : "hidden";
}

// `handCm` the nearer tracked hand's distance (negative: no hand known), `reach` the force
// pull's (NativeDrop.h kPullReach). Off is as before the finder: within reach only.
inline Level LevelOf(const Config& c, bool inScene, float handCm, float reach) {
    if (!inScene) {
        return Level::Hidden;
    }
    if (handCm >= 0.0f && handCm <= reach) {
        return Level::Near;
    }
    return c.on && !c.reachOnly ? Level::Far : Level::Hidden;
}

// The orange highlight's strength (before its fade).
inline float HighlightStrength(const Config& c, Level l) {
    return l == Level::Near ? 1.0f : l == Level::Far ? ValidDim(c.dim) : 0.0f;
}

// The marker's strength (before its fade), `seconds` any steady clock: within reach it pulses
// gently between kNearLow and 1.
inline float MarkerStrength(const Config& c, Level l, double seconds) {
    if (!c.on || l == Level::Hidden) {
        return 0.0f;
    }
    if (l == Level::Far) {
        return kFarMarker;
    }
    const double phase = std::fmod(seconds, static_cast<double>(kPulseSeconds)) / kPulseSeconds;
    const float wave = 0.5f - 0.5f * static_cast<float>(std::cos(2.0 * kPi * phase));
    return kNearLow + (1.0f - kNearLow) * wave;
}

// The marker's angular radius (radians) at `distanceCm`: kWorldRadius, held between
// kMinDegrees and kMaxDegrees, times `size`.
inline float MarkerAngle(float distanceCm, float size) {
    constexpr float kRad = kPi / 180.0f;
    float angle = std::isfinite(distanceCm) && distanceCm > 0.0f
                      ? std::atan2(kWorldRadius, distanceCm)
                      : kMaxDegrees * kRad;
    angle = std::fmin(kMaxDegrees * kRad, std::fmax(kMinDegrees * kRad, angle));
    return angle * ValidSize(size);
}

// How far above the thing the marker is: kLiftCm, or kLiftRadii of its radius when that is
// more (far away), so it never sits on it.
inline float LiftCm(float distanceCm, float angle) {
    const float radius = std::isfinite(distanceCm) && distanceCm > 0.0f
                             ? distanceCm * std::tan(angle)
                             : 0.0f;
    return std::fmax(kLiftCm, kLiftRadii * radius);
}

// The marker in one image (as glow::Project): `at` the thing's middle in the world (cm, Z up),
// `camera` rows forward, left, up and position. False when there is nothing to show.
inline bool ProjectMarker(const float at[3], float strength, float size, const float camera[16],
                          float tanH, float tanV, glow::Glow* out) {
    *out = glow::Glow();
    if (!(strength > 0.0f) || !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    float d[3];
    for (int k = 0; k < 3; ++k) {
        d[k] = at[k] - camera[12 + k];
    }
    const float first = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float angle = MarkerAngle(first, size);
    d[2] += LiftCm(first, angle);
    const float distance = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float along[3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) {
            along[row] += d[k] * camera[row * 4 + k];
        }
    }
    if (!(along[0] >= glow::kNearest) || !std::isfinite(along[0]) || !std::isfinite(along[1]) ||
        !std::isfinite(along[2]) || !std::isfinite(distance)) {
        return false;
    }
    const float scale = 1.0f / (along[0] * tanV);
    const float x = -along[1] * scale;
    const float y = along[2] * scale;
    const float radius = distance * std::tan(angle) * scale;
    // An upright diamond: down its middle, widest half way, with rounded tips.
    for (int i = 0; i < glow::kPoints; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(glow::kPoints - 1);
        const float wide = 1.0f - std::fabs(1.0f - 2.0f * t);
        out->point[i][0] = x;
        out->point[i][1] = y + kTall * radius * (1.0f - 2.0f * t);
        out->point[i][2] = radius * (kTip + (1.0f - kTip) * wide);
        out->point[i][3] = 1.0f;
    }
    out->aspect = tanH / tanV;
    out->fill = 1.0f;
    out->strength = std::fmin(strength, 1.0f);
    return true;
}

// What one thing did since the last image, for the log.
enum class Event { None, Marked, OutOfScene, Taken };

// Whether one thing is in the loaded scene, and when it is marked and when it goes.
class Tracker {
public:
    // `dropped`: lying or falling in the world (not held, sheathed or being pulled);
    // `distanceCm` from Jin; `sceneChanged`: a load, fast travel or Jin alive again lately.
    Event Update(bool dropped, float distanceCm, bool sceneChanged) {
        const bool readable = std::isfinite(distanceCm) && distanceCm >= 0.0f;
        if (dropped && readable) {
            if (!marked_) {
                if (distanceCm <= (far_ ? kSceneBackCm : kSceneCm)) {
                    marked_ = true;
                    far_ = false;
                    return Event::Marked;
                }
                far_ = true;
                return Event::None;
            }
            if (distanceCm > kSceneCm) {
                marked_ = false;
                far_ = true;
                return Event::OutOfScene;
            }
            return Event::None;
        }
        far_ = false;
        if (!marked_) {
            return Event::None;
        }
        marked_ = false;
        // Gone with no take: a load, fast travel, a revival, or a place that cannot be read.
        return sceneChanged || (dropped && !readable) ? Event::OutOfScene : Event::Taken;
    }
    bool inScene() const { return marked_; }

private:
    bool marked_ = false;
    bool far_ = false;  // out of the scene by its distance
};

}  // namespace tsv::finder
